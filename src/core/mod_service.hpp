#pragma once

#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include <QCoro/QCoroTask>

#include "core/error.hpp"
#include "core/events.hpp"
#include "core/profiler.hpp"
#include "core/providers/factory.hpp"
#include "core/services/metadata_cache.hpp"
#include "core/services/startup_impact_service/service.hpp"

namespace px::modrim {

class CoreContext;
class DownloadManager;
class ModWatcher;

// Progress of a running reload, for the header progress bar. An empty `text`
// means the reload finished; `total` 0 means indeterminate.
struct RefreshProgress {
  QString text;
  int done = 0;
  int total = 0;
};

// Orchestrates mod discovery and lifecycle across a set of providers.
class ModService {
 public:
  // `ctx` is not owned and must outlive the service. Without a
  // `metadata_cache`, one is created in the config folder when the context has
  // a config service.
  ModService(CoreContext& ctx, providers::ProviderList providers,
             std::unique_ptr<services::MetadataCache> metadataCache = nullptr);
  ~ModService();

  ModService(const ModService&) = delete;
  ModService& operator=(const ModService&) = delete;

  startup_impact::StartupImpactService& startupImpact() noexcept {
    return m_startupImpact;
  }

  // The watcher that turns external filesystem changes into reloads.
  ModWatcher& watcher() noexcept;
  // Rebinds the watcher to the current download manager; `nullptr` detaches
  // before the previous manager dies.
  void setWatcherDownloads(DownloadManager* downloads);

  // Replaces the provider set.
  void resetProviders(providers::ProviderList providers);
  QHash<QString, QString> providerColors() const;

  // Starts the initial discovery and startup-impact read now, so they overlap
  // window construction. Nothing is published until reload() awaits them.
  void prefetch();

  // Reparses About.xml files when `full` is set. Overlapping calls are
  // serialized: a call made while one runs coalesces into a single rerun after
  // it. `preserveUnsavedActive` keeps the in-memory active order (pruning
  // removed UUIDs) instead of applying ModsConfig.xml.
  QCoro::Task<Result<void>> reload(bool full = false,
                                   bool preserveUnsavedActive = false);

  // Re-reads the active order from ModsConfig.xml, discarding unsaved edits.
  void reloadActiveFromDisk();
  // Keeps the current active order and treats it as saved, dismissing an
  // external ModsConfig.xml change.
  void keepActiveEdits();

  // Available mod-list snapshots, newest first.
  QStringList getSnapshots() const;
  // Restores a snapshot to ModsConfig.xml and reloads live state.
  QCoro::Task<bool> restoreSnapshot(QString snapshotPath);
  // Persists the given active UUIDs as ModsConfig.xml.
  QCoro::Task<bool> saveActiveLayout(QStringList activeIds);

  QCoro::Task<void> close();
  // Synchronous teardown for use after the event loop has stopped.
  void closeSync();

  Event<std::monostate> modsChanged;
  // Drives the header progress bar while reload() parses mods.
  Event<RefreshProgress> reloadProgressChanged;
  // An external ModsConfig.xml change arrived while the active order has
  // unsaved edits; the UI chooses reloadActiveFromDisk() or keepActiveEdits().
  Event<std::monostate> externalModsConfigChanged;

 private:
  struct ReloadRequest;
  struct Prefetch {
    Profiler timer;
    QCoro::Task<Result<providers::ModMap>> discovery;
    QCoro::Task<Result<std::optional<startup_impact::StartupImpactReport>>>
        impact;
  };

  QCoro::Task<Result<providers::ModMap>> discoverOne(
      providers::BaseModProvider& provider, Profiler& timer, bool forceReparse,
      providers::ScanBatch& batch);
  QCoro::Task<Result<providers::ModMap>> collect(Profiler& timer,
                                                 bool forceReparse,
                                                 bool emitProgress = false);
  QCoro::Task<void> drainPrefetch();
  QCoro::Task<Result<void>> runRefreshPipeline(const QString& label,
                                               bool forceReparse,
                                               bool preserveUnsavedActive);
  QCoro::Task<void> runWatcherReload(bool full, bool preserveUnsavedActive);
  QCoro::Task<void> drainWatcherReloads();
  void scheduleWatcherReload(bool full, bool preserveUnsavedActive);
  void onModDirectoriesChanged();
  void onModsConfigChanged();
  void updateWatchedPaths(const AppConfig& cfg);
  QString snapshotsDir() const;

  CoreContext& m_ctx;
  providers::ProviderList m_providers;
  std::unique_ptr<services::MetadataCache> m_metadataCache;
  startup_impact::StartupImpactService m_startupImpact;
  std::unique_ptr<ModWatcher> m_watcher;
  Event<AppConfig>::Id m_configChangedId = 0;
  // Heap-stored so the running discovery coroutine keeps a valid timer
  // reference when a reload takes ownership of the prefetch.
  std::unique_ptr<Prefetch> m_prefetch;
  // Serializes ModsConfig.xml writes; they run on the thread pool.
  mutable QMutex m_saveMutex;
  bool m_closing = false;
  bool m_reloadRunning = false;
  std::shared_ptr<ReloadRequest> m_pendingReload;
  // Watcher-triggered reloads outlive their signal handlers; each task stays
  // alive until it completes (finished ones are pruned on the next trigger).
  std::vector<QCoro::Task<void>> m_watcherReloads;
};

}  // namespace px::modrim
