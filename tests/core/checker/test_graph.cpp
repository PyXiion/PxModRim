#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <memory>
#include <optional>

#include <catch2/catch_test_macros.hpp>

#include "core/checker/graph.hpp"
#include "core/models/metadata/structures.hpp"
#include "core/sort/config.hpp"

using namespace px::modrim;
using namespace px::modrim::checker;

namespace {

std::shared_ptr<AboutXmlMod> makeMod(const QString& packageId) {
  auto m = std::make_shared<AboutXmlMod>();
  m->packageId = CaseInsensitiveStr(packageId);
  m->name = packageId;
  return m;
}

sort::SortSettings settings(bool useAlternativePackageIds = false) {
  sort::SortSettings s;
  s.use_community_rules = false;
  s.use_alternative_package_ids = useAlternativePackageIds;
  return s;
}

}  // namespace

TEST_CASE("ConstraintGraph empty graph") {
  ConstraintGraph g;
  CHECK(g.nodes().isEmpty());
}

TEST_CASE("ConstraintGraph build no edges") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());
  CHECK(g.nodes().contains(PackageId(QStringLiteral("mod.a"))));
  CHECK(g.nodes().contains(PackageId(QStringLiteral("mod.b"))));
  CHECK(g.nodes().size() == 2);
  CHECK(g.pidToIndex().value(PackageId(QStringLiteral("mod.a"))) == 0);
  CHECK(g.pidToIndex().value(PackageId(QStringLiteral("mod.b"))) == 1);
}

TEST_CASE("ConstraintGraph dependency edge") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  DependencyMod dep;
  dep.packageId = CaseInsensitiveStr(QStringLiteral("mod.b"));
  a->aboutRules.dependencies.append(dep);
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());

  auto edges =
      g.edgesOfType(PackageId(QStringLiteral("mod.a")), EdgeType::kDependency);
  REQUIRE(edges.size() == 1);
  const ConstraintEdge edge = *edges.begin();
  CHECK(edge.source == PackageId(QStringLiteral("mod.a")));
  CHECK(edge.target == PackageId(QStringLiteral("mod.b")));
  CHECK(edge.type == EdgeType::kDependency);
  CHECK(edge.origin == EdgeOrigin::kAboutXml);
}

TEST_CASE(
    "ConstraintGraph dependency alternative resolution respects setting") {
  ConstraintGraph g;
  auto consumer = makeMod(QStringLiteral("mod.consumer"));
  auto alternative = makeMod(QStringLiteral("mod.alternative"));
  DependencyMod dependency;
  dependency.packageId = CaseInsensitiveStr(QStringLiteral("mod.dependency"));
  dependency.alternativePackageIds.add(QStringLiteral("mod.alternative"));
  consumer->aboutRules.dependencies.append(dependency);

  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.consumer")), consumer},
      {PackageId(QStringLiteral("mod.alternative")), alternative},
  };
  const QList<PackageId> orderedPids{
      PackageId(QStringLiteral("mod.consumer")),
      PackageId(QStringLiteral("mod.alternative")),
  };

  g.build(mods, orderedPids, settings(true));
  QSet<PackageId> enabledTargets;
  for (const auto& edge : g.edgesOfType(
           PackageId(QStringLiteral("mod.consumer")), EdgeType::kDependency)) {
    enabledTargets.insert(edge.target);
  }
  CHECK(enabledTargets ==
        QSet<PackageId>{PackageId(QStringLiteral("mod.alternative"))});

  g.build(mods, orderedPids, settings(false));
  QSet<PackageId> disabledTargets;
  for (const auto& edge : g.edgesOfType(
           PackageId(QStringLiteral("mod.consumer")), EdgeType::kDependency)) {
    disabledTargets.insert(edge.target);
  }
  CHECK(disabledTargets ==
        QSet<PackageId>{PackageId(QStringLiteral("mod.dependency"))});
}

TEST_CASE("ConstraintGraph resolves alternatives per dependency declaration") {
  ConstraintGraph g;
  const PackageId aPid(QStringLiteral("a.consumer"));
  const PackageId bPid(QStringLiteral("b.consumer"));
  const PackageId primaryPid(QStringLiteral("x"));
  const PackageId yPid(QStringLiteral("y.alt"));
  const PackageId zPid(QStringLiteral("z.alt"));
  auto a = makeMod(aPid.str());
  auto b = makeMod(bPid.str());
  DependencyMod aDependency;
  aDependency.packageId = primaryPid;
  aDependency.alternativePackageIds.add(yPid.str());
  a->aboutRules.dependencies.append(aDependency);
  DependencyMod bDependency;
  bDependency.packageId = primaryPid;
  bDependency.alternativePackageIds.add(zPid.str());
  b->aboutRules.dependencies.append(bDependency);
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {aPid, a},
      {bPid, b},
      {yPid, makeMod(yPid.str())},
      {zPid, makeMod(zPid.str())},
  };
  PackageId aTarget = yPid;
  PackageId bTarget = zPid;
  auto graphSettings = settings(true);

  SECTION("each consumer uses its own accepted alternative") {}

  SECTION("an active primary takes precedence") {
    mods.insert(primaryPid, makeMod(primaryPid.str()));
    aTarget = primaryPid;
    bTarget = primaryPid;
  }

  SECTION("another consumer's alternative cannot satisfy a declaration") {
    mods.remove(zPid);
    bTarget = primaryPid;
  }

  SECTION("disabled alternative resolution keeps both primary edges") {
    graphSettings.use_alternative_package_ids = false;
    aTarget = primaryPid;
    bTarget = primaryPid;
  }

  g.build(mods, mods.keys(), graphSettings);
  const auto aEdges = g.edgesOfType(aPid, EdgeType::kDependency);
  REQUIRE(aEdges.size() == 1);
  CHECK(aEdges.begin()->target == aTarget);
  CHECK(aEdges.begin()->origin == EdgeOrigin::kAboutXml);
  const auto bEdges = g.edgesOfType(bPid, EdgeType::kDependency);
  REQUIRE(bEdges.size() == 1);
  CHECK(bEdges.begin()->target == bTarget);
  CHECK(bEdges.begin()->origin == EdgeOrigin::kAboutXml);
}

TEST_CASE("ConstraintGraph retains alternative resolution for load rules") {
  ConstraintGraph g;
  const PackageId consumerPid(QStringLiteral("mod.consumer"));
  const PackageId primaryPid(QStringLiteral("mod.primary"));
  const PackageId alternativePid(QStringLiteral("mod.alternative"));
  auto consumer = makeMod(consumerPid.str());
  DependencyMod dependency;
  dependency.packageId = primaryPid;
  dependency.alternativePackageIds.add(alternativePid.str());
  consumer->aboutRules.dependencies.append(dependency);
  consumer->aboutRules.loadAfter.add(primaryPid.str());
  sort::CommunityRule rule;
  rule.packageId = consumerPid;
  rule.loadBefore.add(primaryPid.str());
  const sort::CommunityRules communityRules{{consumerPid, rule}};
  const QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {consumerPid, consumer},
      {alternativePid, makeMod(alternativePid.str())},
  };
  auto graphSettings = settings(true);
  graphSettings.use_community_rules = true;

  g.build(mods, mods.keys(), graphSettings, &communityRules);
  const auto aboutEdges = g.edgesOfType(consumerPid, EdgeType::kLoadAfter);
  REQUIRE(aboutEdges.size() == 1);
  CHECK(aboutEdges.begin()->target == alternativePid);
  CHECK(aboutEdges.begin()->origin == EdgeOrigin::kAboutXml);
  const auto communityEdges = g.edgesOfType(consumerPid, EdgeType::kLoadBefore);
  REQUIRE(communityEdges.size() == 1);
  CHECK(communityEdges.begin()->target == alternativePid);
  CHECK(communityEdges.begin()->origin == EdgeOrigin::kCommunityRules);
}

TEST_CASE("ConstraintGraph incompatibility edge") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  a->aboutRules.incompatibleWith.add(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());

  auto edges = g.edgesOfType(PackageId(QStringLiteral("mod.a")),
                             EdgeType::kIncompatibility);
  REQUIRE(edges.size() == 1);
  CHECK(edges.begin()->target == PackageId(QStringLiteral("mod.b")));
}

TEST_CASE("ConstraintGraph load after edge") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  a->aboutRules.loadAfter.add(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());

  auto edges =
      g.edgesOfType(PackageId(QStringLiteral("mod.a")), EdgeType::kLoadAfter);
  REQUIRE(edges.size() == 1);
  CHECK(edges.begin()->target == PackageId(QStringLiteral("mod.b")));
}

TEST_CASE("ConstraintGraph load before edge") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  a->aboutRules.loadBefore.add(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());

  auto edges =
      g.edgesOfType(PackageId(QStringLiteral("mod.a")), EdgeType::kLoadBefore);
  REQUIRE(edges.size() == 1);
  CHECK(edges.begin()->target == PackageId(QStringLiteral("mod.b")));
}

TEST_CASE("ConstraintGraph incoming") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  a->aboutRules.incompatibleWith.add(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());

  auto inc = g.incoming(PackageId(QStringLiteral("mod.b")));
  REQUIRE(inc.size() == 1);
  CHECK(inc.begin()->source == PackageId(QStringLiteral("mod.a")));
}

TEST_CASE("ConstraintGraph update order") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());
  CHECK(g.pidToIndex().value(PackageId(QStringLiteral("mod.a"))) == 0);
  CHECK(g.pidToIndex().value(PackageId(QStringLiteral("mod.b"))) == 1);

  g.updateOrder(
      {PackageId(QStringLiteral("mod.b")), PackageId(QStringLiteral("mod.a"))});
  CHECK(g.pidToIndex().value(PackageId(QStringLiteral("mod.a"))) == 1);
  CHECK(g.pidToIndex().value(PackageId(QStringLiteral("mod.b"))) == 0);
}

TEST_CASE("ConstraintGraph cycle detection") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  auto c = makeMod(QStringLiteral("mod.c"));
  a->aboutRules.loadAfter.add(QStringLiteral("mod.b"));
  b->aboutRules.loadAfter.add(QStringLiteral("mod.c"));
  c->aboutRules.loadAfter.add(QStringLiteral("mod.a"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
      {PackageId(QStringLiteral("mod.c")), c},
  };
  const QList<PackageId> order{
      PackageId(QStringLiteral("mod.a")),
      PackageId(QStringLiteral("mod.b")),
      PackageId(QStringLiteral("mod.c")),
  };
  g.build(mods, order, settings());
  auto cycles = g.findCycles();
  REQUIRE(cycles.size() >= 1);
  QSet<PackageId> cyclePids;
  for (const auto& cycle : cycles) {
    for (const auto& p : cycle) {
      cyclePids.insert(p);
    }
  }
  for (const auto& name : {QStringLiteral("mod.a"), QStringLiteral("mod.b"),
                           QStringLiteral("mod.c")}) {
    CHECK(cyclePids.contains(PackageId(name)));
  }
}

TEST_CASE("ConstraintGraph cycle detection reports overlapping cycles") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  auto c = makeMod(QStringLiteral("mod.c"));
  a->aboutRules.loadAfter.add(QStringLiteral("mod.b"));
  b->aboutRules.loadAfter.add(QStringLiteral("mod.a"));
  b->aboutRules.loadAfter.add(QStringLiteral("mod.c"));
  c->aboutRules.loadAfter.add(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
      {PackageId(QStringLiteral("mod.c")), c},
  };
  const QList<PackageId> order{
      PackageId(QStringLiteral("mod.a")),
      PackageId(QStringLiteral("mod.b")),
      PackageId(QStringLiteral("mod.c")),
  };
  g.build(mods, order, settings());

  auto cycles = g.findCycles();
  REQUIRE(cycles.size() == 1);
  CHECK(QSet<PackageId>(cycles[0].cbegin(), cycles[0].cend()) ==
        QSet<PackageId>(order.cbegin(), order.cend()));
}

TEST_CASE("ConstraintGraph no cycle") {
  ConstraintGraph g;
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  a->aboutRules.loadAfter.add(QStringLiteral("mod.b"));
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods{
      {PackageId(QStringLiteral("mod.a")), a},
      {PackageId(QStringLiteral("mod.b")), b},
  };
  g.build(
      mods,
      {PackageId(QStringLiteral("mod.a")), PackageId(QStringLiteral("mod.b"))},
      settings());
  auto cycles = g.findCycles();
  CHECK(cycles.isEmpty());
}

TEST_CASE("ConstraintGraph cycle detection handles long chain") {
  constexpr int kCount = 5000;
  QList<PackageId> nodes;
  nodes.reserve(kCount);
  QHash<PackageId, std::shared_ptr<AboutXmlMod>> mods;
  for (int i = 0; i < kCount; ++i) {
    PackageId pid(QStringLiteral("mod.%1").arg(i));
    nodes.append(pid);
    mods.insert(pid, makeMod(pid.str()));
  }
  for (int i = 0; i < kCount - 1; ++i) {
    mods[nodes[i]]->aboutRules.loadAfter.add(nodes[i + 1].str());
  }
  ConstraintGraph g;
  g.build(mods, nodes, settings());
  CHECK(g.findCycles().isEmpty());
}

TEST_CASE(
    "ConstraintGraph coalesces declarations without losing edge origins") {
  auto a = makeMod(QStringLiteral("mod.a"));
  const PackageId aPid = a->packageId;
  const PackageId external(QStringLiteral("mod.external"));
  DependencyMod dependency;
  dependency.packageId = external;
  dependency.alternativePackageIds.add(QStringLiteral("mod.alternative"));
  a->aboutRules.dependencies.append(dependency);
  a->aboutRules.dependencies.append(dependency);
  a->aboutRules.loadAfter.add(external);
  a->aboutRules.loadBefore.add(external);
  a->aboutRules.incompatibleWith.add(external);
  sort::CommunityRule rule;
  rule.loadAfter.add(external);
  sort::CommunityRules communityRules{{aPid, rule}};
  auto graphSettings = settings();
  graphSettings.use_community_rules = true;
  ConstraintGraph g;
  g.build({{aPid, a}}, {aPid}, graphSettings, &communityRules);

  const QSet<ConstraintEdge> expected{
      {aPid, external, EdgeType::kDependency, EdgeOrigin::kAboutXml,
       std::nullopt},
      {aPid, external, EdgeType::kLoadAfter, EdgeOrigin::kAboutXml,
       std::nullopt},
      {aPid, external, EdgeType::kLoadAfter, EdgeOrigin::kCommunityRules,
       std::nullopt},
      {aPid, external, EdgeType::kLoadBefore, EdgeOrigin::kAboutXml,
       std::nullopt},
      {aPid, external, EdgeType::kIncompatibility, EdgeOrigin::kAboutXml,
       std::nullopt},
      {aPid, PackageId(QStringLiteral("mod.alternative")),
       EdgeType::kAlternative, EdgeOrigin::kAboutXml, std::nullopt},
  };
  const auto outgoing = g.outgoing(aPid);
  CHECK(outgoing.size() == static_cast<std::size_t>(expected.size()));
  CHECK(QSet<ConstraintEdge>(outgoing.begin(), outgoing.end()) == expected);
  CHECK(g.nodes().contains(external));
  CHECK(g.nodes().contains(PackageId(QStringLiteral("mod.alternative"))));
  CHECK(g.incoming(aPid).empty());
  CHECK(g.outgoing(external).empty());

  for (const PackageId& pid : g.nodes()) {
    QSet<ConstraintEdge> expectedIncoming;
    for (const ConstraintEdge& edge : expected) {
      if (edge.target == pid) {
        expectedIncoming.insert(edge);
      }
    }
    const auto incoming = g.incoming(pid);
    CHECK(incoming.size() == static_cast<std::size_t>(expectedIncoming.size()));
    CHECK(QSet<ConstraintEdge>(incoming.begin(), incoming.end()) ==
          expectedIncoming);
    for (const EdgeType type :
         {EdgeType::kDependency, EdgeType::kLoadAfter, EdgeType::kLoadBefore,
          EdgeType::kIncompatibility, EdgeType::kAlternative}) {
      QSet<ConstraintEdge> expectedTypedIncoming;
      QSet<ConstraintEdge> expectedTypedOutgoing;
      for (const ConstraintEdge& edge : expected) {
        if (edge.type == type && edge.target == pid) {
          expectedTypedIncoming.insert(edge);
        }
        if (edge.type == type && edge.source == pid) {
          expectedTypedOutgoing.insert(edge);
        }
      }
      const auto typedIncoming = g.incomingOfType(pid, type);
      const auto typedOutgoing = g.edgesOfType(pid, type);
      CHECK(typedIncoming.size() ==
            static_cast<std::size_t>(expectedTypedIncoming.size()));
      CHECK(typedOutgoing.size() ==
            static_cast<std::size_t>(expectedTypedOutgoing.size()));
      CHECK(QSet<ConstraintEdge>(typedIncoming.begin(), typedIncoming.end()) ==
            expectedTypedIncoming);
      CHECK(QSet<ConstraintEdge>(typedOutgoing.begin(), typedOutgoing.end()) ==
            expectedTypedOutgoing);
    }
  }
  const PackageId missing(QStringLiteral("mod.missing"));
  CHECK(g.outgoing(missing).empty());
  CHECK(g.incoming(missing).empty());
  CHECK(g.edgesOfType(missing, EdgeType::kDependency).empty());
  CHECK(g.incomingOfType(missing, EdgeType::kDependency).empty());
}

TEST_CASE("ConstraintGraph rebuild and reorder preserve copied snapshots") {
  auto a = makeMod(QStringLiteral("mod.a"));
  auto b = makeMod(QStringLiteral("mod.b"));
  const PackageId aPid = a->packageId;
  const PackageId bPid = b->packageId;
  a->aboutRules.loadAfter.add(bPid);
  b->aboutRules.loadAfter.add(aPid);
  ConstraintGraph g;
  g.build({{aPid, a}, {bPid, b}}, {aPid, bPid}, settings());
  const auto originalCycles = g.findCycles();
  REQUIRE(originalCycles.size() == 1);
  CHECK(originalCycles.front() == QList<PackageId>{aPid, bPid});
  ConstraintGraph snapshot = g;
  const auto snapshotEdges = snapshot.outgoing(aPid);
  REQUIRE(snapshotEdges.size() == 1);

  g.updateOrder({bPid, aPid});
  const auto reorderedCycles = g.findCycles();
  REQUIRE(reorderedCycles.size() == 1);
  CHECK(reorderedCycles.front() == QList<PackageId>{bPid, aPid});
  CHECK(snapshot.findCycles() == originalCycles);
  CHECK(snapshot.pidToIndex().value(aPid) == 0);

  auto replacement = makeMod(QStringLiteral("mod.replacement"));
  const PackageId replacementPid = replacement->packageId;
  g.build({{replacementPid, replacement}}, {replacementPid}, settings());
  CHECK(g.nodes() == QSet<PackageId>{replacementPid});
  CHECK(g.outgoing(aPid).empty());
  CHECK(g.incoming(bPid).empty());
  CHECK(g.findCycles().isEmpty());
  CHECK(snapshot.findCycles() == originalCycles);
  CHECK(snapshotEdges.front().target == bPid);
  CHECK(snapshot.outgoing(aPid).size() == 1);
  CHECK(snapshot.incoming(bPid).size() == 1);
  CHECK(snapshot.nodes().contains(aPid));
  CHECK(snapshot.nodes().contains(bPid));
}

TEST_CASE("ConstraintGraph records declared targets resolved to alternatives") {
  const PackageId consumerPid(QStringLiteral("mod.consumer"));
  const PackageId primaryPid(QStringLiteral("mod.primary"));
  const PackageId alternativePid(QStringLiteral("mod.alternative"));
  auto consumer = makeMod(consumerPid.str());
  DependencyMod dependency;
  dependency.packageId = primaryPid;
  dependency.alternativePackageIds.add(alternativePid.str());
  consumer->aboutRules.dependencies.append(dependency);
  consumer->aboutRules.loadAfter.add(primaryPid.str());
  sort::CommunityRule rule;
  rule.packageId = consumerPid;
  rule.loadBefore.add(primaryPid.str());
  const sort::CommunityRules communityRules{{consumerPid, rule}};
  auto graphSettings = settings(true);
  graphSettings.use_community_rules = true;

  ConstraintGraph g;
  g.build({{consumerPid, consumer},
           {alternativePid, makeMod(alternativePid.str())}},
          {consumerPid, alternativePid}, graphSettings, &communityRules);

  const auto dependencyEdges =
      g.edgesOfType(consumerPid, EdgeType::kDependency);
  REQUIRE(dependencyEdges.size() == 1);
  CHECK(dependencyEdges.front().target == alternativePid);
  CHECK(dependencyEdges.front().originalTarget == primaryPid);

  const auto aboutLoadAfter = g.edgesOfType(consumerPid, EdgeType::kLoadAfter);
  REQUIRE(aboutLoadAfter.size() == 1);
  CHECK(aboutLoadAfter.front().target == alternativePid);
  CHECK(aboutLoadAfter.front().originalTarget == primaryPid);

  const auto communityLoadBefore =
      g.edgesOfType(consumerPid, EdgeType::kLoadBefore);
  REQUIRE(communityLoadBefore.size() == 1);
  CHECK(communityLoadBefore.front().target == alternativePid);
  CHECK(communityLoadBefore.front().originalTarget == primaryPid);

  const auto alternatives = g.edgesOfType(consumerPid, EdgeType::kAlternative);
  REQUIRE(alternatives.size() == 1);
  CHECK(alternatives.front().target == alternativePid);
  CHECK_FALSE(alternatives.front().originalTarget.has_value());

  g.build({{consumerPid, consumer},
           {primaryPid, makeMod(primaryPid.str())},
           {alternativePid, makeMod(alternativePid.str())}},
          {consumerPid, primaryPid, alternativePid}, graphSettings,
          &communityRules);
  const auto resolvedPrimary =
      g.edgesOfType(consumerPid, EdgeType::kDependency);
  REQUIRE(resolvedPrimary.size() == 1);
  CHECK(resolvedPrimary.front().target == primaryPid);
  CHECK_FALSE(resolvedPrimary.front().originalTarget.has_value());

  graphSettings.use_alternative_package_ids = false;
  g.build({{consumerPid, consumer},
           {alternativePid, makeMod(alternativePid.str())}},
          {consumerPid, alternativePid}, graphSettings, &communityRules);
  const auto unresolved = g.edgesOfType(consumerPid, EdgeType::kDependency);
  REQUIRE(unresolved.size() == 1);
  CHECK(unresolved.front().target == primaryPid);
  CHECK_FALSE(unresolved.front().originalTarget.has_value());
}

TEST_CASE("ConstraintEdge equality and hashing include the original target") {
  const PackageId source(QStringLiteral("mod.source"));
  const PackageId target(QStringLiteral("mod.target"));
  const PackageId original(QStringLiteral("mod.original"));
  const ConstraintEdge resolved{source, target, EdgeType::kDependency,
                                EdgeOrigin::kAboutXml, original};
  const ConstraintEdge plain{source, target, EdgeType::kDependency,
                             EdgeOrigin::kAboutXml, std::nullopt};
  CHECK(resolved != plain);
  CHECK(QSet<ConstraintEdge>{resolved, plain}.size() == 2);
}
