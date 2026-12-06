#pragma once

#include <QHash>
#include <QSet>
#include <cstdint>
#include <optional>

#include "core/sort/config.hpp"
#include "core/sort/models.hpp"

namespace px::modrim::sort {

// Why a mod ended up in its final tier.
enum class TierReason : std::uint8_t {
  kTierConfig,
  kCommunityLoadFirst,
  kCommunityLoadLast,
  kPulledByDependency,
  kPushedByDependent,
  kDefault,
};

struct TierAssignment {
  Tier tier = Tier::kTier2;
  TierReason reason = TierReason::kDefault;
  // For the pulled and pushed reasons: the mod whose config, community flag or
  // constraint moved this one. Null on the source mods themselves.
  std::optional<PackageId> anchor;

  bool operator==(const TierAssignment&) const = default;
};

// Tie-break inside a tier: the tier config position, then the package id.
struct SortKey {
  int priority = 0;
  PackageId pid;

  bool operator==(const SortKey&) const = default;
};

struct SortAnalysis {
  QHash<PackageId, TierAssignment> assignments;
  QHash<PackageId, SortKey> keys;
  // True when a tier contained a dependency or load-order cycle and its
  // leftovers were appended in key order instead of topologically.
  bool inCycleFallback = false;
  // The mods that were appended by that fallback.
  QSet<PackageId> cycleFallback;
};

// Per-mod winning tier with the reason and anchor of the final assignment
// pass. Ids outside `canonical_ids` are never returned.
SortAnalysis analyzeTiers(const QSet<PackageId>& canonicalIds,
                          const PackageGraph& deps, const PackageGraph& revDeps,
                          const QSet<PackageId>& loadFirst,
                          const QSet<PackageId>& loadLast,
                          const TierConfig& tierConfig);

// Assigns each canonical id to a Tier from load order and dependency
// constraints. Ids outside `canonical_ids` are never returned.
QHash<PackageId, Tier> assignTiers(const QSet<PackageId>& canonicalIds,
                                   const PackageGraph& deps,
                                   const PackageGraph& revDeps,
                                   const QSet<PackageId>& loadFirst,
                                   const QSet<PackageId>& loadLast,
                                   const TierConfig& tierConfig);

}  // namespace px::modrim::sort
