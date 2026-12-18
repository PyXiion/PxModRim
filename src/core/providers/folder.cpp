#include "core/providers/folder.hpp"

#include <QFileInfo>

#include <spdlog/spdlog.h>

namespace px::modrim::providers {

FolderModProvider::FolderModProvider(QString providerId, QString color,
                                     QString path, bool hasPublishedFileId,
                                     QThreadPool* pool)
    : BaseModProvider(std::move(providerId), std::move(color), std::move(path),
                      pool),
      m_hasPublishedFileId(hasPublishedFileId) {}

QList<ModDirectory> FolderModProvider::scanDirectories(ScanBatch& batch) const {
  if (!QFileInfo::exists(path())) {
    spdlog::debug("{} path does not exist: {}", providerId().toStdString(),
                  path().toStdString());
    return {};
  }
  const QList<ModDirectory> scanned = batch.scan(path());
  QList<ModDirectory> dirs;
  dirs.reserve(scanned.size());
  for (const ModDirectory& dir : scanned) {
    if (dir.hasPublishedFileId == m_hasPublishedFileId) {
      dirs.append(dir);
    }
  }
  return dirs;
}

}  // namespace px::modrim::providers
