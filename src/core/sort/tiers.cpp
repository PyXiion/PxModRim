#include "core/sort/tiers.hpp"

#include <algorithm>
#include <vector>

namespace px::modrim::sort {

namespace {

bool strLess(const PackageId& a, const PackageId& b) {
  return a.str() < b.str();
}

QList<PackageId> sortedPids(const QSet<PackageId>& pids) {
  QList<PackageId> sorted(pids.cbegin(), pids.cend());
  std::ranges::sort(sorted, strLess);
  return sorted;
}

// Position of each package id in the tier config, so the user's explicit picks
// sort first.
QHash<PackageId, int> buildConfigPriority(const TierConfig& tierConfig) {
  QHash<PackageId, int> priority;
  for (std::size_t i = 0; i < tierConfig.tier_0.size(); ++i) {
    priority.insert(tierConfig.tier_0[i], static_cast<int>(i));
  }
  // Tier 1 and tier 3 only fill in ids that tier 0 did not already place, and
  // they are numbered after the earlier lists.
  int base = static_cast<int>(tierConfig.tier_0.size());
  for (const auto* list : {&tierConfig.tier_1, &tierConfig.tier_3}) {
    for (std::size_t i = 0; i < list->size(); ++i) {
      const PackageId& pid = (*list)[i];
      if (!priority.contains(pid)) {
        priority.insert(pid, base + static_cast<int>(i));
      }
    }
    base += static_cast<int>(list->size());
  }
  return priority;
}

// Marks every canonical id reachable from `roots`, including the roots
// themselves, with `tier`. The first canonical root that reaches an id wins,
// so the anchor names the direct dependent that pulled or pushed it.
void applyClosure(QHash<PackageId, TierAssignment>& assignments,
                  const QSet<PackageId>& canonical,
                  const QSet<PackageId>& roots, const PackageGraph& graph,
                  Tier tier, TierReason rootReason, TierReason propagatedReason,
                  bool onlyFromTier2) {
  struct Pending {
    PackageId pid;
    std::optional<PackageId> anchor;
  };

  QSet<PackageId> visited;
  std::vector<Pending> queue;
  for (const PackageId& root : sortedPids(roots)) {
    if (canonical.contains(root)) {
      visited.insert(root);
      queue.push_back(Pending{root, std::nullopt});
    }
  }

  for (std::size_t head = 0; head < queue.size(); ++head) {
    // By value: push_back below may reallocate and invalidate a reference.
    const Pending item = queue[head];
    if (auto it = assignments.find(item.pid); it != assignments.end()) {
      if (!onlyFromTier2 || it->tier == Tier::kTier2) {
        it->tier = tier;
        it->reason = item.anchor ? propagatedReason : rootReason;
        it->anchor = item.anchor;
      }
    }
    for (const PackageId& next : graph.value(item.pid)) {
      if (!visited.contains(next)) {
        visited.insert(next);
        queue.push_back(Pending{next, item.pid});
      }
    }
  }
}

}  // namespace

SortAnalysis analyzeTiers(const QSet<PackageId>& canonicalIds,
                          const PackageGraph& deps, const PackageGraph& revDeps,
                          const QSet<PackageId>& loadFirst,
                          const QSet<PackageId>& loadLast,
                          const TierConfig& tierConfig) {
  SortAnalysis analysis;
  if (canonicalIds.isEmpty()) {
    return analysis;
  }

  const QHash<PackageId, int> configPriority = buildConfigPriority(tierConfig);
  analysis.assignments.reserve(canonicalIds.size());
  analysis.keys.reserve(canonicalIds.size());
  for (const PackageId& pid : canonicalIds) {
    analysis.assignments.insert(
        pid, TierAssignment{Tier::kTier2, TierReason::kDefault, std::nullopt});
    analysis.keys.insert(
        pid, SortKey{configPriority.value(
                         pid, static_cast<int>(configPriority.size())),
                     pid});
  }

  // Tier 3 is the bottom of the load order, so dependents of late mods also
  // sink there. Explicit config wins the reason when both mark the same mod.
  applyClosure(analysis.assignments, canonicalIds, loadLast, revDeps,
               Tier::kTier3, TierReason::kCommunityLoadLast,
               TierReason::kPushedByDependent, false);
  const QSet<PackageId> tier3Config(tierConfig.tier_3.cbegin(),
                                    tierConfig.tier_3.cend());
  applyClosure(analysis.assignments, canonicalIds, tier3Config, revDeps,
               Tier::kTier3, TierReason::kTierConfig,
               TierReason::kPushedByDependent, false);

  // Tier 0 is assigned after tier 3, so a configured tier-0 mod wins over a
  // tier-3 mark.
  const QSet<PackageId> tier0Config(tierConfig.tier_0.cbegin(),
                                    tierConfig.tier_0.cend());
  applyClosure(analysis.assignments, canonicalIds, tier0Config, deps,
               Tier::kTier0, TierReason::kTierConfig,
               TierReason::kPulledByDependency, false);

  // Only tier-2 mods move up: a tier-0 or tier-3 mark is never overridden here.
  const QSet<PackageId> tier1Config(tierConfig.tier_1.cbegin(),
                                    tierConfig.tier_1.cend());
  applyClosure(analysis.assignments, canonicalIds, tier1Config, deps,
               Tier::kTier1, TierReason::kTierConfig,
               TierReason::kPulledByDependency, true);
  applyClosure(analysis.assignments, canonicalIds, loadFirst, deps,
               Tier::kTier1, TierReason::kCommunityLoadFirst,
               TierReason::kPulledByDependency, true);

  return analysis;
}

QHash<PackageId, Tier> assignTiers(const QSet<PackageId>& canonicalIds,
                                   const PackageGraph& deps,
                                   const PackageGraph& revDeps,
                                   const QSet<PackageId>& loadFirst,
                                   const QSet<PackageId>& loadLast,
                                   const TierConfig& tierConfig) {
  const SortAnalysis analysis = analyzeTiers(canonicalIds, deps, revDeps,
                                             loadFirst, loadLast, tierConfig);
  QHash<PackageId, Tier> tiers;
  tiers.reserve(analysis.assignments.size());
  for (auto it = analysis.assignments.cbegin();
       it != analysis.assignments.cend(); ++it) {
    tiers.insert(it.key(), it.value().tier);
  }
  return tiers;
}

}  // namespace px::modrim::sort
