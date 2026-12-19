#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <vector>

#include <QCoro/QCoroTask>

#include "core/config.hpp"
#include "core/downloads/types.hpp"
#include "core/events.hpp"
#include "core/mod_service.hpp"
#include "core/models/view/diagnostics.hpp"
#include "core/services/update_service.hpp"
#include "ui/qml_view.hpp"

class QQmlEngine;

namespace px::modrim {

class AboutController;
class AppContext;
class CoreContext;
class FileDialogService;
class QmlToastNotifier;
class SettingsController;
class UploadReportController;
class WorkspaceGroupingBridge;

// Pure-QObject shell controller: owns the QML view controllers, window chrome
// intents, mod actions, dialogs and option persistence that the legacy
// MainWindow and its panels did with widgets.
class AppController : public QObject {
  Q_OBJECT

  // ── Views & shortcuts ─────────────────────────────
  Q_PROPERTY(QVariantList railTabs READ railTabs CONSTANT)
  Q_PROPERTY(QVariantList railHelpEntries READ railHelpEntries CONSTANT)
  Q_PROPERTY(
      int currentViewIndex READ currentViewIndex NOTIFY currentViewChanged)
  Q_PROPERTY(QVariantList shortcutRows READ shortcutRows CONSTANT)

  // ── Controllers & surfaces ────────────────────────
  Q_PROPERTY(QObject* settingsController READ settingsController CONSTANT)
  Q_PROPERTY(QObject* aboutController READ aboutController CONSTANT)
  Q_PROPERTY(
      QObject* uploadReportController READ uploadReportController CONSTANT)
  Q_PROPERTY(QObject* toasts READ toasts CONSTANT)
  Q_PROPERTY(QObject* workspaceGrouping READ workspaceGrouping CONSTANT)

  // ── Header ────────────────────────────────────────
  Q_PROPERTY(bool isFrameless READ isFrameless CONSTANT)
  Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
  Q_PROPERTY(bool downloadsAvailable READ downloadsAvailable CONSTANT)
  Q_PROPERTY(QVariantList strategies READ strategies CONSTANT)
  Q_PROPERTY(int strategyIndex READ strategyIndex NOTIFY strategyChanged)
  Q_PROPERTY(
      bool maximized READ maximized WRITE setMaximized NOTIFY maximizedChanged)
  Q_PROPERTY(
      bool unsavedChanges READ unsavedChanges NOTIFY unsavedChangesChanged)
  Q_PROPERTY(QString launchState READ launchState NOTIFY launchStateChanged)
  Q_PROPERTY(QString taskText READ taskText NOTIFY taskTextChanged)
  Q_PROPERTY(int taskValue READ taskValue NOTIFY taskTextChanged)
  Q_PROPERTY(int taskTotal READ taskTotal NOTIFY taskTextChanged)
  Q_PROPERTY(bool downloadsBusy READ downloadsBusy NOTIFY downloadsBusyChanged)
  Q_PROPERTY(bool downloadsProgressShown READ downloadsProgressShown NOTIFY
                 downloadsProgressShownChanged)
  Q_PROPERTY(
      QString downloadsText READ downloadsText NOTIFY downloadsProgressChanged)
  Q_PROPERTY(
      int downloadsValue READ downloadsValue NOTIFY downloadsProgressChanged)
  Q_PROPERTY(
      int downloadsTotal READ downloadsTotal NOTIFY downloadsProgressChanged)
  Q_PROPERTY(QString activeProfileName READ activeProfileName WRITE
                 setActiveProfileName NOTIFY activeProfileNameChanged)

  // ── Status bar ────────────────────────────────────
  Q_PROPERTY(
      QVariantMap statusCounts READ statusCounts NOTIFY statusCountsChanged)
  Q_PROPERTY(QString watcherStatusText READ watcherStatusText NOTIFY
                 watcherStatusChanged)
  Q_PROPERTY(QString startupImpactText READ startupImpactText NOTIFY
                 startupImpactChanged)
  Q_PROPERTY(QString diagnosticStatusText READ diagnosticStatusText NOTIFY
                 diagnosticStatusChanged)

  // ── Window ────────────────────────────────────────
  Q_PROPERTY(bool menuBarVisible READ menuBarVisible WRITE setMenuBarVisible
                 NOTIFY menuBarVisibleChanged)
  Q_PROPERTY(bool railCollapsed READ railCollapsed WRITE setRailCollapsed NOTIFY
                 railCollapsedChanged)
  Q_PROPERTY(int initialX READ initialX CONSTANT)
  Q_PROPERTY(int initialY READ initialY CONSTANT)
  Q_PROPERTY(int initialWidth READ initialWidth CONSTANT)
  Q_PROPERTY(int initialHeight READ initialHeight CONSTANT)
  Q_PROPERTY(bool initialMaximized READ initialMaximized CONSTANT)

  // ── Dialogs ───────────────────────────────────────
  Q_PROPERTY(QVariantMap confirmOptions READ confirmOptions NOTIFY
                 confirmOptionsChanged)
  Q_PROPERTY(QVariantMap updateInfo READ updateInfo NOTIFY updateInfoChanged)

 private:
  using DiagnosticsSummary = QHash<QString, view::ModDiagnosticsView>;

 public:
  struct ConfirmOutcome {
    // 0 = rejected, 1 = accepted, 2 = the extra (left-aligned) action.
    int result = 0;
    bool dontAskAgain = false;
  };

  AppController(CoreContext& ctx, AppContext& app, QQmlEngine& engine,
                std::vector<QmlViewSpec> views,
                WorkspaceGroupingBridge* grouping = nullptr,
                QObject* parent = nullptr);
  ~AppController() override;

  bool restartRequested() const noexcept { return m_restartRequested; }
  void startStartupUpdateCheck();
  // AppWindow.qml runs finishClose() after the window's close event so the
  // event loop ends even though quitOnLastWindowClosed is disabled.
  void setAppQuitCallback(std::function<void()> callback);
  Q_INVOKABLE void finishClose();
  Q_INVOKABLE void setModalOpen(bool open);

  QVariantList railTabs() const { return m_railTabs; }
  QVariantList railHelpEntries() const;
  int currentViewIndex() const { return m_currentViewIndex; }
  QVariantList shortcutRows() const;
  QObject* settingsController() const;
  QObject* aboutController() const;
  QObject* uploadReportController() const;
  QObject* toasts() const;
  QObject* workspaceGrouping() const;

  bool isFrameless() const { return true; }
  QString appVersion() const;
  bool downloadsAvailable() const;
  QVariantList strategies() const;
  int strategyIndex() const { return m_strategyIndex; }
  bool maximized() const { return m_maximized; }
  bool unsavedChanges() const { return m_unsavedChanges; }
  const QString& launchState() const { return m_launchState; }
  QString taskText() const {
    return m_refreshText.isEmpty() ? m_dbTaskText : m_refreshText;
  }
  int taskValue() const { return m_refreshText.isEmpty() ? 0 : m_refreshValue; }
  int taskTotal() const { return m_refreshText.isEmpty() ? 0 : m_refreshTotal; }
  bool downloadsBusy() const { return m_downloadsBusy; }
  bool downloadsProgressShown() const { return m_downloadsProgressShown; }
  const QString& downloadsText() const { return m_downloadsText; }
  int downloadsValue() const { return m_downloadsValue; }
  int downloadsTotal() const { return m_downloadsTotal; }
  const QString& activeProfileName() const { return m_activeProfileName; }
  QVariantMap statusCounts() const { return m_statusCounts; }
  const QString& watcherStatusText() const { return m_watcherStatusText; }
  const QString& startupImpactText() const { return m_startupImpactText; }
  const QString& diagnosticStatusText() const { return m_diagnosticStatusText; }
  bool menuBarVisible() const { return m_menuBarVisible; }
  bool railCollapsed() const { return m_railCollapsed; }
  int initialX() const { return m_initialX; }
  int initialY() const { return m_initialY; }
  int initialWidth() const { return m_initialWidth; }
  int initialHeight() const { return m_initialHeight; }
  bool initialMaximized() const { return m_initialMaximized; }
  QVariantMap confirmOptions() const { return m_confirmOptions; }
  QVariantMap updateInfo() const { return m_updateInfo; }

  // ── Views ─────────────────────────────────────────
  // Activates rail index 0; called by AppWindow once the QML tree exists.
  Q_INVOKABLE void start();
  Q_INVOKABLE void activateView(int index);
  Q_INVOKABLE void hoverView(int index);
  Q_INVOKABLE QUrl viewSource(int index);
  Q_INVOKABLE QObject* viewController(int index);
  Q_INVOKABLE void openRoute(const QString& url);
  Q_INVOKABLE void focusSearch();
  Q_INVOKABLE void nextView();
  Q_INVOKABLE void previousView();
  Q_INVOKABLE void openDownloads();

  // ── Mod actions ───────────────────────────────────
  Q_INVOKABLE void save();
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void fullRescan();
  // Emits sortRequested() unless the diff preview is skipped, in which case it
  // sorts directly. M4 wires the preview dialog to sortRequested().
  Q_INVOKABLE void autoSort();
  // Runs the core sort without the preview flow.
  Q_INVOKABLE void applyAutoSort();
  Q_INVOKABLE void updateMods();

  // ── Header & window ───────────────────────────────
  Q_INVOKABLE void launch();
  Q_INVOKABLE void setStrategy(int index);
  Q_INVOKABLE void minimize();
  Q_INVOKABLE void maximize();
  Q_INVOKABLE void closeWindow();
  Q_INVOKABLE void dragStarted();
  Q_INVOKABLE void toggleFullscreen();
  Q_INVOKABLE void setMaximized(bool value);
  Q_INVOKABLE void setRailCollapsed(bool collapsed);
  Q_INVOKABLE void setMenuBarVisible(bool visible);
  Q_INVOKABLE void setActiveProfileName(const QString& name);
  Q_INVOKABLE void saveWindowGeometry(int x, int y, int width, int height,
                                      bool maximized);

  // ── Dialogs & help ────────────────────────────────
  Q_INVOKABLE void openSettings();
  Q_INVOKABLE void openAbout();
  Q_INVOKABLE void openShortcuts();
  Q_INVOKABLE void openUploadReport();
  Q_INVOKABLE void checkUpdatesForUser();
  Q_INVOKABLE void reportIssue();
  Q_INVOKABLE void openLogs();
  Q_INVOKABLE void runHelpAction(const QString& key);
  Q_INVOKABLE void skipUpdate();
  Q_INVOKABLE void clearUpdate();

  // ── Status-bar hooks (M3/M4) ──────────────────────
  Q_INVOKABLE void requestProfiles();
  Q_INVOKABLE void filterErrors();
  Q_INVOKABLE void filterWarnings();
  Q_INVOKABLE void openStartupImpact();

  // ── Close & confirmation ──────────────────────────
  Q_INVOKABLE void requestClose();
  Q_INVOKABLE void requestRestart();
  // QML reports ConfirmDialog's outcome through this single entry point.
  Q_INVOKABLE void resolveConfirm(int result, bool dontAskAgain);

 signals:
  void currentViewChanged();
  void viewChanged(int index);
  void strategyChanged();
  void maximizedChanged();
  void unsavedChangesChanged();
  void launchStateChanged();
  void taskTextChanged();
  void downloadsBusyChanged();
  void downloadsProgressShownChanged();
  void downloadsProgressChanged();
  void activeProfileNameChanged();
  void statusCountsChanged();
  void watcherStatusChanged();
  void startupImpactChanged();
  void diagnosticStatusChanged();
  void menuBarVisibleChanged();
  void railCollapsedChanged();
  void confirmOptionsChanged();
  void confirmationResolved(int result, bool dontAskAgain);
  void confirmationFinished();
  void updateInfoChanged();

  void closeAccepted();
  void minimizeRequested();
  void maximizeToggleRequested();
  void restoreWindowRequested();
  void dragStartRequested();
  void toggleFullscreenRequested();

  void settingsRequested();
  void settingsCloseRequested();
  void aboutRequested();
  void shortcutsRequested();
  void uploadReportRequested();
  void updateRequested();
  void confirmRequested();

  // Intent hooks the M3/M4 workspace and ProfilesDialog connect to.
  void sortRequested();
  void fullRescanRequested();
  void profilesRequested();
  void filterErrorsRequested();
  void filterWarningsRequested();
  void startupImpactRequested();

 protected:
  bool eventFilter(QObject* object, QEvent* event) override;

 private:
  QmlViewController* ensureViewController(int index);
  void teardownViews();
  void refreshUnsavedState();
  void refreshStatusCounts(int errors, int warnings);
  void refreshWatcherStatus();
  void savePrefs();
  void setLaunchState(const QString& state);
  void setDownloadsBusy(bool busy);
  void setDownloadsProgress(const QString& text, int value, int total);
  void setTaskText(const QString& text);
  void setReloadProgress(const QString& text, int value, int total);
  void onDownloadsFinished(const DownloadResult& result);
  void onExternalModsConfigChanged();

  QCoro::Task<void> reloadMods(bool full);
  QCoro::Task<bool> saveActiveMods();
  QCoro::Task<void> autoSortNow();
  QCoro::Task<void> updateModsTask();
  QCoro::Task<void> launchGame();
  QCoro::Task<bool> confirmLaunch(bool AppConfig::* setting,
                                  const QVariantMap& options);
  QCoro::Task<ConfirmOutcome> askConfirm(QVariantMap options);
  QCoro::Task<void> closeFlow();
  QCoro::Task<void> checkUpdates(bool manual);
  QCoro::Task<void> handleExternalConfigChange();
  QCoro::Task<void> refreshStartupImpact();
  QCoro::Task<void> reloadAfterSettings();
  QCoro::Task<void> saveUploadReport(QString text);

  CoreContext& m_ctx;
  AppContext& m_app;
  QPointer<QQmlEngine> m_engine;
  std::function<void()> m_quit;
  std::vector<QmlViewSpec> m_viewSpecs;
  std::vector<QmlViewController*> m_viewControllers;
  WorkspaceGroupingBridge* m_grouping = nullptr;
  FileDialogService* m_fileDialogs = nullptr;
  QmlToastNotifier* m_toasts = nullptr;
  SettingsController* m_settings = nullptr;
  AboutController* m_about = nullptr;
  UploadReportController* m_upload = nullptr;
  services::UpdateService m_updates;

  QVariantList m_railTabs;
  QVariantMap m_statusCounts;
  QVariantMap m_confirmOptions;
  QVariantMap m_updateInfo;
  int m_currentViewIndex = -1;
  int m_strategyIndex = 0;
  int m_errorCount = 0;
  int m_warningCount = 0;
  int m_downloadsValue = 0;
  int m_downloadsTotal = 0;
  int m_initialX = 0;
  int m_initialY = 0;
  int m_initialWidth = 1400;
  int m_initialHeight = 850;
  bool m_initialMaximized = false;
  bool m_maximized = false;
  bool m_unsavedChanges = false;
  bool m_downloadsBusy = false;
  bool m_downloadsProgressShown = true;
  bool m_menuBarVisible = false;
  bool m_railCollapsed = false;
  bool m_startedWithoutGamePath = false;
  bool m_restartRequested = false;
  bool m_closing = false;
  bool m_confirmPending = false;
  bool m_checkingUpdates = false;
  bool m_viewsTornDown = false;
  bool m_externalPromptOpen = false;
  bool m_modalOpen = false;
  QString m_launchState = QStringLiteral("idle");
  QString m_dbTaskText;
  QString m_refreshText;
  int m_refreshValue = 0;
  int m_refreshTotal = 0;
  QString m_downloadsText;
  QString m_activeProfileName;
  QString m_watcherStatusText;
  QString m_startupImpactText = QStringLiteral("Not measured");
  QString m_diagnosticStatusText;
  QString m_pendingUpdateTag;
  quint64 m_impactToken = 0;

  Event<QStringList>::Id m_activeConnection = 0;
  Event<std::monostate>::Id m_modsConnection = 0;
  Event<std::monostate>::Id m_externalConfigConnection = 0;
  Event<DiagnosticsSummary>::Id m_diagnosticsConnection = 0;
  Event<QString>::Id m_statusConnection = 0;
  Event<QString>::Id m_taskConnection = 0;
  Event<RefreshProgress>::Id m_reloadProgressConnection = 0;
  Event<QString>::Id m_warningConnection = 0;
  Event<QString>::Id m_downloadStatusConnection = 0;
  Event<bool>::Id m_downloadBusyConnection = 0;
  Event<DownloadProgress>::Id m_downloadProgressConnection = 0;
  Event<DownloadResult>::Id m_downloadFinishedConnection = 0;
  Event<AppConfig>::Id m_configConnection = 0;
};

}  // namespace px::modrim
