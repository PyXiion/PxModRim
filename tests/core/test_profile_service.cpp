#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <glaze/glaze.hpp>

#include "core/config.hpp"
#include "core/mods_config.hpp"
#include "core/profiles/profile_service.hpp"
#include "test_support.hpp"

namespace {

using namespace px::modrim;
using test_support::readBytes;
using test_support::writeBytes;

constexpr auto kSampleXml = R"(<?xml version="1.0" encoding="utf-8"?>
<ModsConfigData>
  <version>1.6.4871 rev600</version>
  <activeMods>
    <li>ludeon.rimworld</li>
    <li>Alpha.Mod</li>
  </activeMods>
  <knownExpansions>
    <li>ludeon.rimworld.royalty</li>
    <li>ludeon.rimworld.ideology</li>
  </knownExpansions>
</ModsConfigData>
)";

struct Fixture {
  QTemporaryDir dir;
  ConfigService config{dir.path()};
  ModsConfig current;
  QList<InstalledModRef> installed;
  QStringList applied;
  ProfileService service;

  Fixture() : service(config, environment()) {}

  ProfileEnvironment environment() {
    return ProfileEnvironment{
        .currentModsConfig = [this] { return current; },
        .installedMods = [this] { return installed; },
        .setActiveUuids =
            [this](QStringList uuids) { applied = std::move(uuids); },
    };
  }

  QString profilesDir() const {
    return QDir(dir.path()).filePath(QStringLiteral("profiles"));
  }
};

ModsConfig currentWith(const QStringList& active,
                       const QStringList& expansions = {}) {
  ModsConfig config;
  config.version = QStringLiteral("1.6.4871 rev600");
  for (const QString& packageId : active) {
    config.activeMods.append(CaseInsensitiveStr(packageId));
  }
  for (const QString& packageId : expansions) {
    config.knownExpansions.append(CaseInsensitiveStr(packageId));
  }
  return config;
}

InstalledModRef installedMod(const char* packageId, const char* name) {
  return InstalledModRef{
      .uuid = QStringLiteral("uuid-") + QString::fromLatin1(packageId),
      .packageId = QString::fromLatin1(packageId),
      .name = QString::fromLatin1(name),
  };
}

QString idOf(const ModProfile& profile) {
  return QString::fromStdString(profile.id);
}

}  // namespace

TEST_CASE("profile_service creates, lists and reloads a profile") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());

  auto created = fx.service.createProfile(
      QStringLiteral("  My List  "), QStringLiteral("a description"),
      {QStringLiteral("Alpha.Mod"), QStringLiteral("beta.mod")},
      {QStringLiteral("ludeon.rimworld")});
  REQUIRE(created.has_value());
  CHECK(created->schema_version == 1);
  CHECK(created->id.size() == 36);
  CHECK(created->name == "My List");
  CHECK(created->description == "a description");
  CHECK(created->active_package_ids ==
        std::vector<std::string>{"Alpha.Mod", "beta.mod"});
  CHECK(created->known_expansions ==
        std::vector<std::string>{"ludeon.rimworld"});
  CHECK(created->created_utc.ends_with("Z"));
  CHECK(created->created_utc == created->updated_utc);

  const QString path =
      QDir(fx.profilesDir()).filePath(idOf(*created) + QStringLiteral(".json"));
  REQUIRE(QFileInfo::exists(path));

  glz::json_t document;
  REQUIRE_FALSE(glz::read_json(document, readBytes(path)));
  CHECK(document.at("schema_version").get<double>() == 1.0);
  CHECK(document.at("id").get<std::string>() == created->id);
  CHECK(document.at("name").get<std::string>() == "My List");
  CHECK(document.at("active_package_ids").get_array().size() == 2);
  CHECK(document.at("known_expansions")[0].get<std::string>() ==
        "ludeon.rimworld");

  auto listed = fx.service.listProfiles();
  REQUIRE(listed.has_value());
  REQUIRE(listed->size() == 1);
  CHECK((*listed)[0] == *created);

  ProfileService reopened(fx.config, fx.environment());
  auto loaded = reopened.getProfile(idOf(*created));
  REQUIRE(loaded.has_value());
  CHECK(*loaded == *created);
}

TEST_CASE("profile_service rejects blank names") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());

  auto created = fx.service.createProfile(QStringLiteral("   "),
                                          QStringLiteral(""), {}, {});
  CHECK_FALSE(created.has_value());
  CHECK(created.error().message.contains("cannot be empty"));

  auto listed = fx.service.listProfiles();
  REQUIRE(listed.has_value());
  CHECK(listed->isEmpty());
}

TEST_CASE("profile_service renames a profile") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());

  auto created = fx.service.createProfile(QStringLiteral("Original"),
                                          QStringLiteral("desc"), {}, {});
  REQUIRE(created.has_value());

  auto renamed =
      fx.service.renameProfile(idOf(*created), QStringLiteral("  Renamed  "));
  REQUIRE(renamed.has_value());
  CHECK(renamed->name == "Renamed");
  CHECK(renamed->id == created->id);
  CHECK(renamed->description == created->description);
  CHECK(renamed->created_utc == created->created_utc);
  CHECK(renamed->updated_utc.ends_with("Z"));

  auto blank = fx.service.renameProfile(idOf(*created), QStringLiteral("  "));
  CHECK_FALSE(blank.has_value());

  auto loaded = fx.service.getProfile(idOf(*created));
  REQUIRE(loaded.has_value());
  CHECK(loaded->name == "Renamed");
}

TEST_CASE("profile_service snapshots and updates from the current mods") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());
  fx.current =
      currentWith({QStringLiteral("first.mod"), QStringLiteral("second.mod")},
                  {QStringLiteral("ludeon.rimworld")});

  auto created = fx.service.createFromCurrent(QStringLiteral("Current"),
                                              QStringLiteral("live snapshot"));
  REQUIRE(created.has_value());
  CHECK(created->active_package_ids ==
        std::vector<std::string>{"first.mod", "second.mod"});
  CHECK(created->known_expansions ==
        std::vector<std::string>{"ludeon.rimworld"});

  fx.current = currentWith({QStringLiteral("third.mod")},
                           {QStringLiteral("ludeon.rimworld.royalty")});
  auto updated = fx.service.updateProfileFromCurrent(idOf(*created));
  REQUIRE(updated.has_value());
  CHECK(updated->id == created->id);
  CHECK(updated->name == "Current");
  CHECK(updated->description == "live snapshot");
  CHECK(updated->created_utc == created->created_utc);
  CHECK(updated->active_package_ids == std::vector<std::string>{"third.mod"});
  CHECK(updated->known_expansions ==
        std::vector<std::string>{"ludeon.rimworld.royalty"});

  auto reloaded = fx.service.getProfile(idOf(*created));
  REQUIRE(reloaded.has_value());
  CHECK(*reloaded == *updated);
}

TEST_CASE("profile_service duplicates and deletes a profile") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());

  fx.current = currentWith({QStringLiteral("kept.mod")});
  auto source = fx.service.createFromCurrent(QStringLiteral("Source"),
                                             QStringLiteral("d"));
  REQUIRE(source.has_value());

  auto copy =
      fx.service.duplicateProfile(idOf(*source), QStringLiteral("Copy"));
  REQUIRE(copy.has_value());
  CHECK(copy->id != source->id);
  CHECK(copy->name == "Copy");
  CHECK(copy->description == source->description);
  CHECK(copy->active_package_ids == source->active_package_ids);
  CHECK(copy->known_expansions == source->known_expansions);

  auto listed = fx.service.listProfiles();
  REQUIRE(listed.has_value());
  CHECK(listed->size() == 2);

  auto blank = fx.service.duplicateProfile(idOf(*source), QStringLiteral(" "));
  CHECK_FALSE(blank.has_value());

  REQUIRE(fx.service.deleteProfile(idOf(*source)).has_value());
  CHECK_FALSE(QFileInfo::exists(
      QDir(fx.profilesDir())
          .filePath(idOf(*source) + QStringLiteral(".json"))));
  CHECK_FALSE(fx.service.getProfile(idOf(*source)).has_value());

  auto copyStillThere = fx.service.getProfile(idOf(*copy));
  REQUIRE(copyStillThere.has_value());
  CHECK(copyStillThere->name == "Copy");
}

TEST_CASE("profile_service diffs a profile against the current mods") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());
  fx.installed = {
      installedMod("alpha.mod", "Alpha Mod"),
      installedMod("bravo.mod", "Bravo Mod"),
      installedMod("charlie.mod", "Charlie Mod"),
  };
  fx.current =
      currentWith({QStringLiteral("Bravo.Mod"), QStringLiteral("charlie.mod"),
                   QStringLiteral("not.installed")});

  auto profile = fx.service.createProfile(
      QStringLiteral("Diff"), QString(),
      {QStringLiteral("Alpha.Mod"), QStringLiteral("bravo.mod"),
       QStringLiteral("Ghost.Mod"), QStringLiteral("alpha.mod")},
      {});
  REQUIRE(profile.has_value());

  auto diff = fx.service.diffAgainstCurrent(idOf(*profile));
  REQUIRE(diff.has_value());
  CHECK(diff->addedIds == QStringList{"Alpha.Mod", "Ghost.Mod"});
  CHECK(diff->addedNames == QStringList{"Alpha Mod", "Ghost.Mod"});
  CHECK(diff->removedIds == QStringList{"charlie.mod", "not.installed"});
  CHECK(diff->removedNames == QStringList{"Charlie Mod", "not.installed"});
  CHECK(diff->missingPackageIds == QStringList{"Ghost.Mod"});
  CHECK(diff->resultingActiveCount == 2);
}

TEST_CASE("profile_service applies a profile to the active mods") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());
  fx.installed = {
      installedMod("alpha.mod", "Alpha Mod"),
      installedMod("bravo.mod", "Bravo Mod"),
  };

  auto profile = fx.service.createProfile(
      QStringLiteral("Apply"), QString(),
      {QStringLiteral("alpha.mod"), QStringLiteral("ghost.mod"),
       QStringLiteral("bravo.mod"), QStringLiteral("alpha.mod")},
      {});
  REQUIRE(profile.has_value());

  auto applied = fx.service.applyProfileToActive(idOf(*profile));
  REQUIRE(applied.has_value());
  CHECK(applied->appliedUuids ==
        QStringList{"uuid-alpha.mod", "uuid-bravo.mod"});
  CHECK(applied->missingPackageIds == QStringList{"ghost.mod"});
  CHECK(fx.applied == applied->appliedUuids);
}

TEST_CASE("profile_service exports ModsConfig XML without snapshots") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());
  fx.current = currentWith({QStringLiteral("ludeon.rimworld")});

  auto profile = fx.service.createProfile(
      QStringLiteral("Export"), QString(),
      {QStringLiteral("alpha.mod"), QStringLiteral("Beta.Mod")},
      {QStringLiteral("ludeon.rimworld.royalty")});
  REQUIRE(profile.has_value());

  const QString target =
      QDir(fx.dir.path()).filePath(QStringLiteral("out/ModsConfig.xml"));
  REQUIRE(fx.service.exportToXml(idOf(*profile), target).has_value());

  auto parsed = parseModsConfig(target);
  REQUIRE(parsed.has_value());
  CHECK(parsed->version == QStringLiteral("1.6.4871 rev600"));
  REQUIRE(parsed->activeMods.size() == 2);
  CHECK(parsed->activeMods[0].str() == QStringLiteral("alpha.mod"));
  CHECK(parsed->activeMods[1].str() == QStringLiteral("beta.mod"));
  CHECK(parsed->knownExpansions ==
        QList<CaseInsensitiveStr>{
            CaseInsensitiveStr(QStringLiteral("ludeon.rimworld.royalty"))});

  const QString snapshots =
      QDir(fx.dir.path()).filePath(QStringLiteral("snapshots"));
  CHECK_FALSE(QFileInfo::exists(snapshots));

  // Replacing an existing file is still a direct write, with no snapshot.
  REQUIRE(fx.service.exportToXml(idOf(*profile), target).has_value());
  CHECK_FALSE(QFileInfo::exists(snapshots));
  CHECK(parseModsConfig(target).has_value());
}

TEST_CASE("profile_service imports a profile from ModsConfig XML") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());
  const QString xmlPath =
      QDir(fx.dir.path()).filePath(QStringLiteral("nightly.xml"));
  REQUIRE(writeBytes(xmlPath, kSampleXml));

  auto imported =
      fx.service.importFromXml(xmlPath, QStringLiteral("  Imported  "));
  REQUIRE(imported.has_value());
  CHECK(imported->name == "Imported");
  CHECK(imported->description.empty());
  CHECK(imported->active_package_ids ==
        std::vector<std::string>{"ludeon.rimworld", "alpha.mod"});
  CHECK(imported->known_expansions ==
        std::vector<std::string>{"ludeon.rimworld.royalty",
                                 "ludeon.rimworld.ideology"});
  CHECK(imported->created_utc.ends_with("Z"));

  auto stored = fx.service.getProfile(idOf(*imported));
  REQUIRE(stored.has_value());
  CHECK(*stored == *imported);

  // An empty name falls back to the file name.
  auto unnamed = fx.service.importFromXml(xmlPath, QStringView());
  REQUIRE(unnamed.has_value());
  CHECK(unnamed->name == "nightly");

  auto missing = fx.service.importFromXml(
      QDir(fx.dir.path()).filePath(QStringLiteral("absent.xml")),
      QStringLiteral("Absent"));
  CHECK_FALSE(missing.has_value());
  CHECK(missing.error().message.contains("Cannot import"));

  const QString invalidPath =
      QDir(fx.dir.path()).filePath(QStringLiteral("invalid.xml"));
  REQUIRE(writeBytes(invalidPath, "<not-a-mods-config/>"));
  auto invalid = fx.service.importFromXml(invalidPath, QStringLiteral("Bad"));
  CHECK_FALSE(invalid.has_value());
}

TEST_CASE("profile_service reports missing and corrupt files") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());
  REQUIRE(QDir().mkpath(fx.profilesDir()));

  auto missing = fx.service.getProfile(QStringLiteral("absent"));
  CHECK_FALSE(missing.has_value());
  CHECK(missing.error().message.contains("not found"));

  auto escaping = fx.service.getProfile(QStringLiteral("../config"));
  CHECK_FALSE(escaping.has_value());
  CHECK(escaping.error().message.contains("Invalid profile id"));

  CHECK_FALSE(fx.service.deleteProfile(QStringLiteral("absent")).has_value());
  CHECK_FALSE(
      fx.service.diffAgainstCurrent(QStringLiteral("absent")).has_value());
  CHECK_FALSE(
      fx.service.applyProfileToActive(QStringLiteral("absent")).has_value());
  CHECK_FALSE(fx.service
                  .exportToXml(QStringLiteral("absent"),
                               QDir(fx.dir.path()).filePath("out.xml"))
                  .has_value());

  const QString corruptPath =
      QDir(fx.profilesDir()).filePath(QStringLiteral("corrupt.json"));
  REQUIRE(writeBytes(corruptPath, "{not json"));
  auto corrupt = fx.service.getProfile(QStringLiteral("corrupt"));
  CHECK_FALSE(corrupt.has_value());
  CHECK(corrupt.error().message.contains("Invalid profile"));

  const QString oldSchemaPath =
      QDir(fx.profilesDir()).filePath(QStringLiteral("old.json"));
  REQUIRE(writeBytes(oldSchemaPath,
                     R"({"schema_version":0,"id":"old","name":"Old"})"));
  auto oldSchema = fx.service.getProfile(QStringLiteral("old"));
  CHECK_FALSE(oldSchema.has_value());
  CHECK(oldSchema.error().message.contains("Unsupported profile schema"));

  // Corrupt files are skipped when listing, not fatal.
  auto listed = fx.service.listProfiles();
  REQUIRE(listed.has_value());
  CHECK(listed->isEmpty());
}

TEST_CASE("profile_service lists profiles sorted by name") {
  Fixture fx;
  REQUIRE(fx.dir.isValid());

  REQUIRE(fx.service.createProfile(QStringLiteral("beta"), QString(), {}, {})
              .has_value());
  REQUIRE(fx.service.createProfile(QStringLiteral("Alpha"), QString(), {}, {})
              .has_value());

  auto listed = fx.service.listProfiles();
  REQUIRE(listed.has_value());
  REQUIRE(listed->size() == 2);
  CHECK((*listed)[0].name == "Alpha");
  CHECK((*listed)[1].name == "beta");
}
