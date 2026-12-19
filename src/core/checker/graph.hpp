#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <cstdint>
#include <optional>
#include <span>

#include "core/checker/models.hpp"
#include "core/models/metadata/structures.hpp"
#include "core/sort/config.hpp"
#include "core/sort/models.hpp"

namespace px::modrim::checker {

enum class EdgeType : std::uint8_t {
  kDependency,
  kLoadAfter,
  kLoadBefore,
  kIncompatibility,
  kAlternative,
};

enum class EdgeOrigin : std::uint8_t {
  kAboutXml,
  kCommunityRules,
};

struct ConstraintEdge {
  PackageId source;
  PackageId target;
  EdgeType type;
  EdgeOrigin origin;
  // The declared package id when `target` was resolved to an active
  // alternative package id.
  std::optional<PackageId> originalTarget;

  bool operator==(const ConstraintEdge&) const = default;

  friend size_t qHash(const ConstraintEdge& edge, size_t seed = 0) noexcept {
    size_t hash =
        qHashMulti(seed, edge.source, edge.target, edge.type, edge.origin);
    if (edge.originalTarget) {
      hash = qHash(*edge.originalTarget, hash);
    }
    return hash;
  }
};

// Directed graph of mod dependencies, load-order rules and incompatibilities.
// Nodes are the ordered mods plus any package id a rule points at, whether or
// not it is active.
class ConstraintGraph {
 public:
  using Alternatives = QHash<PackageId, PackageId>;

  const QSet<PackageId>& nodes() const noexcept { return m_nodes; }

  // Non-owning views; rebuilding the graph invalidates all returned ranges.
  // Reordering leaves adjacency unchanged, including in copied snapshots.
  std::span<const ConstraintEdge> outgoing(const PackageId& pid) const;
  std::span<const ConstraintEdge> incoming(const PackageId& pid) const;
  std::span<const ConstraintEdge> edgesOfType(const PackageId& pid,
                                              EdgeType type) const;
  std::span<const ConstraintEdge> incomingOfType(const PackageId& pid,
                                                 EdgeType type) const;

  const QHash<PackageId, int>& pidToIndex() const noexcept {
    return m_pidToIndex;
  }

  // Replaces all edges. A null or empty `community_rules` means no community
  // rules.
  void build(const QHash<PackageId, AboutXmlModPtr>& activeMods,
             const QList<PackageId>& orderedPids,
             const sort::SortSettings& settings,
             const sort::CommunityRules* communityRules = nullptr);

  // Replaces the mod ordering without touching edges.
  void updateOrder(const QList<PackageId>& orderedPids);

  // Shortest chain of load-order constraints that forces `earlier` to load
  // before `later`: dependency and load-after edges are traversed
  // target -> source, load-before edges source -> target. Incompatibilities
  // and alternatives never constrain the order. Empty when unreachable.
  QList<ConstraintEdge> shortestLoadOrderPath(const PackageId& earlier,
                                              const PackageId& later) const;

  // Strongly connected components that contain a dependency or load-after
  // cycle. Members are sorted by load index. Cached until the edges change.
  QList<QList<PackageId>> findCycles();

 private:
  template <typename Targets>
  void addEdges(const PackageId& source, const Targets& targets, EdgeType type,
                EdgeOrigin origin, const Alternatives& alternatives);
  void addRules(const PackageId& pid, const BaseRules& rules, EdgeOrigin origin,
                const Alternatives& alternatives,
                const QHash<PackageId, AboutXmlModPtr>& activeMods,
                bool useAlternativePackageIds);
  void rebuildIndex();
  QList<QList<PackageId>> findCycleComponents() const;

  QHash<PackageId, QList<ConstraintEdge>> m_outgoing;
  QHash<PackageId, QList<ConstraintEdge>> m_incoming;
  QSet<PackageId> m_nodes;
  QHash<PackageId, int> m_pidToIndex;
  QList<PackageId> m_orderedPids;
  // Cycle membership depends only on edges, so it survives reorders.
  std::optional<QList<QList<PackageId>>> m_cycleComponents;
};

}  // namespace px::modrim::checker
