#include "ui/plugins/organizer/grouping_bridge.hpp"

#include <QHash>
#include <QVariantMap>
#include <algorithm>
#include <utility>
#include <vector>

#include <spdlog/spdlog.h>

#include "core/context.hpp"
#include "core/mod_service.hpp"
#include "core/organizer/resolve.hpp"
#include "core/organizer/service.hpp"
#include "core/services/activation_service.hpp"
#include "core/services/diagnostics_service.hpp"
#include "ui/plugins/organizer/tree_model.hpp"

namespace px::modrim {
namespace {

using namespace organizer;

// FolderPickerDialog and the workspace use -1 for the unfiled root.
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
  m_diagnosticsId =
      m_ctx.diagnosticsService().diagnosticsSummaryChanged.connect(
          [this](const auto&) { refreshDiagnostics(); });
}

OrganizerGroupingBridge::~OrganizerGroupingBridge() {
  m_service.changed.disconnect(m_changedId);
  m_ctx.modService().modsChanged.disconnect(m_modsId);
  m_ctx.activeStateChanged().disconnect(m_activeId);
  m_ctx.diagnosticsService().diagnosticsSummaryChanged.disconnect(
      m_diagnosticsId);
}

void OrganizerGroupingBridge::refreshDiagnostics() {
  if (m_tree) m_tree->refreshDiagnostics();
}

// ── Folders & tags ──────────────────────────────────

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

QVariantList OrganizerGroupingBridge::tagRowsFor(
    const QStringList& uuids) const {
  QVariantList rows;
  if (!m_service.ready()) return rows;
  const auto& state = m_service.state();
  QList<QSet<qint64>> perMod;
  perMod.reserve(uuids.size());
  for (const QString& uuid : uuids) {
    const auto pid = packageIdOf(m_ctx.allMods(), uuid);
    perMod.append(pid ? state.modTags.value(*pid) : QSet<qint64>{});
  }
  for (const Tag& tag : sortedTags(state)) {
    int matched = 0;
    for (const auto& ids : perMod)
      if (ids.contains(tag.id)) ++matched;
    const int checkState =
        matched > 0 && matched < uuids.size() ? 2 : int(matched > 0);
    rows.append(QVariantMap{{QStringLiteral("id"), tag.id},
                            {QStringLiteral("name"), tag.name},
                            {QStringLiteral("color"), tag.color},
                            {QStringLiteral("checkState"), checkState}});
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

// ── Tree ────────────────────────────────────────────

ModTreeModel* OrganizerGroupingBridge::ensureTree() {
  if (m_tree) return m_tree.get();
  auto& diagnostics = m_ctx.diagnosticsService();
  m_tree = std::make_unique<ModTreeModel>([&diagnostics](const QString& uuid) {
    return diagnostics.summaryFor(uuid);
  });
  return m_tree.get();
}

QAbstractItemModel* OrganizerGroupingBridge::treeModel() const {
  return m_tree.get();
}

void OrganizerGroupingBridge::refreshTree(
    const QString& text, const std::optional<QSet<QString>>& visibleUuids) {
  if (!m_service.ready()) return;
  TreeQuery query;
  query.text = text;
  query.visibleUuids = visibleUuids;
  const bool filtering = !query.isEmpty();
  auto* model = ensureTree();
  model->setTree(m_service.tree(query), m_ctx.allMods(),
                 m_ctx.modService().providerColors(), filtering,
                 m_service.state().tags, m_ctx.activeUuids());
}

bool OrganizerGroupingBridge::treeFiltering() const {
  return m_tree && m_tree->filtering();
}

QVariantList OrganizerGroupingBridge::expandedNodes() const {
  QVariantList rows;
  if (!m_tree) return rows;
  for (const auto& index : m_tree->expandedIndexes())
    rows.append(QVariant::fromValue(index));
  return rows;
}

QStringList OrganizerGroupingBridge::selectedUuids() const {
  QStringList uuids;
  if (!m_tree) return uuids;
  for (const auto* node : m_tree->selectedNodes())
    if (node->leaf) uuids.append(node->leaf->uuid);
  return uuids;
}

void OrganizerGroupingBridge::selectNodes(const QList<QModelIndex>& indexes,
                                          const QString& mode) {
  if (m_tree) m_tree->select(indexes, mode);
}

void OrganizerGroupingBridge::selectUuids(const QStringList& uuids) {
  if (!m_tree) return;
  QList<QModelIndex> indexes;
  indexes.reserve(uuids.size());
  for (const QString& uuid : uuids) {
    const auto index = m_tree->indexForUuid(uuid);
    if (index.isValid()) indexes.append(index);
  }
  m_tree->select(indexes);
}

QVariantMap OrganizerGroupingBridge::nodeInfo(const QModelIndex& index) const {
  QVariantMap info;
  if (!m_tree) return info;
  const auto* node = m_tree->nodeAt(index);
  if (!node) return info;
  QStringList uuids;
  bool placeable = true;
  QStringList manual;
  if (node->leaf) {
    uuids.append(node->leaf->uuid);
    placeable = node->leaf->packageId.has_value();
    if (placeable && node->leaf->placement == Placement::kManual &&
        node->leaf->packageId)
      manual.append(*node->leaf->packageId);
    if (m_tree->isSelected(index)) {
      for (const auto* selected : m_tree->selectedNodes()) {
        if (!selected->leaf) continue;
        uuids.append(selected->leaf->uuid);
        placeable &= selected->leaf->packageId.has_value();
        if (placeable && selected->leaf->placement == Placement::kManual)
          manual.append(*selected->leaf->packageId);
      }
    }
  } else if (node->kind == QStringLiteral("folder")) {
    if (const auto ids = m_service.folderModUuids(node->folderId(), true))
      uuids = *ids;
  }
  info.insert(QStringLiteral("kind"), node->kind);
  info.insert(QStringLiteral("name"), node->leaf ? node->leaf->name
                                      : node->folder
                                          ? node->folder->folder.name
                                          : QStringLiteral("Ungrouped"));
  info.insert(QStringLiteral("folderId"), node->folderId());
  info.insert(QStringLiteral("depth"), node->folder ? node->folder->depth : 0);
  info.insert(QStringLiteral("canPlace"), placeable && !uuids.isEmpty());
  info.insert(QStringLiteral("manual"), manual);
  info.insert(QStringLiteral("uuids"), uuids);
  return info;
}

bool OrganizerGroupingBridge::canDrop(const QModelIndex& source,
                                      const QModelIndex& target) const {
  if (!m_tree) return false;
  const auto* src = m_tree->nodeAt(source);
  const auto* dst = m_tree->nodeAt(target);
  if (!src || !dst || !dst->isContainer() || src == dst) return false;
  if (src->leaf) {
    if (!m_tree->isSelected(source)) return src->leaf->packageId.has_value();
    bool any = false;
    for (const auto* node : m_tree->selectedNodes()) {
      if (!node->leaf) continue;
      any = true;
      if (!node->leaf->packageId) return false;
    }
    return any;
  }
  if (src->kind == QStringLiteral("folder")) {
    const auto targets = m_service.folderMoveTargets(src->folderId());
    return targets && targets->contains(dst->folderId());
  }
  return false;
}

QCoro::Task<void> OrganizerGroupingBridge::dropOn(QModelIndex source,
                                                  QModelIndex target) {
  if (!canDrop(source, target)) co_return;
  const auto* src = m_tree->nodeAt(source);
  const auto* dst = m_tree->nodeAt(target);
  const qint64 destination = dst->folderId();
  if (src->kind == QStringLiteral("folder")) {
    const auto result =
        co_await m_service.moveFolder(src->folderId(), destination);
    if (!result) setError(result.error().message);
    co_return;
  }
  QStringList pids;
  if (m_tree->isSelected(source)) {
    for (const auto* node : m_tree->selectedNodes())
      if (node->leaf && node->leaf->packageId)
        pids.append(*node->leaf->packageId);
  } else if (src->leaf->packageId) {
    pids.append(*src->leaf->packageId);
  }
  co_await place(std::move(pids), destination);
}

QCoro::Task<void> OrganizerGroupingBridge::toggleNode(QModelIndex index) {
  if (!m_tree) co_return;
  const auto* node = m_tree->nodeAt(index);
  if (!node) co_return;
  if (node->leaf) {
    const QStringList uuids{node->leaf->uuid};
    if (m_ctx.activeUuids().contains(node->leaf->uuid))
      m_ctx.activation().apply({}, uuids);
    else
      m_ctx.activation().apply(uuids, {});
    co_return;
  }
  if (!node->isContainer()) co_return;
  co_await applyFolderToggle(node->folderId(),
                             node->kind != QStringLiteral("ungrouped"));
}

QCoro::Task<void> OrganizerGroupingBridge::applyFolderToggle(qint64 folderId,
                                                             bool recursive) {
  const auto change = m_service.folderToggle(folderId, recursive);
  if (!change) {
    setError(change.error().message);
    co_return;
  }
  if (!change->enable.isEmpty() || !change->disable.isEmpty())
    m_ctx.activation().apply(change->enable, change->disable);
  co_return;
}

QCoro::Task<void> OrganizerGroupingBridge::setAllCollapsed(bool collapsed) {
  const auto result = co_await m_service.setAllCollapsed(collapsed);
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::setNodeCollapsed(QModelIndex index,
                                                            bool collapsed) {
  if (!m_tree) co_return;
  const auto* node = m_tree->nodeAt(index);
  if (!node || !node->isContainer() || m_tree->filtering()) co_return;
  co_await setFolderExpanded(node->folderId(), !collapsed);
}

QCoro::Task<void> OrganizerGroupingBridge::setFolderExpanded(qint64 folderId,
                                                             bool expanded) {
  if (!m_service.ready()) co_return;
  const auto result = co_await m_service.setCollapsed(folderId, !expanded);
  if (!result)
    spdlog::error("Cannot toggle folder: {}",
                  result.error().message.toStdString());
}

// ── Folders ─────────────────────────────────────────

QVariantList OrganizerGroupingBridge::folderPickerRows(
    const QSet<qint64>& allowed) const {
  QVariantList rows;
  if (!m_service.ready()) return rows;
  rows.append(QVariantMap{
      {QStringLiteral("id"), kUnfiledId},
      {QStringLiteral("name"), QStringLiteral("Ungrouped (top level)")},
      {QStringLiteral("depth"), 0},
      {QStringLiteral("disabled"),
       !allowed.contains(kUnfiledId) && !allowed.contains(kRootId)},
  });
  const auto add = [&](const FolderNode& node, auto&& self) -> void {
    rows.append(QVariantMap{
        {QStringLiteral("id"), node.folder.id},
        {QStringLiteral("name"), node.folder.name},
        {QStringLiteral("depth"), node.depth},
        {QStringLiteral("disabled"), !allowed.contains(node.folder.id)},
    });
    for (const auto& child : node.children) self(child, self);
  };
  for (const auto& node : m_service.tree().children) add(node, add);
  return rows;
}

QString OrganizerGroupingBridge::folderName(qint64 folderId) const {
  if (!m_service.ready()) return {};
  return m_service.state().folders.value(folderId).name;
}

QSet<qint64> OrganizerGroupingBridge::folderMoveTargets(qint64 folderId) const {
  if (!m_service.ready()) return {};
  const auto targets = m_service.folderMoveTargets(folderId);
  return targets ? *targets : QSet<qint64>{};
}

QCoro::Task<void> OrganizerGroupingBridge::createFolder(QString name,
                                                        qint64 parentId) {
  const auto result = co_await m_service.createFolder(
      std::move(name), parentId == kUnfiledId ? kRootId : parentId);
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::renameFolder(qint64 folderId,
                                                        QString name) {
  const auto result =
      co_await m_service.renameFolder(folderId, std::move(name));
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::deleteFolder(qint64 folderId) {
  const auto result = co_await m_service.deleteFolder(folderId);
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::moveFolder(qint64 folderId,
                                                      qint64 parentId) {
  const auto result = co_await m_service.moveFolder(
      folderId, parentId == kUnfiledId ? kRootId : parentId);
  if (!result) setError(result.error().message);
}

QStringList OrganizerGroupingBridge::packageIdsOf(
    const QStringList& uuids) const {
  QStringList pids;
  pids.reserve(uuids.size());
  const auto& mods = m_ctx.allMods();
  for (const QString& uuid : uuids) {
    const auto pid = packageIdOf(mods, uuid);
    if (pid) pids.append(*pid);
  }
  return pids;
}

QCoro::Task<void> OrganizerGroupingBridge::place(QStringList packageIds,
                                                 qint64 folderId) {
  Result<void> result = folderId == kUnfiledId
                            ? co_await m_service.ungroup(packageIds)
                            : co_await m_service.place(packageIds, folderId);
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::moveToFolder(QStringList uuids,
                                                        qint64 folderId) {
  if (!m_service.ready()) co_return;
  co_await place(packageIdsOf(uuids), folderId);
}

QCoro::Task<void> OrganizerGroupingBridge::resetToRules(QStringList uuids) {
  if (!m_service.ready()) co_return;
  const auto result = co_await m_service.resetToRules(packageIdsOf(uuids));
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::createFolderFrom(QString name,
                                                            QStringList uuids) {
  if (!m_service.ready()) co_return;
  const auto result =
      co_await m_service.createFolderFrom(std::move(name), packageIdsOf(uuids));
  if (!result) setError(result.error().message);
}

// ── Tags ────────────────────────────────────────────

QCoro::Task<void> OrganizerGroupingBridge::createTag(QString name,
                                                     QString color) {
  const auto result =
      co_await m_service.createTag(std::move(name), std::move(color));
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::updateTag(qint64 tagId, QString name,
                                                     QString color) {
  const auto result =
      co_await m_service.updateTag(tagId, std::move(name), std::move(color));
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::deleteTag(qint64 tagId) {
  const auto result = co_await m_service.deleteTag(tagId);
  if (!result) setError(result.error().message);
}

QCoro::Task<void> OrganizerGroupingBridge::assignTag(const QStringList& uuids,
                                                     qint64 tagId, bool add) {
  const auto result = co_await m_service.setModTags(
      packageIdsOf(uuids), add ? QSet<qint64>{tagId} : QSet<qint64>{},
      add ? QSet<qint64>{} : QSet<qint64>{tagId});
  if (!result) setError(result.error().message);
}

// ── Rules ───────────────────────────────────────────

QVariantList OrganizerGroupingBridge::ruleRows() const {
  QVariantList rows;
  if (!m_service.ready()) return rows;
  for (const auto& rule : m_service.state().rules)
    rows.append(QVariantMap{
        {QStringLiteral("field"), QString(ruleFieldName(rule.field))},
        {QStringLiteral("op"), QString(ruleOpName(rule.op))},
        {QStringLiteral("pattern"), rule.pattern},
        {QStringLiteral("folder_id"), rule.folderId}});
  return rows;
}

QVariantList OrganizerGroupingBridge::ruleFolderRows() const {
  QVariantList rows;
  if (!m_service.ready()) return rows;
  const auto& folders = m_service.state().folders;
  QList<QPair<QString, qint64>> paths;
  paths.reserve(folders.size());
  for (const auto& folder : folders) {
    if (folder.id == kRootId) continue;
    QStringList names;
    qint64 id = folder.id;
    while (id != kRootId) {
      const auto& ancestor = *folders.constFind(id);
      names.prepend(ancestor.name);
      id = *ancestor.parentId;
    }
    paths.append({names.join(QStringLiteral(" / ")), folder.id});
  }
  std::ranges::sort(paths, [](const auto& a, const auto& b) {
    return QString::compare(a.first, b.first, Qt::CaseInsensitive) < 0;
  });
  rows.reserve(paths.size());
  for (const auto& [name, id] : paths)
    rows.append(QVariantMap{{QStringLiteral("id"), id},
                            {QStringLiteral("name"), name}});
  return rows;
}

QCoro::Task<void> OrganizerGroupingBridge::saveRules(const QVariantList& rows) {
  QList<RuleSpec> specs;
  specs.reserve(rows.size());
  for (const auto& value : rows) {
    const auto row = value.toMap();
    const auto field =
        parseRuleField(row.value(QStringLiteral("field")).toString());
    const auto op = parseRuleOp(row.value(QStringLiteral("op")).toString());
    if (!field || !op) {
      setError(QStringLiteral("Invalid rule field or operator"));
      co_return;
    }
    specs.append(RuleSpec{*field, *op,
                          row.value(QStringLiteral("pattern")).toString(),
                          row.value(QStringLiteral("folder_id")).toLongLong()});
  }
  const auto result = co_await m_service.setRules(std::move(specs));
  if (!result) {
    setError(result.error().message);
    co_return;
  }
  setError();
  emit rulesChanged();
}

QCoro::Task<int> OrganizerGroupingBridge::addStandardRules() {
  const auto result = co_await m_service.addStandardRules();
  if (!result) {
    setError(result.error().message);
    co_return 0;
  }
  setError();
  emit rulesChanged();
  co_return *result;
}

QVariantMap OrganizerGroupingBridge::previewRules(
    const QVariantList& rows) const {
  QVariantMap result;
  result.insert(QStringLiteral("available"), m_service.ready());
  if (!m_service.ready()) return result;
  QList<RuleSpec> specs;
  specs.reserve(rows.size());
  for (const auto& value : rows) {
    const auto row = value.toMap();
    const auto field =
        parseRuleField(row.value(QStringLiteral("field")).toString());
    const auto op = parseRuleOp(row.value(QStringLiteral("op")).toString());
    if (!field || !op) {
      result.insert(QStringLiteral("error"),
                    QStringLiteral("Invalid rule field or operator"));
      return result;
    }
    specs.append(RuleSpec{*field, *op,
                          row.value(QStringLiteral("pattern")).toString(),
                          row.value(QStringLiteral("folder_id")).toLongLong()});
  }
  const auto preview =
      previewRuleMatches(m_service.state(), m_ctx.allMods(), specs);
  QVariantList counts;
  counts.reserve(preview.counts.size());
  for (const int count : preview.counts) counts.append(count);
  result.insert(QStringLiteral("counts"), counts);
  result.insert(QStringLiteral("assignable"), preview.assignable);
  return result;
}

void OrganizerGroupingBridge::setError(QString message) {
  if (m_error == message) return;
  m_error = std::move(message);
  if (!m_error.isEmpty()) spdlog::warn("organizer: {}", m_error.toStdString());
  emit rulesChanged();
}

}  // namespace px::modrim
