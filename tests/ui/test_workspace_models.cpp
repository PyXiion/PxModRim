#include <QSignalSpy>
#include <QTemporaryDir>
#include <QVariantMap>
#include <algorithm>
#include <memory>
#include <utility>

#include <QCoro/QCoroTask>

#include <catch2/catch_test_macros.hpp>

#include "../core/organizer/test_util.hpp"
#include "core/context.hpp"
#include "core/models/metadata/structures.hpp"
#include "core/organizer/db.hpp"
#include "core/organizer/service.hpp"
#include "core/services/diagnostics_service.hpp"
#include "test_support.hpp"
#include "ui/context.hpp"
#include "ui/models/mod_list_proxy_model.hpp"
#include "ui/models/workspace_filter_model.hpp"
#include "ui/plugins/organizer/grouping_bridge.hpp"
#include "ui/plugins/organizer/plugin.hpp"
#include "ui/theme/palette.hpp"

using namespace px::modrim;
using organizer_test::expect;
using organizer_test::wait;

namespace {

std::shared_ptr<AboutXmlMod> makeMod(const QString& name, const QString& pid,
                                     const QString& author = {},
                                     const QString& provider = "local") {
  auto mod = std::make_shared<AboutXmlMod>();
  mod->name = name;
  mod->providerId = provider;
  mod->packageId = CaseInsensitiveStr(QStringView(pid));
  if (!author.isEmpty()) mod->authors.append(author);
  return mod;
}

int countOf(const WorkspaceFilterModel& model, const QString& key) {
  const int row = model.rowForFilterKey(key);
  REQUIRE(row >= 0);
  return model.data(model.index(row), WorkspaceFilterModel::kCountRole).toInt();
}

QString labelOf(const WorkspaceFilterModel& model, int row) {
  return model.data(model.index(row), WorkspaceFilterModel::kLabelRole)
      .toString();
}

QList<int> rowsOf(const ModListProxyModel& proxy) {
  QList<int> rows;
  for (int row = 0; row < proxy.rowCount(); ++row)
    rows.append(proxy.mapToSource(proxy.index(row)).row());
  return rows;
}

QString nameOf(const WorkspaceFilterModel& model, int row) {
  return model.data(model.index(row), WorkspaceFilterModel::kIconRole)
      .toString();
}

QString sectionOf(const WorkspaceFilterModel& model, int row) {
  return model.data(model.index(row), WorkspaceFilterModel::kSectionRole)
      .toString();
}

// Live organizer service over a private database, with a bridge on top.
struct GroupingFixture {
  QTemporaryDir dir;
  std::unique_ptr<CoreContext> ctx;
  std::unique_ptr<organizer::OrganizerDb> db;
  organizer::OrganizerService* service = nullptr;
  std::unique_ptr<OrganizerGroupingBridge> bridge;
  QHash<QString, ListedModPtr> mods;

  GroupingFixture() {
    REQUIRE(dir.isValid());
    ctx = px::ui_test::makeCore();
    mods.insert(
        QStringLiteral("u-core"),
        makeMod(QStringLiteral("Core"), QStringLiteral("ludeon.rimworld"),
                QStringLiteral("Ludeon"), QStringLiteral("core")));
    mods.insert(QStringLiteral("u-one"),
                makeMod(QStringLiteral("One"), QStringLiteral("a.one"),
                        QStringLiteral("Alice")));
    mods.insert(QStringLiteral("u-two"),
                makeMod(QStringLiteral("Two"), QStringLiteral("a.two"),
                        QStringLiteral("Bob")));
    mods.insert(QStringLiteral("u-three"),
                makeMod(QStringLiteral("Loose"), QStringLiteral("loose.mod"),
                        QStringLiteral("Carol")));
    ctx->load(mods, {QStringLiteral("u-one"), QStringLiteral("u-two")});
    db = std::make_unique<organizer::OrganizerDb>(
        dir.filePath(QStringLiteral("organizer.db")));
    auto plugin = std::make_unique<organizer::OrganizerService>(*ctx, *db);
    service = plugin.get();
    ctx->registerPlugin(std::move(plugin));
    wait(service->init());
    REQUIRE(service->ready());
    bridge = std::make_unique<OrganizerGroupingBridge>(*service, *ctx);
  }

  qint64 folderId(const QString& name) {
    for (const auto& folder : service->state().folders)
      if (folder.name == name) return folder.id;
    return -1;
  }

  qint64 tagId(const QString& name) {
    for (const auto& tag : service->state().tags)
      if (tag.name == name) return tag.id;
    return -1;
  }
};

}  // namespace

TEST_CASE("mod proxy searches authors case-insensitively") {
  ModListModel source;
  ModListProxyModel proxy(&source);
  QHash<QString, ListedModPtr> mods;
  mods.insert(QStringLiteral("u0"),
              makeMod(QStringLiteral("Alpha"), QStringLiteral("a.alpha"),
                      QStringLiteral("Alice Smith")));
  mods.insert(QStringLiteral("u1"),
              makeMod(QStringLiteral("Beta"), QStringLiteral("a.beta"),
                      QStringLiteral("Bob Jones")));
  auto plain = std::make_shared<ListedMod>();
  plain->name = QStringLiteral("Plain");
  mods.insert(QStringLiteral("u2"), plain);
  source.loadMods(mods, {"u0", "u1", "u2"});

  proxy.setSearchFilter("ALICE");
  CHECK(proxy.rowCount() == 1);
  CHECK(proxy.data(proxy.index(0), ModListModel::kUuidRole).toString() == "u0");
  proxy.setSearchFilter("jones");
  CHECK(proxy.proxyRowForUuid("u1") == 0);
  proxy.setSearchFilter("smith");
  CHECK(proxy.rowCount() == 1);
  // A mod without About.xml has no authors, only its name.
  proxy.setSearchFilter("plain");
  CHECK(proxy.proxyRowForUuid("u2") == 0);
  proxy.setSearchFilter("");
  CHECK(proxy.rowCount() == 3);
}

TEST_CASE("mod proxy tag lookup feeds the search filter") {
  ModListModel source;
  ModListProxyModel proxy(&source);
  QHash<QString, ListedModPtr> mods;
  mods.insert(QStringLiteral("u0"),
              makeMod(QStringLiteral("Alpha"), QStringLiteral("a.alpha")));
  mods.insert(QStringLiteral("u1"),
              makeMod(QStringLiteral("Beta"), QStringLiteral("a.beta")));
  source.loadMods(mods, {"u0", "u1"});

  QHash<QString, QStringList> tags{{"u0", {"Quality of Life", "Fixes"}},
                                   {"u1", {"Overhaul"}}};
  proxy.setTagLookup([&tags](const QString& uuid) { return tags.value(uuid); });
  proxy.setSearchFilter("FIXES");
  CHECK(proxy.rowCount() == 1);
  CHECK(proxy.data(proxy.index(0), ModListModel::kUuidRole).toString() == "u0");
  proxy.setSearchFilter("overhaul");
  CHECK(proxy.proxyRowForUuid("u1") == 0);

  // Tag edits reach the same search text through the refresh hook.
  tags["u1"] = {"Overhaul", "quality"};
  proxy.setSearchFilter("quality");
  proxy.refreshTagFilter();
  CHECK(proxy.rowCount() == 2);
  tags.clear();
  proxy.refreshTagFilter();
  CHECK(proxy.rowCount() == 0);
}

TEST_CASE("mod proxy activeOnly keeps the active rows and clamps moves") {
  ModListModel source;
  ModListProxyModel proxy(&source);
  QHash<QString, ListedModPtr> mods;
  for (int i = 0; i < 4; ++i)
    mods.insert(QStringLiteral("u%1").arg(i),
                makeMod(QStringLiteral("Mod %1").arg(i),
                        QStringLiteral("m.%1").arg(i)));
  source.loadMods(mods, {"u0", "u2"});

  QSignalSpy activeOnly(&proxy, &ModListProxyModel::activeOnlyChanged);
  REQUIRE(proxy.rowCount() == 4);
  CHECK_FALSE(proxy.activeOnly());
  CHECK_FALSE(proxy.isFiltered());

  proxy.setActiveOnly(true);
  CHECK(proxy.activeOnly());
  CHECK(proxy.rowCount() == 2);
  CHECK(proxy.activeCount() == 2);
  CHECK(activeOnly.size() == 1);
  CHECK_FALSE(proxy.isFiltered());
  CHECK(rowsOf(proxy) == QList<int>{0, 1});
  CHECK(proxy.data(proxy.index(0), ModListModel::kLoadIndexRole).toInt() == 1);
  CHECK(proxy.data(proxy.index(1), ModListModel::kLoadIndexRole).toInt() == 2);
  CHECK(proxy.proxyRowForUuid("u2") == 1);
  CHECK(proxy.proxyRowForUuid("u1") == -1);

  // Dragging inside the always-active pane reorders only active mods.
  REQUIRE(proxy.moveRow(0, 1, true));
  CHECK(proxy.proxyRowForUuid("u2") == 0);
  CHECK(proxy.proxyRowForUuid("u0") == 1);

  proxy.setActiveOnly(false);
  CHECK(proxy.rowCount() == 4);
  CHECK(rowsOf(proxy).size() == 4);
  CHECK(activeOnly.size() == 2);
  // Search still narrows an active-only list, and clearing it restores rows.
  proxy.setActiveOnly(true);
  proxy.setSearchFilter("Mod 2");
  CHECK(proxy.rowCount() == 1);
  proxy.setSearchFilter("");
  CHECK(proxy.rowCount() == 2);

  // Checking a mod adds it to the pane; unchecking removes it.
  source.setCheckable({"u1"}, true);
  CHECK(proxy.rowCount() == 3);
  CHECK(proxy.proxyRowForUuid("u1") >= 0);
  source.setCheckable({"u0"}, false);
  CHECK(proxy.rowCount() == 2);
  CHECK(proxy.proxyRowForUuid("u0") == -1);
}

TEST_CASE("organizer grouping bridge exposes live folders and membership") {
  GroupingFixture f;
  CHECK(f.bridge->ready());
  REQUIRE(f.bridge->folderRows().isEmpty());

  // A brand-new folder starts empty.
  const auto empty =
      expect(wait(f.service->createFolder(QStringLiteral("Empty"))));
  CHECK(f.bridge->folderUuids(empty.id).isEmpty());

  // Filing a mod notifies the workspace and shows up in the queries.
  QSignalSpy changed(f.bridge.get(), &WorkspaceGroupingBridge::groupingChanged);
  auto top = expect(wait(f.service->createFolder(QStringLiteral("Top"))));
  expect(wait(f.service->place({QStringLiteral("a.one")}, top.id)));
  auto sub =
      expect(wait(f.service->createFolder(QStringLiteral("Sub"), top.id)));
  expect(wait(f.service->place({QStringLiteral("a.two")}, sub.id)));
  CHECK(changed.size() > 0);

  const QVariantList rows = f.bridge->folderRows();
  REQUIRE(rows.size() == 3);
  QStringList names;
  for (const QVariant& value : rows) {
    const QVariantMap row = value.toMap();
    names.append(row.value(QStringLiteral("name")).toString());
    CHECK(row.value(QStringLiteral("expanded")).toBool());
  }
  CHECK(names == QStringList{"Empty", "Top", "Sub"});
  CHECK(rows[1].toMap().value(QStringLiteral("depth")).toInt() == 1);
  CHECK(rows[2].toMap().value(QStringLiteral("depth")).toInt() == 2);
  // Folder counts include descendants.
  CHECK(rows[1].toMap().value(QStringLiteral("count")).toInt() == 2);
  CHECK(rows[2].toMap().value(QStringLiteral("count")).toInt() == 1);

  CHECK(f.bridge->folderUuids(top.id) == QSet<QString>{"u-one", "u-two"});
  CHECK(f.bridge->folderUuids(sub.id) == QSet<QString>{"u-two"});
  CHECK(f.bridge->folderUuids(empty.id).isEmpty());
  // -1 is the unfiled root, and the unfiled query agrees with it.
  CHECK(f.bridge->folderUuids(-1) == QSet<QString>{"u-core", "u-three"});
  CHECK(f.bridge->ungroupedUuids() == f.bridge->folderUuids(-1));

  // Moving back to -1 unfiles the mods again.
  wait(f.bridge->moveToFolder({QStringLiteral("u-two")}, -1));
  CHECK(f.bridge->ungroupedUuids() ==
        QSet<QString>{"u-core", "u-three", "u-two"});
  CHECK(f.bridge->folderUuids(sub.id).isEmpty());

  // Collapse is persisted through the bridge and visible in the rows.
  wait(f.bridge->setFolderExpanded(top.id, false));
  bool topExpanded = true;
  for (const QVariant& value : f.bridge->folderRows())
    if (value.toMap().value(QStringLiteral("id")).toLongLong() == top.id)
      topExpanded = value.toMap().value(QStringLiteral("expanded")).toBool();
  CHECK_FALSE(topExpanded);
  wait(f.bridge->setFolderExpanded(top.id, true));
}

TEST_CASE("organizer grouping bridge covers tags") {
  GroupingFixture f;
  REQUIRE(f.bridge->tagRows().isEmpty());
  auto qol = expect(wait(
      f.service->createTag(QStringLiteral("QoL"), QStringLiteral("#2ecc71"))));
  auto fixes = expect(wait(f.service->createTag(QStringLiteral("Fixes"),
                                                QStringLiteral("#ed4245"))));
  expect(wait(f.service->setModTags({QStringLiteral("a.one")},
                                    {qol.id, fixes.id}, {})));
  expect(
      wait(f.service->setModTags({QStringLiteral("a.two")}, {fixes.id}, {})));

  const QVariantList rows = f.bridge->tagRows();
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].toMap().value(QStringLiteral("name")).toString() == "Fixes");
  CHECK(rows[1].toMap().value(QStringLiteral("name")).toString() == "QoL");
  CHECK(rows[0].toMap().value(QStringLiteral("color")).toString() == "#ed4245");
  CHECK(rows[0].toMap().value(QStringLiteral("count")).toInt() == 2);
  CHECK(rows[1].toMap().value(QStringLiteral("count")).toInt() == 1);

  CHECK(f.bridge->tagUuids(qol.id) == QSet<QString>{"u-one"});
  CHECK(f.bridge->tagUuids(fixes.id) == QSet<QString>{"u-one", "u-two"});
  CHECK(f.bridge->tagsForMod(QStringLiteral("u-one")) ==
        QStringList{"Fixes", "QoL"});
  CHECK(f.bridge->tagsForMod(QStringLiteral("u-three")).isEmpty());
  CHECK(f.bridge->tagsForMod(QStringLiteral("missing")).isEmpty());

  const QVariantList modTags = f.bridge->modTagRows(QStringLiteral("u-two"));
  REQUIRE(modTags.size() == 1);
  CHECK(modTags[0].toMap().value(QStringLiteral("id")).toLongLong() ==
        fixes.id);
  CHECK(modTags[0].toMap().value(QStringLiteral("color")).toString() ==
        "#ed4245");
  CHECK(f.bridge->modTagRows(QStringLiteral("u-three")).isEmpty());
}

TEST_CASE("workspace filters list counts, sources, folders and tags") {
  GroupingFixture f;
  // The invalid mod is unfiled and has no About.xml at all.
  auto broken = std::make_shared<ListedMod>();
  broken->name = QStringLiteral("Broken");
  broken->valid = false;
  broken->providerId = QStringLiteral("local");
  auto coreMod = f.mods.value(QStringLiteral("u-core"));
  coreMod->supportedVersions.insert(QStringLiteral("0.1"));
  broken->supportedVersions.insert(QStringLiteral("0.1"));
  QHash<QString, ListedModPtr> mods = f.mods;
  mods.insert(QStringLiteral("u-broken"), broken);
  f.ctx->load(mods, {QStringLiteral("u-one"), QStringLiteral("u-two")});
  f.ctx->diagnosticsService().rebuild(
      {QStringLiteral("u-one"), QStringLiteral("u-two")});

  WorkspaceFilterModel model(f.ctx->diagnosticsService(), f.bridge.get());
  model.setProviderColors({{QStringLiteral("core"), QStringLiteral("#fff")}});
  model.refresh(mods, {QStringLiteral("u-one"), QStringLiteral("u-two")});

  // Status section first, in a fixed order.
  CHECK(sectionOf(model, 0) == "Status");
  CHECK(labelOf(model, 0) == "All");
  CHECK(countOf(model, "all") == 5);
  CHECK(countOf(model, "active") == 2);
  CHECK(countOf(model, "inactive") == 3);
  // Unparseable mods count as errors even when inactive.
  CHECK(countOf(model, "errors") >= 1);
  CHECK(model.rowForFilterKey("warnings") >= 0);
  CHECK(model.filterKeyAt(0).value() == "all");

  // Sources are sorted by provider rank, not alphabetically.
  const int coreRow = model.rowForFilterKey("provider:core");
  const int localRow = model.rowForFilterKey("provider:local");
  REQUIRE(coreRow >= 0);
  REQUIRE(localRow >= 0);
  CHECK(coreRow < localRow);
  CHECK(sectionOf(model, coreRow) == "Sources");
  CHECK(labelOf(model, coreRow) == "Core");
  CHECK(nameOf(model, coreRow) == "grid");
  CHECK(countOf(model, "provider:core") == 1);
  CHECK(countOf(model, "provider:local") == 4);
  CHECK(model.data(model.index(coreRow), WorkspaceFilterModel::kIconColorRole)
            .toString() == "#fff");
  CHECK(model.rowForFilterKey("provider:none") == -1);

  // Folders: Ungrouped first, then the tree in display order.
  auto top = expect(wait(f.service->createFolder(QStringLiteral("Top"))));
  auto sub =
      expect(wait(f.service->createFolder(QStringLiteral("Sub"), top.id)));
  expect(wait(f.service->place({QStringLiteral("a.one")}, top.id)));
  expect(wait(f.service->place({QStringLiteral("a.two")}, sub.id)));
  model.refresh(mods, {QStringLiteral("u-one"), QStringLiteral("u-two")});
  const int ungrouped = model.rowForFilterKey("ungrouped");
  const int topRow =
      model.rowForFilterKey(QStringLiteral("folder:%1").arg(top.id));
  REQUIRE(ungrouped >= 0);
  REQUIRE(topRow >= 0);
  CHECK(sectionOf(model, ungrouped) == "Folders");
  CHECK(labelOf(model, ungrouped) == "Ungrouped");
  CHECK(countOf(model, "ungrouped") == 3);
  CHECK(topRow == ungrouped + 1);
  CHECK(countOf(model, QStringLiteral("folder:%1").arg(top.id)) == 2);
  CHECK(countOf(model, QStringLiteral("folder:%1").arg(sub.id)) == 1);

  // Tags come last, colored by the organizer.
  auto tag = expect(wait(
      f.service->createTag(QStringLiteral("Fix"), QStringLiteral("#123456"))));
  expect(
      wait(f.service->setModTags({QStringLiteral("a.three")}, {tag.id}, {})));
  model.refresh(mods, {QStringLiteral("u-one"), QStringLiteral("u-two")});
  const int tagRow =
      model.rowForFilterKey(QStringLiteral("tag:%1").arg(tag.id));
  REQUIRE(tagRow >= 0);
  CHECK(sectionOf(model, tagRow) == "Tags");
  CHECK(countOf(model, QStringLiteral("tag:%1").arg(tag.id)) == 0);
  CHECK(model.data(model.index(tagRow), WorkspaceFilterModel::kIconColorRole)
            .toString() == "#123456");

  // Matching UUIDs feed the proxy; All has none so the proxy stays unfiltered.
  const QSet<QString> active{QStringLiteral("u-one"), QStringLiteral("u-two")};
  CHECK_FALSE(model.matchingUuids(0, mods, active, f.ctx->diagnosticsService())
                  .has_value());
  const auto activeSet =
      model.matchingUuids(model.rowForFilterKey("active"), mods, active,
                          f.ctx->diagnosticsService());
  REQUIRE(activeSet.has_value());
  CHECK(*activeSet == active);
  const auto ungroupedSet =
      model.matchingUuids(ungrouped, mods, active, f.ctx->diagnosticsService());
  REQUIRE(ungroupedSet.has_value());
  CHECK(ungroupedSet->contains("u-broken"));
  CHECK(ungroupedSet->contains("u-three"));
}

TEST_CASE("organizer UI plugin registers and clears the workspace bridge") {
  QTemporaryDir dir;
  REQUIRE(dir.isValid());
  auto ctx = px::ui_test::makeCore();
  organizer::OrganizerDb db(dir.filePath(QStringLiteral("organizer.db")));
  auto plugin = std::make_unique<organizer::OrganizerService>(*ctx, db);
  auto* service = plugin.get();
  ctx->registerPlugin(std::move(plugin));
  wait(service->init());

  AppContext app(*ctx);
  app.registerPlugin(std::make_unique<OrganizerUiPlugin>());
  REQUIRE(app.setupAll().has_value());
  REQUIRE(app.workspaceGrouping() != nullptr);
  CHECK(app.workspaceGrouping()->ready());

  // The rail view registration is untouched until the M3b cutover.
  REQUIRE(app.railViews().size() == 1);
  CHECK(QString(app.railViews()[0].meta.viewId) == "organizer");

  REQUIRE(wait(app.shutdownAll()).has_value());
  CHECK(app.workspaceGrouping() == nullptr);
}
