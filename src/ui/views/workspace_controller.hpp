#pragma once

#include <QAbstractItemModel>
#include <QHash>
#include <QMetaObject>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <cstdint>
#include <memory>

#include <QCoro/QCoroQmlTask>
#include <QCoro/QCoroTask>

#include "ui/models/mod_list_proxy_model.hpp"
#include "ui/models/workspace_filter_model.hpp"
#include "ui/panels/mod_info_controller.hpp"
#include "ui/qml_view.hpp"
#include "ui/workspace_grouping.hpp"

namespace px::modrim {

class ModListModel;
class ModSelectionPresenter;

// Controller behind WorkspaceView.qml: one workspace with a Tree, an Order
// list and a Split view over the same mods, selection, search and filters.
// Folders, tags and rules arrive only through WorkspaceGroupingBridge, so the
// shell never names the plugin that provides them.
//
// ModTree.qml and ModList.qml duck-type the legacy panels; the invokable names
// below therefore mirror OrganizerViewPanel and ModListPanel.
class WorkspaceController final : public QmlViewController {
  Q_OBJECT

  // ── Views & panes ─────────────────────────────────
  Q_PROPERTY(
      QString viewMode READ viewMode WRITE setViewMode NOTIFY viewModeChanged)
  Q_PROPERTY(
      bool organizerAvailable READ organizerAvailable NOTIFY organizerChanged)
  Q_PROPERTY(bool ready READ organizerReady NOTIFY organizerChanged)
  Q_PROPERTY(bool compactMode READ compactMode WRITE setCompactMode NOTIFY
                 compactModeChanged)
  Q_PROPERTY(int sidebarWidth READ sidebarWidth WRITE setSidebarWidth NOTIFY
                 sidebarWidthChanged)
  Q_PROPERTY(
      int infoWidth READ infoWidth WRITE setInfoWidth NOTIFY infoWidthChanged)
  Q_PROPERTY(bool infoCollapsed READ infoCollapsed WRITE setInfoCollapsed NOTIFY
                 infoCollapsedChanged)

  // ── Models ────────────────────────────────────────
  Q_PROPERTY(QObject* orderModel READ orderModel CONSTANT)
  Q_PROPERTY(QObject* splitModel READ splitModel CONSTANT)
  Q_PROPERTY(QObject* treeModel READ treeModelObject NOTIFY organizerChanged)
  Q_PROPERTY(QObject* filterModel READ filterModel CONSTANT)
  Q_PROPERTY(QObject* modInfo READ modInfo CONSTANT)
  Q_PROPERTY(
      int highlightRevision READ highlightRevision NOTIFY highlightedChanged)

  // ── Search & filter ───────────────────────────────
  Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchFilter NOTIFY
                 searchQueryChanged)
  Q_PROPERTY(int sidebarIndex READ sidebarIndex NOTIFY filterChanged)
  Q_PROPERTY(QString filterKey READ filterKey NOTIFY filterChanged)

  // ── Selection ─────────────────────────────────────
  Q_PROPERTY(
      QStringList selectedUuids READ selectedUuids NOTIFY selectionChanged)
  Q_PROPERTY(QString selectedUuid READ selectedUuid NOTIFY selectionChanged)
  Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
  Q_PROPERTY(QString selectionLabel READ selectionLabel NOTIFY selectionChanged)
  Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY selectionChanged)
  Q_PROPERTY(QString updateLabel READ updateLabel NOTIFY selectionChanged)
  Q_PROPERTY(
      bool selectionPlaceable READ selectionPlaceable NOTIFY selectionChanged)

  // ── Organizer data (legacy-panel compatible names) ─
  Q_PROPERTY(QVariantList folderRows READ folderRows NOTIFY organizerChanged)
  Q_PROPERTY(QVariantList ruleRows READ ruleRows NOTIFY organizerChanged)
  Q_PROPERTY(QVariantList ruleFolders READ ruleFolders NOTIFY organizerChanged)
  Q_PROPERTY(QVariantList tagRows READ tagRows NOTIFY selectionChanged)
  Q_PROPERTY(int selectedTagCount READ selectedTagCount NOTIFY selectionChanged)
  Q_PROPERTY(QString editorError READ editorError NOTIFY organizerChanged)

  // ── Prompts ───────────────────────────────────────
  // {kind, title, message, detail, acceptText, rejectText, variant}; kind is
  // "activation" or "deleteFolder". resolvePrompt: 0 = cancel, 1 = reject
  // action, 2 = accept.
  Q_PROPERTY(QVariantMap prompt READ prompt NOTIFY promptChanged)

  // ── First run ─────────────────────────────────────
  Q_PROPERTY(bool hasGamePath READ hasGamePath NOTIFY stateChanged)

 public:
  static constexpr QmlViewMeta kQmlMeta{QLatin1StringView("workspace"),
                                        QLatin1StringView("mods"),
                                        QLatin1StringView("Mods")};
  WorkspaceController(CoreContext& ctx, AppContext& app,
                      QObject* parent = nullptr);
  ~WorkspaceController() override;

  QUrl qmlSource() const override;
  bool focusSearch() override;
  void teardown() override;

  QString viewMode() const { return m_viewMode; }
  Q_INVOKABLE void setViewMode(const QString& mode);
  bool organizerAvailable() const { return m_grouping != nullptr; }
  bool organizerReady() const;
  bool compactMode() const { return m_compactMode; }
  Q_INVOKABLE void setCompactMode(bool compact);
  int sidebarWidth() const { return m_sidebarWidth; }
  Q_INVOKABLE void setSidebarWidth(int width);
  int infoWidth() const { return m_infoWidth; }
  Q_INVOKABLE void setInfoWidth(int width);
  bool infoCollapsed() const { return m_infoCollapsed; }
  Q_INVOKABLE void setInfoCollapsed(bool collapsed);

  QObject* orderModel() const { return m_orderProxy; }
  QObject* splitModel() const { return m_splitProxy; }
  QAbstractItemModel* treeModel() const;
  QObject* treeModelObject() const { return treeModel(); }
  QObject* filterModel() const { return m_filterModel; }
  QObject* modInfo() const { return m_modInfo; }
  int highlightRevision() const { return m_highlightRevision; }

  QString searchQuery() const { return m_searchQuery; }
  int sidebarIndex() const { return m_sidebarIndex; }
  const QString& filterKey() const { return m_filterKey; }

  const QStringList& selectedUuids() const { return m_selectedUuids; }
  const QString& selectedUuid() const { return m_selectedUuid; }
  int selectedCount() const { return static_cast<int>(m_selectedUuids.size()); }
  QString selectionLabel() const;
  bool updateAvailable() const;
  QString updateLabel() const;
  bool selectionPlaceable() const;

  QVariantList folderRows() const;
  QVariantList ruleRows() const;
  QVariantList ruleFolders() const;
  QVariantList tagRows() const;
  int selectedTagCount() const;
  QString editorError() const;
  bool hasGamePath() const;
  QVariantMap prompt() const { return m_prompt; }

  // ── Search & filter ───────────────────────────────
  Q_INVOKABLE void setSearchFilter(const QString& text);
  Q_INVOKABLE void selectSidebarFilter(int index);
  Q_INVOKABLE void filterByKey(const QString& key);
  Q_INVOKABLE void filterErrors() { filterByKey(QStringLiteral("errors")); }
  Q_INVOKABLE void filterWarnings() { filterByKey(QStringLiteral("warnings")); }

  // ── Selection ─────────────────────────────────────
  Q_INVOKABLE void selectMod(const QString& uuid);
  Q_INVOKABLE void selectRow(const QModelIndex& index, int modifiers,
                             const QVariantList& range);
  Q_INVOKABLE void clearSelection();
  Q_INVOKABLE void setModActive(const QString& uuid, bool active);
  Q_INVOKABLE QCoro::QmlTask toggleSelected(bool enabled);
  Q_INVOKABLE QCoro::QmlTask toggleUuid(const QString& uuid);
  Q_INVOKABLE void moveOrderRow(int from, int to);
  Q_INVOKABLE void moveRow(int from, int to) { moveOrderRow(from, to); }
  Q_INVOKABLE void dragEnded();
  Q_INVOKABLE void activateModAt(const QString& uuid, int targetActiveRow);
  Q_INVOKABLE QString uuidAt(int row) const;
  Q_INVOKABLE int rowForUuid(const QString& uuid) const;
  Q_INVOKABLE bool isHighlighted(const QString& uuid) const;
  Q_INVOKABLE void highlightRows(const QVariantList& uuids);
  Q_INVOKABLE void modSelected(const QString& uuid) { selectMod(uuid); }

  // ── Bulk actions ──────────────────────────────────
  Q_INVOKABLE QCoro::QmlTask enableSelected();
  Q_INVOKABLE QCoro::QmlTask disableSelected();
  Q_INVOKABLE void moveSelectedToFolder();
  Q_INVOKABLE void manageSelectedTags();
  Q_INVOKABLE void createFolderFromSelection();
  Q_INVOKABLE QCoro::QmlTask updateSelected();

  // ── Tree commands ─────────────────────────────────
  Q_INVOKABLE QCoro::QmlTask persistAllCollapsed(bool collapsed);
  Q_INVOKABLE QCoro::QmlTask persistCollapsed(const QModelIndex& index,
                                              bool collapsed);
  Q_INVOKABLE QVariantList expandedIndexes() const;
  Q_INVOKABLE bool canDrop(const QModelIndex& source,
                           const QModelIndex& target) const;
  Q_INVOKABLE QCoro::QmlTask dropOn(const QModelIndex& source,
                                    const QModelIndex& target);
  Q_INVOKABLE QCoro::QmlTask toggleCheck(const QModelIndex& index);
  Q_INVOKABLE QCoro::QmlTask toggleRow(int row);
  Q_INVOKABLE QCoro::QmlTask toggleRows(const QVariantList& rows);
  // ModList.qml's name for a batch of proxy rows.
  Q_INVOKABLE QCoro::QmlTask toggleChecked(const QVariantList& rows) {
    return toggleRows(rows);
  }
  Q_INVOKABLE void showContextMenu(const QVariantList& uuids);
  Q_INVOKABLE void contextMenu(const QModelIndex& index);
  Q_INVOKABLE void expandAll();
  Q_INVOKABLE void collapseAll();
  Q_INVOKABLE QVariantList folderPickerRows() const;
  Q_INVOKABLE void newFolder();
  Q_INVOKABLE QCoro::QmlTask newSubfolder(const QModelIndex& index);
  Q_INVOKABLE QCoro::QmlTask renameFolderAt(const QModelIndex& index);
  Q_INVOKABLE QCoro::QmlTask deleteFolderAt(const QModelIndex& index);
  Q_INVOKABLE QCoro::QmlTask moveFolderAt(const QModelIndex& index);
  Q_INVOKABLE void renameFolderFromMenu();
  Q_INVOKABLE void newSubfolderFromMenu();
  Q_INVOKABLE void moveFolderFromMenu();
  Q_INVOKABLE void deleteFolderFromMenu();
  Q_INVOKABLE QCoro::QmlTask submitFolderName(const QString& name);
  Q_INVOKABLE QCoro::QmlTask submitFolderChoice(qint64 folderId);

  // ── Rule editor ───────────────────────────────────
  Q_INVOKABLE void openRules();
  Q_INVOKABLE void closeRules();
  Q_INVOKABLE QCoro::QmlTask addStandardRules();
  Q_INVOKABLE QCoro::QmlTask saveRules(const QVariantList& rows);
  Q_INVOKABLE QCoro::QmlTask requestRulePreview(const QVariantList& rows,
                                                int revision);

  // ── Tag editor ────────────────────────────────────
  Q_INVOKABLE void openTags();
  Q_INVOKABLE QCoro::QmlTask createTag(QString name, QString color);
  Q_INVOKABLE QCoro::QmlTask updateTag(qint64 id, QString name, QString color);
  Q_INVOKABLE QCoro::QmlTask deleteTag(qint64 id);
  Q_INVOKABLE QCoro::QmlTask assignTag(qint64 id, bool add);

  // ── Dialogs ───────────────────────────────────────
  Q_INVOKABLE void resolvePrompt(int choice);

  // ── Context menu actions ──────────────────────────
  Q_INVOKABLE void openModFolder(const QString& uuid);
  Q_INVOKABLE void openModUrl(const QString& uuid);
  Q_INVOKABLE void copyPackageId(const QString& uuid);
  Q_INVOKABLE void copyText(const QString& text);
  Q_INVOKABLE QCoro::QmlTask toggleActive(const QString& uuid);
  Q_INVOKABLE void resetOrScrollToMod(const QString& uuid);
  Q_INVOKABLE void explainOrderForMod(const QString& uuid);

  // ── First run ─────────────────────────────────────
  Q_INVOKABLE void openSettings();
  Q_INVOKABLE void autoDetectGamePath();

  // ── Data for host dialogs ─────────────────────────
  Q_INVOKABLE QCoro::QmlTask startupImpactData();

 signals:
  void viewModeChanged();
  void compactModeChanged();
  void sidebarWidthChanged();
  void infoWidthChanged();
  void infoCollapsedChanged();
  void searchQueryChanged();
  void filterChanged();
  void selectionChanged();
  void stateChanged();
  void organizerChanged();
  void highlightedChanged();
  void promptChanged();
  void focusSearchRequested();
  void settingsRequested();
  void startupImpactRequested();
  void rulesSaved();
  void rulesClosed();
  void rulesEditorRequested();
  void rulePreviewReady(int revision, const QVariantMap& result);
  void tagEditorRequested();
  void tagCreated();
  void tagUpdated(qint64 id);
  void scrollToModRequested(const QString& uuid);
  void explainModRequested(const QString& uuid);
  void folderNameRequested(const QString& title, const QString& initial,
                           const QString& verb);
  void folderPickerRequested(const QString& title);
  void renameFolderRequested(const QString& title, const QString& initial);
  void contextMenuRequested(const QVariantMap& info);

 private:
  enum class FolderOp {
    kNone,
    kNew,
    kNewSub,
    kRename,
    kFromSelection,
    kMoveSelection,
    kMoveFolder,
  };
  enum class PromptKind { kNone, kActivation, kDeleteFolder };

  ModListProxyModel* currentProxy() const;
  void reloadModels();
  QCoro::Task<void> refreshImpacts();
  void rebuildTree();
  void resetSidebarIndex();
  void invalidateOrganizer();
  void pruneSelection();
  void savePrefs();
  void applyActive(const QStringList& enable, const QStringList& disable);
  void setPrompt(QVariantMap prompt);
  QString packageIdOf(const QString& uuid) const;
  QString nameOf(const QString& uuid) const;
  QStringList packageIdsOf(const QStringList& uuids) const;
  QStringList selectedPackageIds() const {
    return packageIdsOf(m_selectedUuids);
  }
  QCoro::Task<void> runToggle(QStringList enable, QStringList disable);
  QCoro::Task<void> updateModsTask(const QStringList& uuids);
  QCoro::Task<void> createFolderOp(QString name);
  QCoro::Task<void> createFolderFromOp(QString name);
  QCoro::Task<void> moveSelectionOp(qint64 folderId);
  QCoro::Task<void> createTagTask(QString name, QString color);
  QCoro::Task<void> saveRulesTask(QVariantList rows);
  QCoro::Task<void> saveTag(qint64 id, QString name, QString color);
  QCoro::Task<void> removeTag(qint64 id);
  QCoro::Task<void> setTagAssigned(qint64 id, bool add);
  QCoro::Task<QVariantMap> loadStartupImpactData();
  void resetFolderOp();

  WorkspaceGroupingBridge* m_grouping = nullptr;
  ModListModel* m_listModel = nullptr;
  ModListProxyModel* m_orderProxy = nullptr;
  ModListProxyModel* m_splitProxy = nullptr;
  WorkspaceFilterModel* m_filterModel = nullptr;
  ModInfoController* m_modInfo = nullptr;
  std::unique_ptr<ModSelectionPresenter> m_selection;

  QString m_viewMode;
  bool m_compactMode = false;
  int m_sidebarWidth = 240;
  int m_infoWidth = 360;
  bool m_infoCollapsed = false;
  QString m_searchQuery;
  QString m_filterKey = QStringLiteral("all");
  int m_sidebarIndex = 0;
  QStringList m_selectedUuids;
  QString m_selectedUuid;
  QSet<QString> m_highlighted;
  int m_highlightRevision = 0;
  QVariantMap m_prompt;
  FolderOp m_folderOp = FolderOp::kNone;
  qint64 m_folderTarget = -1;
  PromptKind m_promptKind = PromptKind::kNone;
  QStringList m_pendingEnable;
  QStringList m_pendingDisable;
  QStringList m_pendingDependents;
  qint64 m_menuFolderId = -1;
  int m_menuFolderDepth = 0;
  std::uint64_t m_activeId = 0;
  std::uint64_t m_modsId = 0;
  std::uint64_t m_diagnosticsId = 0;
  std::uint64_t m_configId = 0;
  QMetaObject::Connection m_groupChangedId;
  QMetaObject::Connection m_rulesChangedId;
};

}  // namespace px::modrim
