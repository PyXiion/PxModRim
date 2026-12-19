#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThreadPool>
#include <optional>

#include <QCoro/QCoroTask>

#include <catch2/catch_test_macros.hpp>

#include "core/providers/core.hpp"
#include "core/providers/folder.hpp"

using namespace px::modrim::providers;
using px::modrim::ListedModPtr;
using px::modrim::Result;

namespace {

QCoreApplication& eventLoop() {
  static int argc = 0;
  static QCoreApplication app(argc, nullptr);
  return app;
}

// Runs a discover() coroutine to completion on the Qt event loop.
template <class T>
T runToCompletion(QCoro::Task<T> task) {
  QCoreApplication& app = eventLoop();
  std::optional<T> result;
  auto driver = [](QCoro::Task<T> inner,
                   std::optional<T>* out) -> QCoro::Task<void> {
    *out = co_await std::move(inner);
    QCoreApplication::quit();
  };
  driver(std::move(task), &result);
  // A discover() that never awaits finishes before the loop starts.
  if (!result) {
    app.exec();
  }
  REQUIRE(result.has_value());
  return *result;
}

// Writes a mod directory with About/About.xml, and optionally
// About/PublishedFileId.txt.
QString makeMod(const QString& root, const QString& folder,
                const QString& packageId, bool withPublishedFileId) {
  const QString modPath = QDir(root).filePath(folder);
  REQUIRE(QDir(modPath).mkpath(QStringLiteral("About")));

  QFile about(QDir(modPath).filePath(QStringLiteral("About/About.xml")));
  REQUIRE(about.open(QIODevice::WriteOnly));
  about.write(
      QStringLiteral("<ModMetaData><name>%1</name><packageId>%1</packageId>"
                     "<supportedVersions><li>1.5</li></supportedVersions>"
                     "</ModMetaData>")
          .arg(packageId)
          .toUtf8());

  if (withPublishedFileId) {
    QFile pfid(
        QDir(modPath).filePath(QStringLiteral("About/PublishedFileId.txt")));
    REQUIRE(pfid.open(QIODevice::WriteOnly));
    pfid.write("123456");
  }
  return modPath;
}

void writePublishedFileId(const QString& modPath, const QByteArray& content) {
  QFile pfid(
      QDir(modPath).filePath(QStringLiteral("About/PublishedFileId.txt")));
  REQUIRE(pfid.open(QIODevice::WriteOnly));
  pfid.write(content);
}

// In-memory MetadataCacheStore. `serveCached` makes every candidate a cache
// hit.
class FakeCache final : public MetadataCacheStore {
 public:
  bool serveCached = false;
  ListedModPtr cachedMod;
  int getCalls = 0;
  QList<CachedMod> stored;

  QCoro::Task<px::modrim::providers::CacheLookup> getMods(
      QList<ModCandidate> candidates, QString /*target_version*/) override {
    ++getCalls;
    px::modrim::providers::CacheLookup lookup;
    if (serveCached) {
      lookup.cached.append(cachedMod);
    } else {
      lookup.missing = candidates;
    }
    co_return lookup;
  }

  QCoro::Task<void> putMods(QList<CachedMod> entries,
                            QString /*target_version*/) override {
    stored.append(entries);
    co_return;
  }
};

}  // namespace

TEST_CASE("workshop provider discovers mods that carry a published file id") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString workshop = root.filePath(QStringLiteral("workshop"));
  const QString modPath = makeMod(workshop, QStringLiteral("123456"),
                                  QStringLiteral("author.workshop"), true);

  FolderModProvider provider(QStringLiteral("steam"), QStringLiteral("#3498db"),
                             workshop, true);
  CHECK(provider.providerId() == QStringLiteral("steam"));
  CHECK(provider.path() == workshop);

  const auto discovered =
      runToCompletion(provider.discover(QStringLiteral("1.5")));
  REQUIRE(discovered.has_value());
  REQUIRE(discovered->size() == 1);
  const ListedModPtr mod = discovered->constBegin().value();
  CHECK(mod->modPath() == modPath);
  CHECK(mod->providerId == QStringLiteral("steam"));
}

TEST_CASE(
    "local and downloaded providers split mods on the published file id") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString local = root.path();
  const QString plain = makeMod(local, QStringLiteral("plain"),
                                QStringLiteral("local.mod"), false);
  const QString downloaded = makeMod(local, QStringLiteral("downloaded"),
                                     QStringLiteral("dl.mod"), true);

  FolderModProvider localProvider(QStringLiteral("local"),
                                  QStringLiteral("#2ecc71"), local, false);
  FolderModProvider downloadedProvider(QStringLiteral("downloaded"),
                                       QStringLiteral("#3498db"), local, true);
  CHECK(localProvider.providerId() == QStringLiteral("local"));
  CHECK(downloadedProvider.providerId() == QStringLiteral("downloaded"));

  const auto localMods =
      runToCompletion(localProvider.discover(QStringLiteral("1.5")));
  REQUIRE(localMods.has_value());
  REQUIRE(localMods->size() == 1);
  CHECK(localMods->contains(plain));

  const auto downloadedMods =
      runToCompletion(downloadedProvider.discover(QStringLiteral("1.5")));
  REQUIRE(downloadedMods.has_value());
  REQUIRE(downloadedMods->size() == 1);
  CHECK(downloadedMods->contains(downloaded));
}

TEST_CASE("providers parse several mods through the thread pool") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  for (const char* folder : {"a", "b", "c"}) {
    makeMod(root.path(), QString::fromUtf8(folder),
            QStringLiteral("pool.%1").arg(QString::fromUtf8(folder)), false);
  }

  QThreadPool pool;
  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             root.path(), false, &pool);
  const auto discovered =
      runToCompletion(provider.discover(QStringLiteral("1.5")));
  REQUIRE(discovered.has_value());
  CHECK(discovered->size() == 3);
  for (const ListedModPtr& mod : *discovered) {
    CHECK(mod->valid);
  }
}

TEST_CASE("core provider reads mods from the game's Data directory") {
  QTemporaryDir game;
  REQUIRE(game.isValid());
  CoreModProvider provider(game.path());
  CHECK(provider.providerId() == QStringLiteral("core"));
  CHECK(provider.color() == QStringLiteral("#e67e22"));

  // No Data/ directory: nothing to discover.
  const auto missing =
      runToCompletion(provider.discover(QStringLiteral("1.5")));
  REQUIRE(missing.has_value());
  CHECK(missing->isEmpty());

  makeMod(QDir(game.path()).filePath(QStringLiteral("Data")),
          QStringLiteral("ludeon.rimworld"), QStringLiteral("ludeon.rimworld"),
          false);
  const auto discovered =
      runToCompletion(provider.discover(QStringLiteral("1.5")));
  REQUIRE(discovered.has_value());
  REQUIRE(discovered->size() == 1);
  CHECK(discovered->constBegin().value()->name == QStringLiteral("Core"));
}

TEST_CASE("cached metadata is returned without parsing") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString plain = makeMod(root.path(), QStringLiteral("plain"),
                                QStringLiteral("cached.mod"), false);

  FakeCache cache;
  cache.serveCached = true;
  cache.cachedMod = std::make_shared<px::modrim::AboutXmlMod>();
  REQUIRE(cache.cachedMod->setModPath(plain));

  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             root.path(), false);
  const auto discovered = runToCompletion(
      provider.discover(QStringLiteral("1.5"), nullptr, &cache));
  REQUIRE(discovered.has_value());
  REQUIRE(discovered->size() == 1);
  CHECK(discovered->constBegin().value() == cache.cachedMod);
  CHECK(cache.cachedMod->providerId == QStringLiteral("local"));
  CHECK(cache.stored.isEmpty());
}

TEST_CASE("newly parsed About.xml data is stored in the cache") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString plain = makeMod(root.path(), QStringLiteral("plain"),
                                QStringLiteral("parsed.mod"), false);

  FakeCache cache;
  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             root.path(), false);
  const auto discovered = runToCompletion(
      provider.discover(QStringLiteral("1.5"), nullptr, &cache));
  REQUIRE(discovered.has_value());
  CHECK(discovered->contains(plain));

  REQUIRE(cache.stored.size() == 1);
  CHECK(cache.stored.first().candidate.modPath == plain);
  CHECK(cache.stored.first().mod->valid);
}

TEST_CASE("force_reparse bypasses the cache lookup") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  makeMod(root.path(), QStringLiteral("plain"), QStringLiteral("forced.mod"),
          false);

  FakeCache cache;
  cache.serveCached = true;
  cache.cachedMod = std::make_shared<px::modrim::AboutXmlMod>();

  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             root.path(), false);
  const auto discovered = runToCompletion(provider.discover(
      QStringLiteral("1.5"), nullptr, &cache, /*force_reparse=*/true));
  REQUIRE(discovered.has_value());
  CHECK(cache.getCalls == 0);
  CHECK(discovered->size() == 1);
  CHECK(discovered->constBegin().value() != cache.cachedMod);
}

TEST_CASE("published file id existence alone splits local and downloaded") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString numeric = makeMod(root.path(), QStringLiteral("123456"),
                                  QStringLiteral("empty.id"), false);
  writePublishedFileId(numeric, QByteArray());
  const QString named = makeMod(root.path(), QStringLiteral("invalid-name"),
                                QStringLiteral("invalid.id"), false);
  writePublishedFileId(named, "not a number");

  FolderModProvider local(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                          root.path(), false);
  FolderModProvider downloaded(QStringLiteral("downloaded"),
                               QStringLiteral("#3498db"), root.path(), true);

  const auto localMods = runToCompletion(local.discover(QStringLiteral("1.5")));
  REQUIRE(localMods.has_value());
  CHECK(localMods->isEmpty());

  const auto downloadedMods =
      runToCompletion(downloaded.discover(QStringLiteral("1.5")));
  REQUIRE(downloadedMods.has_value());
  REQUIRE(downloadedMods->size() == 2);
  const auto numericId = downloadedMods->value(numeric)->publishedFileId();
  REQUIRE(numericId.has_value());
  CHECK(*numericId == QStringLiteral("123456"));
  CHECK_FALSE(downloadedMods->value(named)->publishedFileId().has_value());
}

TEST_CASE("a scan batch is one snapshot and the next batch rescans") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  const QString plain = makeMod(root.path(), QStringLiteral("plain"),
                                QStringLiteral("plain.mod"), false);
  const QString workshop = makeMod(root.path(), QStringLiteral("workshop"),
                                   QStringLiteral("workshop.mod"), true);
  FolderModProvider local(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                          root.path(), false);
  FolderModProvider downloaded(QStringLiteral("downloaded"),
                               QStringLiteral("#3498db"), root.path(), true);

  {
    ScanBatch batch;
    const auto localMods = runToCompletion(
        local.discover(QStringLiteral("1.5"), nullptr, nullptr, false, &batch));
    REQUIRE(localMods.has_value());
    REQUIRE(localMods->size() == 1);
    CHECK(localMods->contains(plain));

    // A mod that appears after this batch scanned the path must not show up in
    // another provider's view of the same batch.
    const QString lateWorkshop = makeMod(root.path(), QStringLiteral("late"),
                                         QStringLiteral("late.mod"), true);
    const auto downloadedMods = runToCompletion(downloaded.discover(
        QStringLiteral("1.5"), nullptr, nullptr, false, &batch));
    REQUIRE(downloadedMods.has_value());
    REQUIRE(downloadedMods->size() == 1);
    CHECK(downloadedMods->contains(workshop));
    CHECK_FALSE(downloadedMods->contains(lateWorkshop));
  }

  QDir(plain).removeRecursively();
  const QString added = makeMod(root.path(), QStringLiteral("added"),
                                QStringLiteral("added.mod"), false);
  {
    ScanBatch batch;
    const auto localMods = runToCompletion(
        local.discover(QStringLiteral("1.5"), nullptr, nullptr, false, &batch));
    REQUIRE(localMods.has_value());
    REQUIRE(localMods->size() == 1);
    CHECK(localMods->contains(added));
    CHECK_FALSE(localMods->contains(plain));

    const auto downloadedMods = runToCompletion(downloaded.discover(
        QStringLiteral("1.5"), nullptr, nullptr, false, &batch));
    REQUIRE(downloadedMods.has_value());
    REQUIRE(downloadedMods->size() == 2);
    CHECK(downloadedMods->contains(workshop));
    CHECK(downloadedMods->contains(
        QDir(root.path()).filePath(QStringLiteral("late"))));
  }

  const QString direct = makeMod(root.path(), QStringLiteral("direct"),
                                 QStringLiteral("direct.mod"), false);
  const auto directMods =
      runToCompletion(local.discover(QStringLiteral("1.5")));
  REQUIRE(directMods.has_value());
  CHECK(directMods->contains(direct));
  CHECK(directMods->contains(added));
}

TEST_CASE("folder providers ignore a missing root") {
  QTemporaryDir root;
  REQUIRE(root.isValid());
  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             root.filePath(QStringLiteral("missing")), false);
  const auto discovered =
      runToCompletion(provider.discover(QStringLiteral("1.5")));
  REQUIRE(discovered.has_value());
  CHECK(discovered->isEmpty());
}

TEST_CASE("providers follow symlinked mod directories") {
#ifdef Q_OS_WIN
  SKIP("QFile::link makes .lnk shortcuts on Windows, not symlinks");
#endif
  QTemporaryDir real;
  QTemporaryDir root;
  REQUIRE(real.isValid());
  REQUIRE(root.isValid());
  const QString actual = makeMod(real.path(), QStringLiteral("actual"),
                                 QStringLiteral("linked.mod"), false);
  const QString link = QDir(root.path()).filePath(QStringLiteral("linked"));
  REQUIRE(QFile::link(actual, link));

  FolderModProvider provider(QStringLiteral("local"), QStringLiteral("#2ecc71"),
                             root.path(), false);
  const auto discovered =
      runToCompletion(provider.discover(QStringLiteral("1.5")));
  REQUIRE(discovered.has_value());
  REQUIRE(discovered->size() == 1);
  CHECK(discovered->contains(link));
  CHECK(discovered->value(link)->name == QStringLiteral("linked.mod"));
}

TEST_CASE("core and folder providers classify the same path independently") {
  QTemporaryDir game;
  REQUIRE(game.isValid());
  const QString data = QDir(game.path()).filePath(QStringLiteral("Data"));
  const QString modPath = makeMod(data, QStringLiteral("ludeon.rimworld"),
                                  QStringLiteral("ludeon.rimworld"), true);

  CoreModProvider core(game.path());
  FolderModProvider downloaded(QStringLiteral("downloaded"),
                               QStringLiteral("#3498db"), data, true);

  ScanBatch batch;
  const auto coreMods = runToCompletion(
      core.discover(QStringLiteral("1.5"), nullptr, nullptr, false, &batch));
  REQUIRE(coreMods.has_value());
  REQUIRE(coreMods->size() == 1);
  CHECK(coreMods->contains(modPath));

  const auto downloadedMods = runToCompletion(downloaded.discover(
      QStringLiteral("1.5"), nullptr, nullptr, false, &batch));
  REQUIRE(downloadedMods.has_value());
  REQUIRE(downloadedMods->size() == 1);
  CHECK(downloadedMods->contains(modPath));

  ScanBatch classifiedFirst;
  const auto downloadedFirst = runToCompletion(downloaded.discover(
      QStringLiteral("1.5"), nullptr, nullptr, false, &classifiedFirst));
  REQUIRE(downloadedFirst.has_value());
  REQUIRE(downloadedFirst->size() == 1);
  const auto coreSecond = runToCompletion(core.discover(
      QStringLiteral("1.5"), nullptr, nullptr, false, &classifiedFirst));
  REQUIRE(coreSecond.has_value());
  REQUIRE(coreSecond->size() == 1);
  CHECK(coreSecond->contains(modPath));
}
