#include "core/checker/graph.hpp"

#include <algorithm>
#include <array>
#include <tuple>
#include <vector>

namespace px::modrim::checker {
namespace {

std::span<const ConstraintEdge> ofType(std::span<const ConstraintEdge> edges,
                                       EdgeType type) {
  const auto matching =
      std::ranges::equal_range(edges, type, {}, &ConstraintEdge::type);
  return {matching.begin(), matching.end()};
}

bool strLess(const PackageId& a, const PackageId& b) {
  return a.str() < b.str();
}

// Qt hashes are randomised per process, so the Tarjan traversal visits roots
// and neighbours in name order to keep the reported cycles stable from run to
// run.
QList<PackageId> sortedPids(const QSet<PackageId>& pids) {
  QList<PackageId> sorted(pids.cbegin(), pids.cend());
  std::ranges::sort(sorted, strLess);
  return sorted;
}

QHash<PackageId, PackageId> buildAltMap(
    const QHash<PackageId, AboutXmlModPtr>& activeMods) {
  QHash<PackageId, PackageId> altMap;
  for (const auto& mod : activeMods) {
    for (const DependencyMod& dep : mod->aboutRules.dependencies) {
      if (activeMods.contains(dep.packageId)) {
        continue;
      }
      for (const PackageId& alternativePid : dep.alternativePackageIds) {
        if (activeMods.contains(alternativePid)) {
          altMap.insert(dep.packageId, alternativePid);
          break;
        }
      }
    }
  }
  return altMap;
}

}  // namespace

std::span<const ConstraintEdge> ConstraintGraph::outgoing(
    const PackageId& pid) const {
  if (const auto it = m_outgoing.constFind(pid); it != m_outgoing.cend()) {
    return {it->constData(), static_cast<std::size_t>(it->size())};
  }
  return {};
}

std::span<const ConstraintEdge> ConstraintGraph::incoming(
    const PackageId& pid) const {
  if (const auto it = m_incoming.constFind(pid); it != m_incoming.cend()) {
    return {it->constData(), static_cast<std::size_t>(it->size())};
  }
  return {};
}

std::span<const ConstraintEdge> ConstraintGraph::edgesOfType(
    const PackageId& pid, EdgeType type) const {
  return ofType(outgoing(pid), type);
}

std::span<const ConstraintEdge> ConstraintGraph::incomingOfType(
    const PackageId& pid, EdgeType type) const {
  return ofType(incoming(pid), type);
}

void ConstraintGraph::build(const QHash<PackageId, AboutXmlModPtr>& activeMods,
                            const QList<PackageId>& orderedPids,
                            const sort::SortSettings& settings,
                            const sort::CommunityRules* communityRules) {
  m_outgoing.clear();
  m_incoming.clear();
  m_cycleComponents.reset();
  m_orderedPids = orderedPids;
  rebuildIndex();

  // Pre-populate nodes so mods without any edges are still tracked.
  m_nodes = QSet<PackageId>(orderedPids.cbegin(), orderedPids.cend());

  const Alternatives alternatives = settings.use_alternative_package_ids
                                        ? buildAltMap(activeMods)
                                        : Alternatives{};

  for (auto it = activeMods.cbegin(); it != activeMods.cend(); ++it) {
    addRules(it.key(), it.value()->aboutRules, EdgeOrigin::kAboutXml,
             alternatives, activeMods, settings.use_alternative_package_ids);
  }

  if (settings.use_community_rules && communityRules != nullptr &&
      !communityRules->isEmpty()) {
    for (auto it = activeMods.cbegin(); it != activeMods.cend(); ++it) {
      const auto rule = communityRules->constFind(it.key());
      if (rule == communityRules->cend()) {
        continue;
      }
      addEdges(it.key(), rule->loadAfter, EdgeType::kLoadAfter,
               EdgeOrigin::kCommunityRules, alternatives);
      addEdges(it.key(), rule->loadBefore, EdgeType::kLoadBefore,
               EdgeOrigin::kCommunityRules, alternatives);
    }
  }

  for (auto* adjacency : {&m_outgoing, &m_incoming}) {
    for (auto& edges : *adjacency) {
      std::ranges::sort(
          edges, [](const ConstraintEdge& a, const ConstraintEdge& b) {
            const QString aOriginal =
                a.originalTarget ? a.originalTarget->str() : QString();
            const QString bOriginal =
                b.originalTarget ? b.originalTarget->str() : QString();
            return std::tie(a.type, a.source.str(), a.target.str(), a.origin,
                            aOriginal) < std::tie(b.type, b.source.str(),
                                                  b.target.str(), b.origin,
                                                  bOriginal);
          });
      const auto duplicates = std::ranges::unique(edges);
      edges.erase(duplicates.begin(), duplicates.end());
    }
  }
}

void ConstraintGraph::updateOrder(const QList<PackageId>& orderedPids) {
  m_orderedPids = orderedPids;
  rebuildIndex();
}

QList<ConstraintEdge> ConstraintGraph::shortestLoadOrderPath(
    const PackageId& earlier, const PackageId& later) const {
  if (earlier == later) {
    return {};
  }

  QHash<PackageId, QList<ConstraintEdge>> adjacency;
  for (const PackageId& pid : m_nodes) {
    for (const ConstraintEdge& edge : outgoing(pid)) {
      switch (edge.type) {
        case EdgeType::kDependency:
        case EdgeType::kLoadAfter:
          adjacency[edge.target].append(edge);
          break;
        case EdgeType::kLoadBefore:
          adjacency[edge.source].append(edge);
          break;
        case EdgeType::kIncompatibility:
        case EdgeType::kAlternative:
          break;
      }
    }
  }
  for (auto& edges : adjacency) {
    std::ranges::sort(
        edges, [](const ConstraintEdge& a, const ConstraintEdge& b) {
          const QString aOriginal =
              a.originalTarget ? a.originalTarget->str() : QString();
          const QString bOriginal =
              b.originalTarget ? b.originalTarget->str() : QString();
          return std::tie(a.type, a.source.str(), a.target.str(), a.origin,
                          aOriginal) < std::tie(b.type, b.source.str(),
                                                b.target.str(), b.origin,
                                                bOriginal);
        });
  }

  struct Step {
    PackageId from;
    ConstraintEdge edge;
  };
  QHash<PackageId, Step> cameFrom;
  QSet<PackageId> visited{earlier};
  QList<PackageId> queue{earlier};
  for (qsizetype head = 0; head < queue.size(); ++head) {
    const PackageId current = queue[head];
    for (const ConstraintEdge& edge : adjacency.value(current)) {
      const PackageId next =
          edge.type == EdgeType::kLoadBefore ? edge.target : edge.source;
      if (visited.contains(next)) {
        continue;
      }
      cameFrom.insert(next, Step{current, edge});
      if (next == later) {
        QList<ConstraintEdge> path;
        for (PackageId node = later; node != earlier;) {
          const Step step = cameFrom.value(node);
          path.prepend(step.edge);
          node = step.from;
        }
        return path;
      }
      visited.insert(next);
      queue.append(next);
    }
  }
  return {};
}

void ConstraintGraph::rebuildIndex() {
  m_pidToIndex.clear();
  for (qsizetype i = 0; i < m_orderedPids.size(); ++i) {
    m_pidToIndex.insert(m_orderedPids[i], static_cast<int>(i));
  }
}

QList<QList<PackageId>> ConstraintGraph::findCycles() {
  if (!m_cycleComponents) {
    m_cycleComponents = findCycleComponents();
  }
  const auto missing = static_cast<int>(m_pidToIndex.size());
  QList<QList<PackageId>> result;
  result.reserve(m_cycleComponents->size());
  for (QList<PackageId> component : *m_cycleComponents) {
    std::ranges::stable_sort(component, {}, [&](const PackageId& member) {
      return m_pidToIndex.value(member, missing);
    });
    result.append(std::move(component));
  }
  return result;
}

QList<QList<PackageId>> ConstraintGraph::findCycleComponents() const {
  // Nodes without dependency or load-after edges are trivial components that
  // can never be part of a cycle, so they are left out of the search.
  QHash<PackageId, QList<PackageId>> adjacency;
  for (auto it = m_outgoing.cbegin(); it != m_outgoing.cend(); ++it) {
    QSet<PackageId> targets;
    for (const EdgeType type : {EdgeType::kDependency, EdgeType::kLoadAfter}) {
      for (const auto& edge : ofType(
               {it->constData(), static_cast<std::size_t>(it->size())}, type)) {
        targets.insert(edge.target);
      }
    }
    if (!targets.isEmpty()) {
      adjacency.insert(it.key(), sortedPids(targets));
    }
  }
  for (auto& neighbors : adjacency) {
    neighbors.removeIf(
        [&](const PackageId& target) { return !adjacency.contains(target); });
  }

  struct Frame {
    PackageId pid;
    const QList<PackageId>* neighbors;
    qsizetype next;
  };

  QHash<PackageId, int> indices;
  QHash<PackageId, int> lowlinks;
  std::vector<PackageId> activeStack;
  QSet<PackageId> onStack;
  QList<QList<PackageId>> components;
  int nextIndex = 0;

  for (const PackageId& root :
       sortedPids(QSet<PackageId>(adjacency.keyBegin(), adjacency.keyEnd()))) {
    if (indices.contains(root)) {
      continue;
    }

    indices.insert(root, nextIndex);
    lowlinks.insert(root, nextIndex);
    ++nextIndex;
    activeStack.push_back(root);
    onStack.insert(root);
    std::vector<Frame> dfsStack{Frame{root, &adjacency[root], 0}};

    while (!dfsStack.empty()) {
      Frame& top = dfsStack.back();
      const PackageId pid = top.pid;
      const QList<PackageId>& neighbors = *top.neighbors;

      if (top.next == neighbors.size()) {
        dfsStack.pop_back();
        if (lowlinks[pid] == indices[pid]) {
          QList<PackageId> component;
          while (true) {
            PackageId member = activeStack.back();
            activeStack.pop_back();
            onStack.remove(member);
            const bool isRoot = member == pid;
            component.append(std::move(member));
            if (isRoot) {
              break;
            }
          }
          if (component.size() > 1 || adjacency[pid].contains(pid)) {
            components.append(std::move(component));
          }
        }
        if (!dfsStack.empty()) {
          const PackageId& parent = dfsStack.back().pid;
          lowlinks[parent] = std::min(lowlinks[parent], lowlinks[pid]);
        }
        continue;
      }

      const PackageId neighbor = neighbors[top.next++];
      if (!indices.contains(neighbor)) {
        indices.insert(neighbor, nextIndex);
        lowlinks.insert(neighbor, nextIndex);
        ++nextIndex;
        activeStack.push_back(neighbor);
        onStack.insert(neighbor);
        dfsStack.push_back(Frame{neighbor, &adjacency[neighbor], 0});
      } else if (onStack.contains(neighbor) &&
                 indices[neighbor] < lowlinks[pid]) {
        lowlinks[pid] = indices[neighbor];
      }
    }
  }

  return components;
}

template <typename Targets>
void ConstraintGraph::addEdges(const PackageId& source, const Targets& targets,
                               EdgeType type, EdgeOrigin origin,
                               const Alternatives& alternatives) {
  // Look up the per-source adjacency once, not per target.
  QList<ConstraintEdge>* outEdges = nullptr;
  for (const PackageId& rawTarget : targets) {
    const PackageId target = alternatives.value(rawTarget, rawTarget);
    const std::optional<PackageId> originalTarget =
        target == rawTarget ? std::nullopt
                            : std::optional<PackageId>(rawTarget);
    if (outEdges == nullptr) {
      m_nodes.insert(source);
      outEdges = &m_outgoing[source];
    }
    m_nodes.insert(target);
    const ConstraintEdge edge{source, target, type, origin, originalTarget};
    outEdges->append(edge);
    m_incoming[target].append(edge);
  }
}

void ConstraintGraph::addRules(
    const PackageId& pid, const BaseRules& rules, EdgeOrigin origin,
    const Alternatives& alternatives,
    const QHash<PackageId, AboutXmlModPtr>& activeMods,
    bool useAlternativePackageIds) {
  for (const DependencyMod& dep : rules.dependencies) {
    Alternatives dependencyAlternatives;
    if (useAlternativePackageIds && !activeMods.contains(dep.packageId)) {
      for (const PackageId& alternativePid : dep.alternativePackageIds) {
        if (activeMods.contains(alternativePid)) {
          dependencyAlternatives.insert(dep.packageId, alternativePid);
          break;
        }
      }
    }
    addEdges(pid, std::array{dep.packageId}, EdgeType::kDependency, origin,
             dependencyAlternatives);
    addEdges(pid, dep.alternativePackageIds, EdgeType::kAlternative, origin,
             {});
  }

  addEdges(pid, rules.loadAfter, EdgeType::kLoadAfter, origin, alternatives);
  addEdges(pid, rules.loadBefore, EdgeType::kLoadBefore, origin, alternatives);
  addEdges(pid, rules.incompatibleWith, EdgeType::kIncompatibility, origin,
           alternatives);
}

}  // namespace px::modrim::checker
