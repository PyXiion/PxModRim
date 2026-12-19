#include "core/utils.hpp"

#include <QDir>
#include <QFileInfo>
#include <QTimeZone>

namespace px::modrim {
namespace {

double modificationSeconds(const QFileInfo& info) {
  return static_cast<double>(
             info.fileTime(QFile::FileModificationTime, QTimeZone::UTC)
                 .toMSecsSinceEpoch()) /
         1000.0;
}

std::optional<QFileInfo> locateAboutXml(const QString& modPath) {
  // Check the canonical name first; most mods use it, and QFileInfo keeps the
  // stat data for its mtime and size queries.
  if (!modPath.isEmpty()) {
    QFileInfo info(QDir(modPath).filePath(QStringLiteral("About/About.xml")));
    if (info.isFile()) {
      return info;
    }
  }
  if (!QFileInfo(modPath).isDir()) {
    return std::nullopt;
  }

  // Only the first directory whose name matches "about" (any case) is searched,
  // as in the legacy implementation. Entries are sorted by name, ignoring case,
  // so the fallback is deterministic when several spellings match.
  QDir modDir(modPath);
  modDir.setSorting(QDir::Name | QDir::IgnoreCase);
  const QFileInfoList entries = modDir.entryInfoList(
      QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
  for (const QFileInfo& entry : entries) {
    if (entry.fileName().toLower() != QStringLiteral("about") ||
        !entry.isDir()) {
      continue;
    }
    QDir aboutDir(entry.absoluteFilePath());
    aboutDir.setSorting(QDir::Name | QDir::IgnoreCase);
    const QFileInfoList children = aboutDir.entryInfoList(
        QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
    for (const QFileInfo& child : children) {
      if (child.fileName().toLower() == QStringLiteral("about.xml")) {
        return child;
      }
    }
    break;
  }
  return std::nullopt;
}

}  // namespace

std::optional<AboutXmlFile> findAboutXmlFile(const QString& modPath) {
  const auto info = locateAboutXml(modPath);
  if (!info) {
    return std::nullopt;
  }
  return AboutXmlFile{info->filePath(), modificationSeconds(*info),
                      info->size()};
}

std::optional<QString> findAboutXml(const QString& modPath) {
  const auto info = locateAboutXml(modPath);
  if (!info) {
    return std::nullopt;
  }
  return info->filePath();
}

bool isAsciiDigits(QStringView text) {
  if (text.isEmpty()) {
    return false;
  }
  for (const QChar ch : text) {
    if (ch.unicode() < u'0' || ch.unicode() > u'9') {
      return false;
    }
  }
  return true;
}

}  // namespace px::modrim
