#include "core/providers/base.hpp"

#include <QDir>
#include <QFileInfo>
#include <filesystem>
#include <system_error>

#include <spdlog/spdlog.h>

#include "core/models/metadata/parsing.hpp"
#include "core/utils.hpp"

namespace px::modrim::providers {

namespace {

std::filesystem::path toFsPath(const QString& path) {
  return QFileInfo(path).filesystemFilePath();
}

QString fromFsPath(const std::filesystem::path& path) {
  return QDir::fromNativeSeparators(QFileInfo(path).filePath());
}

Result<ParsedMod> parseOne(const ModCandidate& candidate,
                           const QString& targetVersion) {
  auto mod = createListedModFromPath(candidate.modPath, targetVersion, true,
                                     candidate.aboutXmlPath);
  if (!mod) {
    return std::unexpected(mod.error());
  }
  return ParsedMod{std::move(*mod), candidate};
}

}  // namespace

QList<ModDirectory> scanModDirectory(const QString& modsPath,
                                     bool classifyPublishedFileId) {
  std::error_code ec;
  const std::filesystem::path rootFs = toFsPath(modsPath);
  if (!std::filesystem::is_directory(rootFs, ec)) {
    spdlog::warn("Mod directory not found: {}", modsPath.toStdString());
    return {};
  }

  QList<ModDirectory> found;
  std::filesystem::directory_iterator entry(
      rootFs, std::filesystem::directory_options::skip_permission_denied, ec);
  const std::filesystem::directory_iterator end;
  while (!ec && entry != end) {
    std::error_code entryEc;
    if (entry->is_directory(entryEc)) {
      const QString modPath = fromFsPath(entry->path());
      if (const auto about = findAboutXmlFile(modPath)) {
        bool hasPublishedFileId = false;
        if (classifyPublishedFileId) {
          std::error_code existsEc;
          hasPublishedFileId = std::filesystem::exists(
              entry->path() / "About" / "PublishedFileId.txt", existsEc);
        }
        found.append(ModDirectory{modPath, about->path, about->mtime,
                                  about->size, hasPublishedFileId});
      }
    }
    entry.increment(ec);
  }
  return found;
}

QList<ModDirectory> ScanBatch::scan(const QString& path) {
  std::shared_ptr<PathScan> entry;
  {
    QMutexLocker locker(&m_mutex);
    const auto found = m_scans.find(path);
    if (found == m_scans.end()) {
      entry = std::make_shared<PathScan>();
      m_scans.insert(path, entry);
    } else {
      entry = *found;
    }
  }

  QMutexLocker locker(&entry->mutex);
  if (!entry->done) {
    entry->mods = scanModDirectory(path, true);
    entry->done = true;
  }
  return entry->mods;
}

void ScanBatch::setProgressCallback(ProgressFn callback) {
  QMutexLocker locker(&m_progressMutex);
  m_progress = std::move(callback);
}

void ScanBatch::addTotal(int delta) {
  m_total.fetch_add(delta);
  reportProgress();
}

void ScanBatch::advance(int delta) {
  m_done.fetch_add(delta);
  reportProgress();
}

void ScanBatch::reportProgress() {
  ProgressFn callback;
  {
    QMutexLocker locker(&m_progressMutex);
    callback = m_progress;
  }
  if (callback) {
    callback(m_done.load(), m_total.load());
  }
}

BaseModProvider::BaseModProvider(QString providerId, QString color,
                                 QString path, QThreadPool* pool)
    : m_providerId(std::move(providerId)),
      m_color(std::move(color)),
      m_path(std::move(path)),
      m_pool(pool) {}

QCoro::Task<Result<ModMap>> BaseModProvider::discover(
    QString targetVersion, Profiler* timer, MetadataCacheStore* metadataCache,
    bool forceReparse, ScanBatch* batch) {
  Profiler ownTimer;
  Profiler& tm = timer ? *timer : ownTimer;

  spdlog::debug("{} scanning: {}", m_providerId.toStdString(),
                m_path.toStdString());
  QList<ModDirectory> dirs;
  {
    auto scope = tm("scan_dir");
    dirs = co_await runOnPool<QList<ModDirectory>>(nullptr, [this, batch]() {
      if (batch) {
        return scanDirectories(*batch);
      }
      ScanBatch ownBatch;
      return scanDirectories(ownBatch);
    });
  }

  auto discovered = co_await loadMods(std::move(dirs), std::move(targetVersion),
                                      tm, metadataCache, forceReparse, batch);
  if (discovered) {
    spdlog::info("{} discovered {} mods", m_providerId.toStdString(),
                 discovered->size());
  }
  co_return discovered;
}

QCoro::Task<Result<ModMap>> BaseModProvider::loadMods(
    QList<ModDirectory> dirs, QString targetVersion, Profiler& timer,
    MetadataCacheStore* metadataCache, bool forceReparse, ScanBatch* batch) {
  QList<ModCandidate> candidates;
  candidates.reserve(dirs.size());
  for (const ModDirectory& dir : dirs) {
    candidates.append(
        ModCandidate{dir.modPath, dir.aboutXmlPath, dir.mtime, dir.size});
  }

  ModMap result;
  QList<ModCandidate> missing;
  if (metadataCache && !forceReparse) {
    auto scope = timer("cache_lookup");
    CacheLookup lookup =
        co_await metadataCache->getMods(candidates, targetVersion);
    for (ListedModPtr& mod : lookup.cached) {
      mod->providerId = m_providerId;
      result.insert(mod->uuid(), mod);
    }
    missing = std::move(lookup.missing);
  } else {
    missing = candidates;
  }

  if (!missing.isEmpty()) {
    if (batch) {
      batch->addTotal(static_cast<int>(missing.size()));
    }
    auto scope = timer("parse_xml");
    Result<QList<ParsedMod>> parsed =
        co_await parseCandidates(missing, targetVersion, batch);
    if (!parsed) {
      co_return std::unexpected(parsed.error());
    }
    if (metadataCache) {
      QList<CachedMod> cacheItems;
      for (const ParsedMod& item : *parsed) {
        if (auto about = std::dynamic_pointer_cast<AboutXmlMod>(item.mod)) {
          cacheItems.append(CachedMod{std::move(about), item.candidate});
        }
      }
      if (!cacheItems.isEmpty()) {
        co_await metadataCache->putMods(std::move(cacheItems), targetVersion);
      }
    }
    for (ParsedMod& item : *parsed) {
      item.mod->providerId = m_providerId;
      result.insert(item.mod->uuid(), item.mod);
    }
  }

  // Warm the disk-backed published-file-id cache off the calling thread.
  const QList<ListedModPtr> mods = result.values();
  co_await runOnPool<void>(nullptr, [mods] {
    for (const ListedModPtr& mod : mods) {
      mod->publishedFileId();
    }
  });
  co_return result;
}

QCoro::Task<Result<QList<ParsedMod>>> BaseModProvider::parseCandidates(
    QList<ModCandidate> missing, QString targetVersion, ScanBatch* batch) {
  QList<QFuture<Result<ParsedMod>>> pending;
  pending.reserve(missing.size());
  for (const ModCandidate& candidate : missing) {
    pending.append(
        runOnPool<Result<ParsedMod>>(m_pool, [candidate, targetVersion] {
          return parseOne(candidate, targetVersion);
        }));
  }
  QList<ParsedMod> parsed;
  parsed.reserve(missing.size());
  for (QFuture<Result<ParsedMod>>& future : pending) {
    Result<ParsedMod> item = co_await future;
    if (batch) {
      batch->advance(1);
    }
    if (!item) {
      co_return std::unexpected(item.error());
    }
    parsed.append(std::move(*item));
  }
  co_return parsed;
}

}  // namespace px::modrim::providers
