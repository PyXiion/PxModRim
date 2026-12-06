#include <QByteArray>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSaveFile>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>

#include <QCoro/QCoroTask>

#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/downloads/downloader.hpp"
#include "core/downloads/manager.hpp"
#include "core/services/mod_watcher.hpp"
#include "services/services_support.hpp"

namespace {

using px::modrim::Downloader;
using px::modrim::DownloadManager;
using px::modrim::DownloadResult;
using px::modrim::ListedMod;
using px::modrim::ModWatcher;
using px::modrim::PathConfig;
using px::modrim::Result;
using services_test::EventLoop;

// Claims ids with a fixed prefix and reports a busy flag the test controls.
class FakeDownloader : public Downloader {
 public:
  FakeDownloader(DownloadManager& manager)
      : Downloader(QStringLiteral("fake"), QStringLiteral("Fake"), manager) {}

  bool isDownloading() const override { return m_busy; }
  QSet<QString> activeIds() const override { return {}; }
  bool accepts(const QString&) const override { return false; }
  std::optional<QString> updatableId(const ListedMod&) const override {
    return std::nullopt;
  }
  std::optional<double> lastSynced(const ListedMod&) const override {
    return std::nullopt;
  }
  QCoro::Task<Result<DownloadResult>> downloadMods(QStringList) override {
    co_return std::unexpected(
        px::modrim::Error{QStringLiteral("not supported")});
  }
  void cancel() override {}

  void setBusy(bool busy) { m_busy = busy; }

 private:
  bool m_busy = false;
};

bool waitFor(const std::function<bool()>& done, int timeoutMs = 3000) {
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

struct TestRoots {
  QTemporaryDir dir;

  QString game() const { return QDir(dir.path()).filePath("game"); }
  QString local() const { return QDir(dir.path()).filePath("local"); }
  QString workshop() const { return QDir(dir.path()).filePath("workshop"); }
  QString config() const { return QDir(dir.path()).filePath("config"); }

  PathConfig paths() const {
    PathConfig paths;
    paths.game = game().toStdString();
    paths.local = local().toStdString();
    paths.workshop = workshop().toStdString();
    paths.config_folder = config().toStdString();
    return paths;
  }
};

bool writeConfigAtomic(const QString& path, const QByteArray& content) {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    return false;
  }
  return file.write(content) == content.size() && file.commit();
}

bool writeConfigBytes(const QString& path, const QByteArray& content) {
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return false;
  }
  return file.write(content) == content.size();
}

QByteArray configXml(const char* packageId) {
  return QByteArrayLiteral(
             "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
             "<ModsConfigData><version>1.5</version>"
             "<activeMods><li>") +
         packageId + QByteArrayLiteral("</li></activeMods></ModsConfigData>");
}

struct WatcherSignals {
  int mods = 0;
  int config = 0;
};

QString canonicalPath(const QString& path) {
  return QFileInfo(path).canonicalFilePath();
}

void observe(ModWatcher& watcher, WatcherSignals& observed) {
  QObject::connect(&watcher, &ModWatcher::modDirectoriesChanged, &watcher,
                   [&observed] { ++observed.mods; });
  QObject::connect(&watcher, &ModWatcher::modsConfigChanged, &watcher,
                   [&observed] { ++observed.config; });
}

}  // namespace

TEST_CASE("watcher watches only existing roots and debounces bursts") {
  EventLoop loop;
  TestRoots roots;
  REQUIRE(roots.dir.isValid());
  REQUIRE(QDir().mkpath(roots.local()));
  REQUIRE(QDir().mkpath(roots.config()));
  REQUIRE(QDir().mkpath(roots.game()));

  const QString configPath = QDir(roots.config()).filePath("ModsConfig.xml");
  REQUIRE(writeConfigBytes(configPath, configXml("initial.mod")));

  ModWatcher watcher(roots.paths(), nullptr, 30);
  const QStringList watched = watcher.watchedDirectories();
  CHECK(watched.contains(canonicalPath(roots.local())));
  CHECK(watched.contains(canonicalPath(roots.config())));
  CHECK_FALSE(watched.contains(roots.workshop()));
  CHECK_FALSE(watched.contains(QDir(roots.game()).filePath("Data")));

  WatcherSignals observed;
  observe(watcher, observed);

  REQUIRE(QDir().mkpath(QDir(roots.local()).filePath("mod-a")));
  REQUIRE(QDir().mkpath(QDir(roots.local()).filePath("mod-b")));
  REQUIRE(waitFor([&observed] { return observed.mods > 0; }));
  spinEventLoop(150);
  CHECK(observed.mods == 1);

  REQUIRE(writeConfigAtomic(configPath, configXml("first.mod")));
  REQUIRE(writeConfigAtomic(configPath, configXml("second.mod")));
  REQUIRE(waitFor([&observed] { return observed.config > 0; }));
  spinEventLoop(150);
  CHECK(observed.config == 1);
}

TEST_CASE("atomic ModsConfig.xml replacement is reported only on new content") {
  EventLoop loop;
  TestRoots roots;
  REQUIRE(roots.dir.isValid());
  REQUIRE(QDir().mkpath(roots.config()));
  const QString configPath = QDir(roots.config()).filePath("ModsConfig.xml");
  REQUIRE(writeConfigBytes(configPath, configXml("initial.mod")));

  ModWatcher watcher(roots.paths(), nullptr, 20);
  WatcherSignals observed;
  observe(watcher, observed);

  REQUIRE(writeConfigAtomic(configPath, configXml("changed.mod")));
  REQUIRE(waitFor([&observed] { return observed.config == 1; }));

  REQUIRE(writeConfigAtomic(configPath, configXml("changed.mod")));
  spinEventLoop(120);
  CHECK(observed.config == 1);

  REQUIRE(writeConfigAtomic(configPath, configXml("again.mod")));
  REQUIRE(waitFor([&observed] { return observed.config == 2; }));
}

TEST_CASE("watcher suppresses its own config writes") {
  EventLoop loop;
  TestRoots roots;
  REQUIRE(roots.dir.isValid());
  REQUIRE(QDir().mkpath(roots.config()));
  const QString configPath = QDir(roots.config()).filePath("ModsConfig.xml");
  REQUIRE(writeConfigBytes(configPath, configXml("initial.mod")));

  ModWatcher watcher(roots.paths(), nullptr, 20);
  WatcherSignals observed;
  observe(watcher, observed);

  watcher.beginConfigWrite();
  REQUIRE(writeConfigAtomic(configPath, configXml("self.before_debounce")));
  watcher.endConfigWrite();
  spinEventLoop(120);
  CHECK(observed.config == 0);

  watcher.beginConfigWrite();
  REQUIRE(writeConfigAtomic(configPath, configXml("self.after_debounce")));
  spinEventLoop(120);
  watcher.endConfigWrite();
  CHECK(observed.config == 0);

  REQUIRE(writeConfigAtomic(configPath, configXml("external.mod")));
  REQUIRE(waitFor([&observed] { return observed.config == 1; }));
}

TEST_CASE("checkNow catches in-place edits and directory changes") {
  EventLoop loop;
  TestRoots roots;
  REQUIRE(roots.dir.isValid());
  REQUIRE(QDir().mkpath(roots.local()));
  REQUIRE(QDir().mkpath(roots.config()));
  const QString configPath = QDir(roots.config()).filePath("ModsConfig.xml");
  REQUIRE(writeConfigBytes(configPath, configXml("initial.mod")));

  ModWatcher watcher(roots.paths(), nullptr, 20);
  WatcherSignals observed;
  observe(watcher, observed);

  // In-place write, no atomic replacement: only the digest can notice it.
  REQUIRE(writeConfigBytes(configPath, configXml("in.place.mod")));
  watcher.checkNow();
  CHECK(observed.config == 1);
  spinEventLoop(80);
  CHECK(observed.config == 1);

  REQUIRE(QDir().mkpath(QDir(roots.local()).filePath("new-mod")));
  watcher.checkNow();
  CHECK(observed.mods == 1);

  watcher.checkNow();
  CHECK(observed.config == 1);
}

TEST_CASE("mod directory reloads wait for downloads to finish") {
  EventLoop loop;
  TestRoots roots;
  REQUIRE(roots.dir.isValid());
  REQUIRE(QDir().mkpath(roots.local()));
  REQUIRE(QDir().mkpath(roots.config()));

  DownloadManager manager;
  FakeDownloader downloader(manager);
  manager.registerDownloader(downloader);

  ModWatcher watcher(roots.paths(), &manager, 20);
  WatcherSignals observed;
  observe(watcher, observed);

  downloader.setBusy(true);
  manager.notifyBusy(true);
  REQUIRE(QDir().mkpath(QDir(roots.local()).filePath("during-download")));
  spinEventLoop(120);
  CHECK(observed.mods == 0);

  downloader.setBusy(false);
  manager.notifyBusy(false);
  CHECK(waitFor([&observed] { return observed.mods == 1; }));

  REQUIRE(QDir().mkpath(QDir(roots.local()).filePath("after-download")));
  CHECK(waitFor([&observed] { return observed.mods == 2; }));
}

TEST_CASE("setting new roots rebuilds the watch list") {
  EventLoop loop;
  TestRoots roots;
  REQUIRE(roots.dir.isValid());
  REQUIRE(QDir().mkpath(roots.local()));
  REQUIRE(QDir().mkpath(roots.config()));

  ModWatcher watcher(roots.paths(), nullptr, 20);
  WatcherSignals observed;
  observe(watcher, observed);

  PathConfig paths = roots.paths();
  paths.local = QDir(roots.dir.path()).filePath("other-local").toStdString();
  REQUIRE(QDir().mkpath(QString::fromStdString(paths.local)));
  watcher.setPaths(paths);
  CHECK(watcher.watchedDirectories().contains(
      canonicalPath(QString::fromStdString(paths.local))));
  CHECK_FALSE(
      watcher.watchedDirectories().contains(canonicalPath(roots.local())));

  REQUIRE(
      QDir().mkpath(QDir(QString::fromStdString(paths.local)).filePath("mod")));
  CHECK(waitFor([&observed] { return observed.mods > 0; }));
}
