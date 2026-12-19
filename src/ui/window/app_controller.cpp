#include "ui/window/app_controller.hpp"

#include <QApplication>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QScopeGuard>
#include <QScreen>
#include <QSettings>
#include <algorithm>
#include <chrono>
#include <ranges>
#include <tuple>
#include <utility>

#include <QCoro/QCoroFuture>
#include <QCoro/QCoroSignal>
#include <QtConcurrent/QtConcurrentRun>

#include "core/context.hpp"
#include "core/downloads/manager.hpp"
#include "core/mod_service.hpp"
#include "core/services/diagnostics_service.hpp"
#include "core/services/game_launcher.hpp"
#include "core/services/mod_watcher.hpp"
#include "core/version.hpp"
#include "ui/components/file_dialog_service.hpp"
#include "ui/components/qml_toast_notifier.hpp"
#include "ui/config.hpp"
#include "ui/context.hpp"
#include "ui/navigation.hpp"
#include "ui/panels/about_controller.hpp"
#include "ui/panels/settings_controller.hpp"
#include "ui/panels/upload_report_controller.hpp"
#include "ui/window/geometry.hpp"
#include "ui/workspace_grouping.hpp"

namespace px::modrim {

namespace {

// Matches the legacy bulk-update confirmation threshold.
constexpr qsizetype kUpdateConfirmThreshold = 25;

QString strategyLabel(LaunchStrategy strategy) {
  switch (strategy) {
    case LaunchStrategy::kDirect:
      return QStringLiteral("Direct executable");
    case LaunchStrategy::kSteam:
      return QStringLiteral("Steam");
  }
  return {};
}

QVariantMap confirmPrompt(QString title, QString message, QString detail,
                          QString acceptText, QString rejectText,
                          QString variant = QStringLiteral("warning"),
                          QString extraText = {}) {
  QVariantMap options{
      {QStringLiteral("title"), std::move(title)},
      {QStringLiteral("message"), std::move(message)},
      {QStringLiteral("detail"), std::move(detail)},
      {QStringLiteral("acceptText"), std::move(acceptText)},
      {QStringLiteral("rejectText"), std::move(rejectText)},
      {QStringLiteral("extraText"), std::move(extraText)},
      {QStringLiteral("variant"), std::move(variant)},
  };
  return options;
}

}  // namespace

AppController::AppController(CoreContext& ctx, AppContext& app,
                             QQmlEngine& engine, std::vector<QmlViewSpec> views,
                             WorkspaceGroupingBridge* grouping, QObject* parent)
    : QObject(parent),
      m_ctx(ctx),
      m_app(app),
      m_engine(&engine),
      m_quit([] { QCoreApplication::quit(); }),
      m_viewSpecs(std::move(views)),
      m_viewControllers(m_viewSpecs.size(), nullptr),
      m_grouping(grouping),
      m_updates(px::modrim::appVersion(), ctx.network()),
      m_strategyIndex(static_cast<int>(app.uiPrefs().launch_strategy)),
      m_railCollapsed(app.uiPrefs().rail_collapsed),
      m_startedWithoutGamePath(ctx.config().paths.game.empty()) {
  m_currentViewIndex = m_viewSpecs.empty() ? -1 : 0;
  m_activeProfileName = QStringLiteral("Default");
  m_statusCounts = {{QStringLiteral("total"), 0},
                    {QStringLiteral("active"), 0},
                    {QStringLiteral("errors"), 0},
                    {QStringLiteral("warnings"), 0}};

  m_fileDialogs = new FileDialogService(nullptr, this);
  m_toasts = new QmlToastNotifier(this);
  m_app.setToasts(m_toasts);
  m_settings = new SettingsController(ctx, app, *m_fileDialogs, this);
  m_about = new AboutController(m_toasts, this);
  m_upload = new UploadReportController(ctx, m_toasts, this);

  auto* context = engine.rootContext();
  context->setContextProperty(QStringLiteral("appController"), this);
  context->setContextProperty(QStringLiteral("settings"), m_settings);
  context->setContextProperty(QStringLiteral("aboutController"), m_about);
  context->setContextProperty(QStringLiteral("uploadController"), m_upload);

  for (const auto& spec : m_viewSpecs) {
    m_railTabs.append(QVariantMap{
        {QStringLiteral("viewId"), QString(spec.meta.viewId)},
        {QStringLiteral("icon"), QString(spec.meta.iconName)},
        {QStringLiteral("label"), QString(spec.meta.label)},
        {QStringLiteral("listsDownloads"), spec.meta.listsDownloads}});
  }

  QSettings saved;
  const QScreen* screen = QGuiApplication::primaryScreen();
  const QRect available =
      screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
  const QRect centred(available.center() - QPoint(700, 425), QSize(1400, 850));
  QRect desired = saved.value(QStringLiteral("window/geometry")).toRect();
  if (!desired.isValid()) desired = centred;
  const QRect fitted = fitWindowGeometry(desired, available);
  m_initialX = fitted.x();
  m_initialY = fitted.y();
  m_initialWidth = fitted.width();
  m_initialHeight = fitted.height();
  m_initialMaximized =
      saved.value(QStringLiteral("window/maximized"), false).toBool();

  connect(m_settings, &SettingsController::saved, this, [this] {
    emit settingsCloseRequested();
    const auto& initial = m_app.initialScale();
    if (initial.source == ScaleSource::kSaved &&
        m_app.uiPrefs().ui_scale != initial.scale) {
      m_toasts->info(
          QStringLiteral("Restart PxModRim to apply the interface scale."), 0,
          QStringLiteral("Restart now"), [this] { requestRestart(); });
    }
    reloadAfterSettings();
  });
  connect(m_about, &AboutController::uploadLogsRequested, this,
          [this] { emit uploadReportRequested(); });
  connect(m_upload, &UploadReportController::saveToFileRequested, this,
          [this](const QString& text) { saveUploadReport(text); });

  m_app.setNavigator([this](const QString& url) { openRoute(url); });
  m_activeConnection = m_ctx.activeStateChanged().connect([this](const auto&) {
    refreshUnsavedState();
    refreshStatusCounts(m_errorCount, m_warningCount);
  });
  m_modsConnection =
      m_ctx.modService().modsChanged.connect([this](const auto&) {
        refreshUnsavedState();
        refreshStatusCounts(m_errorCount, m_warningCount);
        refreshWatcherStatus();
        refreshStartupImpact();
      });
  m_externalConfigConnection =
      m_ctx.modService().externalModsConfigChanged.connect(
          [this](const auto&) { onExternalModsConfigChanged(); });

  auto& diagnostics = m_ctx.diagnosticsService();
  m_diagnosticsConnection = diagnostics.diagnosticsSummaryChanged.connect(
      [this](const DiagnosticsSummary& summary) {
        int errors = 0;
        int warnings = 0;
        for (auto it = summary.cbegin(); it != summary.cend(); ++it) {
          errors += it.value().hasErrors ? 1 : 0;
          warnings += it.value().hasWarnings ? 1 : 0;
        }
        refreshStatusCounts(errors, warnings);
      });
  m_statusConnection =
      diagnostics.statusMessageChanged.connect([this](const QString& message) {
        m_diagnosticStatusText = message;
        emit diagnosticStatusChanged();
      });
  m_taskConnection = diagnostics.backgroundTaskChanged.connect(
      [this](const QString& text) { setTaskText(text); });
  m_reloadProgressConnection = m_ctx.modService().reloadProgressChanged.connect(
      [this](const RefreshProgress& progress) {
        setReloadProgress(progress.text, progress.done, progress.total);
      });
  m_warningConnection = diagnostics.warningRaised.connect(
      [this](const QString& message) { m_toasts->warning(message); });

  m_configConnection = m_ctx.configChanged().connect(
      [this](const AppConfig&) { refreshWatcherStatus(); });

  auto& downloads = m_ctx.downloads();
  if (downloads.available()) {
    m_downloadBusyConnection = downloads.busyChanged.connect([this](bool busy) {
      // busyChanged precedes batchStarted, and a lazily created view only sees
      // the batch by being subscribed before it starts.
      if (busy) {
        for (std::size_t index = 0; index < m_viewSpecs.size(); ++index) {
          if (m_viewSpecs[index].meta.listsDownloads) {
            ensureViewController(static_cast<int>(index));
            break;
          }
        }
        setDownloadsProgress(QStringLiteral("Updating mods…"), 0, 0);
      }
      setDownloadsBusy(busy);
      refreshWatcherStatus();
    });
    m_downloadProgressConnection = downloads.downloadProgress.connect(
        [this](const DownloadProgress& progress) {
          setDownloadsProgress(
              QStringLiteral("Updating mods: %1 / %2 · %3 MB")
                  .arg(progress.completed)
                  .arg(progress.total)
                  .arg(progress.bytesDone / 1048576.0, 0, 'f', 0),
              progress.completed, progress.total);
        });
    m_downloadFinishedConnection = downloads.downloadFinished.connect(
        [this](const DownloadResult& result) { onDownloadsFinished(result); });
    m_downloadStatusConnection = downloads.statusMessageChanged.connect(
        [this](const QString& message) { m_toasts->info(message); });
  }

  refreshUnsavedState();
  refreshWatcherStatus();
  refreshStatusCounts(0, 0);
  refreshStartupImpact();

  qApp->installEventFilter(this);
}

AppController::~AppController() {
  qApp->removeEventFilter(this);
  m_app.setNavigator({});
  m_app.setToasts(nullptr);
  m_ctx.activeStateChanged().disconnect(m_activeConnection);
  m_ctx.modService().modsChanged.disconnect(m_modsConnection);
  m_ctx.modService().externalModsConfigChanged.disconnect(
      m_externalConfigConnection);
  auto& diagnostics = m_ctx.diagnosticsService();
  diagnostics.diagnosticsSummaryChanged.disconnect(m_diagnosticsConnection);
  diagnostics.statusMessageChanged.disconnect(m_statusConnection);
  diagnostics.backgroundTaskChanged.disconnect(m_taskConnection);
  m_ctx.modService().reloadProgressChanged.disconnect(
      m_reloadProgressConnection);
  diagnostics.warningRaised.disconnect(m_warningConnection);
  m_ctx.configChanged().disconnect(m_configConnection);
  auto& downloads = m_ctx.downloads();
  downloads.busyChanged.disconnect(m_downloadBusyConnection);
  downloads.downloadProgress.disconnect(m_downloadProgressConnection);
  downloads.downloadFinished.disconnect(m_downloadFinishedConnection);
  downloads.statusMessageChanged.disconnect(m_downloadStatusConnection);
  teardownViews();
  if (m_engine) {
    auto* context = m_engine->rootContext();
    const auto names = {
        QStringLiteral("appController"), QStringLiteral("settings"),
        QStringLiteral("aboutController"), QStringLiteral("uploadController")};
    for (const auto& name : names)
      context->setContextProperty(name, QVariant{});
  }
}

// ── Surfaces ────────────────────────────────────────

QVariantList AppController::railHelpEntries() const {
  return {
      QVariantMap{{QStringLiteral("id"), QStringLiteral("report_issue")},
                  {QStringLiteral("label"), QStringLiteral("Report Issue")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("upload_logs")},
          {QStringLiteral("label"), QStringLiteral("Log & System Info…")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("open_logs")},
          {QStringLiteral("label"), QStringLiteral("Open Logs Folder")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("shortcuts")},
          {QStringLiteral("label"), QStringLiteral("Keyboard Shortcuts")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("check_updates")},
          {QStringLiteral("label"), QStringLiteral("Check for Updates…")}},
      QVariantMap{{QStringLiteral("id"), QStringLiteral("about")},
                  {QStringLiteral("label"), QStringLiteral("About PxModRim")}},
  };
}

QVariantList AppController::shortcutRows() const {
  const auto row = [](const char* keys, const char* action,
                      const char* section) {
    return QVariantMap{
        {QStringLiteral("keys"), QString::fromLatin1(keys)},
        {QStringLiteral("action"), QString::fromLatin1(action)},
        {QStringLiteral("section"), QString::fromLatin1(section)}};
  };
  return {
      row("Ctrl+S", "Save mod list", "General"),
      row("Ctrl+,", "Settings", "General"),
      row("Ctrl+Q", "Quit", "General"),
      row("Alt / Esc", "Show or hide the menu bar", "General"),
      row("Ctrl+1–9", "Switch to view", "Views"),
      row("Ctrl+Tab", "Next view", "Views"),
      row("Ctrl+Shift+Tab", "Previous view", "Views"),
      row("Ctrl+F", "Focus search", "Views"),
      row("F11", "Toggle fullscreen", "Views"),
      row("F5", "Refresh mods", "Mods"),
      row("Ctrl+Shift+R", "Full mod rescan", "Mods"),
      row("F1", "About PxModRim", "Mods"),
      row("Up / Down", "Navigate mod list", "Mod list"),
      row("Shift+Up / Shift+Down", "Extend mod selection", "Mod list"),
      row("Return / Space", "Toggle selected mods", "Mod list"),
      row("Ctrl+A", "Select all mods", "Mod list"),
  };
}

QObject* AppController::settingsController() const { return m_settings; }
QObject* AppController::aboutController() const { return m_about; }
QObject* AppController::uploadReportController() const { return m_upload; }
QObject* AppController::toasts() const { return m_toasts; }
QObject* AppController::workspaceGrouping() const { return m_grouping; }

QString AppController::appVersion() const { return px::modrim::appVersion(); }

bool AppController::downloadsAvailable() const {
  return m_ctx.downloads().available();
}

QVariantList AppController::strategies() const {
  QVariantList list;
  for (const auto strategy :
       {LaunchStrategy::kDirect, LaunchStrategy::kSteam}) {
    list.append(
        QVariantMap{{QStringLiteral("index"), static_cast<int>(strategy)},
                    {QStringLiteral("label"), strategyLabel(strategy)}});
  }
  return list;
}

// ── Views ───────────────────────────────────────────

void AppController::start() {
  if (!m_viewSpecs.empty()) {
    activateView(m_currentViewIndex < 0 ? 0 : m_currentViewIndex);
  }
}

QmlViewController* AppController::ensureViewController(int index) {
  if (index < 0 || index >= static_cast<int>(m_viewSpecs.size())) {
    return nullptr;
  }
  auto*& controller = m_viewControllers[static_cast<std::size_t>(index)];
  if (!controller) {
    const QmlViewFactory& create =
        m_viewSpecs[static_cast<std::size_t>(index)].create;
    if (create) controller = create(m_ctx, m_app, this);
  }
  return controller;
}

QUrl AppController::viewSource(int index) {
  auto* controller = ensureViewController(index);
  return controller ? controller->qmlSource() : QUrl{};
}

QObject* AppController::viewController(int index) {
  return ensureViewController(index);
}

void AppController::activateView(int index) {
  auto* controller = ensureViewController(index);
  if (!controller) return;
  const bool changed = index != m_currentViewIndex;
  m_currentViewIndex = index;
  m_downloadsProgressShown = !m_viewSpecs[index].meta.listsDownloads;
  emit currentViewChanged();
  emit downloadsProgressShownChanged();
  emit viewChanged(index);
  if (changed) {
    hoverView(index - 1);
    hoverView(index + 1);
  }
}

void AppController::hoverView(int index) {
  if (auto* controller = ensureViewController(index)) controller->preload();
}

void AppController::openRoute(const QString& url) {
  const auto route = parseRoute(url);
  if (!route) return;
  if (route->viewId == kSettingsViewId) {
    openSettings();
    return;
  }
  for (std::size_t index = 0; index < m_viewSpecs.size(); ++index) {
    if (route->viewId == m_viewSpecs[index].meta.viewId) {
      activateView(static_cast<int>(index));
      auto* controller = m_viewControllers[index];
      if (controller) controller->openRoute(route->path);
      return;
    }
  }
}

void AppController::focusSearch() {
  if (auto* controller = ensureViewController(m_currentViewIndex)) {
    if (controller->focusSearch()) return;
  }
  for (std::size_t index = 0; index < m_viewSpecs.size(); ++index) {
    if (m_viewSpecs[index].meta.viewId == QLatin1StringView("mods")) {
      activateView(static_cast<int>(index));
      m_viewControllers[index]->focusSearch();
      return;
    }
  }
}

void AppController::nextView() {
  if (m_viewSpecs.empty()) return;
  activateView((m_currentViewIndex + 1) % static_cast<int>(m_viewSpecs.size()));
}

void AppController::previousView() {
  const int count = static_cast<int>(m_viewSpecs.size());
  if (count == 0) return;
  activateView(((m_currentViewIndex - 1) % count + count) % count);
}

void AppController::openDownloads() {
  for (std::size_t index = 0; index < m_viewSpecs.size(); ++index) {
    if (m_viewSpecs[index].meta.listsDownloads) {
      activateView(static_cast<int>(index));
      return;
    }
  }
}

void AppController::teardownViews() {
  if (m_viewsTornDown) return;
  m_viewsTornDown = true;
  for (auto* controller : m_viewControllers) {
    if (controller) controller->teardown();
  }
}

// ── Mod actions ─────────────────────────────────────

void AppController::save() { saveActiveMods(); }

QCoro::Task<bool> AppController::saveActiveMods() {
  QPointer<AppController> guard(this);
  const QStringList active = m_ctx.activeUuids();
  if (!co_await m_ctx.modService().saveActiveLayout(active)) {
    if (guard) m_toasts->warning(QStringLiteral("Config folder not set"));
    co_return false;
  }
  if (!guard) co_return false;
  refreshUnsavedState();
  m_toasts->success(QStringLiteral("Saved %1 active mods").arg(active.size()));
  co_return true;
}

void AppController::refresh() { reloadMods(false); }

void AppController::fullRescan() {
  emit fullRescanRequested();
  reloadMods(true);
}

QCoro::Task<void> AppController::reloadMods(bool full) {
  QPointer<AppController> guard(this);
  if (m_ctx.config().paths.game.empty()) {
    m_toasts->warning(QStringLiteral("Set the game folder in Settings first"));
    co_return;
  }
  const auto count = co_await m_app.refreshMods(full);
  if (!guard) co_return;
  if (!count) {
    m_toasts->error(count.error().message);
    co_return;
  }
  if (!*count) {
    m_toasts->warning(QStringLiteral("No mods found"));
    co_return;
  }
  m_toasts->success((full ? QStringLiteral("Rescanned %1 mods")
                          : QStringLiteral("Reloaded %1 mods"))
                        .arg(*count));
}

void AppController::autoSort() {
  if (m_app.uiPrefs().skip_sort_preview) {
    autoSortNow();
    return;
  }
  emit sortRequested();
}

void AppController::applyAutoSort() { autoSortNow(); }

QCoro::Task<void> AppController::autoSortNow() {
  QPointer<AppController> guard(this);
  const auto result = co_await m_ctx.autoSort();
  if (!guard) co_return;
  if (result.stale) {
    m_toasts->warning(
        QStringLiteral("Mods changed while sorting; the order was left as is"));
    co_return;
  }
  m_toasts->success(QStringLiteral("Sorted %1 mods in %2ms")
                        .arg(result.count)
                        .arg(result.elapsedMs, 0, 'f', 0));
}

void AppController::updateMods() { updateModsTask(); }

QCoro::Task<void> AppController::updateModsTask() {
  QPointer<AppController> guard(this);
  auto& downloads = m_ctx.downloads();
  if (!downloads.available()) co_return;
  if (downloads.isDownloading()) {
    downloads.cancel();
    co_return;
  }
  const auto ids = downloads.updatableIds(m_ctx.allMods().values());
  if (ids.isEmpty()) {
    m_toasts->info(QStringLiteral("No downloaded mods to update"));
    co_return;
  }
  if (ids.size() >= kUpdateConfirmThreshold) {
    const auto outcome = co_await askConfirm(confirmPrompt(
        QStringLiteral("Update Mods"),
        QStringLiteral("Update %1 downloaded mod(s)?").arg(ids.size()),
        QStringLiteral("Only mods managed by a download source are updated."),
        QStringLiteral("Update"), QStringLiteral("Cancel"),
        QStringLiteral("primary")));
    if (!guard || outcome.result != 1) co_return;
  }
  m_toasts->info(QStringLiteral("Updating %1 mods…").arg(ids.size()));
  const auto result = co_await downloads.downloadMods(ids);
  if (!guard) co_return;
  if (!result) m_toasts->error(result.error().message);
}

void AppController::onDownloadsFinished(const DownloadResult& result) {
  const qsizetype ok = result.succeeded.size();
  const qsizetype failed = result.failed.size();
  const qsizetype changed = result.changed.size();
  if (!ok && !failed) {
    m_toasts->info(QStringLiteral("Download cancelled"));
    return;
  }
  const QString summary =
      QStringLiteral("%1 updated, %2 unchanged").arg(changed).arg(ok - changed);
  if (failed) {
    const auto names = m_ctx.downloads().namesById(m_ctx.allMods().values());
    QStringList shown;
    for (const auto& id : result.failed | std::views::take(3))
      shown.append(names.value(id, id));
    m_toasts->warning(QStringLiteral("%1, %2 failed: %3%4")
                          .arg(summary)
                          .arg(failed)
                          .arg(shown.join(QStringLiteral(", ")),
                               failed > 3 ? QStringLiteral("…") : QString()));
  } else {
    m_toasts->success(summary);
  }
  if (changed) m_app.refreshMods();
}

// ── Header state ────────────────────────────────────

void AppController::setStrategy(int index) {
  if (index != static_cast<int>(LaunchStrategy::kDirect) &&
      index != static_cast<int>(LaunchStrategy::kSteam)) {
    return;
  }
  if (m_strategyIndex == index) return;
  m_strategyIndex = index;
  m_app.uiPrefs().launch_strategy = static_cast<LaunchStrategy>(index);
  savePrefs();
  emit strategyChanged();
}

void AppController::minimize() { emit minimizeRequested(); }

void AppController::maximize() { emit maximizeToggleRequested(); }

void AppController::closeWindow() { requestClose(); }

void AppController::dragStarted() { emit dragStartRequested(); }

void AppController::toggleFullscreen() { emit toggleFullscreenRequested(); }

void AppController::setMaximized(bool value) {
  if (m_maximized == value) return;
  m_maximized = value;
  emit maximizedChanged();
}

void AppController::setRailCollapsed(bool collapsed) {
  if (m_railCollapsed == collapsed) return;
  m_railCollapsed = collapsed;
  m_app.uiPrefs().rail_collapsed = collapsed;
  savePrefs();
  emit railCollapsedChanged();
}

void AppController::setMenuBarVisible(bool visible) {
  if (m_menuBarVisible == visible) return;
  m_menuBarVisible = visible;
  emit menuBarVisibleChanged();
}

void AppController::setActiveProfileName(const QString& name) {
  if (m_activeProfileName == name) return;
  m_activeProfileName = name;
  emit activeProfileNameChanged();
}

void AppController::saveWindowGeometry(int x, int y, int width, int height,
                                       bool maximized) {
  QSettings settings;
  if (!maximized) {
    settings.setValue(QStringLiteral("window/geometry"),
                      QRect(x, y, width, height));
  }
  settings.setValue(QStringLiteral("window/maximized"), maximized);
  settings.sync();
}

void AppController::setLaunchState(const QString& state) {
  if (m_launchState == state) return;
  m_launchState = state;
  emit launchStateChanged();
}

void AppController::setDownloadsBusy(bool busy) {
  if (m_downloadsBusy == busy) return;
  m_downloadsBusy = busy;
  emit downloadsBusyChanged();
}

void AppController::setDownloadsProgress(const QString& text, int value,
                                         int total) {
  m_downloadsText = text;
  m_downloadsValue = value;
  m_downloadsTotal = total;
  emit downloadsProgressChanged();
}

void AppController::setTaskText(const QString& text) {
  if (m_dbTaskText == text) return;
  m_dbTaskText = text;
  emit taskTextChanged();
}

void AppController::setReloadProgress(const QString& text, int value,
                                      int total) {
  if (m_refreshText == text && m_refreshValue == value &&
      m_refreshTotal == total) {
    return;
  }
  m_refreshText = text;
  m_refreshValue = value;
  m_refreshTotal = total;
  emit taskTextChanged();
}

void AppController::refreshUnsavedState() {
  const bool unsaved = m_ctx.hasUnsavedActiveChanges();
  if (m_unsavedChanges == unsaved) return;
  m_unsavedChanges = unsaved;
  emit unsavedChangesChanged();
}

void AppController::refreshStatusCounts(int errors, int warnings) {
  m_errorCount = errors;
  m_warningCount = warnings;
  m_statusCounts = {{QStringLiteral("total"), m_ctx.allMods().size()},
                    {QStringLiteral("active"), m_ctx.activeUuids().size()},
                    {QStringLiteral("errors"), errors},
                    {QStringLiteral("warnings"), warnings}};
  emit statusCountsChanged();
}

void AppController::refreshWatcherStatus() {
  const auto& watcher = m_ctx.modService().watcher();
  const auto directories = watcher.watchedDirectories();
  QString text =
      directories.isEmpty()
          ? QStringLiteral("Not watching")
          : QStringLiteral("Watching %1 folders").arg(directories.size());
  if (watcher.isDownloading()) text += QStringLiteral(" · paused for download");
  if (m_watcherStatusText == text) return;
  m_watcherStatusText = text;
  emit watcherStatusChanged();
}

QCoro::Task<void> AppController::refreshStartupImpact() {
  QPointer<AppController> guard(this);
  const quint64 token = ++m_impactToken;
  QStringList emptyPids;
  const auto result = co_await m_ctx.modService().startupImpact().snapshot(
      emptyPids, std::nullopt);
  if (!guard || token != m_impactToken) co_return;
  QString text = QStringLiteral("Not measured");
  if (result && result->report && result->report->loadingTimeS > 0) {
    text = QStringLiteral("%1s measured")
               .arg(result->report->loadingTimeS, 0, 'f', 1);
  }
  if (m_startupImpactText == text) co_return;
  m_startupImpactText = text;
  emit startupImpactChanged();
}

void AppController::savePrefs() {
  if (const auto saved = saveUiPrefs(m_app.uiPrefs(), m_ctx.configService());
      !saved) {
    m_toasts->error(saved.error().message);
  }
}

// ── Dialogs & help ──────────────────────────────────

void AppController::openSettings() { emit settingsRequested(); }

void AppController::openAbout() { emit aboutRequested(); }

void AppController::openShortcuts() { emit shortcutsRequested(); }

void AppController::openUploadReport() { emit uploadReportRequested(); }

void AppController::checkUpdatesForUser() { checkUpdates(true); }

void AppController::reportIssue() { m_about->openReportIssue(); }

void AppController::openLogs() {
  QDesktopServices::openUrl(
      QUrl::fromLocalFile(QDir(configDir()).filePath(QStringLiteral("logs"))));
}

void AppController::runHelpAction(const QString& key) {
  if (key == QLatin1StringView("report_issue")) {
    reportIssue();
  } else if (key == QLatin1StringView("upload_logs")) {
    openUploadReport();
  } else if (key == QLatin1StringView("open_logs")) {
    openLogs();
  } else if (key == QLatin1StringView("shortcuts")) {
    openShortcuts();
  } else if (key == QLatin1StringView("check_updates")) {
    checkUpdatesForUser();
  } else if (key == QLatin1StringView("about")) {
    openAbout();
  }
}

void AppController::skipUpdate() {
  if (m_pendingUpdateTag.isEmpty()) return;
  m_app.uiPrefs().skipped_update_tag = m_pendingUpdateTag.toStdString();
  savePrefs();
}

void AppController::clearUpdate() {
  if (m_updateInfo.isEmpty()) return;
  m_updateInfo.clear();
  emit updateInfoChanged();
}

void AppController::requestProfiles() { emit profilesRequested(); }

void AppController::filterErrors() { emit filterErrorsRequested(); }

void AppController::filterWarnings() { emit filterWarningsRequested(); }

void AppController::openStartupImpact() { emit startupImpactRequested(); }

void AppController::startStartupUpdateCheck() { checkUpdates(false); }

QCoro::Task<void> AppController::checkUpdates(bool manual) {
  if (m_checkingUpdates) co_return;
  m_checkingUpdates = true;
  QPointer<AppController> guard(this);
  const auto release = co_await m_updates.check();
  if (!guard || m_closing) co_return;
  if (!release) {
    m_checkingUpdates = false;
    if (manual) m_toasts->error(QStringLiteral("Could not check for updates"));
    co_return;
  }
  if (!release->has_value()) {
    m_checkingUpdates = false;
    if (manual) m_toasts->success(QStringLiteral("PxModRim is up to date"));
    co_return;
  }
  const auto& info = **release;
  m_checkingUpdates = false;
  if (!manual && info.tag.toStdString() == m_app.uiPrefs().skipped_update_tag) {
    co_return;
  }
  m_pendingUpdateTag = info.tag;
  m_updateInfo = {
      {QStringLiteral("releaseTag"), info.tag},
      {QStringLiteral("currentVersion"), m_updates.currentVersion()},
      {QStringLiteral("notes"), info.notes},
      {QStringLiteral("releaseUrl"), info.url},
      {QStringLiteral("notesAreMarkdown"), true}};
  emit updateInfoChanged();
  emit updateRequested();
}

QCoro::Task<void> AppController::saveUploadReport(QString text) {
  QPointer<AppController> guard(this);
  const auto path = co_await m_fileDialogs->pickSaveFile(
      QStringLiteral("Save Log & System Info"),
      QStringLiteral("pxmodrim-report.txt"),
      QStringLiteral("Text files (*.txt);;All files (*)"));
  if (!guard || !path || path->isEmpty()) co_return;
  QFile file(*path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate |
                 QIODevice::Text) ||
      file.write(text.toUtf8()) < 0) {
    m_toasts->error(
        QStringLiteral("Could not save the report to %1").arg(*path));
    co_return;
  }
  m_toasts->success(QStringLiteral("Report saved to %1").arg(*path));
}

// ── Launch ──────────────────────────────────────────

void AppController::launch() { launchGame(); }

QCoro::Task<bool> AppController::confirmLaunch(bool AppConfig::* setting,
                                               const QVariantMap& options) {
  QPointer<AppController> guard(this);
  const auto outcome = co_await askConfirm(options);
  if (!guard || outcome.result != 1) co_return false;
  if (outcome.dontAskAgain) {
    auto config = m_ctx.config();
    config.*setting = false;
    const auto saved = m_ctx.configService().save(kConfigFile, config);
    if (!saved) {
      m_toasts->error(saved.error().message);
      co_return false;
    }
    m_ctx.updateConfig(std::move(config));
  }
  co_return true;
}

QCoro::Task<void> AppController::launchGame() {
  if (m_launchState != QLatin1StringView("idle")) co_return;
  setLaunchState(QStringLiteral("launching"));
  QPointer<AppController> guard(this);
  auto& launcher = m_ctx.gameLauncher();
  const auto config = m_ctx.config();
  const bool running =
      config.launch_confirm_running &&
      co_await QtConcurrent::run([&launcher] { return launcher.isRunning(); });
  if (!guard || m_closing) co_return;
  const int errors = m_ctx.diagnosticsService().activeErrorCount();
  const auto abort = [this, guard] {
    if (guard) setLaunchState(QStringLiteral("idle"));
  };

  QVariantMap alreadyRunning{
      {QStringLiteral("title"), QStringLiteral("Game Already Running")},
      {QStringLiteral("message"),
       QStringLiteral("RimWorld is already running.")},
      {QStringLiteral("detail"),
       QStringLiteral(
           "A second copy can overwrite the first one's saves and settings.")},
      {QStringLiteral("acceptText"), QStringLiteral("Launch Anyway")},
      {QStringLiteral("rejectText"), QStringLiteral("Cancel")},
      {QStringLiteral("variant"), QStringLiteral("warning")},
      {QStringLiteral("showDontAskAgain"), true},
  };
  if (running) {
    if (!co_await confirmLaunch(&AppConfig::launch_confirm_running,
                                alreadyRunning)) {
      abort();
      co_return;
    }
    if (!guard || m_closing) co_return;
  }

  QVariantMap modErrors{
      {QStringLiteral("title"), QStringLiteral("Mod List Has Errors")},
      {QStringLiteral("message"),
       QStringLiteral("%1 active mod(s) have errors.").arg(errors)},
      {QStringLiteral("detail"),
       QStringLiteral(
           "Missing dependencies or wrong load order can crash the game.")},
      {QStringLiteral("acceptText"), QStringLiteral("Launch Anyway")},
      {QStringLiteral("rejectText"), QStringLiteral("Cancel")},
      {QStringLiteral("variant"), QStringLiteral("warning")},
      {QStringLiteral("showDontAskAgain"), true},
  };
  if (config.launch_confirm_errors && errors > 0) {
    if (!co_await confirmLaunch(&AppConfig::launch_confirm_errors, modErrors)) {
      abort();
      co_return;
    }
    if (!guard || m_closing) co_return;
  }

  QVariantMap unsavedPrompt{
      {QStringLiteral("title"), QStringLiteral("Unsaved Changes")},
      {QStringLiteral("message"),
       QStringLiteral("The active mod list has unsaved changes.")},
      {QStringLiteral("detail"),
       QStringLiteral(
           "The list is saved to ModsConfig.xml before the game starts.")},
      {QStringLiteral("acceptText"), QStringLiteral("Save and Launch")},
      {QStringLiteral("rejectText"), QStringLiteral("Cancel")},
      {QStringLiteral("variant"), QStringLiteral("warning")},
      {QStringLiteral("showDontAskAgain"), true},
  };
  if (config.launch_confirm_unsaved && m_unsavedChanges) {
    if (!co_await confirmLaunch(&AppConfig::launch_confirm_unsaved,
                                unsavedPrompt)) {
      abort();
      co_return;
    }
    if (!guard || m_closing) co_return;
  }

  if (!co_await m_ctx.modService().saveActiveLayout(m_ctx.activeUuids())) {
    if (guard) {
      m_toasts->warning(
          QStringLiteral("Config folder not set — mod list won't be saved"));
    }
  }
  if (!guard || m_closing) co_return;
  const auto result = co_await launcher.launch(m_app.uiPrefs().launch_strategy);
  if (!guard || m_closing) co_return;
  if (!result) {
    m_toasts->warning(result.error().message);
    abort();
    co_return;
  }
  m_toasts->success(*result);
  const auto after = m_ctx.config().after_launch;
  if (!co_await launcher.waitForStart()) {
    if (guard && !m_closing) {
      m_toasts->warning(QStringLiteral("Game did not start"));
      abort();
    }
    co_return;
  }
  if (!guard || m_closing) co_return;
  setLaunchState(QStringLiteral("running"));
  if (after == AfterLaunch::kClose && !m_unsavedChanges) {
    requestClose();
    co_return;
  }
  if (after == AfterLaunch::kMinimize) emit minimizeRequested();
  const auto code = co_await launcher.waitForExit();
  if (!guard || m_closing) co_return;
  if (code && *code) {
    m_toasts->warning(QStringLiteral("Game exited with code %1").arg(*code));
  } else {
    m_toasts->info(QStringLiteral("Game closed"));
  }
  // The game writes a new startup report; import it before refreshing the bar.
  (void)co_await m_ctx.modService().startupImpact().load();
  if (!guard || m_closing) co_return;
  refreshStartupImpact();
  if (after == AfterLaunch::kMinimize) emit restoreWindowRequested();
  abort();
}

// ── Confirmation & close ────────────────────────────

QCoro::Task<AppController::ConfirmOutcome> AppController::askConfirm(
    QVariantMap options) {
  QPointer<AppController> guard(this);
  while (m_confirmPending) {
    co_await qCoro(this, &AppController::confirmationFinished);
    if (!guard) co_return {};
    if (!m_confirmPending) break;
  }
  m_confirmOptions = std::move(options);
  m_confirmPending = true;
  emit confirmOptionsChanged();
  emit confirmRequested();
  const auto answer =
      co_await qCoro(this, &AppController::confirmationResolved);
  if (!guard) co_return {};
  ConfirmOutcome outcome;
  outcome.result = std::get<0>(answer);
  outcome.dontAskAgain = std::get<1>(answer);
  co_return outcome;
}

void AppController::resolveConfirm(int result, bool dontAskAgain) {
  if (!m_confirmPending) return;
  m_confirmPending = false;
  emit confirmationResolved(result, dontAskAgain);
  emit confirmationFinished();
}

void AppController::requestClose() {
  if (m_closing) return;
  m_closing = true;
  closeFlow();
}

void AppController::setAppQuitCallback(std::function<void()> callback) {
  m_quit = std::move(callback);
}

void AppController::finishClose() {
  teardownViews();
  if (!m_quit) return;
  const auto quit = std::move(m_quit);
  m_quit = nullptr;
  quit();
}

void AppController::setModalOpen(bool open) { m_modalOpen = open; }

void AppController::requestRestart() {
  if (m_closing) return;
  m_restartRequested = true;
  requestClose();
}

QCoro::Task<void> AppController::closeFlow() {
  QPointer<AppController> guard(this);
  if (m_ctx.hasUnsavedActiveChanges()) {
    const auto outcome = co_await askConfirm(confirmPrompt(
        QStringLiteral("Unsaved Changes"),
        QStringLiteral("The active mod list has unsaved changes."),
        QStringLiteral(
            "Save before closing, discard the changes, or cancel closing."),
        QStringLiteral("Save changes"), QStringLiteral("Cancel"),
        QStringLiteral("warning"), QStringLiteral("Discard changes")));
    if (!guard) co_return;
    if (outcome.result == 0) {
      m_closing = false;
      m_restartRequested = false;
      co_return;
    }
    if (outcome.result == 1 && !co_await saveActiveMods()) {
      if (!guard) co_return;
      m_closing = false;
      m_restartRequested = false;
      co_return;
    }
  }
  if (!guard) co_return;
  teardownViews();
  emit closeAccepted();
}

void AppController::onExternalModsConfigChanged() {
  handleExternalConfigChange();
}

QCoro::Task<void> AppController::handleExternalConfigChange() {
  QPointer<AppController> guard(this);
  if (m_closing || m_externalPromptOpen) co_return;
  m_externalPromptOpen = true;
  const auto release = qScopeGuard([this] { m_externalPromptOpen = false; });
  const auto outcome = co_await askConfirm(confirmPrompt(
      QStringLiteral("ModsConfig.xml Changed"),
      QStringLiteral("The game's mod list was changed outside PxModRim."),
      QStringLiteral(
          "Reload the list from disk, or keep the edits made here. Keeping "
          "them replaces the file the next time the list is saved."),
      QStringLiteral("Reload from disk"), QStringLiteral("Keep my edits"),
      QStringLiteral("warning")));
  if (!guard || m_closing) co_return;
  if (outcome.result == 1) {
    m_ctx.modService().reloadActiveFromDisk();
  } else {
    m_ctx.modService().keepActiveEdits();
  }
  refreshUnsavedState();
}

QCoro::Task<void> AppController::reloadAfterSettings() {
  QPointer<AppController> guard(this);
  const auto reloaded = co_await m_ctx.modService().reload();
  if (!guard) co_return;
  if (!reloaded) {
    m_toasts->error(reloaded.error().message);
    co_return;
  }
  if (m_startedWithoutGamePath && !m_app.pluginsInitialized() &&
      !m_ctx.config().paths.game.empty()) {
    if (auto initialized = co_await m_app.initAll(); !initialized) {
      if (guard) m_toasts->error(initialized.error().message);
      co_return;
    }
    if (!guard) co_return;
    startStartupUpdateCheck();
  }
  m_toasts->success(QStringLiteral("Settings saved"));
}

// ── Menu bar key handling ───────────────────────────

bool AppController::eventFilter(QObject* object, QEvent* event) {
  if (event->type() == QEvent::ApplicationActivate) {
    if (!m_closing) m_ctx.modService().watcher().checkNow();
    return QObject::eventFilter(object, event);
  }
  if (event->type() == QEvent::KeyPress) {
    auto* key = static_cast<QKeyEvent*>(event);
    // A modal QML dialog or native file picker owns Escape until it closes.
    const bool modal =
        m_modalOpen || QApplication::activeModalWidget() != nullptr;
    if (!modal && key->key() == Qt::Key_Alt &&
        (key->modifiers() & ~Qt::AltModifier) == Qt::NoModifier &&
        !key->isAutoRepeat()) {
      setMenuBarVisible(!m_menuBarVisible);
      return true;
    }
    if (!modal && key->key() == Qt::Key_Escape && m_menuBarVisible) {
      setMenuBarVisible(false);
      return true;
    }
  }
  return QObject::eventFilter(object, event);
}

}  // namespace px::modrim
