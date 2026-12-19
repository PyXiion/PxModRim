#include <QCoreApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QPainter>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>

#include <QCoro/QCoroTask>

#include <catch2/catch_test_macros.hpp>

#include "../core/organizer/test_util.hpp"
#include "core/context.hpp"
#include "core/organizer/db.hpp"
#include "core/organizer/service.hpp"
#include "core/services/diagnostics_service.hpp"
#include "test_support.hpp"
#include "ui/components/svg_provider.hpp"
#include "ui/context.hpp"
#include "ui/panels/mod_info_controller.hpp"
#include "ui/plugins/organizer/grouping_bridge.hpp"
#include "ui/plugins/organizer/plugin.hpp"
#include "ui/plugins/organizer/tree_model.hpp"
#include "ui/theme/qml_theme.hpp"
#include "ui/views/workspace_controller.hpp"
#include "ui/window/app_controller.hpp"

namespace {

using namespace px::modrim;
using organizer_test::expect;
using organizer_test::wait;

template <class Predicate>
void until(Predicate predicate, int timeoutMs = 5000) {
  QElapsedTimer timer;
  timer.start();
  while (!predicate() && timer.elapsed() < timeoutMs) QTest::qWait(10);
  REQUIRE(predicate());
}

std::shared_ptr<AboutXmlMod> makeMod(const QString& name, const QString& pid,
                                     const QString& author = {},
                                     const QString& provider = "local") {
  auto mod = std::make_shared<AboutXmlMod>();
  mod->name = name;
  mod->providerId = provider;
  mod->packageId = CaseInsensitiveStr(QStringView(pid));
  if (!author.isEmpty()) mod->authors.append(author);
  mod->modVersion = QStringLiteral("1.6.0");
  mod->supportedVersions.insert(QStringLiteral("1.6"));
  mod->description =
      QStringLiteral(
          "[b]%1[/b] by %2.\n\nA paragraph of realistic description text so "
          "the "
          "card collapses and offers Show more.\n\nSecond paragraph with more "
          "detail about what the mod changes in the game and why a player "
          "might "
          "want it in their load order.")
          .arg(name, author);
  return mod;
}

bool isBindingWarning(const QString& message) {
  return message.contains(QLatin1String("ReferenceError")) ||
         message.contains(QLatin1String("TypeError")) ||
         message.contains(QLatin1String("is not defined")) ||
         message.contains(QLatin1String("Cannot read property")) ||
         message.contains(QLatin1String("non-existent property")) ||
         message.contains(QLatin1String("Unable to assign")) ||
         message.contains(QLatin1String("Cannot assign to non-existent"));
}

struct MessageLog {
  std::mutex mutex;
  QStringList messages;
  void append(const QString& message) {
    const std::scoped_lock lock(mutex);
    messages.append(message);
  }
  QStringList bindingWarnings() const {
    QStringList result;
    for (const auto& message : messages)
      if (isBindingWarning(message)) result.append(message);
    return result;
  }
};

MessageLog* gLog = nullptr;
QtMessageHandler gPrevious = nullptr;

void captureMessage(QtMsgType type, const QMessageLogContext& context,
                    const QString& message) {
  if (gLog != nullptr) gLog->append(message);
  if (gPrevious != nullptr) gPrevious(type, context, message);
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
};

// A live workspace: organizer service and bridge over a private database, an
// AppContext that publishes the bridge, and the workspace controller itself.
struct WorkspaceFixture {
  QTemporaryDir dir;
  QTemporaryDir modsDir;
  ConfigService config{dir.path()};
  QString coreUuid;
  QString alphaUuid;
  QString betaUuid;
  QString gammaUuid;
  std::unique_ptr<CoreContext> core;
  std::unique_ptr<organizer::OrganizerDb> db;
  organizer::OrganizerService* organizer = nullptr;
  std::unique_ptr<OrganizerGroupingBridge> bridge;
  std::unique_ptr<AppContext> app;
  std::unique_ptr<QQmlEngine> engine;
  std::unique_ptr<WorkspaceController> controller;
  qint64 organizedFolder = -1;
  qint64 fixTag = -1;

  WorkspaceFixture() {
    REQUIRE(dir.isValid());
    AppConfig cfg;
    cfg.paths.game = "/tmp/rimworld";
    core = CoreContext::create(cfg, config);
    REQUIRE(modsDir.isValid());
    // A mod's uuid is its folder, so each one gets its own directory.
    const auto addMod = [this](QHash<QString, ListedModPtr>& mods,
                               const QString& folder, ListedModPtr mod) {
      const QDir root(modsDir.path());
      root.mkpath(folder);
      const QString path = root.filePath(folder);
      REQUIRE(mod->setModPath(path).has_value());
      mods.insert(path, std::move(mod));
      return path;
    };
    QHash<QString, ListedModPtr> mods;
    coreUuid = addMod(
        mods, QStringLiteral("Core"),
        makeMod(QStringLiteral("Core"), QStringLiteral("ludeon.rimworld"),
                QStringLiteral("Ludeon"), "core"));
    // Alpha needs Gamma, so Gamma is a missing dependency while inactive.
    auto alpha = makeMod(QStringLiteral("Alpha"), QStringLiteral("a.alpha"),
                         QStringLiteral("Alice"));
    alpha->aboutRules.setDependency(
        DependencyMod{QStringLiteral("Gamma"),
                      CaseInsensitiveStr(QStringView(u"a.gamma")),
                      QString(),
                      {}});
    alphaUuid = addMod(mods, QStringLiteral("Alpha"), alpha);
    {
      // A real preview so the details pane's scrollable banner is exercised.
      const QDir about(QDir(alphaUuid).filePath(QStringLiteral("About")));
      QDir().mkpath(about.path());
      QImage preview(320, 180, QImage::Format_RGB32);
      preview.fill(QColor(QStringLiteral("#2d3a4a")));
      QPainter painter(&preview);
      painter.setPen(Qt::white);
      painter.setFont(QFont(QStringLiteral("sans"), 22, QFont::Bold));
      painter.drawText(preview.rect(), Qt::AlignCenter,
                       QStringLiteral("Alpha"));
      painter.end();
      preview.save(about.filePath(QStringLiteral("Preview.png")));
    }
    betaUuid = addMod(mods, QStringLiteral("Beta"),
                      makeMod(QStringLiteral("Beta"), QStringLiteral("a.beta"),
                              QStringLiteral("Bob")));
    gammaUuid =
        addMod(mods, QStringLiteral("Gamma"),
               makeMod(QStringLiteral("Gamma"), QStringLiteral("a.gamma"),
                       QStringLiteral("Carol")));
    core->load(mods, {coreUuid, alphaUuid});
    core->diagnosticsService().rebuild(core->activeUuids());
    db = std::make_unique<organizer::OrganizerDb>(
        dir.filePath(QStringLiteral("organizer.db")));
    auto plugin = std::make_unique<organizer::OrganizerService>(*core, *db);
    organizer = plugin.get();
    core->registerPlugin(std::move(plugin));
    wait(organizer->init());
    REQUIRE(organizer->ready());

    auto folder = expect(
        wait(organizer->createFolder(QStringLiteral("Quality of Life"))));
    organizedFolder = folder.id;
    expect(wait(organizer->place({QStringLiteral("a.alpha")}, folder.id)));
    auto tag = expect(wait(organizer->createTag(QStringLiteral("Fix"),
                                                QStringLiteral("#3399aa"))));
    fixTag = tag.id;
    expect(
        wait(organizer->setModTags({QStringLiteral("a.beta")}, {tag.id}, {})));

    bridge = std::make_unique<OrganizerGroupingBridge>(*organizer, *core);
    app = std::make_unique<AppContext>(*core);
    app->setWorkspaceGrouping(bridge.get());
    engine.reset(createQmlEngine(QCoreApplication::instance()));
    engine->rootContext()->setContextProperty(QStringLiteral("Theme"),
                                              new Theme(engine.get()));
    controller = std::make_unique<WorkspaceController>(*core, *app);
  }

  ~WorkspaceFixture() {
    controller.reset();
    app.reset();
    bridge.reset();
    wait(organizer->shutdown());
  }
};

}  // namespace

TEST_CASE("workspace controller exposes the unified view", "[ui][workspace]") {
  WorkspaceFixture f;
  CHECK(f.controller->viewMode() == QStringLiteral("tree"));
  CHECK(f.controller->organizerAvailable());
  CHECK(f.controller->organizerReady());
  CHECK(f.controller->treeModel() != nullptr);
  CHECK(f.controller->orderModel() != nullptr);
  CHECK(f.controller->splitModel() != nullptr);
  CHECK(f.controller->filterModel() != nullptr);
  CHECK(f.controller->modInfo() != nullptr);
  CHECK(f.controller->selectedCount() == 0);
  CHECK(f.controller->qmlSource().toString() ==
        QStringLiteral("qrc:/qt/qml/PxModRim/WorkspaceView.qml"));
}

TEST_CASE("workspace mode switches persist to UiPrefs", "[ui][workspace]") {
  WorkspaceFixture f;
  f.controller->setViewMode(QStringLiteral("order"));
  CHECK(f.controller->viewMode() == QStringLiteral("order"));
  f.controller->setViewMode(QStringLiteral("split"));
  CHECK(f.controller->viewMode() == QStringLiteral("split"));
  f.controller->setViewMode(QStringLiteral("tree"));
  CHECK(f.controller->viewMode() == QStringLiteral("tree"));
  CHECK(f.app->uiPrefs().mods_view_mode == "tree");

  f.controller->setSidebarWidth(10);
  CHECK(f.controller->sidebarWidth() == 140);
  f.controller->setSidebarWidth(900);
  CHECK(f.controller->sidebarWidth() == 420);
  CHECK(f.app->uiPrefs().sidebar_width == 420);

  f.controller->setInfoWidth(10);
  CHECK(f.controller->infoWidth() == 240);
  f.controller->setInfoWidth(900);
  CHECK(f.controller->infoWidth() == 620);
  CHECK(f.app->uiPrefs().info_width == 620);

  CHECK_FALSE(f.controller->infoCollapsed());
  f.controller->setInfoCollapsed(true);
  CHECK(f.controller->infoCollapsed());
  CHECK(f.app->uiPrefs().info_collapsed);

  // A stale mode value falls back instead of breaking the view.
  f.controller->setViewMode(QStringLiteral("bogus"));
  CHECK(f.controller->viewMode() == QStringLiteral("tree"));
}

TEST_CASE("workspace filters apply to both panes", "[ui][workspace]") {
  WorkspaceFixture f;
  CHECK(f.controller->filterKey() == QStringLiteral("all"));

  f.controller->filterByKey(QStringLiteral("active"));
  CHECK(f.controller->filterKey() == QStringLiteral("active"));
  CHECK(f.controller->orderModel()->property("isFiltered").toBool());
  CHECK(f.controller->orderModel()->property("activeCount").toInt() >= 0);

  f.controller->filterByKey(QStringLiteral("all"));
  CHECK_FALSE(f.controller->orderModel()->property("isFiltered").toBool());

  f.controller->setSearchFilter(QStringLiteral("alice"));
  CHECK(f.controller->searchQuery() == QStringLiteral("alice"));
  CHECK(f.controller->orderModel()->property("isFiltered").toBool());
  f.controller->setSearchFilter(QString());
  CHECK_FALSE(f.controller->orderModel()->property("isFiltered").toBool());

  // Sidebar keys: folder and tag rows exist and select their members.
  f.controller->filterByKey(QStringLiteral("folder:%1").arg(f.organizedFolder));
  CHECK(f.controller->filterKey() ==
        QStringLiteral("folder:%1").arg(f.organizedFolder));
  f.controller->filterByKey(QStringLiteral("tag:%1").arg(f.fixTag));
  CHECK(f.controller->filterKey() == QStringLiteral("tag:%1").arg(f.fixTag));
  f.controller->filterErrors();
  CHECK(f.controller->filterKey() == QStringLiteral("errors"));
  f.controller->filterWarnings();
  CHECK(f.controller->filterKey() == QStringLiteral("warnings"));
  f.controller->filterByKey(QStringLiteral("all"));

  // Search matches author and tag names.
  f.controller->setSearchFilter(QStringLiteral("carol"));
  CHECK(f.controller->searchQuery() == QStringLiteral("carol"));
  f.controller->setSearchFilter(QString());

  // A deleted filter key falls back to "all" and clears the proxy filter.
  f.controller->filterByKey(QStringLiteral("tag:%1").arg(f.fixTag));
  REQUIRE(f.controller->filterKey() == QStringLiteral("tag:%1").arg(f.fixTag));
  QSignalSpy filterChanged(f.controller.get(),
                           &WorkspaceController::filterChanged);
  f.controller->deleteTag(f.fixTag);
  until([&] { return f.controller->filterKey() == QStringLiteral("all"); });
  CHECK(filterChanged.size() >= 1);
  CHECK(f.controller->sidebarIndex() == 0);
  CHECK_FALSE(f.controller->orderModel()->property("isFiltered").toBool());
}

TEST_CASE("workspace selection drives ModInfo and load order",
          "[ui][workspace]") {
  WorkspaceFixture f;
  f.controller->selectMod(f.alphaUuid);
  CHECK(f.controller->selectedUuid() == f.alphaUuid);
  CHECK(f.controller->selectedCount() == 1);

  auto* modInfo = f.controller->modInfo();
  REQUIRE(modInfo != nullptr);
  CHECK(modInfo->property("info").isValid());
  CHECK(modInfo->property("previewUrl")
            .toString()
            .startsWith(QStringLiteral("image://modpreviews/")));
  CHECK(modInfo->metaObject()->indexOfProperty("loadOrderInfo") >= 0);
  const QVariantMap loadOrder = modInfo->property("loadOrderInfo").toMap();
  CHECK_FALSE(loadOrder.isEmpty());
  CHECK(loadOrder.value(QStringLiteral("active")).toBool());
  CHECK(loadOrder.value(QStringLiteral("position")).toInt() == 2);
  CHECK(loadOrder.value(QStringLiteral("total")).toInt() == 2);
  CHECK(loadOrder.value(QStringLiteral("tier"))
            .toString()
            .startsWith(QStringLiteral("Tier")));
  CHECK_FALSE(loadOrder.value(QStringLiteral("reason")).toString().isEmpty());
  CHECK(loadOrder.contains(QStringLiteral("candidates")));

  QVariantMap explanation;
  const bool invoked = QMetaObject::invokeMethod(
      modInfo, "explainOrderWith", Q_RETURN_ARG(QVariantMap, explanation),
      Q_ARG(QString, f.coreUuid));
  CHECK(invoked);
  CHECK_FALSE(
      explanation.value(QStringLiteral("summary")).toString().isEmpty());

  f.controller->clearSelection();
  CHECK(f.controller->selectedCount() == 0);
  const QVariantMap health = modInfo->property("modpackHealth").toMap();
  CHECK(health.value(QStringLiteral("hasGamePath")).toBool());
  CHECK(health.value(QStringLiteral("totalCount")).toInt() == 4);
  CHECK(health.value(QStringLiteral("activeCount")).toInt() == 2);
  CHECK(health.value(QStringLiteral("inactiveCount")).toInt() == 2);
  CHECK(health.contains(QStringLiteral("topIssues")));

  // Missing dependencies surface and can be enabled in one call.
  CHECK(health.value(QStringLiteral("missingDepCount")).toInt() >= 1);
  QMetaObject::invokeMethod(modInfo, "enableMissingDeps");
  until([&] { return f.core->activeUuids().size() >= 3; });
}

TEST_CASE("workspace order reordering and split drop", "[ui][workspace]") {
  WorkspaceFixture f;
  f.controller->setViewMode(QStringLiteral("order"));
  REQUIRE(f.core->activeUuids().size() == 2);
  f.controller->moveOrderRow(1, 0);
  CHECK(f.core->activeUuids().first() == f.alphaUuid);

  // Order/Split checkbox rows toggle through the proxy row the delegate passes.
  int alphaRow = f.controller->rowForUuid(f.alphaUuid);
  REQUIRE(alphaRow >= 0);
  f.controller->toggleRow(alphaRow);
  until([&] { return !f.core->activeUuids().contains(f.alphaUuid); });
  // The row moves into the Inactive section, so look it up again.
  alphaRow = f.controller->rowForUuid(f.alphaUuid);
  REQUIRE(alphaRow >= 0);
  f.controller->toggleChecked(QVariantList{alphaRow});
  until([&] { return f.core->activeUuids().contains(f.alphaUuid); });

  f.controller->setViewMode(QStringLiteral("split"));
  f.controller->activateModAt(f.betaUuid, 0);
  CHECK(f.core->activeUuids().contains(f.betaUuid));
  CHECK(f.core->activeUuids().first() == f.betaUuid);
  CHECK((f.controller->selectedUuid().isEmpty() ||
         f.core->allMods().contains(f.controller->selectedUuid())));
}

TEST_CASE("workspace tree commands go through the grouping bridge",
          "[ui][workspace]") {
  WorkspaceFixture f;
  auto* model = f.controller->treeModel();
  REQUIRE(model != nullptr);

  QModelIndex alpha;
  const auto visit = [&](auto&& self, const QModelIndex& parent) -> void {
    const int count = model->rowCount(parent);
    for (int row = 0; row < count && !alpha.isValid(); ++row) {
      const auto index = model->index(row, 0, parent);
      if (model->data(index, ModTreeModel::kUuidRole).toString() == f.alphaUuid)
        alpha = index;
      else
        self(self, index);
    }
  };
  visit(visit, QModelIndex());
  REQUIRE(alpha.isValid());
  CHECK(model->data(alpha, ModTreeModel::kLoadIndexRole).toInt() == 2);

  INFO(f.core->activeUuids().join(',').toStdString());
  f.controller->toggleCheck(alpha);
  QTest::qWait(200);
  INFO(f.core->activeUuids().join(',').toStdString());
  INFO(f.controller->editorError().toStdString());
  INFO(f.controller->uuidAt(0).toStdString());
  CHECK_FALSE(f.core->activeUuids().contains(f.alphaUuid));

  const QVariantList folders = f.controller->folderRows();
  REQUIRE(folders.size() == 1);
  CHECK(folders[0].toMap().value(QStringLiteral("name")).toString() ==
        QStringLiteral("Quality of Life"));
  CHECK_FALSE(f.controller->folderPickerRows().isEmpty());
  CHECK(f.controller->tagRows().size() == 1);
  CHECK(f.controller->ruleFolders().size() == 1);

  // Selection flows from the tree into the shared state.
  f.controller->selectRow(alpha, Qt::NoModifier, {});
  CHECK(f.controller->selectedUuids().contains(f.alphaUuid));

  // Ctrl-click adds to the set instead of replacing it.
  QModelIndex beta;
  const auto visitAll = [&](auto&& self, const QModelIndex& parent) -> void {
    const int count = model->rowCount(parent);
    for (int row = 0; row < count; ++row) {
      const auto index = model->index(row, 0, parent);
      if (model->data(index, ModTreeModel::kUuidRole).toString() == f.betaUuid)
        beta = index;
      self(self, index);
    }
  };
  visitAll(visitAll, QModelIndex());
  REQUIRE(beta.isValid());
  f.controller->selectRow(beta, Qt::ControlModifier, {});
  CHECK(f.controller->selectedCount() == 2);
  CHECK(f.controller->selectionLabel() == QStringLiteral("2 selected"));
}

TEST_CASE("workspace rule editor saves through the bridge", "[ui][workspace]") {
  WorkspaceFixture f;
  QSignalSpy ready(f.controller.get(), &WorkspaceController::rulePreviewReady);
  QVariantMap row;
  row.insert(QStringLiteral("field"), QStringLiteral("package_id"));
  row.insert(QStringLiteral("op"), QStringLiteral("prefix"));
  row.insert(QStringLiteral("pattern"), QStringLiteral("a."));
  row.insert(QStringLiteral("folder_id"), f.organizedFolder);

  f.controller->requestRulePreview(QVariantList{row}, 7);
  REQUIRE(ready.size() == 1);
  CHECK(ready.at(0).at(0).toInt() == 7);
  const QVariantMap preview = ready.at(0).at(1).toMap();
  CHECK(preview.value(QStringLiteral("counts")).toList().size() == 1);

  QSignalSpy saved(f.controller.get(), &WorkspaceController::rulesSaved);
  f.controller->saveRules(QVariantList{row});
  until([&] { return saved.size() == 1; });
  CHECK(f.organizer->state().rules.size() == 1);
  CHECK(f.controller->ruleRows().size() == 1);
  CHECK(f.controller->editorError().isEmpty());
}

TEST_CASE("workspace renders inside AppWindow without binding warnings",
          "[ui][workspace]") {
  WorkspaceFixture f;
  MessageCapture capture;

  // The shell renders only the registered whole-window views; register the
  // workspace the way main.cpp will in M3c.
  f.app->addQmlView<WorkspaceController>();
  std::unique_ptr<AppController> shell = std::make_unique<AppController>(
      *f.core, *f.app, *f.engine, f.app->qmlViews());
  CHECK(f.app->qmlViews().size() == 1);
  CHECK(QString(f.app->qmlViews()[0].meta.viewId) ==
        QStringLiteral("workspace"));

  QQmlComponent component(
      f.engine.get(),
      QUrl(QStringLiteral("qrc:/qt/qml/PxModRim/AppWindow.qml")));
  if (!component.isReady()) INFO(component.errorString().toStdString());
  REQUIRE(component.isReady());
  std::unique_ptr<QObject> window(component.create());
  REQUIRE(window != nullptr);

  auto* repeater = window->findChild<QObject*>(QStringLiteral("viewRepeater"));
  REQUIRE(repeater != nullptr);
  REQUIRE(repeater->property("count").toInt() == 1);
  QQuickItem* loader = nullptr;
  REQUIRE(QMetaObject::invokeMethod(
      repeater, "itemAt", Q_RETURN_ARG(QQuickItem*, loader), Q_ARG(int, 0)));
  REQUIRE(loader != nullptr);
  const bool loaded = QTest::qWaitFor(
      [loader] {
        return loader->property("status").toInt() ==
               static_cast<int>(QQmlComponent::Ready);
      },
      5000);
  QStringList all;
  for (const auto& message : capture.log.messages) all.append(message);
  INFO(all.join('\n').toStdString());
  REQUIRE(loaded);
  CHECK(loader->property("visible").toBool());
  auto* view = loader->property("item").value<QObject*>();
  REQUIRE(view != nullptr);
  REQUIRE(view->objectName() == QString());

  // The workspace QML built its parts.
  CHECK(view->findChild<QObject*>(QStringLiteral("workspaceSidebar")) !=
        nullptr);
  CHECK(view->findChild<QObject*>(QStringLiteral("searchField")) != nullptr);
  CHECK(view->findChild<QObject*>(QStringLiteral("modeSwitcher")) != nullptr);
  CHECK(view->findChild<QObject*>(QStringLiteral("workspaceModInfo")) !=
        nullptr);
  CHECK(view->findChild<QObject*>(QStringLiteral("ruleEditorDialog")) !=
        nullptr);

  // Selecting a mod fills the details pane and its load-order card.
  auto* controllerObject = shell->viewController(0);
  REQUIRE(controllerObject != nullptr);
  QMetaObject::invokeMethod(controllerObject, "selectMod",
                            Q_ARG(QString, f.alphaUuid));
  QTest::qWait(50);
  auto* modInfo = view->findChild<QObject*>(QStringLiteral("workspaceModInfo"));
  REQUIRE(modInfo != nullptr);
  auto* title = modInfo->findChild<QObject*>(QStringLiteral("modTitle"));
  REQUIRE(title != nullptr);
  CHECK(title->property("text").toString() == QStringLiteral("Alpha"));
  auto* modInfoController =
      controllerObject->property("modInfo").value<QObject*>();
  REQUIRE(modInfoController != nullptr);
  const QVariantMap orderInfo =
      modInfoController->property("loadOrderInfo").toMap();
  INFO(orderInfo.value(QStringLiteral("reason")).toString().toStdString());
  INFO(modInfoController->property("info")
           .toMap()
           .value(QStringLiteral("name"))
           .toString()
           .toStdString());
  CHECK(modInfo->property("infoController").value<QObject*>() ==
        controllerObject->property("modInfo").value<QObject*>());
  CHECK(modInfo->property("hasInfo").toBool());
  CAPTURE(orderInfo.value(QStringLiteral("tier")).toString().toStdString());
  CAPTURE(orderInfo.value(QStringLiteral("reason")).toString().toStdString());
  auto* tier = modInfo->findChild<QObject*>(QStringLiteral("tierBadge"));
  REQUIRE(tier != nullptr);
  CHECK(tier->property("text").toString().startsWith(QStringLiteral("Tier")));

  // Tree/Order/Split switching rebuilds the visible pane.
  QMetaObject::invokeMethod(controllerObject, "setViewMode",
                            Q_ARG(QString, QStringLiteral("order")));
  QTest::qWait(50);
  CHECK(controllerObject->property("viewMode").toString() ==
        QStringLiteral("order"));
  QMetaObject::invokeMethod(controllerObject, "setViewMode",
                            Q_ARG(QString, QStringLiteral("split")));
  QTest::qWait(50);
  CHECK(controllerObject->property("viewMode").toString() ==
        QStringLiteral("split"));

  const QStringList warnings = capture.log.bindingWarnings();
  INFO(warnings.join('\n').toStdString());
  CHECK(warnings.isEmpty());
}
