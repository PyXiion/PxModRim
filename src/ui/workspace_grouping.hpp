#pragma once

#include <QAbstractItemModel>
#include <QModelIndex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

#include <QCoro/QCoroTask>

namespace px::modrim {

// Optional workspace capability registered on AppContext by the UI plugin that
// owns virtual folders, tags and auto-folder rules. The shell and
// WorkspaceView.qml only see this interface, so no shell header names the
// plugin behind it.
class WorkspaceGroupingBridge : public QObject {
  Q_OBJECT

 public:
  using QObject::QObject;

  // ── Folders & tags ────────────────────────────────
  // Whether the backing store finished loading; every query below is empty
  // until then.
  virtual bool ready() const = 0;
  // Flattened folder tree in display order, root excluded. Each row is
  // {id, name, depth, count, expanded}.
  virtual QVariantList folderRows() const = 0;
  // UUIDs filed under `folderId`; -1 is the unfiled root. Folder queries are
  // recursive.
  virtual QSet<QString> folderUuids(qint64 folderId) const = 0;
  // UUIDs of mods filed in no folder.
  virtual QSet<QString> ungroupedUuids() const = 0;
  // Tags in display order; each row is {id, name, color, count}.
  virtual QVariantList tagRows() const = 0;
  // Tag rows with a check state for `uuids`: {id, name, color, checkState},
  // where 0 = none tagged, 1 = all tagged, 2 = some.
  virtual QVariantList tagRowsFor(const QStringList& uuids) const = 0;
  // UUIDs tagged with `tagId`.
  virtual QSet<QString> tagUuids(qint64 tagId) const = 0;
  // Tag names on `uuid`, in display order.
  virtual QStringList tagsForMod(const QString& uuid) const = 0;
  // {id, name, color} for each tag on `uuid`, in display order.
  virtual QVariantList modTagRows(const QString& uuid) const = 0;

  // ── Tree model ────────────────────────────────────
  // Folder/tag/mod tree for the workspace, or nullptr when unavailable. The
  // model stays owned by the bridge; roles are read by name from QML.
  virtual QAbstractItemModel* treeModel() const = 0;
  // Rebuilds the tree, keeping only `visibleUuids` when the set is non-empty
  // and matching `text` against name, package id and author.
  virtual void refreshTree(
      const QString& text,
      const std::optional<QSet<QString>>& visibleUuids) = 0;
  // Whether the last refreshTree() narrowed the tree.
  virtual bool treeFiltering() const = 0;
  virtual QVariantList expandedNodes() const = 0;
  virtual QStringList selectedUuids() const = 0;
  virtual void selectNodes(const QList<QModelIndex>& indexes,
                           const QString& mode) = 0;
  // Highlights the nodes of `uuids`, replacing the current selection.
  virtual void selectUuids(const QStringList& uuids) = 0;
  // {kind, name, folderId, depth, canPlace, manual, uuids} for a node; kind is
  // "mod", "folder" or "ungrouped".
  virtual QVariantMap nodeInfo(const QModelIndex& index) const = 0;
  virtual bool canDrop(const QModelIndex& source,
                       const QModelIndex& target) const = 0;
  virtual QCoro::Task<void> dropOn(QModelIndex source, QModelIndex target) = 0;
  virtual QCoro::Task<void> toggleNode(QModelIndex index) = 0;
  virtual QCoro::Task<void> setAllCollapsed(bool collapsed) = 0;
  virtual QCoro::Task<void> setNodeCollapsed(QModelIndex index,
                                             bool collapsed) = 0;

  // ── Folder & mod commands ─────────────────────────
  // Destination rows for FolderPickerDialog: {id, name, depth, disabled};
  // id -1 is the unfiled root, and a set with -1 allows it.
  virtual QVariantList folderPickerRows(const QSet<qint64>& allowed) const = 0;
  virtual QString folderName(qint64 folderId) const = 0;
  virtual QSet<qint64> folderMoveTargets(qint64 folderId) const = 0;
  virtual QCoro::Task<void> createFolder(QString name, qint64 parentId) = 0;
  virtual QCoro::Task<void> renameFolder(qint64 folderId, QString name) = 0;
  virtual QCoro::Task<void> deleteFolder(qint64 folderId) = 0;
  virtual QCoro::Task<void> moveFolder(qint64 folderId, qint64 parentId) = 0;
  virtual QCoro::Task<void> moveToFolder(QStringList uuids,
                                         qint64 folderId) = 0;
  virtual QCoro::Task<void> resetToRules(QStringList uuids) = 0;
  virtual QCoro::Task<void> setFolderExpanded(qint64 folderId,
                                              bool expanded) = 0;
  virtual QCoro::Task<void> createFolderFrom(QString name,
                                             QStringList uuids) = 0;

  // ── Tags ──────────────────────────────────────────
  virtual QCoro::Task<void> createTag(QString name, QString color) = 0;
  virtual QCoro::Task<void> updateTag(qint64 tagId, QString name,
                                      QString color) = 0;
  virtual QCoro::Task<void> deleteTag(qint64 tagId) = 0;
  virtual QCoro::Task<void> assignTag(const QStringList& uuids, qint64 tagId,
                                      bool add) = 0;

  // ── Auto-folder rules ─────────────────────────────
  // Rules and destinations as RuleEditor.qml rows: {field, op, pattern,
  // folder_id} and {id, name}.
  virtual QVariantList ruleRows() const = 0;
  virtual QVariantList ruleFolderRows() const = 0;
  virtual QCoro::Task<void> saveRules(const QVariantList& rows) = 0;
  virtual QCoro::Task<int> addStandardRules() = 0;
  // First-match counts for a draft rule list; {available, counts, assignable,
  // error} where `counts` is one entry per row.
  virtual QVariantMap previewRules(const QVariantList& rows) const = 0;

  // Last rejected operation, shown by the dialogs. Empty after a success.
  virtual QString lastError() const = 0;

 signals:
  // folderRows() or a membership query changed.
  void groupingChanged();
  // ruleRows(), folder rows or lastError changed.
  void rulesChanged();
  // tagRows() or mod tags changed.
  void tagsChanged();
};

}  // namespace px::modrim
