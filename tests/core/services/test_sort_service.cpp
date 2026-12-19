#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <memory>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/config.hpp"
#include "core/context.hpp"
#include "core/services/diagnostics_service.hpp"
#include "core/services/sort_service.hpp"
#include "services_support.hpp"

using px::modrim::AboutXmlMod;
using px::modrim::AppConfig;
using px::modrim::CaseInsensitiveStr;
using px::modrim::ConfigService;
using px::modrim::CoreContext;
using px::modrim::DependencyMod;
using px::modrim::ListedMod;
using px::modrim::ListedModPtr;
using px::modrim::SortService;
using px::modrim::sort::PackageId;

namespace {

std::shared_ptr<AboutXmlMod> about(const QString& name,
                                   const QString& packageId) {
  auto mod = std::make_shared<AboutXmlMod>();
  mod->name = name;
  mod->packageId = CaseInsensitiveStr(packageId);
  mod->providerId = QStringLiteral("stub");
  mod->valid = true;
  return mod;
}

// `deps` maps a dependency package id to its alternative package ids.
std::shared_ptr<AboutXmlMod> aboutWithDeps(
    const QString& name, const QString& packageId,
    const QHash<QString, QStringList>& deps) {
  auto mod = about(name, packageId);
  for (auto it = deps.cbegin(); it != deps.cend(); ++it) {
    DependencyMod dep;
    dep.name = QStringLiteral("Dep of %1").arg(name);
    dep.packageId = CaseInsensitiveStr(it.key());
    for (const auto& alt : it.value()) {
      dep.alternativePackageIds.add(alt);
    }
    mod->aboutRules.dependencies.append(std::move(dep));
  }
  return mod;
}

std::unique_ptr<CoreContext> makeContext(ConfigService& configService) {
  AppConfig cfg;
  return CoreContext::create(cfg, configService);
}

ListedModPtr listed(const QString& name) {
  auto mod = std::make_shared<ListedMod>();
  mod->name = name;
  mod->providerId = QStringLiteral("stub");
  return mod;
}

QHash<QString, ListedModPtr> mods(
    std::initializer_list<std::pair<QString, ListedModPtr>> entries) {
  QHash<QString, ListedModPtr> result;
  for (const auto& [uuid, mod] : entries) {
    result.insert(uuid, mod);
  }
  return result;
}

}  // namespace

TEST_CASE("duplicate inactive copy does not replace the active uuid") {
  const auto all = mods({
      {QStringLiteral("uuid-active"), about("Active Copy", "shared.package")},
      {QStringLiteral("uuid-inactive"),
       about("Inactive Copy", "shared.package")},
  });

  const auto ordered =
      SortService::orderUuids({PackageId(QStringLiteral("shared.package"))},
                              all, {QStringLiteral("uuid-active")});

  CHECK(ordered == QStringList{QStringLiteral("uuid-active")});
}

TEST_CASE("order_uuids follows the sorted package ids and drops unknown ones") {
  const auto all = mods({
      {QStringLiteral("uuid-a"), about("Mod A", "mod.a")},
      {QStringLiteral("uuid-b"), about("Mod B", "mod.b")},
  });

  const auto ordered = SortService::orderUuids(
      {PackageId(QStringLiteral("mod.b")), PackageId(QStringLiteral("ghost")),
       PackageId(QStringLiteral("mod.a"))},
      all, {QStringLiteral("uuid-a"), QStringLiteral("uuid-b")});

  CHECK(ordered ==
        QStringList{QStringLiteral("uuid-b"), QStringLiteral("uuid-a")});
}

TEST_CASE("order_uuids skips active mods that are not about.xml mods") {
  const auto all = mods({
      {QStringLiteral("uuid-folder"), listed("Folder Mod")},
      {QStringLiteral("uuid-a"), about("Mod A", "mod.a")},
  });

  const auto ordered = SortService::orderUuids(
      {PackageId(QStringLiteral("mod.a"))}, all,
      {QStringLiteral("uuid-folder"), QStringLiteral("uuid-a")});

  CHECK(ordered == QStringList{QStringLiteral("uuid-a")});
}

TEST_CASE("missing dependencies: no dependencies yields nothing") {
  const auto all = mods({
      {QStringLiteral("uuid-a"), about("Mod A", "mod.a")},
      {QStringLiteral("uuid-b"), about("Mod B", "mod.b")},
  });

  CHECK(SortService::missingDependencyUuids(
            all, {QStringLiteral("uuid-a"), QStringLiteral("uuid-b")})
            .isEmpty());
}

TEST_CASE("missing dependency that exists as an inactive mod is enabled") {
  const auto all = mods({
      {QStringLiteral("uuid-a"),
       aboutWithDeps("Mod A", "mod.a", {{"mod.b", {}}})},
      {QStringLiteral("uuid-b"), about("Mod B", "mod.b")},
  });

  CHECK(SortService::missingDependencyUuids(all, {QStringLiteral("uuid-a")}) ==
        QStringList{QStringLiteral("uuid-b")});
}

TEST_CASE("missing dependency that is not among the known mods is ignored") {
  const auto all = mods({
      {QStringLiteral("uuid-a"),
       aboutWithDeps("Mod A", "mod.a", {{"mod.b", {}}})},
  });

  CHECK(SortService::missingDependencyUuids(all, {QStringLiteral("uuid-a")})
            .isEmpty());
}

TEST_CASE("missing dependency that is already active is not enabled again") {
  const auto all = mods({
      {QStringLiteral("uuid-a"),
       aboutWithDeps("Mod A", "mod.a", {{"mod.b", {}}})},
      {QStringLiteral("uuid-b"), about("Mod B", "mod.b")},
  });

  CHECK(SortService::missingDependencyUuids(
            all, {QStringLiteral("uuid-a"), QStringLiteral("uuid-b")})
            .isEmpty());
}

TEST_CASE(
    "dependency satisfied by an active alternative package id is not missing") {
  const auto all = mods({
      {QStringLiteral("uuid-a"),
       aboutWithDeps("Mod A", "mod.a", {{"mod.b", {QStringLiteral("mod.c")}}})},
      {QStringLiteral("uuid-c"), about("Mod C", "mod.c")},
  });

  CHECK(SortService::missingDependencyUuids(
            all, {QStringLiteral("uuid-a"), QStringLiteral("uuid-c")})
            .isEmpty());
}

TEST_CASE("non about.xml mods in the active set contribute no dependencies") {
  const auto all = mods({
      {QStringLiteral("uuid-folder"), listed("Folder Mod")},
      {QStringLiteral("uuid-a"), about("Mod A", "mod.a")},
  });

  CHECK(SortService::missingDependencyUuids(
            all, {QStringLiteral("uuid-folder"), QStringLiteral("uuid-a")})
            .isEmpty());
}

TEST_CASE("a dependency shared by two active mods is listed once") {
  const auto all = mods({
      {QStringLiteral("uuid-a"),
       aboutWithDeps("Mod A", "mod.a", {{"mod.c", {}}})},
      {QStringLiteral("uuid-b"),
       aboutWithDeps("Mod B", "mod.b", {{"mod.c", {}}})},
      {QStringLiteral("uuid-c"), about("Mod C", "mod.c")},
  });

  CHECK(SortService::missingDependencyUuids(
            all, {QStringLiteral("uuid-a"), QStringLiteral("uuid-b")}) ==
        QStringList{QStringLiteral("uuid-c")});
}

TEST_CASE("an empty active set needs nothing") {
  const auto all = mods({
      {QStringLiteral("uuid-a"),
       aboutWithDeps("Mod A", "mod.a", {{"mod.b", {}}})},
      {QStringLiteral("uuid-b"), about("Mod B", "mod.b")},
  });

  CHECK(SortService::missingDependencyUuids(all, {}).isEmpty());
}

TEST_CASE("a mod without dependencies adds nothing to the result") {
  const auto all = mods({
      {QStringLiteral("uuid-a"), about("Mod A", "mod.a")},
      {QStringLiteral("uuid-b"),
       aboutWithDeps("Mod B", "mod.b", {{"mod.a", {}}})},
  });

  CHECK(SortService::missingDependencyUuids(
            all, {QStringLiteral("uuid-a"), QStringLiteral("uuid-b")})
            .isEmpty());
}

TEST_CASE("preview_auto_sort leaves the context and diagnostics untouched") {
  services_test::EventLoop loop;
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  ConfigService configService(directory.path());
  auto ctx = makeContext(configService);
  ctx->load({{QStringLiteral("uuid-a"),
              aboutWithDeps("Mod A", "mod.a", {{"mod.b", {}}})},
             {QStringLiteral("uuid-b"), about("Mod B", "mod.b")}},
            {QStringLiteral("uuid-a")});
  ctx->diagnosticsService().rebuild();
  REQUIRE(ctx->diagnosticsService().activeModsByPid().size() == 1);

  const quint64 revision = ctx->sortInputsRevision();
  const QStringList before = ctx->activeUuids();

  const auto preview = ctx->sortService().previewAutoSort();
  REQUIRE(preview.has_value());
  CHECK(preview->baseRevision == revision);
  CHECK(preview->beforeUuids == before);
  CHECK(preview->addedDependencyUuids == QStringList{QStringLiteral("uuid-b")});
  CHECK(preview->afterUuids ==
        QStringList{QStringLiteral("uuid-b"), QStringLiteral("uuid-a")});
  CHECK(preview->analysis.assignments.contains(
      PackageId(QStringLiteral("mod.a"))));
  CHECK(preview->analysis.assignments.contains(
      PackageId(QStringLiteral("mod.b"))));

  CHECK(ctx->activeUuids() == before);
  CHECK(ctx->sortInputsRevision() == revision);
  const auto activeMods = ctx->diagnosticsService().activeModsByPid();
  REQUIRE(activeMods.size() == 1);
  CHECK_FALSE(activeMods.contains(PackageId(QStringLiteral("mod.b"))));
  CHECK(ctx->diagnosticsService().constraintGraph().pidToIndex().size() == 1);
}

TEST_CASE("apply_sort_preview enables dependencies and rebuilds diagnostics") {
  services_test::EventLoop loop;
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  ConfigService configService(directory.path());
  auto ctx = makeContext(configService);
  ctx->load({{QStringLiteral("uuid-a"),
              aboutWithDeps("Mod A", "mod.a", {{"mod.b", {}}})},
             {QStringLiteral("uuid-b"), about("Mod B", "mod.b")}},
            {QStringLiteral("uuid-a")});
  ctx->diagnosticsService().rebuild();

  const auto preview = ctx->sortService().previewAutoSort();
  REQUIRE(preview.has_value());

  std::vector<QStringList> events;
  const auto id = ctx->activeStateChanged().connect(
      [&events](const QStringList& active) { events.push_back(active); });

  const quint64 revision = ctx->sortInputsRevision();
  const auto applied = ctx->applySortPreview(*preview);
  CHECK_FALSE(applied.stale);
  CHECK(applied.count == 2);
  CHECK(ctx->activeUuids() == preview->afterUuids);
  CHECK(ctx->sortInputsRevision() > revision);
  REQUIRE(events.size() == 1);
  CHECK(events.front() == preview->afterUuids);
  CHECK(ctx->diagnosticsService().activeModsByPid().contains(
      PackageId(QStringLiteral("mod.b"))));
  CHECK(ctx->loadedActiveUuids() == QStringList{QStringLiteral("uuid-a")});

  const quint64 appliedRevision = ctx->sortInputsRevision();
  const auto stale = ctx->applySortPreview(*preview);
  CHECK(stale.stale);
  CHECK(stale.count == 0);
  CHECK(ctx->activeUuids() == preview->afterUuids);
  CHECK(ctx->sortInputsRevision() == appliedRevision);
  CHECK(ctx->activeStateChanged().disconnect(id));
}

TEST_CASE("apply_sort_preview reorders when membership is unchanged") {
  services_test::EventLoop loop;
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  ConfigService configService(directory.path());
  auto ctx = makeContext(configService);
  ctx->load({{QStringLiteral("uuid-b"), about("Mod B", "mod.b")},
             {QStringLiteral("uuid-a"), about("Mod A", "mod.a")}},
            {QStringLiteral("uuid-b"), QStringLiteral("uuid-a")});
  ctx->diagnosticsService().rebuild();

  const auto preview = ctx->sortService().previewAutoSort();
  REQUIRE(preview.has_value());
  CHECK(preview->addedDependencyUuids.isEmpty());
  CHECK(preview->afterUuids ==
        QStringList{QStringLiteral("uuid-a"), QStringLiteral("uuid-b")});

  const auto applied = ctx->applySortPreview(*preview);
  CHECK_FALSE(applied.stale);
  CHECK(ctx->activeUuids() == preview->afterUuids);
  const auto& pidToIndex =
      ctx->diagnosticsService().constraintGraph().pidToIndex();
  CHECK(pidToIndex.value(PackageId(QStringLiteral("mod.a"))) == 0);
  CHECK(pidToIndex.value(PackageId(QStringLiteral("mod.b"))) == 1);
}

TEST_CASE("apply_sort_preview rejects a preview invalidated by config") {
  services_test::EventLoop loop;
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  ConfigService configService(directory.path());
  auto ctx = makeContext(configService);
  ctx->load({{QStringLiteral("uuid-a"), about("Mod A", "mod.a")},
             {QStringLiteral("uuid-b"), about("Mod B", "mod.b")}},
            {QStringLiteral("uuid-b"), QStringLiteral("uuid-a")});
  ctx->diagnosticsService().rebuild();

  const auto preview = ctx->sortService().previewAutoSort();
  REQUIRE(preview.has_value());
  const QStringList before = ctx->activeUuids();

  ctx->updateConfig(ctx->config());
  const quint64 revision = ctx->sortInputsRevision();
  const auto stale = ctx->applySortPreview(*preview);
  CHECK(stale.stale);
  CHECK(stale.count == 0);
  CHECK(ctx->activeUuids() == before);
  CHECK(ctx->sortInputsRevision() == revision);
}
