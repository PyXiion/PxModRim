#include "ui/views/workspace_controller.hpp"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <optional>
#include <utility>

#include <QCoro/QCoroTask>

#include <spdlog/spdlog.h>

#include "core/config.hpp"
#include "core/context.hpp"
#include "core/downloads/manager.hpp"
#include "core/mod_service.hpp"
#include "core/models/metadata/structures.hpp"
#include "core/services/activation_service.hpp"
#include "core/services/diagnostics_service.hpp"
#include "core/services/startup_impact_service/service.hpp"
#include "ui/components/mod_updates.hpp"
#include "ui/config.hpp"
#include "ui/context.hpp"
#include "ui/mod_selection.hpp"
#include "ui/models/mod_list_model.hpp"
#include "ui/panels/startup_impact_data.hpp"

namespace px::modrim {
namespace {

constexpr int kMinSidebarWidth = 140;
constexpr int kMaxSidebarWidth = 420;
constexpr int kMinInfoWidth = 240;
constexpr int kMaxInfoWidth = 620;

std::optional<QString> packageIdOfMod(const ListedMod& mod) {
  if (const auto* about = dynamic_cast<const AboutXmlMod*>(&mod))
    return about->packageId.str();
  return std::nullopt;
}

QString urlOf(const ListedMod& mod) {
  const auto* about = dynamic_cast<const AboutXmlMod*>(&mod);
  if (!about) return {};
  const QUrl url(about->url);
  const auto scheme = url.scheme().toLower();
  return scheme == QLatin1StringView("http") ||
                 scheme == QLatin1StringView("https")
             ? about->url
             : QString{};
}

QString promptDetail(const QStringList& names) {
  QStringList shown;
  for (qsizetype i = 0; i < std::min<qsizetype>(6, names.size()); ++i)
    shown.append(names[i]);
  QString detail = shown.join(QStringLiteral(", "));
  if (names.size() > shown.size())
    detail += QStringLiteral(" and %1 more").arg(names.size() - shown.size());
  return detail;
}

QCoro::Task<void> done() { co_return; }

}  // namespace

WorkspaceController::WorkspaceController(CoreContext& ctx, AppContext& app,
                                         QObject* parent)
    : QmlViewController(ctx, app, parent),
      m_grouping(app.workspaceGrouping()),
      m_listModel(new ModListModel(ctx.modService().providerColors(),
                                   &ctx.diagnosticsService(), this)),
      m_orderProxy(new ModListProxyModel(m_listModel, this)),
      m_splitProxy(new ModListProxyModel(m_listModel, this)),
      m_filterModel(
          new WorkspaceFilterModel(ctx.diagnosticsService(), m_grouping, this)),
      m_modInfo(new ModInfoController(ctx, app, app.uiPrefs(), this)),
      m_selection(std::make_unique<ModSelectionPresenter>(ctx, *m_modInfo)) {
  m_splitProxy->setActiveOnly(true);
  m_viewMode = QString::fromStdString(app.uiPrefs().mods_view_mode);
  if (m_viewMode != QStringLiteral("order") &&
      m_viewMode != QStringLiteral("tree") &&
      m_viewMode != QStringLiteral("split"))
    m_viewMode =
        organizerAvailable() ? QStringLiteral("tree") : QStringLiteral("order");
  if (!organizerAvailable()) m_viewMode = QStringLiteral("order");
  m_compactMode = ctx.config().compact_mod_list;
  m_sidebarWidth = std::clamp(app.uiPrefs().sidebar_width, kMinSidebarWidth,
                              kMaxSidebarWidth);
  m_infoWidth =
      std::clamp(app.uiPrefs().info_width, kMinInfoWidth, kMaxInfoWidth);
  m_infoCollapsed = app.uiPrefs().info_collapsed;
  m_sidebarIndex =
      std::max(0, m_filterModel->rowForFilterKey(QStringLiteral("all")));
  m_filterKey = m_filterModel->filterKeyAt(m_sidebarIndex)
                    .value_or(QStringLiteral("all"));

  const auto tagLookup = [this](const QString& uuid) {
    return m_grouping != nullptr ? m_grouping->tagsForMod(uuid) : QStringList{};
  };
  m_orderProxy->setTagLookup(tagLookup);
  m_splitProxy->setTagLookup(tagLookup);

  connect(m_modInfo, &ModInfoController::modRequested, this,
          &WorkspaceController::selectMod);
  connect(m_modInfo, &ModInfoController::settingsRequested, this,
          &WorkspaceController::settingsRequested);
  connect(m_modInfo, &ModInfoController::startupImpactRequested, this,
          &WorkspaceController::startupImpactRequested);
  if (m_grouping != nullptr) {
    m_groupChangedId = connect(
        m_grouping, &WorkspaceGroupingBridge::groupingChanged, this, [this] {
          m_filterModel->refresh(m_ctx.allMods(),
                                 QSet<QString>(m_ctx.activeUuids().cbegin(),
                                               m_ctx.activeUuids().cend()));
          resetSidebarIndex();
          m_orderProxy->refreshTagFilter();
          m_splitProxy->refreshTagFilter();
          invalidateOrganizer();
          emit organizerChanged();
        });
    m_rulesChangedId =
        connect(m_grouping, &WorkspaceGroupingBridge::rulesChanged, this,
                [this] { emit organizerChanged(); });
  }

  m_activeId = m_ctx.activeStateChanged().connect(
      [this](const QStringList&) { reloadModels(); });
  m_modsId = m_ctx.modService().modsChanged.connect(
      [this](const auto&) { reloadModels(); });
  m_diagnosticsId =
      m_ctx.diagnosticsService().diagnosticsSummaryChanged.connect(
          [this](const auto&) { emit organizerChanged(); });
  m_configId = m_ctx.configChanged().connect([this](const AppConfig& cfg) {
    if (m_compactMode != cfg.compact_mod_list) {
      m_compactMode = cfg.compact_mod_list;
      emit compactModeChanged();
    }
    reloadModels();
  });

  reloadModels();
}

WorkspaceController::~WorkspaceController() {
  m_ctx.activeStateChanged().disconnect(m_activeId);
  m_ctx.modService().modsChanged.disconnect(m_modsId);
  m_ctx.diagnosticsService().diagnosticsSummaryChanged.disconnect(
      m_diagnosticsId);
  m_ctx.configChanged().disconnect(m_configId);
  if (m_grouping != nullptr) {
    disconnect(m_groupChangedId);
    disconnect(m_rulesChangedId);
  }
}

QUrl WorkspaceController::qmlSource() const {
  return QUrl(QStringLiteral("qrc:/qt/qml/PxModRim/WorkspaceView.qml"));
}

bool WorkspaceController::focusSearch() {
  emit focusSearchRequested();
  return true;
}

void WorkspaceController::teardown() { m_selection.reset(); }

// ── Preferences ─────────────────────────────────────

void WorkspaceController::setViewMode(const QString& mode) {
  QString next = mode;
  if (next != QStringLiteral("order") && next != QStringLiteral("tree") &&
      next != QStringLiteral("split"))
    return;
  if (next != QStringLiteral("order") && !organizerAvailable())
    next = QStringLiteral("order");
  if (next == m_viewMode) return;
  m_viewMode = next;
  savePrefs();
  emit viewModeChanged();
}

void WorkspaceController::setCompactMode(bool compact) {
  if (m_compactMode == compact) return;
  m_compactMode = compact;
  savePrefs();
  emit compactModeChanged();
  AppConfig cfg = m_ctx.config();
  cfg.compact_mod_list = compact;
  if (const auto saved = m_ctx.configService().save(kConfigFile, cfg); !saved) {
    spdlog::warn("cannot save compact mode: {}",
                 saved.error().message.toStdString());
    return;
  }
  m_ctx.updateConfig(std::move(cfg));
}

void WorkspaceController::setSidebarWidth(int width) {
  width = std::clamp(width, kMinSidebarWidth, kMaxSidebarWidth);
  if (m_sidebarWidth == width) return;
  m_sidebarWidth = width;
  savePrefs();
  emit sidebarWidthChanged();
}

void WorkspaceController::setInfoWidth(int width) {
  width = std::clamp(width, kMinInfoWidth, kMaxInfoWidth);
  if (m_infoWidth == width) return;
  m_infoWidth = width;
  savePrefs();
  emit infoWidthChanged();
}

void WorkspaceController::setInfoCollapsed(bool collapsed) {
  if (m_infoCollapsed == collapsed) return;
  m_infoCollapsed = collapsed;
  savePrefs();
  emit infoCollapsedChanged();
}

void WorkspaceController::savePrefs() {
  UiPrefs& prefs = m_app.uiPrefs();
  prefs.mods_view_mode = m_viewMode.toStdString();
  prefs.sidebar_width = m_sidebarWidth;
  prefs.info_width = m_infoWidth;
  prefs.info_collapsed = m_infoCollapsed;
  if (const auto saved = saveUiPrefs(prefs, m_ctx.configService()); !saved)
    spdlog::warn("cannot save UI prefs: {}",
                 saved.error().message.toStdString());
}

// ── Queries ─────────────────────────────────────────

bool WorkspaceController::organizerReady() const {
  return m_grouping != nullptr && m_grouping->ready();
}

QAbstractItemModel* WorkspaceController::treeModel() const {
  return m_grouping != nullptr ? m_grouping->treeModel() : nullptr;
}

bool WorkspaceController::hasGamePath() const {
  return !m_ctx.config().paths.game.empty();
}

QVariantList WorkspaceController::folderRows() const {
  return m_grouping != nullptr ? m_grouping->folderRows() : QVariantList{};
}

QVariantList WorkspaceController::ruleRows() const {
  return m_grouping != nullptr ? m_grouping->ruleRows() : QVariantList{};
}

QVariantList WorkspaceController::ruleFolders() const {
  return m_grouping != nullptr ? m_grouping->ruleFolderRows() : QVariantList{};
}

QVariantList WorkspaceController::tagRows() const {
  return m_grouping != nullptr ? m_grouping->tagRows() : QVariantList{};
}

int WorkspaceController::selectedTagCount() const {
  return static_cast<int>(selectedPackageIds().size());
}

QString WorkspaceController::editorError() const {
  return m_grouping != nullptr ? m_grouping->lastError() : QString{};
}

QString WorkspaceController::selectionLabel() const {
  const int count = selectedCount();
  return count == 1 ? QStringLiteral("1 selected")
                    : QStringLiteral("%1 selected").arg(count);
}

bool WorkspaceController::updateAvailable() const {
  return !updatableIds(m_ctx, m_selectedUuids).isEmpty();
}

QString WorkspaceController::updateLabel() const {
  return updateState(m_ctx, m_selectedUuids).label;
}

QString WorkspaceController::packageIdOf(const QString& uuid) const {
  const auto mod = m_ctx.allMods().value(uuid);
  if (!mod) return {};
  return packageIdOfMod(*mod).value_or(QString{});
}

QString WorkspaceController::nameOf(const QString& uuid) const {
  return m_ctx.allMods().value(uuid) ? m_ctx.allMods().value(uuid)->name : uuid;
}

QStringList WorkspaceController::packageIdsOf(const QStringList& uuids) const {
  QStringList pids;
  pids.reserve(uuids.size());
  for (const QString& uuid : uuids) {
    const QString pid = packageIdOf(uuid);
    if (!pid.isEmpty()) pids.append(pid);
  }
  return pids;
}

bool WorkspaceController::selectionPlaceable() const {
  if (m_selectedUuids.isEmpty()) return false;
  for (const QString& uuid : m_selectedUuids) {
    const auto mod = m_ctx.allMods().value(uuid);
    if (!mod || !packageIdOfMod(*mod)) return false;
  }
  return true;
}

// ── Models ──────────────────────────────────────────

ModListProxyModel* WorkspaceController::currentProxy() const {
  return m_viewMode == QStringLiteral("split") ? m_splitProxy : m_orderProxy;
}

void WorkspaceController::reloadModels() {
  m_listModel->updateProviderColors(m_ctx.modService().providerColors());
  m_listModel->loadMods(m_ctx.allMods(), m_ctx.activeUuids());
  const QSet<QString> active(m_ctx.activeUuids().cbegin(),
                             m_ctx.activeUuids().cend());
  m_filterModel->setProviderColors(m_ctx.modService().providerColors());
  m_filterModel->refresh(m_ctx.allMods(), active);
  // The refreshed model resets its rows, so the key is the durable selection.
  resetSidebarIndex();
  refreshImpacts();
  invalidateOrganizer();
  pruneSelection();
  emit stateChanged();
}

void WorkspaceController::resetSidebarIndex() {
  const int row = m_filterModel->rowForFilterKey(m_filterKey);
  if (row < 0) {
    const int fallback =
        std::max(0, m_filterModel->rowForFilterKey(QStringLiteral("all")));
    selectSidebarFilter(fallback);
    return;
  }
  if (row != m_sidebarIndex) {
    m_sidebarIndex = row;
    emit filterChanged();
  }
}

QCoro::Task<void> WorkspaceController::refreshImpacts() {
  QPointer<WorkspaceController> guard(this);
  const auto impacts =
      co_await m_ctx.modService().startupImpact().getAllAverages();
  if (!guard || !impacts) co_return;
  guard->m_listModel->setStartupImpact(*impacts);
}

void WorkspaceController::rebuildTree() {
  if (m_grouping == nullptr || !m_grouping->ready()) return;
  const auto visible = m_filterModel->matchingUuids(
      m_sidebarIndex, m_ctx.allMods(),
      QSet<QString>(m_ctx.activeUuids().cbegin(), m_ctx.activeUuids().cend()),
      m_ctx.diagnosticsService());
  m_grouping->refreshTree(m_searchQuery, visible);
}

void WorkspaceController::invalidateOrganizer() {
  rebuildTree();
  if (m_grouping != nullptr) m_grouping->selectUuids(m_selectedUuids);
  emit organizerChanged();
}

void WorkspaceController::pruneSelection() {
  QStringList kept;
  for (const QString& uuid : m_selectedUuids)
    if (m_ctx.allMods().contains(uuid)) kept.append(uuid);
  const bool primaryGone =
      !m_selectedUuid.isEmpty() && !m_ctx.allMods().contains(m_selectedUuid);
  if (kept == m_selectedUuids && !primaryGone) return;
  m_selectedUuids = std::move(kept);
  if (primaryGone)
    m_selectedUuid =
        m_selectedUuids.size() == 1 ? m_selectedUuids.front() : QString{};
  emit selectionChanged();
  m_selection->show(m_selectedUuid);
}

void WorkspaceController::applyActive(const QStringList& enable,
                                      const QStringList& disable) {
  m_ctx.activation().apply(enable, disable);
}

// ── Search & filter ─────────────────────────────────

void WorkspaceController::setSearchFilter(const QString& text) {
  if (m_searchQuery == text) return;
  m_searchQuery = text;
  m_orderProxy->setSearchFilter(text);
  m_splitProxy->setSearchFilter(text);
  rebuildTree();
  emit searchQueryChanged();
  emit organizerChanged();
}

void WorkspaceController::selectSidebarFilter(int index) {
  const auto key = m_filterModel->filterKeyAt(index);
  if (!key) return;
  m_sidebarIndex = index;
  m_filterKey = *key;
  const auto uuids = m_filterModel->matchingUuids(
      index, m_ctx.allMods(),
      QSet<QString>(m_ctx.activeUuids().cbegin(), m_ctx.activeUuids().cend()),
      m_ctx.diagnosticsService());
  m_orderProxy->setSidebarFilter(uuids);
  m_splitProxy->setSidebarFilter(uuids);
  rebuildTree();
  emit filterChanged();
  emit organizerChanged();
}

void WorkspaceController::filterByKey(const QString& key) {
  const int row = m_filterModel->rowForFilterKey(key);
  if (row >= 0) selectSidebarFilter(row);
}

// ── Selection ───────────────────────────────────────

void WorkspaceController::selectMod(const QString& uuid) {
  if (uuid.isEmpty() || !m_ctx.allMods().contains(uuid)) {
    clearSelection();
    return;
  }
  if (m_selectedUuids == QStringList{uuid} && m_selectedUuid == uuid) {
    m_selection->show(uuid);
    return;
  }
  m_selectedUuids = QStringList{uuid};
  m_selectedUuid = uuid;
  if (m_grouping != nullptr) m_grouping->selectUuids(m_selectedUuids);
  emit selectionChanged();
  m_selection->show(uuid);
}

void WorkspaceController::selectRow(const QModelIndex& index, int modifiers,
                                    const QVariantList& range) {
  if (m_grouping == nullptr || !index.isValid()) return;
  if (modifiers & Qt::ShiftModifier) {
    QList<QModelIndex> indexes;
    indexes.reserve(range.size());
    for (const auto& value : range) {
      const auto item = value.value<QModelIndex>();
      if (item.isValid()) indexes.append(item);
    }
    if (indexes.isEmpty()) indexes.append(index);
    m_grouping->selectNodes(indexes, QStringLiteral("replace"));
  } else {
    m_grouping->selectNodes({index}, (modifiers & Qt::ControlModifier)
                                         ? QStringLiteral("toggle")
                                         : QStringLiteral("replace"));
  }
  const QStringList selected = m_grouping->selectedUuids();
  if (selected == m_selectedUuids && selected.size() == 1) {
    // Re-click of the same row still refreshes the selected mod.
    m_selection->show(m_selectedUuid);
    return;
  }
  m_selectedUuids = selected;
  m_selectedUuid =
      m_selectedUuids.size() == 1 ? m_selectedUuids.front() : QString{};
  emit selectionChanged();
  m_selection->show(m_selectedUuid);
}

void WorkspaceController::clearSelection() {
  const bool had = !m_selectedUuids.isEmpty() || !m_selectedUuid.isEmpty();
  m_selectedUuids.clear();
  m_selectedUuid.clear();
  if (m_grouping != nullptr) m_grouping->selectUuids({});
  if (had) emit selectionChanged();
  m_selection->clear();
}

void WorkspaceController::setModActive(const QString& uuid, bool active) {
  if (uuid.isEmpty() || !m_ctx.allMods().contains(uuid)) return;
  if (active)
    applyActive({uuid}, {});
  else
    applyActive({}, {uuid});
}

QCoro::QmlTask WorkspaceController::toggleSelected(bool enabled) {
  return runToggle(enabled ? m_selectedUuids : QStringList{},
                   enabled ? QStringList{} : m_selectedUuids);
}

QCoro::QmlTask WorkspaceController::toggleUuid(const QString& uuid) {
  if (uuid.isEmpty()) return done();
  const bool active = m_ctx.activeUuids().contains(uuid);
  return runToggle(active ? QStringList{} : QStringList{uuid},
                   active ? QStringList{uuid} : QStringList{});
}

QCoro::QmlTask WorkspaceController::toggleRow(int row) {
  const QString uuid = uuidAt(row);
  return uuid.isEmpty() ? done() : toggleUuid(uuid);
}

QCoro::QmlTask WorkspaceController::toggleRows(const QVariantList& rows) {
  QStringList uuids;
  for (const auto& value : rows) {
    const QString uuid = uuidAt(value.toInt());
    if (!uuid.isEmpty()) uuids.append(uuid);
  }
  if (uuids.isEmpty()) return done();
  const auto& active = m_ctx.activeUuids();
  QStringList enable, disable;
  for (const QString& uuid : uuids)
    (active.contains(uuid) ? disable : enable).append(uuid);
  return runToggle(enable, disable);
}

QCoro::Task<void> WorkspaceController::runToggle(QStringList enable,
                                                 QStringList disable) {
  disable.removeIf([this](const QString& uuid) {
    return !m_ctx.activeUuids().contains(uuid) ||
           !m_ctx.allMods().contains(uuid);
  });
  enable.removeIf([this](const QString& uuid) {
    return m_ctx.activeUuids().contains(uuid) ||
           !m_ctx.allMods().contains(uuid);
  });
  if (enable.isEmpty() && disable.isEmpty()) co_return;
  // Disabling a mod its dependents need would break their load; ask first.
  const auto dependents = m_ctx.activation().dependentsOf(disable, enable);
  if (!dependents.isEmpty()) {
    m_pendingEnable = std::move(enable);
    m_pendingDisable = std::move(disable);
    m_pendingDependents = dependents;
    m_promptKind = PromptKind::kActivation;
    QStringList names;
    names.reserve(dependents.size());
    for (const QString& uuid : dependents) names.append(nameOf(uuid));
    setPrompt(QVariantMap{
        {QStringLiteral("kind"), QStringLiteral("activation")},
        {QStringLiteral("title"), QStringLiteral("Disable dependent mods?")},
        {QStringLiteral("message"),
         dependents.size() == 1
             ? QStringLiteral(
                   "An active mod needs what you are disabling and will fail "
                   "to load without it.")
             : QStringLiteral(
                   "%1 active mods need what you are disabling and will fail "
                   "to load without it.")
                   .arg(dependents.size())},
        {QStringLiteral("detail"), promptDetail(names)},
        {QStringLiteral("acceptText"), QStringLiteral("Disable them too")},
        {QStringLiteral("rejectText"), QStringLiteral("Cancel")},
        {QStringLiteral("extraText"), QStringLiteral("Keep them enabled")},
        {QStringLiteral("variant"), QStringLiteral("warning")}});
    co_return;
  }
  if (m_ctx.activation().apply(enable, disable) && !enable.isEmpty()) {
    QVariantList highlighted;
    for (const QString& uuid : enable) highlighted.append(uuid);
    highlightRows(highlighted);
  }
}

void WorkspaceController::moveOrderRow(int from, int to) {
  if (!currentProxy()->moveRow(from, to, true)) return;
  dragEnded();
}

void WorkspaceController::dragEnded() {
  m_ctx.setActive(m_listModel->activeUuids());
}

void WorkspaceController::activateModAt(const QString& uuid,
                                        int targetActiveRow) {
  if (!m_ctx.allMods().contains(uuid)) return;
  QStringList active = m_ctx.activeUuids();
  const bool wasActive = active.contains(uuid);
  active.removeAll(uuid);
  const int target =
      std::clamp(targetActiveRow, 0, static_cast<int>(active.size()));
  active.insert(target, uuid);
  if (!wasActive) m_ctx.activation().apply({uuid}, {});
  m_ctx.setActive(active);
  highlightRows(QVariantList{uuid});
}

QString WorkspaceController::uuidAt(int row) const {
  ModListProxyModel* proxy = currentProxy();
  if (row < 0 || row >= proxy->rowCount()) return {};
  const auto* item =
      m_listModel->getItem(proxy->mapToSource(proxy->index(row)).row());
  return item ? item->uuid : QString{};
}

int WorkspaceController::rowForUuid(const QString& uuid) const {
  return currentProxy()->proxyRowForUuid(uuid);
}

bool WorkspaceController::isHighlighted(const QString& uuid) const {
  return m_highlighted.contains(uuid);
}

void WorkspaceController::highlightRows(const QVariantList& uuids) {
  QSet<QString> next;
  for (const auto& value : uuids) next.insert(value.toString());
  m_highlighted = std::move(next);
  ++m_highlightRevision;
  emit highlightedChanged();
  QTimer::singleShot(1500, this, [this] {
    if (m_highlighted.isEmpty()) return;
    m_highlighted.clear();
    ++m_highlightRevision;
    emit highlightedChanged();
  });
}

// ── Bulk actions ────────────────────────────────────

QCoro::QmlTask WorkspaceController::enableSelected() {
  return runToggle(m_selectedUuids, {});
}

QCoro::QmlTask WorkspaceController::disableSelected() {
  return runToggle({}, m_selectedUuids);
}

void WorkspaceController::moveSelectedToFolder() {
  if (m_grouping == nullptr || !selectionPlaceable()) return;
  m_folderOp = FolderOp::kMoveSelection;
  emit folderPickerRequested(QStringLiteral("Move to Folder"));
}

void WorkspaceController::manageSelectedTags() {
  if (m_grouping == nullptr || m_selectedUuids.isEmpty()) return;
  openTags();
}

void WorkspaceController::createFolderFromSelection() {
  if (m_grouping == nullptr || !selectionPlaceable()) return;
  m_folderOp = FolderOp::kFromSelection;
  emit folderNameRequested(QStringLiteral("Create Folder from Selection"),
                           QString{}, QStringLiteral("Create"));
}

QCoro::QmlTask WorkspaceController::updateSelected() {
  return updateModsTask(m_selectedUuids);
}

QCoro::Task<void> WorkspaceController::updateModsTask(
    const QStringList& uuids) {
  const QStringList ids = updatableIds(m_ctx, uuids);
  if (ids.isEmpty()) co_return;
  const auto result = co_await m_ctx.downloads().downloadMods(ids);
  if (!result)
    spdlog::warn("mod update not started: {}",
                 result.error().message.toStdString());
}

// ── Tree commands ───────────────────────────────────

QCoro::QmlTask WorkspaceController::persistAllCollapsed(bool collapsed) {
  if (m_grouping == nullptr) return done();
  return m_grouping->setAllCollapsed(collapsed);
}

QCoro::QmlTask WorkspaceController::persistCollapsed(const QModelIndex& index,
                                                     bool collapsed) {
  if (m_grouping == nullptr) return done();
  return m_grouping->setNodeCollapsed(index, collapsed);
}

QVariantList WorkspaceController::expandedIndexes() const {
  return m_grouping != nullptr ? m_grouping->expandedNodes() : QVariantList{};
}

bool WorkspaceController::canDrop(const QModelIndex& source,
                                  const QModelIndex& target) const {
  return m_grouping != nullptr && m_grouping->canDrop(source, target);
}

QCoro::QmlTask WorkspaceController::dropOn(const QModelIndex& source,
                                           const QModelIndex& target) {
  if (m_grouping == nullptr) return done();
  return m_grouping->dropOn(source, target);
}

QCoro::QmlTask WorkspaceController::toggleCheck(const QModelIndex& index) {
  if (m_grouping == nullptr) return done();
  return m_grouping->toggleNode(index);
}

void WorkspaceController::showContextMenu(const QVariantList& uuids) {
  QStringList list;
  for (const auto& value : uuids) list.append(value.toString());
  if (list.isEmpty()) list = m_selectedUuids;
  if (list.isEmpty()) return;
  QVariantMap info;
  info.insert(QStringLiteral("uuids"), list);
  info.insert(QStringLiteral("canUpdate"),
              !updatableIds(m_ctx, list).isEmpty());
  info.insert(QStringLiteral("canPlace"), [&] {
    for (const QString& uuid : list) {
      const auto mod = m_ctx.allMods().value(uuid);
      if (!mod || !packageIdOfMod(*mod)) return false;
    }
    return true;
  }());
  bool anyActive = false;
  bool anyInactive = false;
  for (const QString& uuid : list) {
    if (m_ctx.activeUuids().contains(uuid))
      anyActive = true;
    else
      anyInactive = true;
  }
  info.insert(QStringLiteral("anyActive"), anyActive);
  info.insert(QStringLiteral("anyInactive"), anyInactive);
  emit contextMenuRequested(info);
}

void WorkspaceController::contextMenu(const QModelIndex& index) {
  if (m_grouping == nullptr) return;
  const QVariantMap node = m_grouping->nodeInfo(index);
  selectRow(index, Qt::NoModifier, {});
  const bool isMod =
      node.value(QStringLiteral("kind")) == QLatin1StringView("mod");
  if (isMod) {
    QVariantList selected;
    for (const QString& uuid : m_selectedUuids) selected.append(uuid);
    showContextMenu(selected);
    return;
  }
  const bool ungrouped =
      node.value(QStringLiteral("kind")) == QLatin1StringView("ungrouped");
  m_menuFolderId = node.value(QStringLiteral("folderId")).toLongLong();
  m_menuFolderDepth = node.value(QStringLiteral("depth")).toInt();
  QVariantMap info = node;
  info.insert(QStringLiteral("kind"), QStringLiteral("folder"));
  info.insert(QStringLiteral("folderId"), m_menuFolderId);
  info.insert(QStringLiteral("canCreateSubfolder"),
              !ungrouped && m_menuFolderDepth < 2);
  info.insert(QStringLiteral("ungrouped"), ungrouped);
  emit contextMenuRequested(info);
}

void WorkspaceController::expandAll() {
  if (m_grouping == nullptr) return;
  m_grouping->setAllCollapsed(false);
}

void WorkspaceController::collapseAll() {
  if (m_grouping == nullptr) return;
  m_grouping->setAllCollapsed(true);
}

QVariantList WorkspaceController::folderPickerRows() const {
  if (m_grouping == nullptr) return {};
  if (m_folderOp == FolderOp::kMoveFolder) {
    return m_grouping->folderPickerRows(
        m_grouping->folderMoveTargets(m_folderTarget));
  }
  QSet<qint64> allowed;
  for (const auto& value : m_grouping->folderRows())
    allowed.insert(value.toMap().value(QStringLiteral("id")).toLongLong());
  allowed.insert(-1);
  return m_grouping->folderPickerRows(allowed);
}

void WorkspaceController::newFolder() {
  if (m_grouping == nullptr) return;
  m_folderOp = FolderOp::kNew;
  m_folderTarget = -1;
  emit folderNameRequested(QStringLiteral("New Folder"), QString{},
                           QStringLiteral("Create"));
}

QCoro::QmlTask WorkspaceController::newSubfolder(const QModelIndex& index) {
  if (m_grouping == nullptr) return done();
  m_folderOp = FolderOp::kNewSub;
  m_folderTarget = m_grouping->nodeInfo(index)
                       .value(QStringLiteral("folderId"))
                       .toLongLong();
  emit folderNameRequested(QStringLiteral("New Subfolder"), QString{},
                           QStringLiteral("Create"));
  return done();
}

QCoro::QmlTask WorkspaceController::renameFolderAt(const QModelIndex& index) {
  if (m_grouping == nullptr) return done();
  const qint64 id = m_grouping->nodeInfo(index)
                        .value(QStringLiteral("folderId"))
                        .toLongLong();
  m_folderOp = FolderOp::kRename;
  m_folderTarget = id;
  emit renameFolderRequested(QStringLiteral("Rename Folder"),
                             m_grouping->folderName(id));
  return done();
}

QCoro::QmlTask WorkspaceController::deleteFolderAt(const QModelIndex& index) {
  if (m_grouping == nullptr) return done();
  const QVariantMap node = m_grouping->nodeInfo(index);
  if (node.value(QStringLiteral("kind")) == QLatin1StringView("ungrouped"))
    return done();
  const qint64 id = node.value(QStringLiteral("folderId")).toLongLong();
  m_folderTarget = id;
  m_promptKind = PromptKind::kDeleteFolder;
  setPrompt(QVariantMap{
      {QStringLiteral("kind"), QStringLiteral("deleteFolder")},
      {QStringLiteral("title"), QStringLiteral("Delete Folder")},
      {QStringLiteral("message"),
       QStringLiteral("Delete ‘%1’ and its subfolders?")
           .arg(m_grouping->folderName(id))},
      {QStringLiteral("detail"),
       QStringLiteral(
           "Their mods become ungrouped. Load order is not affected.")},
      {QStringLiteral("acceptText"), QStringLiteral("Delete")},
      {QStringLiteral("rejectText"), QStringLiteral("Cancel")},
      {QStringLiteral("variant"), QStringLiteral("danger")}});
  return done();
}

void WorkspaceController::renameFolderFromMenu() {
  if (m_grouping == nullptr || m_menuFolderId < 0) return;
  m_folderOp = FolderOp::kRename;
  m_folderTarget = m_menuFolderId;
  emit renameFolderRequested(QStringLiteral("Rename Folder"),
                             m_grouping->folderName(m_menuFolderId));
}

void WorkspaceController::newSubfolderFromMenu() {
  if (m_grouping == nullptr || m_menuFolderId < 0) return;
  m_folderOp = FolderOp::kNewSub;
  m_folderTarget = m_menuFolderId;
  emit folderNameRequested(QStringLiteral("New Subfolder"), QString{},
                           QStringLiteral("Create"));
}

void WorkspaceController::moveFolderFromMenu() {
  if (m_grouping == nullptr || m_menuFolderId < 0) return;
  m_folderOp = FolderOp::kMoveFolder;
  m_folderTarget = m_menuFolderId;
  emit folderPickerRequested(QStringLiteral("Move Folder"));
}

void WorkspaceController::deleteFolderFromMenu() {
  if (m_grouping == nullptr || m_menuFolderId < 0) return;
  const qint64 id = m_menuFolderId;
  m_folderTarget = id;
  m_promptKind = PromptKind::kDeleteFolder;
  setPrompt(QVariantMap{
      {QStringLiteral("kind"), QStringLiteral("deleteFolder")},
      {QStringLiteral("title"), QStringLiteral("Delete Folder")},
      {QStringLiteral("message"),
       QStringLiteral("Delete ‘%1’ and its subfolders?")
           .arg(m_grouping->folderName(id))},
      {QStringLiteral("detail"),
       QStringLiteral(
           "Their mods become ungrouped. Load order is not affected.")},
      {QStringLiteral("acceptText"), QStringLiteral("Delete")},
      {QStringLiteral("rejectText"), QStringLiteral("Cancel")},
      {QStringLiteral("variant"), QStringLiteral("danger")}});
}

QCoro::QmlTask WorkspaceController::moveFolderAt(const QModelIndex& index) {
  if (m_grouping == nullptr) return done();
  m_folderOp = FolderOp::kMoveFolder;
  m_folderTarget = m_grouping->nodeInfo(index)
                       .value(QStringLiteral("folderId"))
                       .toLongLong();
  emit folderPickerRequested(QStringLiteral("Move Folder"));
  return done();
}

QCoro::QmlTask WorkspaceController::submitFolderName(const QString& name) {
  const QString trimmed = name.trimmed();
  if (trimmed.isEmpty()) return done();
  switch (m_folderOp) {
    case FolderOp::kNew:
    case FolderOp::kNewSub:
      return createFolderOp(trimmed);
    case FolderOp::kRename:
      if (m_grouping != nullptr) {
        const qint64 id = m_folderTarget;
        resetFolderOp();
        return m_grouping->renameFolder(id, trimmed);
      }
      break;
    case FolderOp::kFromSelection:
      return createFolderFromOp(trimmed);
    default:
      break;
  }
  resetFolderOp();
  return done();
}

QCoro::QmlTask WorkspaceController::submitFolderChoice(qint64 folderId) {
  switch (m_folderOp) {
    case FolderOp::kMoveSelection:
      return moveSelectionOp(folderId);
    case FolderOp::kMoveFolder: {
      if (m_grouping == nullptr) break;
      const qint64 id = m_folderTarget;
      resetFolderOp();
      return m_grouping->moveFolder(id, folderId);
    }
    default:
      break;
  }
  resetFolderOp();
  return done();
}

QCoro::Task<void> WorkspaceController::createFolderOp(QString name) {
  const qint64 parent = m_folderTarget;
  resetFolderOp();
  if (m_grouping == nullptr) co_return;
  co_await m_grouping->createFolder(std::move(name), parent);
}

QCoro::Task<void> WorkspaceController::createFolderFromOp(QString name) {
  const QStringList uuids = m_selectedUuids;
  resetFolderOp();
  if (m_grouping == nullptr) co_return;
  co_await m_grouping->createFolderFrom(std::move(name), uuids);
}

QCoro::Task<void> WorkspaceController::moveSelectionOp(qint64 folderId) {
  const QStringList uuids = m_selectedUuids;
  resetFolderOp();
  if (m_grouping == nullptr) co_return;
  co_await m_grouping->moveToFolder(uuids, folderId);
}

void WorkspaceController::resetFolderOp() {
  m_folderOp = FolderOp::kNone;
  m_folderTarget = -1;
}

// ── Rule editor ─────────────────────────────────────

void WorkspaceController::openRules() {
  if (m_grouping == nullptr || !organizerReady()) return;
  emit rulesEditorRequested();
}

void WorkspaceController::closeRules() { emit rulesClosed(); }

QCoro::QmlTask WorkspaceController::addStandardRules() {
  if (m_grouping == nullptr) return done();
  return m_grouping->addStandardRules();
}

QCoro::QmlTask WorkspaceController::saveRules(const QVariantList& rows) {
  if (m_grouping == nullptr) return done();
  return saveRulesTask(rows);
}

QCoro::Task<void> WorkspaceController::saveRulesTask(QVariantList rows) {
  if (m_grouping == nullptr) co_return;
  QPointer<WorkspaceController> guard(this);
  co_await m_grouping->saveRules(rows);
  if (!guard) co_return;
  if (m_grouping->lastError().isEmpty()) emit rulesSaved();
}

QCoro::QmlTask WorkspaceController::requestRulePreview(const QVariantList& rows,
                                                       int revision) {
  if (m_grouping == nullptr) return done();
  const QVariantMap result = m_grouping->previewRules(rows);
  if (result.value(QStringLiteral("available")).toBool())
    emit rulePreviewReady(revision, result);
  return done();
}

// ── Tag editor ──────────────────────────────────────

void WorkspaceController::openTags() {
  if (m_grouping == nullptr) return;
  emit tagEditorRequested();
}

QCoro::QmlTask WorkspaceController::createTag(QString name, QString color) {
  return createTagTask(std::move(name), std::move(color));
}

QCoro::Task<void> WorkspaceController::createTagTask(QString name,
                                                     QString color) {
  if (m_grouping == nullptr) co_return;
  co_await m_grouping->createTag(std::move(name), std::move(color));
  if (m_grouping->lastError().isEmpty()) emit tagCreated();
}

QCoro::QmlTask WorkspaceController::updateTag(qint64 id, QString name,
                                              QString color) {
  return saveTag(id, std::move(name), std::move(color));
}

QCoro::Task<void> WorkspaceController::saveTag(qint64 id, QString name,
                                               QString color) {
  if (m_grouping == nullptr) co_return;
  co_await m_grouping->updateTag(id, std::move(name), std::move(color));
  if (m_grouping->lastError().isEmpty()) emit tagUpdated(id);
}

QCoro::QmlTask WorkspaceController::deleteTag(qint64 id) {
  return removeTag(id);
}

QCoro::Task<void> WorkspaceController::removeTag(qint64 id) {
  if (m_grouping == nullptr) co_return;
  co_await m_grouping->deleteTag(id);
  emit selectionChanged();
}

QCoro::QmlTask WorkspaceController::assignTag(qint64 id, bool add) {
  return setTagAssigned(id, add);
}

QCoro::Task<void> WorkspaceController::setTagAssigned(qint64 id, bool add) {
  if (m_grouping == nullptr) co_return;
  co_await m_grouping->assignTag(m_selectedUuids, id, add);
  emit selectionChanged();
}

// ── Prompts ─────────────────────────────────────────

void WorkspaceController::resolvePrompt(int choice) {
  const PromptKind kind = m_promptKind;
  m_promptKind = PromptKind::kNone;
  const qint64 folder = m_folderTarget;
  setPrompt({});
  if (kind == PromptKind::kActivation) {
    QStringList enable = std::move(m_pendingEnable);
    QStringList disable = std::move(m_pendingDisable);
    QStringList dependents = std::move(m_pendingDependents);
    m_pendingEnable.clear();
    m_pendingDisable.clear();
    m_pendingDependents.clear();
    // 0 is a cancelled prompt: the active state stays untouched.
    if (choice == 0) return;
    // 1 keeps the dependents enabled; 2 turns them off with the rest.
    if (choice == 2) disable += dependents;
    m_ctx.activation().apply(enable, disable);
    return;
  }
  if (kind == PromptKind::kDeleteFolder && choice == 2) {
    if (m_grouping != nullptr) m_grouping->deleteFolder(folder);
  }
}

void WorkspaceController::setPrompt(QVariantMap prompt) {
  if (m_prompt == prompt) return;
  m_prompt = std::move(prompt);
  emit promptChanged();
}

// ── Context menu actions ────────────────────────────

void WorkspaceController::openModFolder(const QString& uuid) {
  const auto mod = m_ctx.allMods().value(uuid);
  if (!mod || !mod->modPath()) return;
  QDesktopServices::openUrl(QUrl::fromLocalFile(*mod->modPath()));
}

void WorkspaceController::openModUrl(const QString& uuid) {
  const auto mod = m_ctx.allMods().value(uuid);
  if (!mod) return;
  const QString url = urlOf(*mod);
  if (!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
}

void WorkspaceController::copyPackageId(const QString& uuid) {
  const QString pid = packageIdOf(uuid);
  if (!pid.isEmpty()) copyText(pid);
}

void WorkspaceController::copyText(const QString& text) {
  QGuiApplication::clipboard()->setText(text);
}

QCoro::QmlTask WorkspaceController::toggleActive(const QString& uuid) {
  return toggleUuid(uuid);
}

void WorkspaceController::resetOrScrollToMod(const QString& uuid) {
  if (!m_ctx.allMods().contains(uuid)) return;
  if (rowForUuid(uuid) < 0) {
    // Clear every filter so the mod has a row again, then scroll.
    if (m_filterKey != QLatin1StringView("all"))
      filterByKey(QStringLiteral("all"));
    if (!m_searchQuery.isEmpty()) setSearchFilter(QString{});
    if (m_viewMode != QStringLiteral("order") && !organizerReady())
      setViewMode(QStringLiteral("order"));
  }
  emit scrollToModRequested(uuid);
}

void WorkspaceController::explainOrderForMod(const QString& uuid) {
  selectMod(uuid);
  emit explainModRequested(uuid);
}

// ── First run ───────────────────────────────────────

void WorkspaceController::openSettings() { emit settingsRequested(); }

void WorkspaceController::autoDetectGamePath() {
  PathConfig detected = detectGamePaths();
  if (detected.game.empty()) {
    emit settingsRequested();
    return;
  }
  AppConfig cfg = m_ctx.config();
  cfg.paths = std::move(detected);
  if (const auto saved = m_ctx.configService().save(kConfigFile, cfg); !saved) {
    spdlog::warn("cannot save detected game paths: {}",
                 saved.error().message.toStdString());
    emit settingsRequested();
    return;
  }
  m_ctx.updateConfig(cfg);
  m_ctx.resetProviders(cfg.paths);
  emit stateChanged();
}

// ── Dialog data ─────────────────────────────────────

QCoro::QmlTask WorkspaceController::startupImpactData() {
  return loadStartupImpactData();
}

QCoro::Task<QVariantMap> WorkspaceController::loadStartupImpactData() {
  const std::optional<QString> pid = m_modInfo->selectedPackageId();
  const QStringList activePids = m_modInfo->activePackageIds();
  QPointer<WorkspaceController> guard(this);
  auto snapshot =
      co_await m_ctx.modService().startupImpact().snapshot(activePids, pid);
  if (!guard) co_return {};
  if (!snapshot || !snapshot->report) co_return {};
  co_return buildStartupImpact(*snapshot->report, activePids, pid,
                               snapshot->selectedAvg);
}

}  // namespace px::modrim
