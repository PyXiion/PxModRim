#include "core/profiles/profile_service.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <chrono>
#include <format>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <glaze/glaze.hpp>
#include <pugixml.hpp>
#include <spdlog/spdlog.h>

#include "core/config.hpp"
#include "core/file_io.hpp"
#include "core/mods_config.hpp"

namespace px::modrim {

namespace {

constexpr auto kDefaultModsConfigVersion = "1.5";

std::string utcNow() {
  using namespace std::chrono;
  const auto now = system_clock::now();
  const auto millis =
      duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
  const auto wholeSeconds = floor<std::chrono::seconds>(now);
  return std::format("{:%Y-%m-%dT%H:%M:%S}.{:03}Z", wholeSeconds,
                     millis.count());
}

std::optional<std::string> normalizedName(QStringView name) {
  const QString trimmed = name.toString().trimmed();
  if (trimmed.isEmpty()) {
    return std::nullopt;
  }
  return trimmed.toStdString();
}

bool isValidProfileId(QStringView id) {
  const QString text = id.toString();
  return !text.isEmpty() && text != QStringLiteral(".") &&
         text != QStringLiteral("..") && !text.contains(QLatin1Char('/')) &&
         !text.contains(QLatin1Char('\\'));
}

// CaseInsensitiveStr lowercases package ids on construction.
QStringList packageIds(const QList<CaseInsensitiveStr>& values) {
  QStringList ids;
  ids.reserve(values.size());
  for (const CaseInsensitiveStr& value : values) {
    ids.append(value.str());
  }
  return ids;
}

std::vector<std::string> toStdStrings(const QStringList& values) {
  std::vector<std::string> out;
  out.reserve(static_cast<std::size_t>(values.size()));
  for (const QString& value : values) {
    out.push_back(value.toStdString());
  }
  return out;
}

QHash<CaseInsensitiveStr, InstalledModRef> indexInstalled(
    const QList<InstalledModRef>& mods) {
  QHash<CaseInsensitiveStr, InstalledModRef> index;
  index.reserve(mods.size());
  for (const InstalledModRef& mod : mods) {
    index.insert(CaseInsensitiveStr(mod.packageId), mod);
  }
  return index;
}

QString displayName(const QHash<CaseInsensitiveStr, InstalledModRef>& index,
                    const CaseInsensitiveStr& packageId,
                    const QString& fallbackName) {
  const auto found = index.find(packageId);
  return found == index.end() ? fallbackName : found->name;
}

Result<ModProfile> readProfileFile(const QString& path) {
  auto bytes = readFileBytes(path);
  if (!bytes) {
    return std::unexpected(Error{QStringLiteral("Cannot read profile %1: %2")
                                     .arg(path, bytes.error().message)});
  }

  ModProfile profile;
  if (auto error = glz::read<kJsonReadOpts>(profile, *bytes)) {
    return std::unexpected(Error{
        QStringLiteral("Invalid profile %1: %2")
            .arg(path,
                 QString::fromStdString(glz::format_error(error, *bytes)))});
  }
  if (profile.schema_version < 1) {
    return std::unexpected(
        Error{QStringLiteral("Unsupported profile schema version %1 in %2")
                  .arg(profile.schema_version)
                  .arg(path)});
  }
  return profile;
}

Result<void> writeProfileFile(const QString& path, const ModProfile& profile) {
  auto text = glz::write<kJsonPrettyOpts>(profile);
  if (!text) {
    return std::unexpected(
        Error{QStringLiteral("Cannot encode profile %1").arg(path)});
  }
  auto written = writeFileAtomically(path, *text);
  if (!written) {
    return std::unexpected(Error{QStringLiteral("Cannot write profile %1: %2")
                                     .arg(path, written.error().message)});
  }
  return {};
}

}  // namespace

ProfileService::ProfileService(ConfigService& configService,
                               ProfileEnvironment environment)
    : m_configService(configService), m_environment(std::move(environment)) {}

QString ProfileService::profilesDir() const {
  return QDir(m_configService.directory()).filePath(QStringLiteral("profiles"));
}

QString ProfileService::fileFor(const QString& id) const {
  return QDir(profilesDir()).filePath(id + QStringLiteral(".json"));
}

Result<ModProfile> ProfileService::loadProfile(const QString& id) const {
  if (!isValidProfileId(id)) {
    return std::unexpected(
        Error{QStringLiteral("Invalid profile id: %1").arg(id)});
  }
  const QString path = fileFor(id);
  if (!QFileInfo::exists(path)) {
    return std::unexpected(
        Error{QStringLiteral("Profile not found: %1").arg(id)});
  }
  return readProfileFile(path);
}

Result<QList<ModProfile>> ProfileService::listProfiles() const {
  const QDir dir(profilesDir());
  if (!dir.exists()) {
    return QList<ModProfile>{};
  }

  QList<ModProfile> profiles;
  const QFileInfoList files =
      dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
  for (const QFileInfo& file : files) {
    auto profile = readProfileFile(file.absoluteFilePath());
    if (!profile) {
      spdlog::warn("Skipping profile {}: {}", file.fileName().toStdString(),
                   profile.error().message.toStdString());
      continue;
    }
    profiles.append(std::move(*profile));
  }

  std::ranges::sort(profiles, [](const ModProfile& lhs, const ModProfile& rhs) {
    const int byName = QString::fromStdString(lhs.name).compare(
        QString::fromStdString(rhs.name), Qt::CaseInsensitive);
    if (byName != 0) {
      return byName < 0;
    }
    return lhs.id < rhs.id;
  });
  return profiles;
}

Result<ModProfile> ProfileService::getProfile(const QString& id) const {
  return loadProfile(id);
}

Result<ModProfile> ProfileService::createProfile(
    QStringView name, QStringView description,
    const QStringList& activePackageIds, const QStringList& knownExpansions) {
  const auto trimmedName = normalizedName(name);
  if (!trimmedName) {
    return std::unexpected(
        Error{QStringLiteral("Profile name cannot be empty")});
  }

  ModProfile profile;
  profile.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
  profile.name = *trimmedName;
  profile.description = description.toString().toStdString();
  profile.active_package_ids = toStdStrings(activePackageIds);
  profile.known_expansions = toStdStrings(knownExpansions);
  profile.created_utc = utcNow();
  profile.updated_utc = profile.created_utc;

  if (auto saved = writeProfileFile(fileFor(QString::fromStdString(profile.id)),
                                    profile);
      !saved) {
    return std::unexpected(saved.error());
  }
  return profile;
}

Result<ModProfile> ProfileService::createFromCurrent(QStringView name,
                                                     QStringView description) {
  const ModsConfig current = m_environment.currentModsConfig();
  return createProfile(name, description, packageIds(current.activeMods),
                       packageIds(current.knownExpansions));
}

Result<ModProfile> ProfileService::renameProfile(const QString& id,
                                                 QStringView newName) {
  auto profile = loadProfile(id);
  if (!profile) {
    return std::unexpected(profile.error());
  }
  const auto trimmedName = normalizedName(newName);
  if (!trimmedName) {
    return std::unexpected(
        Error{QStringLiteral("Profile name cannot be empty")});
  }

  profile->name = *trimmedName;
  profile->updated_utc = utcNow();
  if (auto saved = writeProfileFile(fileFor(id), *profile); !saved) {
    return std::unexpected(saved.error());
  }
  return *profile;
}

Result<ModProfile> ProfileService::updateProfileFromCurrent(const QString& id) {
  auto profile = loadProfile(id);
  if (!profile) {
    return std::unexpected(profile.error());
  }

  const ModsConfig current = m_environment.currentModsConfig();
  profile->active_package_ids = toStdStrings(packageIds(current.activeMods));
  profile->known_expansions = toStdStrings(packageIds(current.knownExpansions));
  profile->updated_utc = utcNow();
  if (auto saved = writeProfileFile(fileFor(id), *profile); !saved) {
    return std::unexpected(saved.error());
  }
  return *profile;
}

Result<ModProfile> ProfileService::duplicateProfile(const QString& id,
                                                    QStringView newName) {
  auto source = loadProfile(id);
  if (!source) {
    return std::unexpected(source.error());
  }
  const auto trimmedName = normalizedName(newName);
  if (!trimmedName) {
    return std::unexpected(
        Error{QStringLiteral("Profile name cannot be empty")});
  }

  ModProfile copy = *source;
  copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
  copy.name = *trimmedName;
  copy.created_utc = utcNow();
  copy.updated_utc = copy.created_utc;
  if (auto saved =
          writeProfileFile(fileFor(QString::fromStdString(copy.id)), copy);
      !saved) {
    return std::unexpected(saved.error());
  }
  return copy;
}

Result<void> ProfileService::deleteProfile(const QString& id) {
  if (!isValidProfileId(id)) {
    return std::unexpected(
        Error{QStringLiteral("Invalid profile id: %1").arg(id)});
  }
  const QString path = fileFor(id);
  if (!QFileInfo(path).isFile()) {
    return std::unexpected(
        Error{QStringLiteral("Profile not found: %1").arg(id)});
  }
  if (!QFile::remove(path)) {
    return std::unexpected(
        Error{QStringLiteral("Cannot delete profile %1").arg(id)});
  }
  return {};
}

Result<ProfileDiff> ProfileService::diffAgainstCurrent(
    const QString& id) const {
  auto profile = loadProfile(id);
  if (!profile) {
    return std::unexpected(profile.error());
  }

  const ModsConfig current = m_environment.currentModsConfig();
  const auto installed = indexInstalled(m_environment.installedMods());
  const QStringList active = packageIds(current.activeMods);

  QSet<CaseInsensitiveStr> activeSet;
  for (const QString& packageId : active) {
    activeSet.insert(CaseInsensitiveStr(packageId));
  }
  QSet<CaseInsensitiveStr> profileSet;
  for (const std::string& packageId : profile->active_package_ids) {
    profileSet.insert(CaseInsensitiveStr(QString::fromStdString(packageId)));
  }

  ProfileDiff diff;
  QSet<CaseInsensitiveStr> seen;
  for (const std::string& packageId : profile->active_package_ids) {
    const QString text = QString::fromStdString(packageId);
    const CaseInsensitiveStr key(text);
    if (activeSet.contains(key) || seen.contains(key)) {
      continue;
    }
    seen.insert(key);
    diff.addedIds.append(text);
    diff.addedNames.append(displayName(installed, key, text));
  }

  seen.clear();
  for (const QString& packageId : active) {
    const CaseInsensitiveStr key(packageId);
    if (profileSet.contains(key) || seen.contains(key)) {
      continue;
    }
    seen.insert(key);
    diff.removedIds.append(key.str());
    diff.removedNames.append(displayName(installed, key, key.str()));
  }

  seen.clear();
  for (const std::string& packageId : profile->active_package_ids) {
    const QString text = QString::fromStdString(packageId);
    const CaseInsensitiveStr key(text);
    if (installed.contains(key) || seen.contains(key)) {
      continue;
    }
    seen.insert(key);
    diff.missingPackageIds.append(text);
  }

  diff.resultingActiveCount = static_cast<int>(profileSet.size() - seen.size());
  return diff;
}

Result<ProfileApplyResult> ProfileService::applyProfileToActive(
    const QString& id) {
  auto profile = loadProfile(id);
  if (!profile) {
    return std::unexpected(profile.error());
  }

  const auto installed = indexInstalled(m_environment.installedMods());
  ProfileApplyResult result;
  QSet<QString> appliedUuids;
  QSet<CaseInsensitiveStr> missingSeen;
  for (const std::string& packageId : profile->active_package_ids) {
    const QString text = QString::fromStdString(packageId);
    const CaseInsensitiveStr key(text);
    const auto found = installed.find(key);
    if (found == installed.end()) {
      if (!missingSeen.contains(key)) {
        missingSeen.insert(key);
        result.missingPackageIds.append(text);
      }
      continue;
    }
    if (appliedUuids.contains(found->uuid)) {
      continue;
    }
    appliedUuids.insert(found->uuid);
    result.appliedUuids.append(found->uuid);
  }

  m_environment.setActiveUuids(result.appliedUuids);
  return result;
}

Result<ModProfile> ProfileService::importFromXml(const QString& xmlPath,
                                                 QStringView profileName) {
  const auto config = parseModsConfig(xmlPath);
  if (!config) {
    return std::unexpected(Error{
        QStringLiteral("Cannot import ModsConfig XML from %1").arg(xmlPath)});
  }

  QString name = profileName.toString().trimmed();
  if (name.isEmpty()) {
    name = QFileInfo(xmlPath).completeBaseName();
  }
  return createProfile(name, QString(), packageIds(config->activeMods),
                       packageIds(config->knownExpansions));
}

Result<void> ProfileService::exportToXml(const QString& id,
                                         const QString& targetXmlPath) const {
  auto profile = loadProfile(id);
  if (!profile) {
    return std::unexpected(profile.error());
  }

  QString version = m_environment.currentModsConfig().version.trimmed();
  if (version.isEmpty()) {
    version = QString::fromLatin1(kDefaultModsConfigVersion);
  }

  pugi::xml_document doc;
  pugi::xml_node root = doc.append_child("ModsConfigData");
  root.append_child("version").text().set(version.toUtf8().constData());
  pugi::xml_node active = root.append_child("activeMods");
  for (const std::string& packageId : profile->active_package_ids) {
    active.append_child("li").text().set(packageId.c_str());
  }
  pugi::xml_node expansions = root.append_child("knownExpansions");
  for (const std::string& packageId : profile->known_expansions) {
    expansions.append_child("li").text().set(packageId.c_str());
  }

  pugi::xml_node declaration = doc.prepend_child(pugi::node_declaration);
  declaration.append_attribute("version") = "1.0";
  declaration.append_attribute("encoding") = "utf-8";

  std::ostringstream out;
  doc.save(out, "  ", pugi::format_default, pugi::encoding_utf8);
  auto written = writeFileAtomically(targetXmlPath, out.view());
  if (!written) {
    return std::unexpected(
        Error{QStringLiteral("Cannot write %1: %2")
                  .arg(targetXmlPath, written.error().message)});
  }
  return {};
}

}  // namespace px::modrim
