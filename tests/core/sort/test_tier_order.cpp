#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <initializer_list>
#include <memory>

#include <catch2/catch_test_macros.hpp>

#include "core/checker/graph.hpp"
#include "core/checker/sort.hpp"
#include "core/models/metadata/structures.hpp"
#include "core/sort/config.hpp"

using px::modrim::AboutXmlMod;
using px::modrim::CaseInsensitiveSet;
using px::modrim::CaseInsensitiveStr;
using px::modrim::DependencyMod;
using px::modrim::checker::ConstraintGraph;
using px::modrim::checker::explainOrder;
using px::modrim::checker::OrderExplanationKind;
using px::modrim::checker::topologicalSort;
using px::modrim::checker::TopologicalSortResult;
using px::modrim::checker::topologicalSortWithAnalysis;
using px::modrim::sort::PackageId;
using px::modrim::sort::SortSettings;
using px::modrim::sort::Tier;
using px::modrim::sort::TierConfig;
using px::modrim::sort::TierReason;

namespace {

using ModPtr = std::shared_ptr<AboutXmlMod>;
using ModMap = QHash<PackageId, ModPtr>;

PackageId pid(const QString& value) { return PackageId(value); }

ModPtr makeMod(const QString& packageId) {
  auto mod = std::make_shared<AboutXmlMod>();
  mod->packageId = CaseInsensitiveStr(packageId);
  mod->name = packageId;
  return mod;
}

ModMap activeDict(std::initializer_list<ModPtr> mods) {
  ModMap result;
  for (const auto& mod : mods) {
    result.insert(mod->packageId, mod);
  }
  return result;
}

// Community rules are off and alternative ids are ignored, so only the tier
// config and explicit load-order rules shape the result.
QList<PackageId> sortMods(
    const ModMap& mods, const TierConfig& tierConfig = TierConfig::defaults()) {
  SortSettings settings;
  settings.use_community_rules = false;
  settings.use_alternative_package_ids = false;
  settings.tier_config = tierConfig;

  ConstraintGraph graph;
  graph.build(mods, mods.keys(), settings);
  return topologicalSort(mods, graph, settings);
}

// Checks only the entries of `result` that belong to `expected`, in their
// order.
void assertOrder(const QList<PackageId>& result, const QStringList& expected) {
  QStringList inTier;
  for (const auto& entry : result) {
    if (expected.contains(entry.str())) {
      inTier.append(entry.str());
    }
  }
  CHECK(inTier == expected);
}

}  // namespace

TEST_CASE("tier 0 mods follow the config order") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("brrainz.harmony")),
      makeMod(QStringLiteral("zetrith.prepatcher")),
      makeMod(QStringLiteral("ludeon.rimworld")),
      makeMod(QStringLiteral("ludeon.rimworld.royalty")),
      makeMod(QStringLiteral("ludeon.rimworld.ideology")),
      makeMod(QStringLiteral("ludeon.rimworld.biotech")),
      makeMod(QStringLiteral("ludeon.rimworld.anomaly")),
      makeMod(QStringLiteral("ludeon.rimworld.odyssey")),
  });

  assertOrder(sortMods(mods), {QStringLiteral("zetrith.prepatcher"),
                               QStringLiteral("brrainz.harmony"),
                               QStringLiteral("ludeon.rimworld"),
                               QStringLiteral("ludeon.rimworld.royalty"),
                               QStringLiteral("ludeon.rimworld.ideology"),
                               QStringLiteral("ludeon.rimworld.biotech"),
                               QStringLiteral("ludeon.rimworld.anomaly"),
                               QStringLiteral("ludeon.rimworld.odyssey")});
}

TEST_CASE("tier 0 partial active set keeps config order") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("ludeon.rimworld.biotech")),
      makeMod(QStringLiteral("zetrith.prepatcher")),
      makeMod(QStringLiteral("ludeon.rimworld.royalty")),
  });

  assertOrder(sortMods(mods), {QStringLiteral("zetrith.prepatcher"),
                               QStringLiteral("ludeon.rimworld.royalty"),
                               QStringLiteral("ludeon.rimworld.biotech")});
}

TEST_CASE("tier 0 load-after rule orders mods within the tier") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("brrainz.harmony")),
      makeMod(QStringLiteral("zetrith.prepatcher")),
  });
  mods.value(pid(QStringLiteral("brrainz.harmony")))->aboutRules.loadAfter =
      CaseInsensitiveSet(QStringList{QStringLiteral("zetrith.prepatcher")});

  assertOrder(sortMods(mods), {QStringLiteral("zetrith.prepatcher"),
                               QStringLiteral("brrainz.harmony")});
}

TEST_CASE("tier 1 mods follow the config order") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("unlimitedhugs.hugslib")),
      makeMod(QStringLiteral("adaptive.storage.framework")),
      makeMod(QStringLiteral("aoba.framework")),
      makeMod(QStringLiteral("smashphil.vehicleframework")),
      makeMod(QStringLiteral("vanillaexpanded.backgrounds")),
  });

  assertOrder(sortMods(mods), {QStringLiteral("adaptive.storage.framework"),
                               QStringLiteral("aoba.framework"),
                               QStringLiteral("smashphil.vehicleframework"),
                               QStringLiteral("unlimitedhugs.hugslib"),
                               QStringLiteral("vanillaexpanded.backgrounds")});
}

TEST_CASE("tier 1 partial active set keeps config order") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("smashphil.vehicleframework")),
      makeMod(QStringLiteral("adaptive.storage.framework")),
      makeMod(QStringLiteral("vanillaexpanded.backgrounds")),
  });

  assertOrder(sortMods(mods), {QStringLiteral("adaptive.storage.framework"),
                               QStringLiteral("smashphil.vehicleframework"),
                               QStringLiteral("vanillaexpanded.backgrounds")});
}

TEST_CASE("tier 1 load-after rule orders mods within the tier") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("aoba.exosuit.framework")),
      makeMod(QStringLiteral("aoba.framework")),
  });
  mods.value(pid(QStringLiteral("aoba.exosuit.framework")))
      ->aboutRules.loadAfter =
      CaseInsensitiveSet(QStringList{QStringLiteral("aoba.framework")});

  assertOrder(sortMods(mods), {QStringLiteral("aoba.framework"),
                               QStringLiteral("aoba.exosuit.framework")});
}

TEST_CASE("tiers are ordered: 0 before 1 before 2 before 3") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("some.two.mod")),
      makeMod(QStringLiteral("brrainz.harmony")),
      makeMod(QStringLiteral("adaptive.storage.framework")),
      makeMod(QStringLiteral("some.three.mod")),
  });
  TierConfig tierConfig;
  tierConfig.tier_0 = {pid(QStringLiteral("brrainz.harmony"))};
  tierConfig.tier_1 = {pid(QStringLiteral("adaptive.storage.framework"))};
  tierConfig.tier_3 = {pid(QStringLiteral("some.three.mod"))};

  const auto result = sortMods(mods, tierConfig);

  CHECK(result.indexOf(pid(QStringLiteral("brrainz.harmony"))) <
        result.indexOf(pid(QStringLiteral("adaptive.storage.framework"))));
  CHECK(result.indexOf(pid(QStringLiteral("adaptive.storage.framework"))) <
        result.indexOf(pid(QStringLiteral("some.two.mod"))));
  CHECK(result.indexOf(pid(QStringLiteral("some.two.mod"))) <
        result.indexOf(pid(QStringLiteral("some.three.mod"))));
}

TEST_CASE("mods outside every configured tier come after configured mods") {
  const auto mods = activeDict({
      makeMod(QStringLiteral("unknown.first")),
      makeMod(QStringLiteral("zetrith.prepatcher")),
      makeMod(QStringLiteral("unknown.second")),
      makeMod(QStringLiteral("brrainz.harmony")),
  });
  TierConfig tierConfig;
  tierConfig.tier_0 = {pid(QStringLiteral("zetrith.prepatcher")),
                       pid(QStringLiteral("brrainz.harmony"))};

  assertOrder(sortMods(mods, tierConfig), {QStringLiteral("zetrith.prepatcher"),
                                           QStringLiteral("brrainz.harmony")});
}

TEST_CASE(
    "explain_order follows dependency, load-after and load-before chains") {
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  auto c = makeMod(QStringLiteral("mod.c"));
  auto d = makeMod(QStringLiteral("mod.d"));
  DependencyMod dependency;
  dependency.packageId = pid(QStringLiteral("mod.a"));
  b->aboutRules.dependencies.append(dependency);
  c->aboutRules.loadAfter.add(QStringLiteral("mod.b"));
  c->aboutRules.loadBefore.add(QStringLiteral("mod.d"));
  const ModMap mods{{pid(QStringLiteral("mod.a")), a},
                    {pid(QStringLiteral("mod.b")), b},
                    {pid(QStringLiteral("mod.c")), c},
                    {pid(QStringLiteral("mod.d")), d}};
  SortSettings settings;
  settings.use_community_rules = false;
  settings.use_alternative_package_ids = false;
  ConstraintGraph graph;
  graph.build(mods, mods.keys(), settings);

  const TopologicalSortResult result =
      topologicalSortWithAnalysis(mods, graph, settings);
  CHECK(result.order == QList<PackageId>{pid(QStringLiteral("mod.a")),
                                         pid(QStringLiteral("mod.b")),
                                         pid(QStringLiteral("mod.c")),
                                         pid(QStringLiteral("mod.d"))});

  const auto explanation =
      explainOrder(graph, pid(QStringLiteral("mod.a")),
                   pid(QStringLiteral("mod.d")), result.analysis);
  CHECK(explanation.kind == OrderExplanationKind::kConstraintChain);
  CHECK(explanation.earlierBeforeLater);
  REQUIRE(explanation.chain.size() == 3);
  CHECK(explanation.chain[0].type ==
        px::modrim::checker::EdgeType::kDependency);
  CHECK(explanation.chain[0].source == pid(QStringLiteral("mod.b")));
  CHECK(explanation.chain[0].target == pid(QStringLiteral("mod.a")));
  CHECK(explanation.chain[1].type == px::modrim::checker::EdgeType::kLoadAfter);
  CHECK(explanation.chain[1].source == pid(QStringLiteral("mod.c")));
  CHECK(explanation.chain[1].target == pid(QStringLiteral("mod.b")));
  CHECK(explanation.chain[2].type ==
        px::modrim::checker::EdgeType::kLoadBefore);
  CHECK(explanation.chain[2].source == pid(QStringLiteral("mod.c")));
  CHECK(explanation.chain[2].target == pid(QStringLiteral("mod.d")));

  const auto reversed =
      explainOrder(graph, pid(QStringLiteral("mod.d")),
                   pid(QStringLiteral("mod.a")), result.analysis);
  CHECK(reversed.kind == OrderExplanationKind::kTieBreak);
  CHECK_FALSE(reversed.earlierBeforeLater);
}

TEST_CASE("explain_order picks the shortest constraint chain") {
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  auto c = makeMod(QStringLiteral("mod.c"));
  auto d = makeMod(QStringLiteral("mod.d"));
  DependencyMod dependency;
  dependency.packageId = pid(QStringLiteral("mod.a"));
  b->aboutRules.dependencies.append(dependency);
  c->aboutRules.loadAfter.add(QStringLiteral("mod.b"));
  c->aboutRules.loadBefore.add(QStringLiteral("mod.d"));
  a->aboutRules.loadBefore.add(QStringLiteral("mod.d"));
  const ModMap mods{{pid(QStringLiteral("mod.a")), a},
                    {pid(QStringLiteral("mod.b")), b},
                    {pid(QStringLiteral("mod.c")), c},
                    {pid(QStringLiteral("mod.d")), d}};
  SortSettings settings;
  settings.use_community_rules = false;
  settings.use_alternative_package_ids = false;
  ConstraintGraph graph;
  graph.build(mods, mods.keys(), settings);
  const TopologicalSortResult result =
      topologicalSortWithAnalysis(mods, graph, settings);

  const auto explanation =
      explainOrder(graph, pid(QStringLiteral("mod.a")),
                   pid(QStringLiteral("mod.d")), result.analysis);
  CHECK(explanation.kind == OrderExplanationKind::kConstraintChain);
  REQUIRE(explanation.chain.size() == 1);
  CHECK(explanation.chain.front().type ==
        px::modrim::checker::EdgeType::kLoadBefore);
  CHECK(explanation.chain.front().source == pid(QStringLiteral("mod.a")));
  CHECK(explanation.chain.front().target == pid(QStringLiteral("mod.d")));
}

TEST_CASE("explain_order reports different tiers and their reasons") {
  const auto mods = activeDict({makeMod(QStringLiteral("mod.root")),
                                makeMod(QStringLiteral("mod.other"))});
  TierConfig config;
  config.tier_0 = {pid(QStringLiteral("mod.root"))};
  SortSettings settings;
  settings.use_community_rules = false;
  settings.use_alternative_package_ids = false;
  settings.tier_config = config;
  ConstraintGraph graph;
  graph.build(mods, mods.keys(), settings);
  const TopologicalSortResult result =
      topologicalSortWithAnalysis(mods, graph, settings);

  const auto explanation =
      explainOrder(graph, pid(QStringLiteral("mod.root")),
                   pid(QStringLiteral("mod.other")), result.analysis);
  CHECK(explanation.kind == OrderExplanationKind::kTierDifference);
  CHECK(explanation.earlier.tier == Tier::kTier0);
  CHECK(explanation.earlier.reason == TierReason::kTierConfig);
  CHECK(explanation.later.tier == Tier::kTier2);
  CHECK(explanation.later.reason == TierReason::kDefault);
  CHECK(explanation.earlierBeforeLater);

  const auto reversed =
      explainOrder(graph, pid(QStringLiteral("mod.other")),
                   pid(QStringLiteral("mod.root")), result.analysis);
  CHECK(reversed.kind == OrderExplanationKind::kTierDifference);
  CHECK_FALSE(reversed.earlierBeforeLater);
}

TEST_CASE("explain_order reports cycle fallback") {
  auto x = makeMod(QStringLiteral("mod.x"));
  auto y = makeMod(QStringLiteral("mod.y"));
  x->aboutRules.loadAfter.add(QStringLiteral("mod.y"));
  y->aboutRules.loadAfter.add(QStringLiteral("mod.x"));
  const ModMap mods{{pid(QStringLiteral("mod.x")), x},
                    {pid(QStringLiteral("mod.y")), y}};
  SortSettings settings;
  settings.use_community_rules = false;
  settings.use_alternative_package_ids = false;
  ConstraintGraph graph;
  graph.build(mods, mods.keys(), settings);
  const TopologicalSortResult result =
      topologicalSortWithAnalysis(mods, graph, settings);

  REQUIRE(result.analysis.inCycleFallback);
  CHECK(result.analysis.cycleFallback.contains(pid(QStringLiteral("mod.x"))));
  CHECK(result.analysis.cycleFallback.contains(pid(QStringLiteral("mod.y"))));

  const auto explanation =
      explainOrder(graph, pid(QStringLiteral("mod.x")),
                   pid(QStringLiteral("mod.y")), result.analysis);
  CHECK(explanation.kind == OrderExplanationKind::kCycleFallback);
  CHECK(explanation.earlierBeforeLater);
}

TEST_CASE("explain_order falls back to the tier key") {
  const auto mods = activeDict({makeMod(QStringLiteral("mod.zeta")),
                                makeMod(QStringLiteral("mod.alpha"))});
  SortSettings settings;
  settings.use_community_rules = false;
  settings.use_alternative_package_ids = false;
  ConstraintGraph graph;
  graph.build(mods, mods.keys(), settings);
  const TopologicalSortResult result =
      topologicalSortWithAnalysis(mods, graph, settings);

  const auto explanation =
      explainOrder(graph, pid(QStringLiteral("mod.alpha")),
                   pid(QStringLiteral("mod.zeta")), result.analysis);
  CHECK(explanation.kind == OrderExplanationKind::kTieBreak);
  CHECK(explanation.earlierBeforeLater);
  CHECK(explanation.earlierKey.priority == explanation.laterKey.priority);
  CHECK(explanation.earlierKey.pid.str() < explanation.laterKey.pid.str());

  TierConfig config;
  config.tier_1 = {pid(QStringLiteral("mod.zeta")),
                   pid(QStringLiteral("mod.alpha"))};
  SortSettings configured = settings;
  configured.tier_config = config;
  ConstraintGraph configuredGraph;
  configuredGraph.build(mods, mods.keys(), configured);
  const TopologicalSortResult configuredResult =
      topologicalSortWithAnalysis(mods, configuredGraph, configured);

  const auto byConfig =
      explainOrder(configuredGraph, pid(QStringLiteral("mod.zeta")),
                   pid(QStringLiteral("mod.alpha")), configuredResult.analysis);
  CHECK(byConfig.kind == OrderExplanationKind::kTieBreak);
  CHECK(byConfig.earlierBeforeLater);
  CHECK(byConfig.earlierKey.priority < byConfig.laterKey.priority);
}
