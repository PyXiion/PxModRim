#pragma once

#include <QHash>
#include <QList>
#include <QMutex>
#include <QPromise>
#include <QRunnable>
#include <QString>
#include <QThreadPool>
#include <atomic>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

#include <QCoro/QCoroFuture>
#include <QCoro/QCoroTask>

#include "core/error.hpp"
#include "core/models/metadata/structures.hpp"
#include "core/profiler.hpp"

namespace px::modrim::providers {

// Runs `fn` on `pool`, or on the global pool when `pool` is null, and returns a
// future for its result. Awaiting the future from a coroutine resumes it on the
// calling thread.
template <class R, class F>
QFuture<R> runOnPool(QThreadPool* pool, F&& fn) {
  auto promise = std::make_shared<QPromise<R>>();
  QFuture<R> future = promise->future();
  QThreadPool* target = pool ? pool : QThreadPool::globalInstance();
  target->start(
      QRunnable::create([promise, fn = std::forward<F>(fn)]() mutable {
        promise->start();
        if constexpr (std::is_void_v<R>) {
          fn();
        } else {
          promise->addResult(fn());
        }
        promise->finish();
      }));
  return future;
}

// A directory that holds a mod, with the About.xml that describes it and the
// stat data that cache entries are validated against. `hasPublishedFileId` is
// only meaningful for scans that asked for PublishedFileId.txt classification.
struct ModDirectory {
  QString modPath;
  QString aboutXmlPath;
  double mtime = 0.0;
  qint64 size = 0;
  bool hasPublishedFileId = false;
};

// The subset of a ModDirectory that metadata caches are keyed and validated on.
struct ModCandidate {
  QString modPath;
  QString aboutXmlPath;
  double mtime = 0.0;
  qint64 size = 0;
};

// A freshly parsed mod and the candidate it came from.
struct ParsedMod {
  ListedModPtr mod;
  ModCandidate candidate;
};

// An AboutXmlMod ready to be stored by a metadata cache.
struct CachedMod {
  std::shared_ptr<AboutXmlMod> mod;
  ModCandidate candidate;
};

struct CacheLookup {
  QList<ListedModPtr> cached;
  QList<ModCandidate> missing;
};

// Persistent store of parsed About.xml metadata, keyed by About.xml path and
// validated by its mtime and size. Implemented by the cache service; providers
// only depend on this interface.
class MetadataCacheStore {
 public:
  MetadataCacheStore() = default;
  MetadataCacheStore(const MetadataCacheStore&) = delete;
  MetadataCacheStore& operator=(const MetadataCacheStore&) = delete;
  virtual ~MetadataCacheStore() = default;

  // Returns the entries that are still valid for `target_version`; everything
  // else is missing.
  virtual QCoro::Task<CacheLookup> getMods(QList<ModCandidate> candidates,
                                           QString targetVersion) = 0;
  virtual QCoro::Task<void> putMods(QList<CachedMod> entries,
                                    QString targetVersion) = 0;
};

// Discovered mods keyed by uuid (the mod path for mods on disk).
using ModMap = QHash<QString, ListedModPtr>;

// Lists the subdirectories of `modsPath` that contain an About/About.xml. When
// `classifyPublishedFileId` is set, each entry records whether the canonical
// About/PublishedFileId.txt exists, without reading it.
QList<ModDirectory> scanModDirectory(const QString& modsPath,
                                     bool classifyPublishedFileId = false);

// Caches classified directory scans for one discovery batch, so folder
// providers that read the same root (local and downloaded) scan and partition
// it once. Repeated scans of one path return the same snapshot. A batch is not
// reused across refreshes, and two overlapping refreshes use separate batches.
// Core providers instead scan their path without PublishedFileId
// classification.
class ScanBatch {
 public:
  using ProgressFn = std::function<void(int done, int total)>;

  // Entries for `path`, recording whether About/PublishedFileId.txt exists.
  // The first call scans; later calls reuse the snapshot.
  QList<ModDirectory> scan(const QString& path);

  // Called with the running parse totals whenever they change. Used by
  // ModService to drive the reload progress bar; runs on the calling thread.
  void setProgressCallback(ProgressFn callback);
  void addTotal(int delta);
  void advance(int delta = 1);

 private:
  void reportProgress();

  struct PathScan {
    QMutex mutex;
    bool done = false;
    QList<ModDirectory> mods;
  };

  QHash<QString, std::shared_ptr<PathScan>> m_scans;
  QMutex m_mutex;
  std::atomic<int> m_total{0};
  std::atomic<int> m_done{0};
  ProgressFn m_progress;
  QMutex m_progressMutex;
};

class BaseModProvider {
 public:
  // `path` is the root this provider scans. `pool` is optional and not owned;
  // it must outlive the provider.
  BaseModProvider(QString providerId, QString color, QString path,
                  QThreadPool* pool = nullptr);
  BaseModProvider(const BaseModProvider&) = delete;
  BaseModProvider& operator=(const BaseModProvider&) = delete;
  virtual ~BaseModProvider() = default;

  const QString& providerId() const noexcept { return m_providerId; }
  const QString& color() const noexcept { return m_color; }
  const QString& path() const noexcept { return m_path; }

  // `metadataCache` serves this call only; null parses everything. `batch`
  // shares directory scans with providers discovered as part of the same
  // refresh; null gives this call a private batch, so it always scans fresh.
  QCoro::Task<Result<ModMap>> discover(
      QString targetVersion, Profiler* timer = nullptr,
      MetadataCacheStore* metadataCache = nullptr, bool forceReparse = false,
      ScanBatch* batch = nullptr);

 protected:
  // The mod directories this provider offers. Blocking: runs on the thread
  // pool.
  virtual QList<ModDirectory> scanDirectories(ScanBatch& batch) const = 0;

  // Loads metadata for `dirs`, using the cache where entries are still valid.
  // `batch` receives parse progress when it is not null.
  QCoro::Task<Result<ModMap>> loadMods(QList<ModDirectory> dirs,
                                       QString targetVersion, Profiler& timer,
                                       MetadataCacheStore* metadataCache,
                                       bool forceReparse,
                                       ScanBatch* batch = nullptr);

 private:
  QCoro::Task<Result<QList<ParsedMod>>> parseCandidates(
      QList<ModCandidate> missing, QString targetVersion,
      ScanBatch* batch = nullptr);

  QString m_providerId;
  QString m_color;
  QString m_path;
  QThreadPool* m_pool;
};

}  // namespace px::modrim::providers
