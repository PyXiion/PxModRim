#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQuickItem>
#include <QSet>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <memory>
#include <mutex>

#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/context.hpp"
#include "core/workshop/catalog.hpp"
#include "ui/components/svg_provider.hpp"
#include "ui/context.hpp"
#include "ui/plugins/downloads/plugin.hpp"
#include "ui/plugins/workshop/plugin.hpp"
#include "ui/theme/qml_theme.hpp"
#include "ui/window/app_controller.hpp"

#ifdef PX_HAS_STEAM
#include "core/downloads/steam.hpp"
#include "ui/plugins/steam_workshop/bridge_obj.hpp"
#include "ui/plugins/steam_workshop/plugin.hpp"
#endif

namespace {

using px::modrim::AppContext;
using px::modrim::AppController;
using px::modrim::ConfigService;
using px::modrim::CoreContext;
using px::modrim::QmlViewSpec;

QQuickItem* repeaterItem(QObject* repeater, int index) {
  QQuickItem* item = nullptr;
  if (!QMetaObject::invokeMethod(repeater, "itemAt",
                                 Q_RETURN_ARG(QQuickItem*, item),
                                 Q_ARG(int, index))) {
    return nullptr;
  }
  return item;
}

// QML binding and type failures are warnings, not component errors, so a
// standalone load can still report Ready while every binding is broken.
bool isBindingWarning(const QString& message) {
  return message.contains(QLatin1String("ReferenceError")) ||
         message.contains(QLatin1String("TypeError")) ||
         message.contains(QLatin1String("is not defined")) ||
         message.contains(QLatin1String("Cannot read property")) ||
         message.contains(QLatin1String("non-existent property"));
}

struct MessageLog {
  std::mutex mutex;
  QStringList messages;
};

MessageLog* gLog = nullptr;
QtMessageHandler gPrevious = nullptr;

void captureMessage(QtMsgType type, const QMessageLogContext& context,
                    const QString& message) {
  if (gLog) {
    const std::scoped_lock lock(gLog->mutex);
    gLog->messages.append(message);
  }
  if (gPrevious) gPrevious(type, context, message);
}

struct MessageCapture {
  MessageLog log;
  MessageCapture() {
    gLog = &log;
    gPrevious = qInstallMessageHandler(captureMessage);
  }
  ~MessageCapture() {
    qInstallMessageHandler(gPrevious);
    gLog = nullptr;
    gPrevious = nullptr;
  }
  QStringList bindingWarnings() const {
    QStringList result;
    for (const auto& message : log.messages)
      if (isBindingWarning(message)) result.append(message);
    return result;
  }
};

struct ShellFixture {
  QTemporaryDir directory;
  ConfigService config{directory.path()};
  std::unique_ptr<CoreContext> core;
  std::unique_ptr<AppContext> app;
  std::unique_ptr<QQmlEngine> engine;
  std::unique_ptr<AppController> controller;
  px::modrim::workshop::WorkshopCatalog* catalog = nullptr;

  ShellFixture() {
    REQUIRE(directory.isValid());
    core = CoreContext::create({}, config);
    core->registerPlugin(
        std::make_unique<px::modrim::workshop::WorkshopCatalog>(
            config, core->downloads(),
            [this] { return core->allMods().values(); }));
#ifdef PX_HAS_STEAM
    core->registerPlugin(std::make_unique<px::modrim::SteamDownloader>(
        px::modrim::SteamDownloaderDeps{
            .manager = core->downloads(),
            .config = core->configService(),
            .localModsPath = [] { return QString{}; },
            .installedMods = [this] { return core->allMods().values(); }}));
#endif
    app = std::make_unique<AppContext>(*core);
    app->registerPlugin(std::make_unique<px::modrim::DownloadsUiPlugin>());
    app->registerPlugin(
        std::make_unique<px::modrim::workshop::WorkshopUiPlugin>());
#ifdef PX_HAS_STEAM
    app->registerPlugin(std::make_unique<px::modrim::SteamWorkshopUiPlugin>());
#endif
    REQUIRE(app->setupAll().has_value());
    catalog = static_cast<px::modrim::workshop::WorkshopCatalog*>(
        core->plugins().get(QStringLiteral("workshop_catalog")));
    REQUIRE(catalog != nullptr);
    // Keep the Workshop view offline; this test only checks shell plumbing.
    catalog->setBaseUrl({});
    engine.reset(px::modrim::createQmlEngine(nullptr));
    engine->rootContext()->setContextProperty(
        QStringLiteral("Theme"), new px::modrim::Theme(engine.get()));
    controller =
        std::make_unique<AppController>(*core, *app, *engine, app->qmlViews());
  }

  int indexOf(const QString& viewId) const {
    const auto& views = app->qmlViews();
    for (std::size_t index = 0; index < views.size(); ++index)
      if (QString(views[index].meta.viewId) == viewId)
        return static_cast<int>(index);
    return -1;
  }

  QObject* loadWindow() {
    QQmlComponent component(
        engine.get(),
        QUrl(QStringLiteral("qrc:/qt/qml/PxModRim/AppWindow.qml")));
    if (!component.isReady()) {
      INFO(component.errorString().toStdString());
      REQUIRE(component.isReady());
    }
    auto* window = component.create();
    REQUIRE(window != nullptr);
    return window;
  }
};

QStringList viewIds(const std::vector<QmlViewSpec>& views) {
  QStringList ids;
  for (const auto& view : views) ids.append(QString(view.meta.viewId));
  return ids;
}

}  // namespace

TEST_CASE("AppContext registers the migrated plugin QML views",
          "[ui][window][m2d]") {
  ShellFixture fixture;

  const auto qml = viewIds(fixture.app->qmlViews());
  CHECK(qml.contains(QStringLiteral("downloads")));
  CHECK(qml.contains(QStringLiteral("workshop")));
#ifdef PX_HAS_STEAM
  CHECK(qml.contains(QStringLiteral("steam_workshop")));
#endif

  const auto& views = fixture.app->qmlViews();
  for (const auto& view : views) {
    const QString id(view.meta.viewId);
    CAPTURE(id.toStdString());
    if (id == QStringLiteral("downloads")) {
      CHECK(QString(view.meta.label) == QStringLiteral("Downloads"));
      CHECK(view.meta.listsDownloads);
    } else if (id == QStringLiteral("workshop")) {
      CHECK(QString(view.meta.label) == QStringLiteral("Workshop"));
      CHECK_FALSE(view.meta.listsDownloads);
    }
#ifdef PX_HAS_STEAM
    else if (id == QStringLiteral("steam_workshop")) {
      CHECK(QString(view.meta.label) == QStringLiteral("Steam Workshop"));
    }
#endif
    CHECK(view.create != nullptr);
  }

  // The widget rail stays populated until M3 retires MainWindow.
  QStringList rail;
  for (const auto& view : fixture.app->railViews())
    rail.append(QString(view.meta.viewId));
  CHECK(rail.contains(QStringLiteral("downloads")));
  CHECK(rail.contains(QStringLiteral("workshop")));
}

TEST_CASE("AppWindow instantiates every plugin view from AppContext",
          "[ui][window][m2d]") {
  ShellFixture fixture;
  MessageCapture capture;
  std::unique_ptr<QObject> window(fixture.loadWindow());
  REQUIRE(window != nullptr);

  auto* repeater = window->findChild<QObject*>(QStringLiteral("viewRepeater"));
  REQUIRE(repeater != nullptr);
  const int count = static_cast<int>(fixture.app->qmlViews().size());
  REQUIRE(repeater->property("count").toInt() == count);
  CHECK(count >= 2);

  for (int index = 0; index < count; ++index) {
    fixture.controller->activateView(index);
    auto* loader = repeaterItem(repeater, index);
    REQUIRE(loader != nullptr);
    CAPTURE(index);
    const bool ready = QTest::qWaitFor(
        [loader] {
          return loader->property("status").toInt() ==
                 static_cast<int>(QQmlComponent::Ready);
        },
        5000);
    REQUIRE(ready);
    CHECK(loader->property("visible").toBool());
    auto* view = loader->property("item").value<QObject*>();
    REQUIRE(view != nullptr);
    CHECK(view->property("viewController").value<QObject*>() ==
          fixture.controller->viewController(index));
  }

  const int downloads = fixture.indexOf(QStringLiteral("downloads"));
  const int workshop = fixture.indexOf(QStringLiteral("workshop"));
  REQUIRE(downloads >= 0);
  REQUIRE(workshop >= 0);

  fixture.controller->openRoute(QStringLiteral("modrim://workshop/mods"));
  CHECK(fixture.controller->currentViewIndex() == workshop);
  CHECK(fixture.controller->viewController(workshop)
            ->property("tab")
            .toString() == QStringLiteral("Mods"));
  CHECK_FALSE(
      fixture.controller->viewController(workshop)->property("busy").toBool());

  fixture.controller->openRoute(QStringLiteral("modrim://downloads"));
  CHECK(fixture.controller->currentViewIndex() == downloads);
  auto* downloadsController = fixture.controller->viewController(downloads);
  REQUIRE(downloadsController != nullptr);
  CHECK(QMetaObject::invokeMethod(downloadsController, "stop"));

#ifdef PX_HAS_STEAM
  const int steam = fixture.indexOf(QStringLiteral("steam_workshop"));
  REQUIRE(steam >= 0);
  fixture.controller->openRoute(QStringLiteral("modrim://steam_workshop"));
  CHECK(fixture.controller->currentViewIndex() == steam);
#ifdef PX_HAS_WEBENGINE
  auto* steamController = fixture.controller->viewController(steam);
  REQUIRE(steamController != nullptr);
  CHECK(steamController->property("hasWebEngine").toBool());
  auto* steamLoader = repeaterItem(repeater, steam);
  REQUIRE(steamLoader != nullptr);
  auto* steamView = steamLoader->property("item").value<QObject*>();
  REQUIRE(steamView != nullptr);
  auto* innerLoader =
      steamView->findChild<QObject*>(QStringLiteral("steamWorkshopLoader"));
  REQUIRE(innerLoader != nullptr);
  const bool innerReady = QTest::qWaitFor(
      [innerLoader] {
        return innerLoader->property("status").toInt() ==
               static_cast<int>(QQmlComponent::Ready);
      },
      5000);
  REQUIRE(innerReady);
  auto* workshopView = innerLoader->property("item").value<QObject*>();
  REQUIRE(workshopView != nullptr);
  // viewController must exist before SteamWorkshop.qml runs onCompleted, which
  // is what calls preload().
  CHECK(workshopView->property("viewController").value<QObject*>() ==
        steamController);
  auto* bridge = steamController->property("webBridge").value<QObject*>();
  REQUIRE(bridge != nullptr);
  auto* webView =
      workshopView->findChild<QObject*>(QStringLiteral("workshopWeb"));
  REQUIRE(webView != nullptr);
  QQmlExpression scriptCount(qmlContext(webView), webView,
                             QStringLiteral("userScripts.collection.length"));
  const int scripts = scriptCount.evaluate().toInt();
  CHECK_FALSE(scriptCount.hasError());
  CHECK(scripts > 0);
  auto* steamBridge = qobject_cast<px::modrim::PxModRimBridge*>(bridge);
  REQUIRE(steamBridge != nullptr);
  CHECK(steamBridge->page() == webView);
  auto* qmlView = dynamic_cast<px::modrim::QmlViewController*>(steamController);
  REQUIRE(qmlView != nullptr);
  qmlView->teardown();
  CHECK(steamBridge->page() == nullptr);
#else
  CHECK_FALSE(fixture.controller->viewController(steam)
                  ->property("hasWebEngine")
                  .toBool());
#endif
#endif

  window.reset();
  const auto warnings = capture.bindingWarnings();
  INFO(warnings.join(QLatin1Char('\n')).toStdString());
  CHECK(warnings.isEmpty());
}
