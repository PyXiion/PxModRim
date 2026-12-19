#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <cmath>

#include <catch2/catch_test_macros.hpp>

#include "core/models/metadata/parsing.hpp"
#include "core/providers/folder.hpp"
#include "core/services/metadata_cache.hpp"
#include "services_support.hpp"

using namespace px::modrim;
using namespace px::modrim::providers;
using namespace px::modrim::services;
using services_test::EventLoop;
using services_test::runAsync;
using services_test::writeText;

namespace {

constexpr auto kAboutV1 = R"(<?xml version="1.0" encoding="utf-8"?>
<ModMetaData>
  <name>Sample Mod One</name>
  <author>TestAuthor</author>
  <packageId>Author.SampleModOne</packageId>
  <supportedVersions>
    <li>1.4</li>
    <li>1.5</li>
  </supportedVersions>
  <description>Initial description</description>
  <modVersion>1.0.0</modVersion>
  <url>https://example.com/mod</url>
  <modIconPath>UI/Icon.png</modIconPath>
  <modDependencies>
    <li>
      <packageId>ludeon.rimworld</packageId>
      <displayName>RimWorld</displayName>
    </li>
  </modDependencies>
</ModMetaData>
)";

// Same length as kAboutV1, so only the mtime tells the two apart.
constexpr auto kAboutSameSize = R"(<?xml version="1.0" encoding="utf-8"?>
<ModMetaData>
  <name>Sample Mod Two</name>
  <author>TestAuthor</author>
  <packageId>Author.SampleModOne</packageId>
  <supportedVersions>
    <li>1.4</li>
    <li>1.5</li>
  </supportedVersions>
  <description>Initial description</description>
  <modVersion>1.0.0</modVersion>
  <url>https://example.com/mod</url>
  <modIconPath>UI/Icon.png</modIconPath>
  <modDependencies>
    <li>
      <packageId>ludeon.rimworld</packageId>
      <displayName>RimWorld</displayName>
    </li>
  </modDependencies>
</ModMetaData>
)";

constexpr auto kAboutTwo = R"(<?xml version="1.0" encoding="utf-8"?>
<ModMetaData>
  <name>Sample Mod Two</name>
  <author>OtherAuthor</author>
  <packageId>Author.SampleModTwo</packageId>
  <supportedVersions>
    <li>1.5</li>
  </supportedVersions>
  <description>Second mod description</description>
</ModMetaData>
)";

// Writes About/About.xml (and optionally About/PublishedFileId.txt) under
// `modDir`.
QString createMod(const QString& modDir, const char* xml,
                  bool withPublishedFileId = false) {
  REQUIRE(QDir().mkpath(QDir(modDir).filePath(QStringLiteral("About"))));
  REQUIRE(
      writeText(QDir(modDir).filePath(QStringLiteral("About/About.xml")), xml));
  if (withPublishedFileId) {
    REQUIRE(writeText(
        QDir(modDir).filePath(QStringLiteral("About/PublishedFileId.txt")),
        "123456"));
  }
  return modDir;
}

// Stat data the way the providers take it: About.xml mtime in seconds, and its
// size.
ModCandidate candidateFor(const QString& modDir) {
  const QString about =
      QDir(modDir).filePath(QStringLiteral("About/About.xml"));
  const QFileInfo info(about);
  return ModCandidate{modDir, about,
                      info.lastModified().toMSecsSinceEpoch() / 1000.0,
                      info.size()};
}

// Parses the mod exactly as the providers do, so cache entries match real ones.
std::shared_ptr<AboutXmlMod> parseAbout(const QString& modDir) {
  auto listed = createListedModFromPath(modDir, QStringLiteral("1.5"), true);
  REQUIRE(listed.has_value());
  auto about = std::dynamic_pointer_cast<AboutXmlMod>(*listed);
  REQUIRE(about != nullptr);
  return about;
}

// Moves About.xml's mtime, keeping the file's contents.
void setAboutMtime(const ModCandidate& candidate, double mtimeSeconds) {
  QFile file(candidate.aboutXmlPath);
  REQUIRE(file.open(QIODevice::ReadWrite));
  REQUIRE(file.setFileTime(
      QDateTime::fromMSecsSinceEpoch(std::llround(mtimeSeconds * 1000)),
      QFileDevice::FileModificationTime));
}

// Reads mod_path values with an independent connection, to check what the cache
// stored.
QStringList storedModPaths(const QString& dbPath) {
  const QString name = QStringLiteral("metadata-cache-test-reader");
  QStringList paths;
  {
    QSqlDatabase db =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    db.setDatabaseName(dbPath);
    REQUIRE(db.open());
    QSqlQuery query(db);
    REQUIRE(query.exec(
        QStringLiteral("SELECT mod_path FROM mod_metadata ORDER BY mod_path")));
    while (query.next()) {
      paths.append(query.value(0).toString());
    }
  }
  QSqlDatabase::removeDatabase(name);
  return paths;
}

}  // namespace

TEST_CASE("cache returns the parsed fields of a stored mod") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString modDir =
      createMod(QDir(root.path()).filePath(QStringLiteral("ModA")), kAboutV1);
  const ModCandidate candidate = candidateFor(modDir);
  const QString dbPath = metadataCachePath(root.path());
  MetadataCache cache(dbPath);

  runAsync(cache.putMods({CachedMod{parseAbout(modDir), candidate}},
                         QStringLiteral("1.5")));
  const CacheLookup lookup =
      runAsync(cache.getMods({candidate}, QStringLiteral("1.5")));

  REQUIRE(lookup.cached.size() == 1);
  REQUIRE(lookup.missing.isEmpty());
  const auto mod = std::dynamic_pointer_cast<AboutXmlMod>(lookup.cached[0]);
  REQUIRE(mod != nullptr);
  CHECK(mod->name == QStringLiteral("Sample Mod One"));
  CHECK(mod->packageId.str() == QStringLiteral("author.samplemodone"));
  CHECK(mod->authors == QStringList{QStringLiteral("TestAuthor")});
  CHECK(mod->supportedVersions ==
        QSet<QString>{QStringLiteral("1.4"), QStringLiteral("1.5")});
  CHECK(mod->description == QStringLiteral("Initial description"));
  CHECK(mod->modVersion == QStringLiteral("1.0.0"));
  CHECK(mod->url == QStringLiteral("https://example.com/mod"));
  REQUIRE(mod->modIconPath.has_value());
  CHECK(*mod->modIconPath == QStringLiteral("UI/Icon.png"));
  CHECK(std::abs(mod->mtime - candidate.mtime) < 1e-3);
  CHECK(mod->aboutRules.dependencies.size() == 1);
  CHECK(mod->aboutRules.hasDependency(
      CaseInsensitiveStr(QStringLiteral("ludeon.rimworld"))));
  REQUIRE(mod->modPath().has_value());
  CHECK(*mod->modPath() == modDir);
}

TEST_CASE(
    "cache entries are misses when the file size, mtime or target version "
    "changes") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString modDir =
      createMod(QDir(root.path()).filePath(QStringLiteral("ModA")), kAboutV1);
  const ModCandidate candidate = candidateFor(modDir);
  MetadataCache cache(metadataCachePath(root.path()));
  runAsync(cache.putMods({CachedMod{parseAbout(modDir), candidate}},
                         QStringLiteral("1.5")));

  ModCandidate resized = candidate;
  resized.size += 1;
  ModCandidate touched = candidate;
  touched.mtime += 5.0;

  for (const ModCandidate& stale : {resized, touched}) {
    const CacheLookup lookup =
        runAsync(cache.getMods({stale}, QStringLiteral("1.5")));
    CHECK(lookup.cached.isEmpty());
    CHECK(lookup.missing.size() == 1);
  }
  const CacheLookup otherVersion =
      runAsync(cache.getMods({candidate}, QStringLiteral("1.4")));
  CHECK(otherVersion.cached.isEmpty());
  CHECK(otherVersion.missing.size() == 1);
}

TEST_CASE("discovery rewrites Python cache dependencies in declaration order") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString modsRoot = QDir(root.path()).filePath(QStringLiteral("mods"));
  const QString modDir =
      createMod(QDir(modsRoot).filePath(QStringLiteral("ModA")), R"(
<ModMetaData>
  <name>Python Cached Mod</name>
  <packageId>author.cached</packageId>
  <supportedVersions><li>1.5</li></supportedVersions>
  <modDependencies>
    <li><packageId>z.first</packageId><displayName>First</displayName></li>
    <li><packageId>a.second</packageId><displayName>Second</displayName></li>
  </modDependencies>
</ModMetaData>
)");
  const ModCandidate candidate = candidateFor(modDir);
  const QString dbPath = metadataCachePath(root.path());
  const QString connection = QStringLiteral("python-metadata-cache-fixture");
  {
    QSqlDatabase db =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    db.setDatabaseName(dbPath);
    REQUIRE(db.open());
    QSqlQuery query(db);
    REQUIRE(query.exec(QStringLiteral(R"(
CREATE TABLE mod_metadata (
  mod_path TEXT PRIMARY KEY,
  about_path TEXT NOT NULL,
  mtime REAL NOT NULL,
  file_size INTEGER NOT NULL DEFAULT 0,
  target_version TEXT NOT NULL,
  payload_json TEXT NOT NULL
))")));
    REQUIRE(query.exec(QStringLiteral("PRAGMA user_version = 2")));
    REQUIRE(query.prepare(
        QStringLiteral("INSERT INTO mod_metadata VALUES (?, ?, ?, ?, ?, ?)")));
    query.addBindValue(normalizePath(modDir));
    query.addBindValue(normalizePath(candidate.aboutXmlPath));
    query.addBindValue(candidate.mtime);
    query.addBindValue(candidate.size);
    query.addBindValue(QStringLiteral("1.5"));
    query.addBindValue(QStringLiteral(R"({
  "name": "Python Cached Mod",
  "package_id": "author.cached",
  "authors": [],
  "mod_version": "",
  "mod_icon_path": null,
  "steam_app_id": -1,
  "url": "",
  "description": "",
  "supported_versions": ["1.5"],
  "valid": true,
  "mtime": %1,
  "about_rules": {
    "load_before": [],
    "load_after": [],
    "incompatible_with": [],
    "dependencies": {
      "z.first": {
        "name": "First", "package_id": "z.first", "workshop_url": "",
        "alternative_package_ids": []
      },
      "a.second": {
        "name": "Second", "package_id": "a.second", "workshop_url": "",
        "alternative_package_ids": []
      }
    }
  }
})")
                           .arg(QString::number(candidate.mtime, 'f', 3)));
    REQUIRE(query.exec());
    query.finish();

    MetadataCache cache(dbPath);
    const CacheLookup legacy =
        runAsync(cache.getMods({candidate}, QStringLiteral("1.5")));
    CHECK(legacy.cached.isEmpty());
    REQUIRE(legacy.missing.size() == 1);
    FolderModProvider provider(QStringLiteral("local"),
                               QStringLiteral("#2ecc71"), modsRoot, false);
    for (int pass = 0; pass < 2; ++pass) {
      const auto discovered =
          runAsync(provider.discover(QStringLiteral("1.5"), nullptr, &cache));
      REQUIRE(discovered.has_value());
      REQUIRE(discovered->contains(modDir));
      const auto mod =
          std::dynamic_pointer_cast<AboutXmlMod>((*discovered)[modDir]);
      REQUIRE(mod != nullptr);
      REQUIRE(mod->aboutRules.dependencies.size() == 2);
      CHECK(mod->aboutRules.dependencies[0].packageId.str() ==
            QStringLiteral("z.first"));
      CHECK(mod->aboutRules.dependencies[1].packageId.str() ==
            QStringLiteral("a.second"));
    }

    REQUIRE(
        query.exec(QStringLiteral("SELECT payload_json FROM mod_metadata")));
    REQUIRE(query.next());
    const QJsonObject payload =
        QJsonDocument::fromJson(query.value(0).toByteArray()).object();
    const QJsonValue dependencies = payload.value(QStringLiteral("about_rules"))
                                        .toObject()
                                        .value(QStringLiteral("dependencies"));
    REQUIRE(dependencies.isArray());
    const QJsonArray array = dependencies.toArray();
    REQUIRE(array.size() == 2);
    CHECK(array[0].toObject().value(QStringLiteral("package_id")).toString() ==
          QStringLiteral("z.first"));
    CHECK(array[1].toObject().value(QStringLiteral("package_id")).toString() ==
          QStringLiteral("a.second"));
  }
  QSqlDatabase::removeDatabase(connection);
}

TEST_CASE("foreign payload shape is reparsed and cache refreshed") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString modsRoot = QDir(root.path()).filePath(QStringLiteral("mods"));
  const QString modDir =
      createMod(QDir(modsRoot).filePath(QStringLiteral("ModA")), kAboutV1);
  const QString dbPath = metadataCachePath(root.path());
  MetadataCache cache(dbPath);
  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             modsRoot, false);

  const auto initial =
      runAsync(provider.discover(QStringLiteral("1.5"), nullptr, &cache));
  REQUIRE(initial.has_value());
  REQUIRE(initial->contains(modDir));
  runAsync(cache.close());

  const QString connection = QStringLiteral("foreign-metadata-cache-fixture");
  {
    QSqlDatabase db =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    db.setDatabaseName(dbPath);
    REQUIRE(db.open());
    QSqlQuery query(db);
    REQUIRE(query.exec(QStringLiteral(R"(
UPDATE mod_metadata
SET payload_json = json_set(
  payload_json,
  '$.about_rules.dependencies',
  json_object('x.y', json_object('package_id', 'x.y'))
))")));
    REQUIRE(query.prepare(QStringLiteral(
        "SELECT payload_json FROM mod_metadata WHERE mod_path = ?")));
    query.addBindValue(normalizePath(modDir));
    REQUIRE(query.exec());
    REQUIRE(query.next());
    const QJsonObject corrupted =
        QJsonDocument::fromJson(query.value(0).toByteArray()).object();
    REQUIRE(corrupted.value(QStringLiteral("about_rules"))
                .toObject()
                .value(QStringLiteral("dependencies"))
                .isObject());
  }
  QSqlDatabase::removeDatabase(connection);

  for (int pass = 0; pass < 2; ++pass) {
    const auto discovered =
        runAsync(provider.discover(QStringLiteral("1.5"), nullptr, &cache));
    REQUIRE(discovered.has_value());
    REQUIRE(discovered->contains(modDir));
    const auto mod =
        std::dynamic_pointer_cast<AboutXmlMod>((*discovered)[modDir]);
    REQUIRE(mod != nullptr);
    REQUIRE(mod->aboutRules.dependencies.size() == 1);
    CHECK(mod->aboutRules.dependencies[0].packageId.str() ==
          QStringLiteral("ludeon.rimworld"));
  }

  const QString readConnection = QStringLiteral("foreign-metadata-reader");
  {
    QSqlDatabase db =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), readConnection);
    db.setDatabaseName(dbPath);
    REQUIRE(db.open());
    QSqlQuery query(db);
    REQUIRE(
        query.exec(QStringLiteral("SELECT payload_json FROM mod_metadata")));
    REQUIRE(query.next());
    const QJsonObject payload =
        QJsonDocument::fromJson(query.value(0).toByteArray()).object();
    const QJsonValue dependencies = payload.value(QStringLiteral("about_rules"))
                                        .toObject()
                                        .value(QStringLiteral("dependencies"));
    REQUIRE(dependencies.isArray());
    const QJsonArray array = dependencies.toArray();
    REQUIRE(array.size() == 1);
    CHECK(array[0].toObject().value(QStringLiteral("package_id")).toString() ==
          QStringLiteral("ludeon.rimworld"));
  }
  QSqlDatabase::removeDatabase(readConnection);
}

TEST_CASE("pruning removes entries for mods that disappeared") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString modA =
      createMod(QDir(root.path()).filePath(QStringLiteral("ModA")), kAboutV1);
  const QString modB =
      createMod(QDir(root.path()).filePath(QStringLiteral("ModB")), kAboutTwo);
  const QString dbPath = metadataCachePath(root.path());
  MetadataCache cache(dbPath);
  runAsync(cache.putMods({CachedMod{parseAbout(modA), candidateFor(modA)},
                          CachedMod{parseAbout(modB), candidateFor(modB)}},
                         QStringLiteral("1.5")));
  QStringList expectedPaths{normalizePath(modA), normalizePath(modB)};
  expectedPaths.sort();
  REQUIRE(storedModPaths(dbPath) == expectedPaths);

  runAsync(cache.pruneDisappeared(QSet<QString>{normalizePath(modA)}));

  CHECK(storedModPaths(dbPath) == QStringList{normalizePath(modA)});
  const CacheLookup lookup =
      runAsync(cache.getMods({candidateFor(modB)}, QStringLiteral("1.5")));
  CHECK(lookup.cached.isEmpty());
}

TEST_CASE("corrupt cache database is recovered and keeps working") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString modDir =
      createMod(QDir(root.path()).filePath(QStringLiteral("ModA")), kAboutV1);
  const ModCandidate candidate = candidateFor(modDir);
  const QString dbPath = metadataCachePath(root.path());
  {
    MetadataCache cache(dbPath);
    runAsync(cache.putMods({CachedMod{parseAbout(modDir), candidate}},
                           QStringLiteral("1.5")));
    runAsync(cache.close());
  }
  QByteArray garbage;
  for (int i = 0; i < 50; ++i) {
    garbage += "corrupt non-sqlite data";
  }
  REQUIRE(writeText(dbPath, garbage));

  MetadataCache recovered(dbPath);
  const CacheLookup empty =
      runAsync(recovered.getMods({candidate}, QStringLiteral("1.5")));
  CHECK(empty.cached.isEmpty());
  REQUIRE(empty.missing.size() == 1);

  runAsync(recovered.putMods({CachedMod{parseAbout(modDir), candidate}},
                             QStringLiteral("1.5")));
  const CacheLookup warm =
      runAsync(recovered.getMods({candidate}, QStringLiteral("1.5")));
  CHECK(warm.cached.size() == 1);
}

TEST_CASE("providers reuse cached metadata and reparse when the file changes") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString modsRoot = QDir(root.path()).filePath(QStringLiteral("mods"));
  const QString modDir =
      createMod(QDir(modsRoot).filePath(QStringLiteral("ModA")), kAboutV1);
  const QString about =
      QDir(modDir).filePath(QStringLiteral("About/About.xml"));
  const ModCandidate original = candidateFor(modDir);
  MetadataCache cache(metadataCachePath(root.path()));
  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             modsRoot, false);

  auto first =
      runAsync(provider.discover(QStringLiteral("1.5"), nullptr, &cache));
  REQUIRE(first.has_value());
  REQUIRE(first->contains(modDir));
  CHECK((*first)[modDir]->name == QStringLiteral("Sample Mod One"));

  // Same size and mtime, different text: the cache still answers, a forced
  // reparse does not.
  REQUIRE(writeText(about, kAboutSameSize));
  setAboutMtime(original, original.mtime);
  auto cached =
      runAsync(provider.discover(QStringLiteral("1.5"), nullptr, &cache));
  REQUIRE(cached.has_value());
  CHECK((*cached)[modDir]->name == QStringLiteral("Sample Mod One"));
  auto forced =
      runAsync(provider.discover(QStringLiteral("1.5"), nullptr, &cache, true));
  REQUIRE(forced.has_value());
  CHECK((*forced)[modDir]->name == QStringLiteral("Sample Mod Two"));

  // A new mtime invalidates the entry even though the cache is consulted.
  setAboutMtime(original, original.mtime + 5.0);
  auto changed =
      runAsync(provider.discover(QStringLiteral("1.5"), nullptr, &cache));
  REQUIRE(changed.has_value());
  CHECK((*changed)[modDir]->name == QStringLiteral("Sample Mod Two"));
  // mtime lives on AboutXmlMod; ListedMod has no such field.
  const auto changedAbout =
      std::dynamic_pointer_cast<AboutXmlMod>((*changed)[modDir]);
  REQUIRE(changedAbout != nullptr);
  CHECK(std::abs(changedAbout->mtime - (original.mtime + 5.0)) < 1e-3);
}

TEST_CASE("providers keep their identity when they share one cache") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString localRoot = QDir(root.path()).filePath(QStringLiteral("local"));
  const QString downloadedRoot =
      QDir(root.path()).filePath(QStringLiteral("downloaded"));
  const QString localMod =
      createMod(QDir(localRoot).filePath(QStringLiteral("LocalMod")), kAboutV1);
  const QString steamMod =
      createMod(QDir(downloadedRoot).filePath(QStringLiteral("SteamMod")),
                kAboutTwo, true);
  MetadataCache cache(metadataCachePath(root.path()));
  FolderModProvider local(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                          localRoot, false);
  FolderModProvider downloaded(QStringLiteral("downloaded"),
                               QStringLiteral("#3498db"), downloadedRoot, true);

  for (int pass = 0; pass < 2; ++pass) {
    auto localMods =
        runAsync(local.discover(QStringLiteral("1.5"), nullptr, &cache));
    auto steamMods =
        runAsync(downloaded.discover(QStringLiteral("1.5"), nullptr, &cache));
    REQUIRE(localMods.has_value());
    REQUIRE(steamMods.has_value());
    REQUIRE(localMods->contains(localMod));
    REQUIRE(steamMods->contains(steamMod));
    CHECK((*localMods)[localMod]->providerId == QStringLiteral("local"));
    CHECK((*steamMods)[steamMod]->providerId == QStringLiteral("downloaded"));
  }
}

TEST_CASE("normalize_paths matches normalize_path, including symlinks") {
#ifdef Q_OS_WIN
  SKIP("QFile::link makes .lnk shortcuts on Windows, not symlinks");
#endif
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString real = QDir(root.path()).filePath(QStringLiteral("real"));
  const QString other = QDir(root.path()).filePath(QStringLiteral("other"));
  REQUIRE(QDir().mkpath(QDir(real).filePath(QStringLiteral("mod"))));
  REQUIRE(QDir().mkpath(other));
  REQUIRE(
      QFile::link(real, QDir(root.path()).filePath(QStringLiteral("linkdir"))));
  REQUIRE(QFile::link(other, QDir(real).filePath(QStringLiteral("linkmod"))));

  const QString linkdir = QDir(root.path()).filePath(QStringLiteral("linkdir"));
  const QStringList paths{
      QDir(real).filePath(QStringLiteral("mod")),
      QDir(linkdir).filePath(QStringLiteral("mod")),
      QDir(linkdir).filePath(QStringLiteral("linkmod")),
      QDir(root.path()).filePath(QStringLiteral("linkdir/../real/mod")),
      QDir(root.path()).filePath(QStringLiteral("missing/x")),
      QStringLiteral("relative/mod"),
  };

  QStringList expected;
  for (const QString& path : paths) {
    expected.append(normalizePath(path));
  }
  CHECK(normalizePaths(paths) == expected);
  CHECK(normalizePath(QDir(linkdir).filePath(QStringLiteral("linkmod"))) ==
        normalizePath(other));
}

TEST_CASE("cache lookup handles mixed entries across SQL chunks") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString dbPath = metadataCachePath(root.path());
  MetadataCache cache(dbPath);
  const QString absent = QDir(root.path()).filePath(QStringLiteral("absent"));
  const ModCandidate initialMiss{
      absent, absent + QStringLiteral("/About/About.xml"), 0.0, 0};
  runAsync(cache.getMods({initialMiss}, QStringLiteral("1.5")));

  QList<ModCandidate> candidates;
  QStringList expectedHits;
  QStringList expectedMisses;
  const QString connection = QStringLiteral("metadata-cache-chunk-fixture");
  {
    QSqlDatabase db =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    db.setDatabaseName(dbPath);
    REQUIRE(db.open());
    REQUIRE(db.transaction());
    QSqlQuery query(db);
    REQUIRE(
        query.prepare(QStringLiteral("INSERT INTO mod_metadata "
                                     "(mod_path, about_path, mtime, file_size, "
                                     "target_version, payload_json) "
                                     "VALUES (?, ?, ?, ?, ?, ?)")));
    for (int i = 0; i < 1007; ++i) {
      const QString path =
          QDir(root.path()).filePath(QStringLiteral("Mod%1").arg(i));
      candidates.append(ModCandidate{
          path, path + QStringLiteral("/About/About.xml"), 1234.0, 42});
      if (i % 4 == 0) {
        expectedHits.append(path);
      } else {
        expectedMisses.append(path);
      }
      if (i % 4 == 3) {
        continue;
      }
      query.bindValue(0, normalizePath(path));
      query.bindValue(1, candidates.last().aboutXmlPath);
      query.bindValue(2, i % 4 == 1 ? 1235.0 : 1234.0);
      query.bindValue(3, 42);
      query.bindValue(4, QStringLiteral("1.5"));
      query.bindValue(
          5, i % 4 == 2 ? QStringLiteral("not JSON")
                        : QStringLiteral(
                              R"({"name":"Cached","package_id":"test.mod"})"));
      REQUIRE(query.exec());
    }
    REQUIRE(db.commit());
  }
  QSqlDatabase::removeDatabase(connection);

  const CacheLookup lookup =
      runAsync(cache.getMods(candidates, QStringLiteral("1.5")));
  QStringList hitPaths;
  for (const auto& mod : lookup.cached) {
    REQUIRE(mod->modPath().has_value());
    hitPaths.append(*mod->modPath());
  }
  hitPaths.sort();
  expectedHits.sort();
  CHECK(hitPaths == expectedHits);
  QStringList missingPaths;
  for (const auto& candidate : lookup.missing) {
    missingPaths.append(candidate.modPath);
  }
  CHECK(missingPaths == expectedMisses);
}

TEST_CASE("cache preserves Unicode metadata in TEXT payloads") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString path = QDir(root.path()).filePath(QStringLiteral("Mod"));
  const ModCandidate candidate{path, path + QStringLiteral("/About/About.xml"),
                               1234.0, 42};
  auto mod = std::make_shared<AboutXmlMod>();
  REQUIRE(mod->setModPath(path).has_value());
  mod->name = QStringLiteral("Мод 日本語 🌍");
  mod->description = QStringLiteral("Описание — café");
  mod->authors = QStringList{QStringLiteral("作者")};
  MetadataCache cache(metadataCachePath(root.path()));
  runAsync(cache.putMods({CachedMod{mod, candidate}}, QStringLiteral("1.5")));
  const CacheLookup lookup =
      runAsync(cache.getMods({candidate}, QStringLiteral("1.5")));
  REQUIRE(lookup.cached.size() == 1);
  REQUIRE(lookup.missing.isEmpty());
  const auto cached =
      std::dynamic_pointer_cast<AboutXmlMod>(lookup.cached.front());
  REQUIRE(cached != nullptr);
  CHECK(cached->name == mod->name);
  CHECK(cached->description == mod->description);
  CHECK(cached->authors == mod->authors);
}

TEST_CASE(
    "cache normalized duplicates keep first position and last candidate") {
  EventLoop loop;
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString path = QDir(root.path()).filePath(QStringLiteral("Mod"));
  const ModCandidate original{path, path + QStringLiteral("/About/About.xml"),
                              1234.0, 42};
  ModCandidate last = original;
  last.modPath = root.path() + QStringLiteral("/./Mod");
  last.aboutXmlPath = QStringLiteral("last candidate about path");
  last.mtime += 1.0;
  ModCandidate other = original;
  other.modPath = QDir(root.path()).filePath(QStringLiteral("Other"));
  MetadataCache cache(metadataCachePath(root.path()));
  auto mod = std::make_shared<AboutXmlMod>();
  REQUIRE(mod->setModPath(path).has_value());
  runAsync(cache.putMods({CachedMod{mod, original}}, QStringLiteral("1.5")));

  const QList<ModCandidate> candidates{original, other, last};
  const CacheLookup stale =
      runAsync(cache.getMods(candidates, QStringLiteral("1.5")));
  CHECK(stale.cached.isEmpty());
  REQUIRE(stale.missing.size() == 2);
  CHECK(stale.missing[0].modPath == last.modPath);
  CHECK(stale.missing[0].aboutXmlPath == last.aboutXmlPath);
  CHECK(stale.missing[0].mtime == last.mtime);
  CHECK(stale.missing[1].modPath == other.modPath);

  runAsync(cache.putMods({CachedMod{mod, last}}, QStringLiteral("1.5")));
  const CacheLookup fresh =
      runAsync(cache.getMods(candidates, QStringLiteral("1.5")));
  REQUIRE(fresh.cached.size() == 1);
  REQUIRE(fresh.cached[0]->modPath().has_value());
  CHECK(*fresh.cached[0]->modPath() == last.modPath);
  REQUIRE(fresh.missing.size() == 1);
  CHECK(fresh.missing[0].modPath == other.modPath);
}
