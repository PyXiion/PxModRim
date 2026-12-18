#pragma once

#include <QByteArray>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "core/config.hpp"
#include "core/events.hpp"

namespace px::modrim {

class DownloadManager;

// Watches the mod roots and the config folder for external changes and
// debounces bursts into one notification per group. Only existing directories
// are watched: ModsConfig.xml itself is never watched because atomic QSaveFile
// replacement changes its inode, and mod subfolders are not watched to stay
// under fs.inotify.max_user_watches.
class ModWatcher : public QObject {
  Q_OBJECT

 public:
  static constexpr int kDefaultDebounceMs = 400;

  // `downloads` is optional; when set, mod directory notifications are
  // deferred while a download is running.
  explicit ModWatcher(PathConfig paths, DownloadManager* downloads = nullptr,
                      int debounceMs = kDefaultDebounceMs,
                      QObject* parent = nullptr);
  ~ModWatcher() override;

  ModWatcher(const ModWatcher&) = delete;
  ModWatcher& operator=(const ModWatcher&) = delete;

  void setPaths(const PathConfig& paths);
  const PathConfig& paths() const noexcept { return m_paths; }
  void setDebounceInterval(int ms);
  // Switches the download manager reference and its busy listener. Pass
  // nullptr to detach before the current manager dies; safe to call
  // repeatedly.
  void setDownloads(DownloadManager* downloads);
  // Actively watched directories, for diagnostics and tests.
  QStringList watchedDirectories() const;
  bool isDownloading() const;

  // Marks the start of a PxModRim write to ModsConfig.xml; the resulting
  // directory event is not reported as external.
  void beginConfigWrite();
  // Ends a PxModRim write and re-baselines the digest, so a debounce that fires
  // later still compares equal.
  void endConfigWrite();

  // Re-checks the ModsConfig.xml digest and directory mtimes immediately, after
  // a burst of debounced events was missed (for example on ApplicationActivate
  // while the process was suspended).
  void checkNow();

 signals:
  void modDirectoriesChanged();
  void modsConfigChanged();

 private:
  struct DirectoryStamp {
    bool exists = false;
    qint64 mtimeMs = 0;

    friend bool operator==(const DirectoryStamp&,
                           const DirectoryStamp&) = default;
  };

  void refreshWatches();
  bool ensureWatchedDirectories();
  QHash<QString, DirectoryStamp> rootStamps() const;
  QByteArray configDigest() const;
  void processModDirectories();
  void processModsConfig();
  void notifyModDirectories();
  QString configRoot() const;
  QStringList modRoots() const;

  PathConfig m_paths;
  DownloadManager* m_downloads = nullptr;
  QFileSystemWatcher m_watcher;
  QTimer m_modsDebounce;
  QTimer m_configDebounce;
  QHash<QString, DirectoryStamp> m_rootStamps;
  QByteArray m_configDigest;
  Event<bool>::Id m_busyChangedId = 0;
  bool m_modChangePending = false;
  int m_configWriteDepth = 0;
};

}  // namespace px::modrim
