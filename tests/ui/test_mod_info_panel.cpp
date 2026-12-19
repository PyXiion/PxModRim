#include <QCoreApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWidget>
#include <QWidget>
#include <memory>

#include <catch2/catch_test_macros.hpp>

#include "core/context.hpp"
#include "core/models/metadata/structures.hpp"
#include "test_support.hpp"
#include "ui/components/svg_provider.hpp"
#include "ui/panels/mod_info_panel.hpp"
#include "ui/theme/qml_theme.hpp"
#include "ui/ui_prefs.hpp"

namespace {
struct InfoFixture {
  std::unique_ptr<px::modrim::CoreContext> ctx = px::ui_test::makeCore();
  std::unique_ptr<QQmlEngine> engine{
      px::modrim::createQmlEngine(QCoreApplication::instance())};
  QWidget parent;
  px::modrim::UiPrefs prefs;
  std::unique_ptr<px::modrim::ModInfoPanel> panel;

  InfoFixture() {
    auto mod = std::make_shared<px::modrim::AboutXmlMod>();
    mod->name = QStringLiteral("Example");
    mod->providerId = QStringLiteral("local");
    mod->packageId =
        px::modrim::CaseInsensitiveStr(QStringView(u"example.mod"));
    ctx->load({{QStringLiteral("example"), mod}}, {});
    engine->rootContext()->setContextProperty(
        QStringLiteral("Theme"), new px::modrim::Theme(engine.get()));
    panel = std::make_unique<px::modrim::ModInfoPanel>(*ctx, engine.get(),
                                                       prefs, &parent);
  }
};
}  // namespace

TEST_CASE("mod info builds its QML surface once on first selection") {
  InfoFixture fixture;
  CHECK(fixture.panel->findChild<QQuickWidget*>() == nullptr);

  const auto mod = fixture.ctx->allMods().value(QStringLiteral("example"));
  REQUIRE(mod);
  fixture.panel->showMod(mod, {});

  auto* quick = fixture.panel->findChild<QQuickWidget*>();
  REQUIRE(quick != nullptr);
  auto* root = quick->rootObject();
  REQUIRE(root != nullptr);
  CHECK(fixture.panel->findChildren<QQuickWidget*>().size() == 1);
  CHECK_FALSE(root->property("info").isNull());
  CHECK_FALSE(quick->isHidden());

  fixture.panel->clear();
  CHECK(quick->isHidden());
  fixture.panel->showMod(mod, {});
  CHECK(fixture.panel->findChildren<QQuickWidget*>().size() == 1);
  CHECK(quick->rootObject() == root);
  CHECK_FALSE(quick->isHidden());
}
