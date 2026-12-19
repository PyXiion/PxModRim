#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <functional>

#include "core/error.hpp"
#include "core/models/metadata/structures.hpp"
#include "core/profiles/profile.hpp"

namespace px::modrim {

class ConfigService;

// One installed mod as the live catalog sees it.
struct InstalledModRef {
  QString uuid;
  QString packageId;
  QString name;

  bool operator==(const InstalledModRef&) const = default;
};

// Live state that ProfileService reads and writes. Callbacks keep the service
// independent of CoreContext; production wiring forwards to the context and
// the mod service.
struct ProfileEnvironment {
  std::function<ModsConfig()> currentModsConfig;
  std::function<QList<InstalledModRef>()> installedMods;
  std::function<void(QStringList)> setActiveUuids;
};

// Named modlist profiles stored as JSON under <configDir>/profiles/<id>.json.
class ProfileService {
 public:
  ProfileService(ConfigService& configService, ProfileEnvironment environment);

  // Sorted by name, case-insensitively, with the id as tie-breaker. Unreadable
  // or corrupt files are skipped.
  Result<QList<ModProfile>> listProfiles() const;
  Result<ModProfile> getProfile(const QString& id) const;

  Result<ModProfile> createProfile(QStringView name, QStringView description,
                                   const QStringList& activePackageIds,
                                   const QStringList& knownExpansions);
  Result<ModProfile> createFromCurrent(QStringView name,
                                       QStringView description);
  Result<ModProfile> renameProfile(const QString& id, QStringView newName);
  Result<ModProfile> updateProfileFromCurrent(const QString& id);
  Result<ModProfile> duplicateProfile(const QString& id, QStringView newName);
  Result<void> deleteProfile(const QString& id);

  Result<ProfileDiff> diffAgainstCurrent(const QString& id) const;
  // Resolves the profile's package ids to the uuids of installed mods and
  // publishes them through setActiveUuids. Package ids without an installed mod
  // are reported and skipped. Persisting the layout (and snapshotting the
  // previous ModsConfig.xml) stays with the caller.
  Result<ProfileApplyResult> applyProfileToActive(const QString& id);

  Result<ModProfile> importFromXml(const QString& xmlPath,
                                   QStringView profileName);
  // Writes a standalone ModsConfig.xml to the chosen path. Unlike ModService
  // saves, it creates no snapshot.
  Result<void> exportToXml(const QString& id,
                           const QString& targetXmlPath) const;

 private:
  QString profilesDir() const;
  QString fileFor(const QString& id) const;
  Result<ModProfile> loadProfile(const QString& id) const;

  ConfigService& m_configService;
  ProfileEnvironment m_environment;
};

}  // namespace px::modrim
