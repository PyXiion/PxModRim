#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QObject>
#include <QSaveFile>
#include <QSemaphore>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <zlib.h>

#include <QCoro/QCoroTask>

#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/context.hpp"
#include "core/mod_service.hpp"
#include "core/mods_config.hpp"
#include "core/providers/base.hpp"
#include "core/providers/folder.hpp"
#include "core/services/mod_watcher.hpp"
#include "services/services_support.hpp"
#include "test_support.hpp"

namespace {

using px::modrim::AppConfig;
using px::modrim::ConfigService;
using px::modrim::CoreContext;
using px::modrim::PathConfig;
using px::modrim::RefreshProgress;
using px::modrim::providers::BaseModProvider;
using px::modrim::providers::FolderModProvider;
using px::modrim::providers::ModDirectory;
using px::modrim::providers::ProviderList;
using px::modrim::providers::ScanBatch;
using services_test::EventLoop;
using services_test::runAsync;

QTemporaryDir& sharedConfigDir() {
  static QTemporaryDir dir;
  return dir;
}

ConfigService& sharedConfigService() {
  static ConfigService service(sharedConfigDir().path());
  return service;
}

bool waitFor(const std::function<bool()>& done, int timeoutMs = 5000) {
  QElapsedTimer timer;
  timer.start();
  while (!done() && timer.elapsed() < timeoutMs) {
    QEventLoop loop;
    QTimer::singleShot(5, &loop, &QEventLoop::quit);
    loop.exec();
  }
  return done();
}

void spinEventLoop(int ms) {
  QEventLoop loop;
  QTimer::singleShot(ms, &loop, &QEventLoop::quit);
  loop.exec();
}

QByteArray gzipBytes(const QByteArray& content) {
  z_stream stream{};
  if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8,
                   Z_DEFAULT_STRATEGY) != Z_OK) {
    return {};
  }
  stream.next_in =
      reinterpret_cast<Bytef*>(const_cast<char*>(content.constData()));
  stream.avail_in = static_cast<uInt>(content.size());

  QByteArray compressed;
  std::array<char, 16384> buffer{};
  int status = Z_OK;
  do {
    stream.next_out = reinterpret_cast<Bytef*>(buffer.data());
    stream.avail_out = static_cast<uInt>(buffer.size());
    status = deflate(&stream, Z_FINISH);
    if (status != Z_OK && status != Z_STREAM_END) {
      deflateEnd(&stream);
      return {};
    }
    compressed.append(buffer.data(), buffer.size() - stream.avail_out);
  } while (status != Z_STREAM_END);
  deflateEnd(&stream);
  return compressed;
}

bool writeGzip(const QString& path, const QByteArray& content) {
  const QByteArray compressed = gzipBytes(content);
  if (compressed.isEmpty()) {
    return false;
  }
  return test_support::writeBytes(
      path, std::string(compressed.constData(),
                        static_cast<size_t>(compressed.size())));
}

// Keeps the rule databases fresh so reload() never starts a network refresh.
void ensureDiagnosticsCaches() {
  const QString dir = sharedConfigDir().path();
  QDir().mkpath(dir);
  REQUIRE(test_support::writeBytes(
      QDir(dir).filePath(QStringLiteral("ModIdsToFix.xml")),
      "<ModIdsToFix><li>pxmodrim.test</li></ModIdsToFix>"));
  REQUIRE(writeGzip(
      QDir(dir).filePath(QStringLiteral("replacements.json.gz")),
      QByteArrayLiteral(
          R"({"rules":[{"oldWorkshopId":"1","newPackageId":"pxmodrim.test","newName":"Test"}]})")));
}

QString makeMod(const QString& root, const QString& folder,
                const QString& packageId) {
  const QString modPath = QDir(root).filePath(folder);
  REQUIRE(QDir(modPath).mkpath(QStringLiteral("About")));
  REQUIRE(test_support::writeBytes(
      QDir(modPath).filePath(QStringLiteral("About/About.xml")),
      QStringLiteral(
          "<ModMetaData><name>%1</name><packageId>%1</packageId>"
          "<supportedVersions><li>1.5</li></supportedVersions></ModMetaData>")
          .arg(packageId)
          .toStdString()));
  return modPath;
}

QString configXml(const QStringList& packageIds) {
  QString xml = QStringLiteral(
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
      "<ModsConfigData><version>1.5</version><activeMods>");
  for (const QString& packageId : packageIds) {
    xml += QStringLiteral("<li>%1</li>").arg(packageId);
  }
  xml += QStringLiteral("</activeMods></ModsConfigData>");
  return xml;
}

bool writeConfig(const QString& path, const QStringList& packageIds) {
  return test_support::writeBytes(path, configXml(packageIds).toStdString());
}

bool writeConfigAtomic(const QString& path, const QStringList& packageIds) {
  const QByteArray content = configXml(packageIds).toUtf8();
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    return false;
  }
  return file.write(content) == content.size() && file.commit();
}

std::unique_ptr<CoreContext> makeContext(const QString& localRoot) {
  ensureDiagnosticsCaches();
  AppConfig cfg;
  cfg.paths.local = localRoot.toStdString();
  cfg.paths.config_folder = sharedConfigDir().path().toStdString();
  auto ctx = CoreContext::create(cfg, sharedConfigService());
  // Automatic reloads would race the explicit reloads these tests drive.
  ctx->modService().watcher().setPaths(PathConfig{});
  return ctx;
}

ProviderList folderProviders(const QString& localRoot) {
  ProviderList providers;
  providers.push_back(std::make_unique<FolderModProvider>(
      QStringLiteral("local"), QStringLiteral("#2ecc71"), localRoot, false));
  return providers;
}

// Blocks the first directory scan until the test releases it.
class GatedProvider final : public BaseModProvider {
 public:
  GatedProvider()
      : BaseModProvider(QStringLiteral("gate"), QStringLiteral("#ffffff"),
                        QStringLiteral("/gate")) {}

  mutable QSemaphore started;
  mutable QSemaphore gate;
  mutable std::atomic<int> scans = 0;
  mutable std::atomic<int> maxConcurrentScans = 0;

 protected:
  QList<ModDirectory> scanDirectories(ScanBatch&) const override {
    const int current = ++m_activeScans;
    int previous = maxConcurrentScans.load();
    while (current > previous &&
           !maxConcurrentScans.compare_exchange_weak(previous, current)) {
    }
    const int scan = scans.fetch_add(1) + 1;
    if (scan == 1) {
      started.release();
      gate.acquire();
    }
    --m_activeScans;
    return {};
  }

 private:
  mutable std::atomic<int> m_activeScans = 0;
};

}  // namespace

TEST_CASE("reload reports determinate progress and clears it") {
  EventLoop loop;
  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  const QString local = dir.filePath(QStringLiteral("local"));
  REQUIRE(QDir().mkpath(local));
  for (const char* name : {"a", "b", "c"}) {
    makeMod(local, QString::fromUtf8(name),
            QStringLiteral("progress.") + QString::fromUtf8(name));
  }
  auto ctx = makeContext(local);
  auto& service = ctx->modService();
  service.resetProviders(folderProviders(local));

  std::vector<RefreshProgress> events;
  const auto connection = service.reloadProgressChanged.connect(
      [&events](const RefreshProgress& progress) {
        events.push_back(progress);
      });

  service.prefetch();
  REQUIRE(runAsync(service.reload(true)).has_value());

  REQUIRE(!events.empty());
  CHECK(events.front().text.contains(QStringLiteral("Rescanning all mods")));
  CHECK(events.front().total == 0);

  bool sawCounting = false;
  int lastDone = 0;
  for (const RefreshProgress& progress : events) {
    if (!progress.text.startsWith(QStringLiteral("Rescanning mods:"))) {
      continue;
    }
    CHECK(progress.total == 3);
    CHECK(progress.done >= lastDone);
    lastDone = progress.done;
    sawCounting = true;
  }
  CHECK(sawCounting);
  CHECK(lastDone == 3);

  CHECK(events.back().text.isEmpty());
  CHECK(events.back().done == 0);
  CHECK(events.back().total == 0);

  service.reloadProgressChanged.disconnect(connection);
  runAsync(ctx->close());
}

TEST_CASE("overlapping reloads coalesce into one rerun") {
  EventLoop loop;
  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  const QString local = dir.filePath(QStringLiteral("local"));
  REQUIRE(QDir().mkpath(local));
  auto ctx = makeContext(local);
  auto& service = ctx->modService();

  auto provider = std::make_unique<GatedProvider>();
  GatedProvider* gate = provider.get();
  ProviderList providers;
  providers.push_back(std::move(provider));
  service.resetProviders(std::move(providers));

  service.prefetch();
  auto first = service.reload();
  REQUIRE(waitFor([gate] { return gate->scans.load() >= 1; }));
  REQUIRE_FALSE(first.isReady());

  auto second = service.reload();
  REQUIRE_FALSE(second.isReady());

  gate->gate.release();
  const auto firstResult = runAsync(std::move(first));
  const auto secondResult = runAsync(std::move(second));

  CHECK(firstResult.has_value());
  CHECK(secondResult.has_value());
  CHECK(gate->scans.load() == 2);
  CHECK(gate->maxConcurrentScans.load() == 1);
  CHECK(ctx->allMods().isEmpty());

  runAsync(ctx->close());
}

TEST_CASE("reload preserves unsaved active order and prunes deleted mods") {
  EventLoop loop;
  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  const QString local = dir.filePath(QStringLiteral("local"));
  REQUIRE(QDir().mkpath(local));
  const QString modA =
      makeMod(local, QStringLiteral("a"), QStringLiteral("a.mod"));
  const QString modB =
      makeMod(local, QStringLiteral("b"), QStringLiteral("b.mod"));
  REQUIRE(writeConfig(
      QDir(sharedConfigDir().path()).filePath(QStringLiteral("ModsConfig.xml")),
      {QStringLiteral("a.mod")}));

  auto ctx = makeContext(local);
  auto& service = ctx->modService();
  service.resetProviders(folderProviders(local));

  service.prefetch();
  REQUIRE(runAsync(service.reload()).has_value());
  REQUIRE(ctx->activeUuids() == QStringList{modA});
  REQUIRE(ctx->loadedActiveUuids() == QStringList{modA});

  ctx->setActive({modB, modA});
  REQUIRE(ctx->hasUnsavedActiveChanges());
  service.prefetch();
  REQUIRE(runAsync(service.reload(false, true)).has_value());
  CHECK(ctx->activeUuids() == QStringList{modB, modA});
  CHECK(ctx->loadedActiveUuids() == QStringList{modA});

  service.prefetch();
  REQUIRE(runAsync(service.reload()).has_value());
  CHECK(ctx->activeUuids() == QStringList{modA});
  CHECK(ctx->loadedActiveUuids() == QStringList{modA});

  ctx->setActive({modB, modA});
  REQUIRE(QDir(modB).removeRecursively());
  service.prefetch();
  REQUIRE(runAsync(service.reload(false, true)).has_value());
  CHECK(ctx->activeUuids() == QStringList{modA});
  CHECK(ctx->loadedActiveUuids() == QStringList{modA});

  runAsync(ctx->close());
}

TEST_CASE("external ModsConfig edits prompt only while edits are unsaved") {
  EventLoop loop;
  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  const QString local = dir.filePath(QStringLiteral("local"));
  REQUIRE(QDir().mkpath(local));
  const QString modA =
      makeMod(local, QStringLiteral("a"), QStringLiteral("a.mod"));
  const QString modB =
      makeMod(local, QStringLiteral("b"), QStringLiteral("b.mod"));
  const QString configPath =
      QDir(sharedConfigDir().path()).filePath(QStringLiteral("ModsConfig.xml"));
  REQUIRE(writeConfig(configPath, {QStringLiteral("a.mod")}));

  auto ctx = makeContext(local);
  auto& service = ctx->modService();
  service.resetProviders(folderProviders(local));
  service.prefetch();
  REQUIRE(runAsync(service.reload()).has_value());
  REQUIRE(ctx->activeUuids() == QStringList{modA});

  int externalChanges = 0;
  service.externalModsConfigChanged.connect(
      [&externalChanges](const std::monostate&) { ++externalChanges; });

  auto& watcher = service.watcher();
  watcher.setDebounceInterval(20);
  watcher.setPaths(ctx->config().paths);

  ctx->setActive({modB, modA});
  REQUIRE(writeConfigAtomic(configPath, {QStringLiteral("b.mod")}));
  REQUIRE(waitFor([&externalChanges] { return externalChanges == 1; }));
  CHECK(ctx->activeUuids() == QStringList{modB, modA});

  // Clean state: the disk change is applied without prompting.
  service.reloadActiveFromDisk();
  REQUIRE(ctx->activeUuids() == QStringList{modB});
  REQUIRE_FALSE(ctx->hasUnsavedActiveChanges());
  REQUIRE(writeConfigAtomic(configPath, {QStringLiteral("a.mod")}));
  REQUIRE(waitFor(
      [&ctx, modA] { return ctx->activeUuids() == QStringList{modA}; }));
  CHECK(externalChanges == 1);

  runAsync(ctx->close());
}

TEST_CASE("saving the layout suppresses its own ModsConfig notification") {
  EventLoop loop;
  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  const QString local = dir.filePath(QStringLiteral("local"));
  REQUIRE(QDir().mkpath(local));
  const QString modA =
      makeMod(local, QStringLiteral("a"), QStringLiteral("a.mod"));
  const QString modB =
      makeMod(local, QStringLiteral("b"), QStringLiteral("b.mod"));
  const QString configPath =
      QDir(sharedConfigDir().path()).filePath(QStringLiteral("ModsConfig.xml"));
  REQUIRE(writeConfig(configPath, {QStringLiteral("a.mod")}));

  auto ctx = makeContext(local);
  auto& service = ctx->modService();
  service.resetProviders(folderProviders(local));
  service.prefetch();
  REQUIRE(runAsync(service.reload()).has_value());

  int externalChanges = 0;
  service.externalModsConfigChanged.connect(
      [&externalChanges](const std::monostate&) { ++externalChanges; });

  auto& watcher = service.watcher();
  watcher.setDebounceInterval(20);
  watcher.setPaths(ctx->config().paths);

  ctx->setActive({modA, modB});
  REQUIRE(runAsync(service.saveActiveLayout({modA, modB})));
  CHECK(ctx->loadedActiveUuids() == QStringList{modA, modB});
  CHECK_FALSE(ctx->hasUnsavedActiveChanges());

  spinEventLoop(150);
  CHECK(externalChanges == 0);

  ctx->setActive({modB, modA});
  REQUIRE(writeConfigAtomic(configPath, {QStringLiteral("a.mod")}));
  REQUIRE(waitFor([&externalChanges] { return externalChanges == 1; }));

  runAsync(ctx->close());
}
