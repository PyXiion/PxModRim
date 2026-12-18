#include "core/mod_service.hpp"

#include <QDir>
#include <QFuture>
#include <QPromise>
#include <QScopeGuard>
#include <QSet>
#include <algorithm>
#include <utility>
#include <vector>

#include <QCoro/QCoroFuture>

#include <spdlog/spdlog.h>

#include "core/context.hpp"
#include "core/mods_config.hpp"
#include "core/services/diagnostics_service.hpp"
#include "core/services/mod_discovery.hpp"
#include "core/services/mod_watcher.hpp"

namespace px::modrim {

namespace {

QString configFolderOf(const CoreContext& ctx) {
  return QString::fromStdString(ctx.config().paths.config_folder);
}

}  // namespace

struct ModService::ReloadRequest {
  bool full = false;
  bool preserveUnsavedActive = false;
  std::optional<Result<void>> result;
  QPromise<void> completion;

  ReloadRequest() { completion.start(); }
};

ModService::ModService(CoreContext& ctx, providers::ProviderList providers,
                       std::unique_ptr<services::MetadataCache> metadataCache)
    : m_ctx(ctx),
      m_providers(std::move(providers)),
      m_metadataCache(std::move(metadataCache)),
      m_startupImpact(ctx) {
  if (!m_metadataCache) {
    m_metadataCache = std::make_unique<services::MetadataCache>(
        services::metadataCachePath(ctx.configService().directory()));
  }
  m_watcher =
      std::make_unique<ModWatcher>(ctx.config().paths, &ctx.downloads());
  QObject::connect(m_watcher.get(), &ModWatcher::modDirectoriesChanged,
                   m_watcher.get(), [this] { onModDirectoriesChanged(); });
  QObject::connect(m_watcher.get(), &ModWatcher::modsConfigChanged,
                   m_watcher.get(), [this] { onModsConfigChanged(); });
  m_configChangedId = ctx.configChanged().connect(
      [this](const AppConfig& cfg) { updateWatchedPaths(cfg); });
}

ModService::~ModService() {
  m_closing = true;
  if (m_configChangedId != 0) {
    m_ctx.configChanged().disconnect(m_configChangedId);
  }
}

ModWatcher& ModService::watcher() noexcept { return *m_watcher; }

void ModService::setWatcherDownloads(DownloadManager* downloads) {
  m_watcher->setDownloads(downloads);
}

void ModService::resetProviders(providers::ProviderList providers) {
  m_providers = std::move(providers);
}

QHash<QString, QString> ModService::providerColors() const {
  QHash<QString, QString> colors;
  for (const auto& provider : m_providers) {
    colors.insert(provider->providerId(), provider->color());
  }
  return colors;
}

QCoro::Task<Result<providers::ModMap>> ModService::discoverOne(
    providers::BaseModProvider& provider, Profiler& timer, bool forceReparse,
    providers::ScanBatch& batch) {
  auto scope = timer(QStringLiteral("provider.%1").arg(provider.providerId()));
  co_return co_await provider.discover(m_ctx.targetVersion(), &timer,
                                       m_metadataCache.get(), forceReparse,
                                       &batch);
}

QCoro::Task<Result<providers::ModMap>> ModService::collect(Profiler& timer,
                                                           bool forceReparse,
                                                           bool emitProgress) {
  // Each provider profiles into its own tree, since their discoveries
  // interleave.
  auto scope = timer(QStringLiteral("discover"));

  // Shared by every provider of this refresh, and alive until all of them have
  // joined.
  providers::ScanBatch batch;
  if (emitProgress) {
    batch.setProgressCallback([this, forceReparse](int done, int total) {
      reloadProgressChanged.notify(RefreshProgress{
          forceReparse
              ? QStringLiteral("Rescanning mods: %1 / %2").arg(done).arg(total)
              : QStringLiteral("Refreshing mods: %1 / %2").arg(done).arg(total),
          done, total});
    });
  }
  std::vector<std::unique_ptr<Profiler>> childTimers;
  std::vector<QCoro::Task<Result<providers::ModMap>>> tasks;
  childTimers.reserve(m_providers.size());
  tasks.reserve(m_providers.size());
  for (const auto& provider : m_providers) {
    childTimers.push_back(std::make_unique<Profiler>());
    tasks.push_back(
        discoverOne(*provider, *childTimers.back(), forceReparse, batch));
  }

  providers::ModMap allMods;
  std::optional<Error> failure;
  for (std::size_t i = 0; i < tasks.size(); ++i) {
    auto result = co_await tasks[i];
    timer.adopt(*childTimers[i]);
    if (!result) {
      if (!failure) {
        failure = result.error();
      }
      continue;
    }
    for (auto it = result->cbegin(); it != result->cend(); ++it) {
      allMods.insert(it.key(), it.value());
    }
  }
  if (failure) {
    co_return std::unexpected(*failure);
  }

  if (m_metadataCache) {
    auto prune = timer(QStringLiteral("cache_prune"));
    QStringList modPaths;
    for (const auto& mod : allMods) {
      if (mod->modPath()) {
        modPaths.append(*mod->modPath());
      }
    }
    const QStringList livePaths = co_await providers::runOnPool<QStringList>(
        nullptr, [modPaths] { return services::normalizePaths(modPaths); });
    co_await m_metadataCache->pruneDisappeared(
        QSet<QString>(livePaths.cbegin(), livePaths.cend()));
  }

  co_return allMods;
}

void ModService::prefetch() {
  if (m_prefetch) {
    return;
  }
  m_ctx.diagnosticsService().prefetch();
  m_prefetch = std::make_unique<Prefetch>();
  m_prefetch->discovery = collect(m_prefetch->timer, false);
  m_prefetch->impact = m_startupImpact.load();
}

QCoro::Task<Result<void>> ModService::runRefreshPipeline(
    const QString& label, bool forceReparse, bool preserveUnsavedActive) {
  Profiler timer;
  auto scope = timer(QStringLiteral("mod_service.%1").arg(label));
  const auto clearProgress =
      qScopeGuard([this] { reloadProgressChanged.notify(RefreshProgress{}); });
  reloadProgressChanged.notify(
      RefreshProgress{forceReparse ? QStringLiteral("Rescanning all mods…")
                                   : QStringLiteral("Refreshing mods…"),
                      0, 0});

  // A forced rescan never reuses the startup discovery; a prefetch left behind
  // (only possible for a forced first refresh) is drained by close().
  std::unique_ptr<Prefetch> prefetched;
  if (m_prefetch && !forceReparse) {
    prefetched = std::move(m_prefetch);
  }
  QCoro::Task<Result<providers::ModMap>> discovery;
  QCoro::Task<Result<std::optional<startup_impact::StartupImpactReport>>>
      impact;
  Profiler discoverTimer;
  if (prefetched) {
    discovery = std::move(prefetched->discovery);
    impact = std::move(prefetched->impact);
  } else {
    discovery = collect(discoverTimer, forceReparse, /*emitProgress=*/true);
    impact = m_startupImpact.load();
  }
  Profiler diagnosticsTimer;
  auto diagnostics = m_ctx.diagnosticsService().initialize(&diagnosticsTimer);

  auto discovered = co_await std::move(discovery);

  // Publishes the discovered state only after the window exists (the pipeline
  // starts post-show) and before the other reads join, as before. The prefetch
  // itself publishes nothing.
  if (discovered) {
    auto resolve = timer(QStringLiteral("resolve_active"));
    if (preserveUnsavedActive) {
      m_ctx.updateDiscoveredModsKeepingActive(std::move(*discovered));
    } else {
      const QStringList active =
          services::resolveActiveUuids(*discovered, configFolderOf(m_ctx));
      m_ctx.load(std::move(*discovered), active);
    }
  }

  co_await diagnostics;
  const auto loaded = co_await std::move(impact);
  timer.adopt(prefetched ? prefetched->timer : discoverTimer);
  timer.adopt(diagnosticsTimer);

  if (!discovered) {
    co_return std::unexpected(discovered.error());
  }
  if (!loaded) {
    co_return std::unexpected(loaded.error());
  }

  reloadProgressChanged.notify(
      RefreshProgress{QStringLiteral("Updating diagnostics…"), 0, 0});
  m_ctx.diagnosticsService().rebuild(m_ctx.activeUuids(), &timer);
  spdlog::debug("Profile report:\n{}", timer.render().toStdString());
  modsChanged.notify(std::monostate{});
  co_return {};
}

QCoro::Task<void> ModService::drainPrefetch() {
  std::unique_ptr<Prefetch> prefetched = std::move(m_prefetch);
  if (!prefetched) {
    co_return;
  }
  (void)co_await std::move(prefetched->discovery);
  (void)co_await std::move(prefetched->impact);
}

QString ModService::snapshotsDir() const {
  return QDir(m_ctx.configService().directory())
      .filePath(QStringLiteral("snapshots"));
}

QCoro::Task<Result<void>> ModService::reload(bool full,
                                             bool preserveUnsavedActive) {
  if (m_reloadRunning) {
    if (!m_pendingReload) {
      m_pendingReload = std::make_shared<ReloadRequest>();
    }
    const std::shared_ptr<ReloadRequest> pending = m_pendingReload;
    pending->full = pending->full || full;
    pending->preserveUnsavedActive =
        pending->preserveUnsavedActive || preserveUnsavedActive;
    QFuture<void> finished = pending->completion.future();
    co_await finished;
    co_return *pending->result;
  }

  m_reloadRunning = true;
  const auto stopRunning = qScopeGuard([this] { m_reloadRunning = false; });

  // The prefetch marks the startup refresh, whose rule download waits for
  // initAll(). Every later reload (settings, snapshot restore, downloads) is
  // past startup and refreshes stale rules itself.
  const bool startup = m_prefetch != nullptr;
  auto result = co_await runRefreshPipeline(QStringLiteral("reload"), full,
                                            preserveUnsavedActive);
  if (result && !startup) {
    m_ctx.diagnosticsService().startBackgroundRefresh();
  }

  // A reload requested while this one ran is rerun only after the pipeline (and
  // its m_ctx.load()) finished, so discoveries never interleave.
  while (m_pendingReload) {
    const std::shared_ptr<ReloadRequest> next =
        std::exchange(m_pendingReload, nullptr);
    auto rerun = co_await runRefreshPipeline(
        QStringLiteral("reload"), next->full, next->preserveUnsavedActive);
    if (rerun) {
      m_ctx.diagnosticsService().startBackgroundRefresh();
    }
    next->result = std::move(rerun);
    next->completion.finish();
  }
  co_return result;
}

void ModService::reloadActiveFromDisk() {
  m_ctx.setLoadedActive(
      services::resolveActiveUuids(m_ctx.allMods(), configFolderOf(m_ctx)));
}

void ModService::keepActiveEdits() { m_ctx.markActiveAsLoaded(); }

void ModService::updateWatchedPaths(const AppConfig& cfg) {
  if (cfg.paths != m_watcher->paths()) {
    m_watcher->setPaths(cfg.paths);
  }
}

void ModService::onModDirectoriesChanged() {
  if (m_closing) {
    return;
  }
  scheduleWatcherReload(false, m_ctx.hasUnsavedActiveChanges());
}

void ModService::onModsConfigChanged() {
  if (m_closing) {
    return;
  }
  if (m_ctx.hasUnsavedActiveChanges()) {
    externalModsConfigChanged.notify(std::monostate{});
    return;
  }
  reloadActiveFromDisk();
}

void ModService::scheduleWatcherReload(bool full, bool preserveUnsavedActive) {
  std::erase_if(m_watcherReloads,
                [](QCoro::Task<void>& task) { return task.isReady(); });
  m_watcherReloads.push_back(runWatcherReload(full, preserveUnsavedActive));
}

QCoro::Task<void> ModService::runWatcherReload(bool full,
                                               bool preserveUnsavedActive) {
  auto result = co_await reload(full, preserveUnsavedActive);
  if (!result) {
    spdlog::warn("Watcher reload failed: {}",
                 result.error().message.toStdString());
  }
}

QCoro::Task<void> ModService::drainWatcherReloads() {
  while (!m_watcherReloads.empty()) {
    std::vector<QCoro::Task<void>> tasks = std::move(m_watcherReloads);
    m_watcherReloads.clear();
    for (auto& task : tasks) {
      co_await task;
    }
  }
}

QStringList ModService::getSnapshots() const {
  return px::modrim::getSnapshots(snapshotsDir());
}

QCoro::Task<bool> ModService::restoreSnapshot(QString snapshotPath) {
  const QString configFolder = configFolderOf(m_ctx);
  const QString snapshots = snapshotsDir();
  if (configFolder.isEmpty()) {
    spdlog::warn("Cannot restore snapshot: configuration is incomplete");
    co_return false;
  }

  const QString configPath = modsConfigPath(configFolder);
  m_watcher->beginConfigWrite();
  auto restored = px::modrim::restoreSnapshot(
      snapshotPath, configPath, snapshots, m_ctx.config().max_snapshots);
  m_watcher->endConfigWrite();
  if (!restored) {
    spdlog::warn("Failed to restore snapshot: {}",
                 restored.error().message.toStdString());
    co_return false;
  }
  auto reloaded = co_await reload();
  if (!reloaded) {
    spdlog::error("Reload after snapshot restore failed: {}",
                  reloaded.error().message.toStdString());
    co_return false;
  }
  co_return true;
}

QCoro::Task<bool> ModService::saveActiveLayout(QStringList activeIds) {
  const QString configFolder = configFolderOf(m_ctx);
  if (configFolder.isEmpty()) {
    co_return false;
  }

  const auto& mods = m_ctx.allMods();
  QList<CaseInsensitiveStr> packageIds;
  for (const QString& uuid : activeIds) {
    if (auto about = std::dynamic_pointer_cast<AboutXmlMod>(mods.value(uuid))) {
      packageIds.append(about->packageId);
    }
  }
  const QString configPath = modsConfigPath(configFolder);
  const QString targetVersion = m_ctx.targetVersion();
  const int maxSnapshots = m_ctx.config().max_snapshots;
  const QString snapshotsPath = snapshotsDir();

  m_watcher->beginConfigWrite();
  auto written = co_await providers::runOnPool<Result<void>>(
      nullptr, [this, configPath, snapshotsPath, targetVersion, maxSnapshots,
                packageIds = std::move(packageIds)] {
        QMutexLocker lock(&m_saveMutex);
        const auto existing = parseModsConfig(configPath);
        ModsConfig data;
        data.version = targetVersion;
        data.activeMods = packageIds;
        data.knownExpansions =
            existing ? existing->knownExpansions : QList<CaseInsensitiveStr>{};
        return writeModsConfig(configPath, data, snapshotsPath, maxSnapshots);
      });
  m_watcher->endConfigWrite();
  if (!written) {
    spdlog::warn("Failed to save ModsConfig.xml: {}",
                 written.error().message.toStdString());
    co_return false;
  }
  m_ctx.setLoadedActive(activeIds);
  co_return true;
}

QCoro::Task<void> ModService::close() {
  m_closing = true;
  co_await drainWatcherReloads();
  co_await drainPrefetch();
  if (m_metadataCache) {
    co_await m_metadataCache->close();
  }
}

void ModService::closeSync() {
  // closeSync runs after a setup failure, which precedes the prefetch. A live
  // prefetch must be drained by close(): its provider scans borrow stack state.
  Q_ASSERT(!m_prefetch);
  // Destroying the cache closes its connection and joins its worker thread.
  m_metadataCache.reset();
}

}  // namespace px::modrim
