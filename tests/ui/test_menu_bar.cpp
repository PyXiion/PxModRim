#include <QAction>
#include <QCoreApplication>
#include <QKeySequence>
#include <QMainWindow>
#include <QMenu>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWidget>
#include <QTest>
#include <memory>
#include <set>

#include <catch2/catch_test_macros.hpp>

#include "ui/components/header_controller.hpp"
#include "ui/components/header_panel.hpp"
#include "ui/components/svg_provider.hpp"
#include "ui/theme/qml_theme.hpp"
#include "ui/window/actions.hpp"
#include "ui/window/menu_bar.hpp"

TEST_CASE("Every window action belongs to exactly one menu", "[ui][window]") {
  std::multiset<px::modrim::ActionId> placed;
  for (const auto& menu : px::modrim::menuLayout())
    for (const auto id : menu.actions)
      if (id) placed.insert(*id);
  REQUIRE(placed.size() == px::modrim::actionSpecs().size());
  for (const auto& spec : px::modrim::actionSpecs())
    CHECK(placed.count(spec.id) == 1);
}

TEST_CASE("Window shortcuts are unique and view switching is collapsed",
          "[ui][window]") {
  std::set<QString> shortcuts;
  for (const auto& spec : px::modrim::actionSpecs())
    if (!spec.shortcut.isEmpty()) CHECK(shortcuts.insert(spec.shortcut).second);
  std::set<std::pair<QString, QString>> unique;
  int viewRows = 0;
  bool save = false, refresh = false;
  for (const auto& row : px::modrim::shortcutRows()) {
    CHECK(unique.emplace(row.first, row.second).second);
    if (row.second == QStringLiteral("Switch to view")) ++viewRows;
    save |= row.second == QStringLiteral("Save mod list");
    refresh |= row.second == QStringLiteral("Refresh mods");
  }
  CHECK(viewRows == 1);
  CHECK(save);
  CHECK(refresh);
}

TEST_CASE("Hidden menu actions retain their window shortcuts", "[ui][window]") {
  QMainWindow window;
  const auto actions = px::modrim::createActions(window);
  px::modrim::MenuBar menu(actions, &window);
  menu.hide();
  bool triggered = false;
  QObject::connect(actions.at(px::modrim::ActionId::kSave), &QAction::triggered,
                   &window, [&] { triggered = true; });
  QMenu* file = nullptr;
  for (auto* item : menu.findChildren<QMenu*>())
    if (item->title() == QStringLiteral("&File")) file = item;
  REQUIRE(file != nullptr);
  auto* save = actions.at(px::modrim::ActionId::kSave);
  CHECK(file->actions().contains(save));
  CHECK(save->shortcut() == QKeySequence(QStringLiteral("Ctrl+S")));
  CHECK(window.actions().contains(save));
  save->trigger();
  CHECK(triggered);
}

TEST_CASE("Header creates the launch strategy menu on first open",
          "[ui][window]") {
  std::unique_ptr<QQmlEngine> engine{
      px::modrim::createQmlEngine(QCoreApplication::instance())};
  engine->rootContext()->setContextProperty(
      QStringLiteral("Theme"), new px::modrim::Theme(engine.get()));
  px::modrim::HeaderController controller(true, 0, QStringLiteral("test"),
                                          QVariantMap{}, false);
  px::modrim::HeaderPanel panel(controller, engine.get());
  panel.resize(900, 80);
  panel.show();
  REQUIRE(panel.status() == QQuickWidget::Ready);
  auto* root = panel.rootObject();
  REQUIRE(root != nullptr);
  auto* logo = root->findChild<QQuickItem*>(QStringLiteral("logoImage"));
  REQUIRE(logo != nullptr);
  QTRY_VERIFY(logo->property("status").toInt() == 1);

  const auto menu = [root] {
    return root->findChild<QObject*>(QStringLiteral("launchStrategyMenu"));
  };
  const auto strategy = [](QObject* popup, const QString& text) -> QQuickItem* {
    if (!popup) return nullptr;
    for (auto* item : popup->findChildren<QQuickItem*>())
      if (item->property("text").toString() == text) return item;
    return nullptr;
  };

  REQUIRE(QMetaObject::invokeMethod(root, "openStrategyMenu",
                                    Qt::DirectConnection));
  auto* popup = menu();
  REQUIRE(popup != nullptr);
  QTRY_VERIFY(popup->property("visible").toBool());
  const auto checked = [&](const QString& text) {
    auto* item = strategy(popup, text);
    return item && item->property("checked").toBool();
  };
  QTRY_VERIFY(checked(QStringLiteral("Direct executable")));

  popup->setProperty("visible", false);
  REQUIRE(QMetaObject::invokeMethod(root, "openStrategyMenu",
                                    Qt::DirectConnection));
  CHECK(menu() == popup);
  QTRY_VERIFY(popup->property("visible").toBool());

  QTRY_VERIFY(strategy(popup, QStringLiteral("Steam")) != nullptr);
  auto* steam = strategy(popup, QStringLiteral("Steam"));
  REQUIRE(steam != nullptr);
  REQUIRE(QMetaObject::invokeMethod(steam, "triggered", Qt::DirectConnection));
  CHECK(controller.strategyIndex() == 1);
  QTRY_VERIFY(checked(QStringLiteral("Steam")));
}
