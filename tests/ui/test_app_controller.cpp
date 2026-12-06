#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QKeyEvent>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/context.hpp"
#include "core/models/metadata/structures.hpp"
#include "ui/components/svg_provider.hpp"
#include "ui/context.hpp"
#include "ui/qml_view.hpp"
#include "ui/theme/qml_theme.hpp"
#include "ui/window/app_controller.hpp"

namespace {

using px::modrim::AppContext;
using px::modrim::AppController;
using px::modrim::CoreContext;
using px::modrim::QmlViewController;
using px::modrim::QmlViewMeta;
using px::modrim::QmlViewSpec;

void waitMs(int ms) {
  QEventLoop loop;
  QTimer::singleShot(ms, &loop, &QEventLoop::quit);
  loop.exec();
}

QString writeView(const QTemporaryDir& dir, const QString& name) {
  const QString path = QDir(dir.path()).filePath(name);
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {};
  file.write("import QtQuick\nItem { property var viewController }\n");
  return path;
}

QmlViewSpec viewSpec(
    QLatin1StringView id,
    std::function<QmlViewController*(CoreContext&, AppContext&, QObject*)>
        create) {
  return QmlViewSpec{QmlViewMeta{id, QLatin1StringView("mods"), id},
                     std::move(create)};
}

class TestView : public QmlViewController {
 public:
  TestView(CoreContext& ctx, AppContext& app, QUrl source, bool takesFocus,
           QObject* parent = nullptr)
      : QmlViewController(ctx, app, parent),
        m_source(std::move(source)),
        m_takesFocus(takesFocus) {}

  QUrl qmlSource() const override { return m_source; }

  bool focusSearch() override {
    ++focusCalls;
    return m_takesFocus;
  }

  int focusCalls = 0;

 private:
  QUrl m_source;
  bool m_takesFocus;
};

struct Fixture {
  QTemporaryDir directory;
  px::modrim::ConfigService configService{directory.path()};
  std::unique_ptr<CoreContext> core;
  std::unique_ptr<AppContext> app;
  std::unique_ptr<QQmlEngine> engine;
  std::unique_ptr<AppController> controller;

  explicit Fixture(std::vector<QmlViewSpec> views = {}) {
    core = CoreContext::create({}, configService);
    app = std::make_unique<AppContext>(*core);
    engine.reset(px::modrim::createQmlEngine(nullptr));
    engine->rootContext()->setContextProperty(
        QStringLiteral("Theme"), new px::modrim::Theme(engine.get()));
    controller =
        std::make_unique<AppController>(*core, *app, *engine, std::move(views));
  }
};

std::unique_ptr<QObject> createWindow(QQmlEngine& engine) {
  QQmlComponent component(
      &engine, QUrl(QStringLiteral("qrc:/qt/qml/PxModRim/AppWindow.qml")));
  if (!component.isReady()) FAIL(component.errorString().toStdString());
  auto window = std::unique_ptr<QObject>(component.create());
  if (!window) FAIL(component.errorString().toStdString());
  return window;
}

QQuickItem* repeaterItem(QObject* repeater, int index) {
  QQuickItem* item = nullptr;
  if (!QMetaObject::invokeMethod(repeater, "itemAt",
                                 Q_RETURN_ARG(QQuickItem*, item),
                                 Q_ARG(int, index))) {
    return nullptr;
  }
  return item;
}

QObject* childWithName(QObject* parent, const char* name) {
  return parent->findChild<QObject*>(QString::fromLatin1(name));
}

}  // namespace

TEST_CASE("AppWindow loads the first view and then the switched one",
          "[ui][window][m2c]") {
  QTemporaryDir qmlDir;
  REQUIRE(qmlDir.isValid());
  const QString first = writeView(qmlDir, QStringLiteral("first.qml"));
  const QString second = writeView(qmlDir, QStringLiteral("second.qml"));
  REQUIRE(!first.isEmpty());
  REQUIRE(!second.isEmpty());

  Fixture fixture(
      {viewSpec(QLatin1StringView("first"),
                [&](CoreContext& ctx, AppContext& app, QObject* parent) {
                  return new TestView(ctx, app, QUrl::fromLocalFile(first),
                                      true, parent);
                }),
       viewSpec(QLatin1StringView("second"),
                [&](CoreContext& ctx, AppContext& app, QObject* parent) {
                  return new TestView(ctx, app, QUrl::fromLocalFile(second),
                                      true, parent);
                })});
  auto window = createWindow(*fixture.engine);
  auto* repeater = childWithName(window.get(), "viewRepeater");
  REQUIRE(repeater != nullptr);
  REQUIRE(repeater->property("count").toInt() == 2);

  auto* firstLoader = repeaterItem(repeater, 0);
  REQUIRE(firstLoader != nullptr);
  CHECK(firstLoader->property("loaded").toBool());
  CHECK(firstLoader->property("visible").toBool());
  CHECK(firstLoader->property("status").toInt() ==
        static_cast<int>(QQmlComponent::Ready));
  CHECK(window->property("visible").toBool());

  fixture.controller->activateView(1);
  waitMs(20);

  auto* secondLoader = repeaterItem(repeater, 1);
  REQUIRE(secondLoader != nullptr);
  CHECK(secondLoader->property("loaded").toBool());
  CHECK(secondLoader->property("visible").toBool());
  CHECK(secondLoader->property("status").toInt() ==
        static_cast<int>(QQmlComponent::Ready));
  CHECK_FALSE(firstLoader->property("visible").toBool());
}

TEST_CASE("Ctrl+F falls back to the mods view when a view declines focus",
          "[ui][window][m2c]") {
  TestView* other = nullptr;
  TestView* mods = nullptr;
  Fixture fixture(
      {viewSpec(QLatin1StringView("other"),
                [&](CoreContext& ctx, AppContext& app, QObject* parent) {
                  other = new TestView(ctx, app, QUrl{}, false, parent);
                  return other;
                }),
       viewSpec(QLatin1StringView("mods"),
                [&](CoreContext& ctx, AppContext& app, QObject* parent) {
                  mods = new TestView(ctx, app, QUrl{}, true, parent);
                  return mods;
                })});
  fixture.controller->activateView(0);
  REQUIRE(other != nullptr);

  fixture.controller->focusSearch();
  CHECK(other->focusCalls == 1);
  CHECK(fixture.controller->currentViewIndex() == 1);
  REQUIRE(mods != nullptr);
  CHECK(mods->focusCalls == 1);
}

TEST_CASE("The AppWindow resize handles use matching diagonal cursors",
          "[ui][window][m2c]") {
  auto engine =
      std::unique_ptr<QQmlEngine>(px::modrim::createQmlEngine(nullptr));
  engine->rootContext()->setContextProperty(
      QStringLiteral("Theme"), new px::modrim::Theme(engine.get()));
  auto window = createWindow(*engine);

  const auto cursor = [&](const char* name) {
    auto* handle = childWithName(window.get(), name);
    REQUIRE(handle != nullptr);
    return handle->property("cursorShape").toInt();
  };
  CHECK(cursor("resizeTopLeft") == static_cast<int>(Qt::SizeFDiagCursor));
  CHECK(cursor("resizeTopRight") == static_cast<int>(Qt::SizeBDiagCursor));
  CHECK(cursor("resizeBottomLeft") == static_cast<int>(Qt::SizeBDiagCursor));
  CHECK(cursor("resizeBottomRight") == static_cast<int>(Qt::SizeFDiagCursor));
}

TEST_CASE("Reopening SettingsDialog rebuilds the settings form",
          "[ui][window][m2c]") {
  Fixture fixture;
  auto window = createWindow(*fixture.engine);
  auto* dialog = childWithName(window.get(), "settingsDialog");
  REQUIRE(dialog != nullptr);
  auto* loader = childWithName(dialog, "settingsLoader");
  REQUIRE(loader != nullptr);

  REQUIRE(QMetaObject::invokeMethod(dialog, "open"));
  waitMs(50);
  CHECK(loader->property("active").toBool());
  CHECK(loader->property("status").toInt() ==
        static_cast<int>(QQmlComponent::Ready));
  CHECK(loader->property("item").value<QObject*>() != nullptr);

  REQUIRE(QMetaObject::invokeMethod(dialog, "close"));
  waitMs(50);
  CHECK_FALSE(loader->property("active").toBool());
  CHECK(loader->property("item").value<QObject*>() == nullptr);

  REQUIRE(QMetaObject::invokeMethod(dialog, "open"));
  waitMs(50);
  CHECK(loader->property("active").toBool());
  CHECK(loader->property("status").toInt() ==
        static_cast<int>(QQmlComponent::Ready));
  CHECK(loader->property("item").value<QObject*>() != nullptr);
}

TEST_CASE("An accepted close runs the quit callback exactly once",
          "[ui][window][m2c]") {
  Fixture fixture;
  int quits = 0;
  fixture.controller->setAppQuitCallback([&quits] { ++quits; });
  auto window = createWindow(*fixture.engine);

  fixture.controller->requestClose();
  waitMs(50);
  CHECK(quits == 1);
  CHECK_FALSE(window->property("visible").toBool());

  fixture.controller->requestClose();
  waitMs(20);
  CHECK(quits == 1);
}

TEST_CASE("A pending launch confirmation survives controller destruction",
          "[ui][window][m2c]") {
  Fixture fixture;
  auto a = std::make_shared<px::modrim::AboutXmlMod>();
  a->packageId = px::modrim::CaseInsensitiveStr(u"test.a");
  auto b = std::make_shared<px::modrim::AboutXmlMod>();
  b->packageId = px::modrim::CaseInsensitiveStr(u"test.b");
  fixture.core->load({{QStringLiteral("a"), a}, {QStringLiteral("b"), b}},
                     {QStringLiteral("a"), QStringLiteral("b")});
  fixture.core->setActive({QStringLiteral("a")});
  REQUIRE(fixture.controller->unsavedChanges());

  QSignalSpy confirmSpy(fixture.controller.get(),
                        &AppController::confirmRequested);
  fixture.controller->launch();
  if (confirmSpy.isEmpty()) REQUIRE(confirmSpy.wait(5000));
  REQUIRE(confirmSpy.count() == 1);

  fixture.controller.reset();
  waitMs(50);
}

TEST_CASE("The rail collapse toggle is opt-in for the widget shell",
          "[ui][window][m2c]") {
  auto engine =
      std::unique_ptr<QQmlEngine>(px::modrim::createQmlEngine(nullptr));
  engine->rootContext()->setContextProperty(
      QStringLiteral("Theme"), new px::modrim::Theme(engine.get()));
  QQmlComponent component(
      engine.get(), QUrl(QStringLiteral("qrc:/qt/qml/PxModRim/IconRail.qml")));
  if (!component.isReady()) FAIL(component.errorString().toStdString());
  auto rail = std::unique_ptr<QObject>(component.create());
  if (!rail) FAIL(component.errorString().toStdString());

  auto* toggle =
      rail->findChild<QObject*>(QStringLiteral("railCollapseButton"));
  REQUIRE(toggle != nullptr);
  CHECK_FALSE(toggle->property("visible").toBool());

  rail->setProperty("showCollapseToggle", true);
  CHECK(toggle->property("visible").toBool());
}

TEST_CASE("Alt and Escape do not steal keys while a modal is open",
          "[ui][window][m2c]") {
  Fixture fixture;
  fixture.controller->setMenuBarVisible(true);
  fixture.controller->setModalOpen(true);

  QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
  QCoreApplication::sendEvent(qApp, &escape);
  CHECK(fixture.controller->menuBarVisible());

  fixture.controller->setModalOpen(false);
  QCoreApplication::sendEvent(qApp, &escape);
  CHECK_FALSE(fixture.controller->menuBarVisible());

  QKeyEvent alt(QEvent::KeyPress, Qt::Key_Alt, Qt::AltModifier);
  QCoreApplication::sendEvent(qApp, &alt);
  CHECK(fixture.controller->menuBarVisible());
}
