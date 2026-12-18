#include <QList>
#include <QSet>
#include <QString>

#include <catch2/catch_test_macros.hpp>

#include "core/sort/tiers.hpp"

using px::modrim::sort::analyzeTiers;
using px::modrim::sort::assignTiers;
using px::modrim::sort::PackageGraph;
using px::modrim::sort::PackageId;
using px::modrim::sort::Tier;
using px::modrim::sort::TierConfig;
using px::modrim::sort::TierReason;

namespace {

PackageId pid(const QString& value) { return PackageId(value); }

void addEdge(PackageGraph& graph, const QString& from, const QString& to) {
  graph[pid(from)].insert(pid(to));
}

}  // namespace

TEST_CASE("assign_tiers places tier 0 mods and their dependencies in tier 0") {
  PackageGraph deps;
  addEdge(deps, QStringLiteral("zetrith"), QStringLiteral("bar"));
  const QSet<PackageId> canonical{pid(QStringLiteral("zetrith")),
                                  pid(QStringLiteral("bar")),
                                  pid(QStringLiteral("other"))};
  TierConfig config;
  config.tier_0 = {pid(QStringLiteral("zetrith"))};

  const auto tiers = assignTiers(canonical, deps, {}, {}, {}, config);

  CHECK(tiers.value(pid(QStringLiteral("zetrith"))) == Tier::kTier0);
  CHECK(tiers.value(pid(QStringLiteral("bar"))) == Tier::kTier0);
  CHECK(tiers.value(pid(QStringLiteral("other"))) == Tier::kTier2);
}

TEST_CASE("assign_tiers sinks load-last mods and their dependents to tier 3") {
  PackageGraph revDeps;
  addEdge(revDeps, QStringLiteral("late"), QStringLiteral("dependent"));
  const QSet<PackageId> canonical{pid(QStringLiteral("late")),
                                  pid(QStringLiteral("dependent")),
                                  pid(QStringLiteral("mid"))};

  const auto tiers =
      assignTiers(canonical, {}, revDeps, {},
                  QSet<PackageId>{pid(QStringLiteral("late"))}, TierConfig{});

  CHECK(tiers.value(pid(QStringLiteral("late"))) == Tier::kTier3);
  CHECK(tiers.value(pid(QStringLiteral("dependent"))) == Tier::kTier3);
  CHECK(tiers.value(pid(QStringLiteral("mid"))) == Tier::kTier2);
}

TEST_CASE("tier 0 overrides tier 3 on overlap") {
  const QSet<PackageId> canonical{pid(QStringLiteral("x"))};
  TierConfig config;
  config.tier_0 = {pid(QStringLiteral("x"))};

  const auto tiers = assignTiers(
      canonical, {}, {}, {}, QSet<PackageId>{pid(QStringLiteral("x"))}, config);

  CHECK(tiers.value(pid(QStringLiteral("x"))) == Tier::kTier0);
}

TEST_CASE("tier 1 only promotes tier 2 mods") {
  const QSet<PackageId> canonical{pid(QStringLiteral("first")),
                                  pid(QStringLiteral("last"))};
  const QSet<PackageId> loadFirst{pid(QStringLiteral("first")),
                                  pid(QStringLiteral("last"))};
  const QSet<PackageId> loadLast{pid(QStringLiteral("last"))};

  const auto tiers =
      assignTiers(canonical, {}, {}, loadFirst, loadLast, TierConfig{});

  CHECK(tiers.value(pid(QStringLiteral("first"))) == Tier::kTier1);
  CHECK(tiers.value(pid(QStringLiteral("last"))) == Tier::kTier3);
}

TEST_CASE("assign_tiers never returns ids outside the canonical set") {
  const QSet<PackageId> canonical{pid(QStringLiteral("a"))};
  TierConfig config;
  config.tier_0 = {pid(QStringLiteral("ghost"))};
  config.tier_3 = {pid(QStringLiteral("ghost"))};

  const auto tiers = assignTiers(canonical, {}, {}, {}, {}, config);

  CHECK(tiers.size() == 1);
  CHECK_FALSE(tiers.contains(pid(QStringLiteral("ghost"))));
  CHECK(tiers.value(pid(QStringLiteral("a"))) == Tier::kTier2);
}

TEST_CASE("analyze_tiers records the winning reason and anchor") {
  PackageGraph deps;
  addEdge(deps, QStringLiteral("root0"), QStringLiteral("dep0"));
  PackageGraph revDeps;
  addEdge(revDeps, QStringLiteral("late"), QStringLiteral("lateDependent"));
  const QSet<PackageId> canonical{
      pid(QStringLiteral("root0")), pid(QStringLiteral("dep0")),
      pid(QStringLiteral("late")), pid(QStringLiteral("lateDependent")),
      pid(QStringLiteral("plain"))};
  TierConfig config;
  config.tier_0 = {pid(QStringLiteral("root0"))};

  const auto analysis =
      analyzeTiers(canonical, deps, revDeps, {},
                   QSet<PackageId>{pid(QStringLiteral("late"))}, config);

  const auto root0 = analysis.assignments.value(pid(QStringLiteral("root0")));
  CHECK(root0.tier == Tier::kTier0);
  CHECK(root0.reason == TierReason::kTierConfig);
  CHECK_FALSE(root0.anchor.has_value());

  const auto dep0 = analysis.assignments.value(pid(QStringLiteral("dep0")));
  CHECK(dep0.tier == Tier::kTier0);
  CHECK(dep0.reason == TierReason::kPulledByDependency);
  CHECK(dep0.anchor == pid(QStringLiteral("root0")));

  const auto late = analysis.assignments.value(pid(QStringLiteral("late")));
  CHECK(late.tier == Tier::kTier3);
  CHECK(late.reason == TierReason::kCommunityLoadLast);
  CHECK_FALSE(late.anchor.has_value());

  const auto lateDependent =
      analysis.assignments.value(pid(QStringLiteral("lateDependent")));
  CHECK(lateDependent.tier == Tier::kTier3);
  CHECK(lateDependent.reason == TierReason::kPushedByDependent);
  CHECK(lateDependent.anchor == pid(QStringLiteral("late")));

  const auto plain = analysis.assignments.value(pid(QStringLiteral("plain")));
  CHECK(plain.tier == Tier::kTier2);
  CHECK(plain.reason == TierReason::kDefault);
  CHECK_FALSE(plain.anchor.has_value());

  CHECK(analysis.keys.value(pid(QStringLiteral("root0"))).priority == 0);
  CHECK(analysis.keys.value(pid(QStringLiteral("dep0"))).priority == 1);
  CHECK(analysis.keys.value(pid(QStringLiteral("plain"))).pid ==
        pid(QStringLiteral("plain")));
  CHECK_FALSE(analysis.inCycleFallback);
  CHECK(analysis.cycleFallback.isEmpty());
}

TEST_CASE("analyze_tiers keeps the reason of the final winning pass") {
  PackageGraph deps;
  addEdge(deps, QStringLiteral("root0"), QStringLiteral("lateDependent"));
  PackageGraph revDeps;
  addEdge(revDeps, QStringLiteral("late"), QStringLiteral("lateDependent"));
  const QSet<PackageId> canonical{pid(QStringLiteral("root0")),
                                  pid(QStringLiteral("late")),
                                  pid(QStringLiteral("lateDependent"))};
  TierConfig config;
  config.tier_0 = {pid(QStringLiteral("root0"))};
  config.tier_3 = {pid(QStringLiteral("late"))};

  const auto analysis =
      analyzeTiers(canonical, deps, revDeps, {},
                   QSet<PackageId>{pid(QStringLiteral("late"))}, config);

  const auto late = analysis.assignments.value(pid(QStringLiteral("late")));
  CHECK(late.tier == Tier::kTier3);
  CHECK(late.reason == TierReason::kTierConfig);
  CHECK_FALSE(late.anchor.has_value());

  const auto lateDependent =
      analysis.assignments.value(pid(QStringLiteral("lateDependent")));
  CHECK(lateDependent.tier == Tier::kTier0);
  CHECK(lateDependent.reason == TierReason::kPulledByDependency);
  CHECK(lateDependent.anchor == pid(QStringLiteral("root0")));
}

TEST_CASE("analyze_tiers distinguishes configured and community tier 1") {
  PackageGraph deps;
  addEdge(deps, QStringLiteral("configured"), QStringLiteral("configuredDep"));
  addEdge(deps, QStringLiteral("loadFirst"), QStringLiteral("loadFirstDep"));
  const QSet<PackageId> canonical{
      pid(QStringLiteral("configured")), pid(QStringLiteral("configuredDep")),
      pid(QStringLiteral("loadFirst")), pid(QStringLiteral("loadFirstDep")),
      pid(QStringLiteral("late"))};
  TierConfig config;
  config.tier_1 = {pid(QStringLiteral("configured"))};

  const auto analysis =
      analyzeTiers(canonical, deps, {},
                   QSet<PackageId>{pid(QStringLiteral("loadFirst")),
                                   pid(QStringLiteral("late"))},
                   QSet<PackageId>{pid(QStringLiteral("late"))}, config);

  const auto configured =
      analysis.assignments.value(pid(QStringLiteral("configured")));
  CHECK(configured.tier == Tier::kTier1);
  CHECK(configured.reason == TierReason::kTierConfig);

  const auto configuredDep =
      analysis.assignments.value(pid(QStringLiteral("configuredDep")));
  CHECK(configuredDep.tier == Tier::kTier1);
  CHECK(configuredDep.reason == TierReason::kPulledByDependency);
  CHECK(configuredDep.anchor == pid(QStringLiteral("configured")));

  const auto loadFirst =
      analysis.assignments.value(pid(QStringLiteral("loadFirst")));
  CHECK(loadFirst.tier == Tier::kTier1);
  CHECK(loadFirst.reason == TierReason::kCommunityLoadFirst);

  const auto loadFirstDep =
      analysis.assignments.value(pid(QStringLiteral("loadFirstDep")));
  CHECK(loadFirstDep.tier == Tier::kTier1);
  CHECK(loadFirstDep.reason == TierReason::kPulledByDependency);
  CHECK(loadFirstDep.anchor == pid(QStringLiteral("loadFirst")));

  const auto late = analysis.assignments.value(pid(QStringLiteral("late")));
  CHECK(late.tier == Tier::kTier3);
  CHECK(late.reason == TierReason::kCommunityLoadLast);
}

TEST_CASE(
    "analyze_tiers keeps every fan-out node when the closure queue "
    "reallocates") {
  // Each root fans out to 12 nodes, so the BFS queue reallocates several times
  // while the current node is still being processed.
  constexpr int kFanOut = 12;
  QSet<PackageId> canonical;
  PackageGraph deps;
  PackageGraph revDeps;
  TierConfig config;

  const auto node = [](const QString& prefix, int index) {
    return pid(QStringLiteral("%1_%2").arg(prefix).arg(index, 2, 10,
                                                       QLatin1Char('0')));
  };
  const auto addFanOut = [&](PackageGraph& graph, const QString& root,
                             const QString& prefix) {
    const PackageId rootPid = node(root, 0);
    canonical.insert(rootPid);
    graph.insert(rootPid, {});
    for (int i = 1; i <= kFanOut; ++i) {
      const PackageId child = node(prefix, i);
      canonical.insert(child);
      graph.insert(child, {});
      graph[rootPid].insert(child);
    }
    return rootPid;
  };

  const PackageId root0 =
      addFanOut(deps, QStringLiteral("root0"), QStringLiteral("dep0"));
  const PackageId root1 =
      addFanOut(deps, QStringLiteral("root1"), QStringLiteral("dep1"));
  const PackageId root3 =
      addFanOut(revDeps, QStringLiteral("root3"), QStringLiteral("dependent3"));
  config.tier_0 = {root0};
  config.tier_1 = {root1};
  const QSet<PackageId> loadLast{root3};

  const auto analysis =
      analyzeTiers(canonical, deps, revDeps, {}, loadLast, config);

  CHECK(analysis.assignments.size() == 3 * (kFanOut + 1));

  const auto checkNode = [&](const PackageId& subject, Tier tier,
                             TierReason reason,
                             const std::optional<PackageId>& anchor) {
    const auto assigned = analysis.assignments.constFind(subject);
    REQUIRE(assigned != analysis.assignments.cend());
    CHECK(assigned.value().tier == tier);
    CHECK(assigned.value().reason == reason);
    CHECK(assigned.value().anchor == anchor);
  };

  checkNode(root0, Tier::kTier0, TierReason::kTierConfig, std::nullopt);
  for (int i = 1; i <= kFanOut; ++i) {
    checkNode(node(QStringLiteral("dep0"), i), Tier::kTier0,
              TierReason::kPulledByDependency, root0);
  }

  checkNode(root1, Tier::kTier1, TierReason::kTierConfig, std::nullopt);
  for (int i = 1; i <= kFanOut; ++i) {
    checkNode(node(QStringLiteral("dep1"), i), Tier::kTier1,
              TierReason::kPulledByDependency, root1);
  }

  checkNode(root3, Tier::kTier3, TierReason::kCommunityLoadLast, std::nullopt);
  for (int i = 1; i <= kFanOut; ++i) {
    checkNode(node(QStringLiteral("dependent3"), i), Tier::kTier3,
              TierReason::kPushedByDependent, root3);
  }
}
