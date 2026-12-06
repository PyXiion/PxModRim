#include "ui/plugins/organizer/grouping_bridge.hpp"

#include <QVariantMap>
#include <algorithm>
#include <utility>
#include <vector>

#include <spdlog/spdlog.h>

#include "core/context.hpp"
#include "core/mod_service.hpp"
#include "core/organizer/resolve.hpp"
#include "core/organizer/service.hpp"

namespace px::modrim {
namespace {
using namespace organizer;

constexpr qint64 kUnfiledId = -1;

// Tags sorted the way the organizer shows them.
std::vector<Tag> sortedTags(const OrganizerState& state) {
  std::vector<Tag> tags(state.tags.cbegin(), state.tags.cend());
  std::ranges::sort(tags, [](const Tag& a, const Tag& b) {
    return std::pair(a.name.toCaseFolded(), a.id) <
           std::pair(b.name.toCaseFolded(), b.id);
  });
  return tags;
}

void addRows(const FolderNode& node, QVariantList& rows) {
  for (const FolderNode& child : node.children) {
    rows.append(QVariantMap{
        {QStringLiteral("id"), child.folder.id},
        {QStringLiteral("name"), child.folder.name},
        {QStringLiteral("depth"), child.depth},
        {QStringLiteral("count"), child.total},
        {QStringLiteral("expanded"), !child.folder.collapsed},
    });
    addRows(child, rows);
  }
}

QSet<QString> uuidsOf(const QList<ModLeaf>& leaves) {
  QSet<QString> uuids;
  uuids.reserve(leaves.size());
  for (const ModLeaf& leaf : leaves) uuids.insert(leaf.uuid);
  return uuids;
}

// Tag names on the mod with `pid`. Package ids are lowercase keys.
QStringList tagNames(const OrganizerState& state, QSet<qint64> ids) {
  std::vector<Tag> tags;
  for (const Tag& tag : sortedTags(state))
    if (ids.contains(tag.id)) tags.push_back(tag);
  QStringList names;
  names.reserve(static_cast<qsizetype>(tags.size()));
  for (const Tag& tag : tags) names.append(tag.name);
  return names;
}

std::optional<QString> packageIdOf(const QHash<QString, ListedModPtr>& mods,
                                   const QString& uuid) {
  const auto it = mods.constFind(uuid);
  return it == mods.cend() ? std::nullopt : modPackageId(**it);
}
}  // namespace

OrganizerGroupingBridge::OrganizerGroupingBridge(
    organizer::OrganizerService& service, CoreContext& ctx, QObject* parent)
    : WorkspaceGroupingBridge(parent), m_service(service), m_ctx(ctx) {
  m_changedId = m_service.changed.connect(
      [this](const std::monostate&) { emit groupingChanged(); });
  m_modsId = m_ctx.modService().modsChanged.connect(
      [this](const std::monostate&) { emit groupingChanged(); });
  m_activeId = m_ctx.activeStateChanged().connect(
      [this](const QStringList&) { emit groupingChanged(); });
}

OrganizerGroupingBridge::~OrganizerGroupingBridge() {
  m_service.changed.disconnect(m_changedId);
  m_ctx.modService().modsChanged.disconnect(m_modsId);
  m_ctx.activeStateChanged().disconnect(m_activeId);
}

bool OrganizerGroupingBridge::ready() const { return m_service.ready(); }

QVariantList OrganizerGroupingBridge::folderRows() const {
  QVariantList rows;
  if (!m_service.ready()) return rows;
  addRows(m_service.tree(), rows);
  return rows;
}

QSet<QString> OrganizerGroupingBridge::folderUuids(qint64 folderId) const {
  if (!m_service.ready()) return {};
  if (folderId == kUnfiledId) return ungroupedUuids();
  const auto uuids = m_service.folderModUuids(folderId, true);
  if (!uuids) return {};
  return QSet<QString>(uuids->cbegin(), uuids->cend());
}

QSet<QString> OrganizerGroupingBridge::ungroupedUuids() const {
  if (!m_service.ready()) return {};
  // The root node's direct mods are exactly the unfiled ones.
  return uuidsOf(m_service.tree().mods);
}

QVariantList OrganizerGroupingBridge::tagRows() const {
  QVariantList rows;
  if (!m_service.ready()) return rows;
  const auto& state = m_service.state();
  // Count only discovered mods, matching tagUuids() and the core sidebar: a
  // package id left in the database by a removed mod has no row to filter.
  QHash<qint64, int> counts;
  const auto& mods = m_ctx.allMods();
  for (auto it = mods.cbegin(); it != mods.cend(); ++it) {
    const auto pid = modPackageId(**it);
    if (!pid) continue;
    for (const qint64 tagId : state.modTags.value(*pid)) counts[tagId] += 1;
  }
  for (const Tag& tag : sortedTags(state)) {
    rows.append(QVariantMap{
        {QStringLiteral("id"), tag.id},
        {QStringLiteral("name"), tag.name},
        {QStringLiteral("color"), tag.color},
        {QStringLiteral("count"), counts.value(tag.id)},
    });
  }
  return rows;
}

QSet<QString> OrganizerGroupingBridge::tagUuids(qint64 tagId) const {
  QSet<QString> uuids;
  if (!m_service.ready()) return uuids;
  const auto& mods = m_ctx.allMods();
  for (auto it = mods.cbegin(); it != mods.cend(); ++it) {
    const auto pid = modPackageId(**it);
    if (pid && m_service.state().modTags.value(*pid).contains(tagId))
      uuids.insert(it.key());
  }
  return uuids;
}

QStringList OrganizerGroupingBridge::tagsForMod(const QString& uuid) const {
  if (!m_service.ready()) return {};
  const auto pid = packageIdOf(m_ctx.allMods(), uuid);
  if (!pid) return {};
  return tagNames(m_service.state(), m_service.state().modTags.value(*pid));
}

QVariantList OrganizerGroupingBridge::modTagRows(const QString& uuid) const {
  QVariantList rows;
  if (!m_service.ready()) return rows;
  const auto pid = packageIdOf(m_ctx.allMods(), uuid);
  if (!pid) return rows;
  const auto& state = m_service.state();
  const auto ids = state.modTags.value(*pid);
  for (const Tag& tag : sortedTags(state))
    if (ids.contains(tag.id))
      rows.append(QVariantMap{{QStringLiteral("id"), tag.id},
                              {QStringLiteral("name"), tag.name},
                              {QStringLiteral("color"), tag.color}});
  return rows;
}

QCoro::Task<void> OrganizerGroupingBridge::moveToFolder(QStringList uuids,
                                                        qint64 folderId) {
  if (!m_service.ready()) co_return;
  QStringList packageIds;
  packageIds.reserve(uuids.size());
  const auto& mods = m_ctx.allMods();
  for (const QString& uuid : uuids) {
    const auto pid = packageIdOf(mods, uuid);
    if (pid) packageIds.append(*pid);
  }
  Result<void> moved;
  if (folderId == kUnfiledId) {
    moved = co_await m_service.ungroup(std::move(packageIds));
  } else {
    moved = co_await m_service.place(std::move(packageIds), folderId);
  }
  if (!moved)
    spdlog::error("Cannot move mods: {}", moved.error().message.toStdString());
}

QCoro::Task<void> OrganizerGroupingBridge::setFolderExpanded(qint64 folderId,
                                                             bool expanded) {
  if (!m_service.ready()) co_return;
  if (auto result = co_await m_service.setCollapsed(folderId, !expanded);
      !result)
    spdlog::error("Cannot toggle folder: {}",
                  result.error().message.toStdString());
}

}  // namespace px::modrim
