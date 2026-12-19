#pragma once

#include <QHash>
#include <QList>
#include <cstdint>
#include <memory>

#include "core/checker/graph.hpp"
#include "core/checker/models.hpp"
#include "core/profiler.hpp"
#include "core/sort/config.hpp"
#include "core/sort/models.hpp"
#include "core/sort/tiers.hpp"

namespace px::modrim::checker {

struct TopologicalSortResult {
  QList<PackageId> order;
  sort::SortAnalysis analysis;
};

// Orders active mods by tier, then by dependencies and load-order constraints,
// breaking ties by the tier config priority and then by package id. Mods caught
// in a cycle are appended at the end of their tier in the same key order. The
// analysis records the winning tier assignment of every sorted mod.
TopologicalSortResult topologicalSortWithAnalysis(
    const QHash<PackageId, std::shared_ptr<AboutXmlMod>>& activeMods,
    const ConstraintGraph& graph, const sort::SortSettings& settings,
    const sort::CommunityRules* communityRules = nullptr,
    Profiler* timer = nullptr);

// Same ordering without the analysis.
QList<PackageId> topologicalSort(
    const QHash<PackageId, std::shared_ptr<AboutXmlMod>>& activeMods,
    const ConstraintGraph& graph, const sort::SortSettings& settings,
    const sort::CommunityRules* communityRules = nullptr,
    Profiler* timer = nullptr);

// Why `earlier` sorts before `later`. Tiers decide first; inside one tier a
// cycle fallback overrides constraints, then the shortest load-order chain,
// then the tier config priority and package id key.
enum class OrderExplanationKind : std::uint8_t {
  kTierDifference,
  kCycleFallback,
  kConstraintChain,
  kTieBreak,
  kUnrelated,
};

struct OrderExplanation {
  OrderExplanationKind kind = OrderExplanationKind::kUnrelated;
  sort::TierAssignment earlier;
  sort::TierAssignment later;
  sort::SortKey earlierKey;
  sort::SortKey laterKey;
  // Shortest constraint chain from `earlier` to `later`, when one exists.
  QList<ConstraintEdge> chain;
  // Whether the recorded order puts `earlier` before `later`.
  bool earlierBeforeLater = false;
};

// Missing assignments (a package id outside the analysis) yield
// `OrderExplanationKind::kUnrelated`.
OrderExplanation explainOrder(const ConstraintGraph& graph,
                              const PackageId& earlier, const PackageId& later,
                              const sort::SortAnalysis& analysis);

}  // namespace px::modrim::checker
