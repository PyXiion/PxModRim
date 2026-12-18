#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <cstdint>
#include <memory>
#include <optional>

#include "ui/workspace_grouping.hpp"

namespace px::modrim {

namespace organizer {
class OrganizerService;
}

class CoreContext;
class ModTreeModel;

// Workspace grouping backed by the organizer plugin: virtual folders, tags,
// auto-folder rules and the workspace tree, all behind the shell-facing
// WorkspaceGroupingBridge interface.
class OrganizerGroupingBridge final : public WorkspaceGroupingBridge {
  Q_OBJECT

 public:
  OrganizerGroupingBridge(organizer::OrganizerService& service,
                          CoreContext& ctx, QObject* parent = nullptr);
  ~OrganizerGroupingBridge() override;

  bool ready() const override;
  QVariantList folderRows() const override;
  QSet<QString> folderUuids(qint64 folderId) const override;
  QSet<QString> ungroupedUuids() const override;
  QVariantList tagRows() const override;
  QVariantList tagRowsFor(const QStringList& uuids) const override;
  QSet<QString> tagUuids(qint64 tagId) const override;
  QStringList tagsForMod(const QString& uuid) const override;
  QVariantList modTagRows(const QString& uuid) const override;

  QAbstractItemModel* treeModel() const override;
  void refreshTree(const QString& text,
                   const std::optional<QSet<QString>>& visibleUuids) override;
  bool treeFiltering() const override;
  QVariantList expandedNodes() const override;
  QStringList selectedUuids() const override;
  void selectNodes(const QList<QModelIndex>& indexes,
                   const QString& mode) override;
  void selectUuids(const QStringList& uuids) override;
  QVariantMap nodeInfo(const QModelIndex& index) const override;
  bool canDrop(const QModelIndex& source,
               const QModelIndex& target) const override;
  QCoro::Task<void> dropOn(QModelIndex source, QModelIndex target) override;
  QCoro::Task<void> toggleNode(QModelIndex index) override;
  QCoro::Task<void> setAllCollapsed(bool collapsed) override;
  QCoro::Task<void> setNodeCollapsed(QModelIndex index,
                                     bool collapsed) override;
  QCoro::Task<void> setFolderExpanded(qint64 folderId, bool expanded) override;

  QVariantList folderPickerRows(const QSet<qint64>& allowed) const override;
  QString folderName(qint64 folderId) const override;
  QSet<qint64> folderMoveTargets(qint64 folderId) const override;
  QCoro::Task<void> createFolder(QString name, qint64 parentId) override;
  QCoro::Task<void> renameFolder(qint64 folderId, QString name) override;
  QCoro::Task<void> deleteFolder(qint64 folderId) override;
  QCoro::Task<void> moveFolder(qint64 folderId, qint64 parentId) override;
  QCoro::Task<void> moveToFolder(QStringList uuids, qint64 folderId) override;
  QCoro::Task<void> resetToRules(QStringList uuids) override;
  QCoro::Task<void> createFolderFrom(QString name, QStringList uuids) override;

  QCoro::Task<void> createTag(QString name, QString color) override;
  QCoro::Task<void> updateTag(qint64 tagId, QString name,
                              QString color) override;
  QCoro::Task<void> deleteTag(qint64 tagId) override;
  QCoro::Task<void> assignTag(const QStringList& uuids, qint64 tagId,
                              bool add) override;

  QVariantList ruleRows() const override;
  QVariantList ruleFolderRows() const override;
  QCoro::Task<void> saveRules(const QVariantList& rows) override;
  QCoro::Task<int> addStandardRules() override;
  QVariantMap previewRules(const QVariantList& rows) const override;
  QString lastError() const override { return m_error; }

 private:
  void setError(QString message = {});
  void refreshDiagnostics();
  QStringList packageIdsOf(const QStringList& uuids) const;
  ModTreeModel* ensureTree();
  QCoro::Task<void> place(QStringList packageIds, qint64 folderId);
  QCoro::Task<void> applyFolderToggle(qint64 folderId, bool recursive);

  organizer::OrganizerService& m_service;
  CoreContext& m_ctx;
  std::unique_ptr<ModTreeModel> m_tree;
  QString m_error;
  std::uint64_t m_changedId = 0;
  std::uint64_t m_modsId = 0;
  std::uint64_t m_activeId = 0;
  std::uint64_t m_diagnosticsId = 0;
};

}  // namespace px::modrim
