#include "core/services/mod_watcher.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
#include <utility>

#include "core/downloads/manager.hpp"
#include "core/mods_config.hpp"

namespace px::modrim {

namespace {

QString normalizedDirectory(const QString& path) {
  if (path.isEmpty()) {
    return {};
  }
  const QFileInfo info(path);
  const QString canonical = info.canonicalFilePath();
  return QDir::cleanPath(canonical.isEmpty() ? info.absoluteFilePath()
                                             : canonical);
}

}  // namespace

ModWatcher::ModWatcher(PathConfig paths, DownloadManager* downloads,
                       int debounceMs, QObject* parent)
    : QObject(parent), m_paths(std::move(paths)) {
  m_modsDebounce.setSingleShot(true);
  m_configDebounce.setSingleShot(true);
  connect(&m_modsDebounce, &QTimer::timeout, this,
          &ModWatcher::processModDirectories);
  connect(&m_configDebounce, &QTimer::timeout, this,
          &ModWatcher::processModsConfig);
  connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
          [this](const QString& path) {
            const QString normalized = normalizedDirectory(path);
            if (normalized == configRoot()) {
              m_configDebounce.start();
            } else if (m_rootStamps.contains(normalized)) {
              m_modsDebounce.start();
            }
          });
  setDownloads(downloads);
  setDebounceInterval(debounceMs);
  refreshWatches();
}

ModWatcher::~ModWatcher() { setDownloads(nullptr); }

void ModWatcher::setDownloads(DownloadManager* downloads) {
  if (m_downloads && m_busyChangedId != 0) {
    m_downloads->busyChanged.disconnect(m_busyChangedId);
  }
  m_busyChangedId = 0;
  m_downloads = downloads;
  if (!m_downloads) return;
  m_busyChangedId = m_downloads->busyChanged.connect([this](bool busy) {
    if (!busy && m_modChangePending && !isDownloading()) {
      m_modChangePending = false;
      emit modDirectoriesChanged();
    }
  });
}

void ModWatcher::setPaths(const PathConfig& paths) {
  m_paths = paths;
  refreshWatches();
}

void ModWatcher::setDebounceInterval(int ms) {
  m_modsDebounce.setInterval(std::max(0, ms));
  m_configDebounce.setInterval(std::max(0, ms));
}

QStringList ModWatcher::watchedDirectories() const {
  return m_watcher.directories();
}

bool ModWatcher::isDownloading() const {
  return m_downloads != nullptr && m_downloads->isDownloading();
}

void ModWatcher::beginConfigWrite() { ++m_configWriteDepth; }

void ModWatcher::endConfigWrite() {
  m_configWriteDepth = std::max(0, m_configWriteDepth - 1);
  m_configDigest = configDigest();
}

void ModWatcher::checkNow() {
  m_modsDebounce.stop();
  m_configDebounce.stop();
  const bool rootsChanged = ensureWatchedDirectories();
  QHash<QString, DirectoryStamp> stamps = rootStamps();
  if (rootsChanged || stamps != m_rootStamps) {
    m_rootStamps = std::move(stamps);
    notifyModDirectories();
  }
  processModsConfig();
}

void ModWatcher::refreshWatches() {
  m_modsDebounce.stop();
  m_configDebounce.stop();
  m_modChangePending = false;
  m_configWriteDepth = 0;
  const QStringList watched = m_watcher.directories();
  if (!watched.isEmpty()) {
    m_watcher.removePaths(watched);
  }

  m_rootStamps.clear();
  for (const QString& root : modRoots()) {
    if (!QFileInfo(root).isDir()) {
      continue;
    }
    m_watcher.addPath(root);
    const QFileInfo info(root);
    m_rootStamps.insert(
        root, DirectoryStamp{true, info.lastModified().toMSecsSinceEpoch()});
  }
  const QString config = configRoot();
  if (!config.isEmpty() && QFileInfo(config).isDir()) {
    m_watcher.addPath(config);
  }
  m_configDigest = configDigest();
}

bool ModWatcher::ensureWatchedDirectories() {
  bool rootsChanged = false;
  const QStringList watchedList = m_watcher.directories();
  const QSet<QString> watched(watchedList.cbegin(), watchedList.cend());
  for (const QString& root : modRoots()) {
    const bool exists = QFileInfo(root).isDir();
    const bool isWatched = watched.contains(root);
    if (exists && !isWatched) {
      m_watcher.addPath(root);
      rootsChanged = true;
    } else if (!exists && isWatched) {
      m_watcher.removePath(root);
      rootsChanged = true;
    }
  }
  const QString config = configRoot();
  if (!config.isEmpty()) {
    const bool exists = QFileInfo(config).isDir();
    if (exists && !watched.contains(config)) {
      m_watcher.addPath(config);
    } else if (!exists && watched.contains(config)) {
      m_watcher.removePath(config);
    }
  }
  return rootsChanged;
}

QHash<QString, ModWatcher::DirectoryStamp> ModWatcher::rootStamps() const {
  QHash<QString, DirectoryStamp> stamps;
  for (const QString& root : modRoots()) {
    const QFileInfo info(root);
    if (info.isDir()) {
      stamps.insert(
          root, DirectoryStamp{true, info.lastModified().toMSecsSinceEpoch()});
    }
  }
  return stamps;
}

QByteArray ModWatcher::configDigest() const {
  const QString config = configRoot();
  if (config.isEmpty()) {
    return QByteArrayLiteral("missing");
  }
  return modsConfigDigest(modsConfigPath(config));
}

void ModWatcher::processModDirectories() {
  ensureWatchedDirectories();
  m_rootStamps = rootStamps();
  notifyModDirectories();
}

void ModWatcher::processModsConfig() {
  const QByteArray current = configDigest();
  if (current == m_configDigest) {
    return;
  }
  m_configDigest = current;
  if (m_configWriteDepth > 0) {
    return;
  }
  emit modsConfigChanged();
}

void ModWatcher::notifyModDirectories() {
  if (isDownloading()) {
    m_modChangePending = true;
    return;
  }
  m_modChangePending = false;
  emit modDirectoriesChanged();
}

QString ModWatcher::configRoot() const {
  return normalizedDirectory(QString::fromStdString(m_paths.config_folder));
}

QStringList ModWatcher::modRoots() const {
  QStringList roots;
  const auto add = [&roots](const QString& path) {
    if (!path.isEmpty() && !roots.contains(path)) {
      roots.append(path);
    }
  };
  if (!m_paths.game.empty()) {
    add(normalizedDirectory(QDir(QString::fromStdString(m_paths.game))
                                .filePath(QStringLiteral("Data"))));
  }
  add(normalizedDirectory(QString::fromStdString(m_paths.local)));
  add(normalizedDirectory(QString::fromStdString(m_paths.workshop)));
  return roots;
}

}  // namespace px::modrim
