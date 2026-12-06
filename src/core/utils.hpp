#pragma once

#include <QString>
#include <QStringView>
#include <optional>

namespace px::modrim {

// An About.xml found inside a mod directory, with the stat data that metadata
// cache entries are validated against.
struct AboutXmlFile {
  QString path;
  double mtime = 0.0;
  qint64 size = 0;
};

// Case-insensitive search for About/About.xml inside a mod directory.
std::optional<AboutXmlFile> findAboutXmlFile(const QString& modPath);

// Convenience wrapper for callers that only need the path.
std::optional<QString> findAboutXml(const QString& modPath);

// True for a non-empty string made only of ASCII digits (Python's str.isdigit
// for ASCII input).
bool isAsciiDigits(QStringView text);

}  // namespace px::modrim
