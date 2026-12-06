#include "ui/panels/settings_controller.hpp"

#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QPointer>
#include <utility>
#include <vector>

#include "core/config.hpp"
#include "core/loading.hpp"
#include "core/mod_service.hpp"
#include "core/sort/community_service.hpp"
#include "ui/components/file_dialog_service.hpp"
#include "ui/config.hpp"
#include "ui/context.hpp"
#include "ui/settings_section.hpp"

namespace px::modrim {

namespace {

const QMap<QString, QString> kBrowseTitles{
    {QStringLiteral("game"), QStringLiteral("Select RimWorld Game Folder")},
    {QStringLiteral("local"), QStringLiteral("Select Local Mods Folder")},
    {QStringLiteral("workshop"), QStringLiteral("Select Workshop Mods Folder")},
    {QStringLiteral("config"), QStringLiteral("Select RimWorld Config Folder")},
};

QString describeScaleOverride(const ResolvedScale& scale) {
  if (scale.source == ScaleSource::kSaved) return {};
  if (scale.source == ScaleSource::kQtEnv) {
    return QStringLiteral(
               "Overridden by the QT_SCALE_FACTOR environment variable "
               "(%1); this setting has no effect while it is set.")
        .arg(scale.qtScaleFactor);
  }
  const QString origin = scale.source == ScaleSource::kCli
                             ? QStringLiteral("--ui-scale")
                             : QStringLiteral("PX_UI_SCALE");
  return QStringLiteral(
             "This session uses %1% from %2; the saved value applies "
             "when that is removed.")
      .arg(scale.scale)
      .arg(origin);
}

}  // namespace

SettingsController::SettingsController(CoreContext& ctx, AppContext& app,
                                       FileDialogService& fileDialogs,
                                       QObject* parent)
    : QObject(parent),
      m_ctx(ctx),
      m_app(app),
      m_fileDialogs(fileDialogs),
      m_scaleOverrideNote(describeScaleOverride(app.initialScale())) {
  reload();
}

void SettingsController::reload() {
  setError({});
  rebuild();
}

void SettingsController::rebuild() {
  const auto& cfg = m_ctx.config();
  const auto text = [](const std::string& value) {
    return QString::fromStdString(value);
  };
  m_initial = {
      {QStringLiteral("game"), text(cfg.paths.game)},
      {QStringLiteral("local"), text(cfg.paths.local)},
      {QStringLiteral("workshop"), text(cfg.paths.workshop)},
      {QStringLiteral("config"), text(cfg.paths.config_folder)},
      {QStringLiteral("compact"), cfg.compact_mod_list},
      {QStringLiteral("uiScale"), m_app.uiPrefs().ui_scale},
      {QStringLiteral("launchArgs"), text(cfg.launch_args)},
      {QStringLiteral("launchWrapper"), text(cfg.launch_wrapper)},
      {QStringLiteral("afterLaunch"), static_cast<int>(cfg.after_launch)},
      {QStringLiteral("confirmErrors"), cfg.launch_confirm_errors},
      {QStringLiteral("confirmUnsaved"), cfg.launch_confirm_unsaved},
      {QStringLiteral("confirmRunning"), cfg.launch_confirm_running},
      {QStringLiteral("useAltIds"), cfg.sort.use_alternative_package_ids},
      {QStringLiteral("checkMissing"), cfg.sort.check_missing_dependencies},
      {QStringLiteral("useCommunity"), cfg.sort.use_community_rules},
      {QStringLiteral("skipSortPreview"), m_app.uiPrefs().skip_sort_preview}};

  for (auto* section : m_sectionObjects) section->deleteLater();
  m_sectionObjects.clear();
  m_sections.clear();
  for (const auto& factory : m_app.settingsSections()) {
    auto* section = factory(this);
    m_sectionObjects.push_back(section);
    m_sections.append(
        QVariantMap{{QStringLiteral("title"), section->title()},
                    {QStringLiteral("source"), section->source().toString()},
                    {QStringLiteral("section"),
                     QVariant::fromValue(static_cast<QObject*>(section))}});
  }

  const auto path = communityRulesFile();
  if (!m_communityBusy) {
    m_communityStatus = QFileInfo::exists(path)
                            ? QStringLiteral("Found: ") + path
                            : QStringLiteral("Not downloaded");
  }
  m_cacheAvailable = !cfg.paths.config_folder.empty();
  if (!m_cacheBusy) {
    m_cacheStatus = m_cacheAvailable
                        ? QStringLiteral("Cache ready")
                        : QStringLiteral("No config folder — not available");
  }
  if (!m_communityBusy) {
    m_communityProgressText.clear();
    m_communityProgress = 0;
    m_communityProgressTotal = 100;
  }

  emit initialChanged();
  emit sectionsChanged();
  emit communityChanged();
  emit cacheChanged();
}

void SettingsController::browse(const QString& key) { browseFor(key); }

QCoro::Task<void> SettingsController::browseFor(const QString& key) {
  if (!kBrowseTitles.contains(key)) co_return;
  QPointer<SettingsController> guard(this);
  const auto path =
      co_await m_fileDialogs.pickDirectory(kBrowseTitles.value(key));
  if (!guard || !path) co_return;
  emit pathPicked(key, *path);
}

QString SettingsController::localCandidate(const QString& gamePath) const {
  const auto path = QDir(gamePath).filePath(QStringLiteral("Mods"));
  return QFileInfo(path).isDir() ? path : QString{};
}

void SettingsController::autoDetect() {
  const auto paths = detectGamePaths();
  const std::pair<const char*, const std::string*> values[]{
      {"game", &paths.game},
      {"local", &paths.local},
      {"workshop", &paths.workshop},
      {"config", &paths.config_folder}};
  for (const auto& [key, value] : values) {
    if (!value->empty())
      emit pathPicked(QString::fromLatin1(key), QString::fromStdString(*value));
  }
}

QCoro::QmlTask SettingsController::downloadCommunityRules() {
  return downloadRules();
}

QCoro::Task<void> SettingsController::downloadRules() {
  if (m_communityBusy) co_return;
  m_communityBusy = true;
  m_communityStatus = QStringLiteral("Downloading…");
  m_communityProgressText = QStringLiteral("Starting download…");
  m_communityProgress = 0;
  m_communityProgressTotal = 100;
  emit communityChanged();

  sort::CommunityRulesService service(m_ctx.configService(), m_ctx.network());
  QPointer<SettingsController> guard(this);
  // The coroutine frame outlives the dialog when it closes mid-download, so
  // the progress state lives there instead of on `this`.
  LoadingState loading;
  connect(&loading, &LoadingState::changed, this,
          [this](const QString& status, int, int current, int total) {
            m_communityProgressText = status;
            m_communityProgress = current;
            m_communityProgressTotal = total;
            emit communityChanged();
          });
  const auto path = co_await service.ensureRules(loading);
  if (!guard) co_return;
  m_communityStatus = path ? QStringLiteral("Downloaded: ") + *path
                           : QStringLiteral("Download failed");
  m_communityProgressText.clear();
  m_communityBusy = false;
  emit communityChanged();
}

QCoro::QmlTask SettingsController::clearCache() { return clearImpactCache(); }

QCoro::Task<void> SettingsController::clearImpactCache() {
  if (m_cacheBusy) co_return;
  m_cacheBusy = true;
  m_cacheStatus = QStringLiteral("Clearing…");
  emit cacheChanged();

  QPointer<SettingsController> guard(this);
  const auto result = co_await m_ctx.modService().startupImpact().clear();
  if (!guard) co_return;
  m_cacheStatus = result ? QStringLiteral("Cache cleared")
                         : QStringLiteral("Error: ") + result.error().message;
  m_cacheBusy = false;
  emit cacheChanged();
}

void SettingsController::save(const QVariantMap& values) {
  auto config = m_ctx.config();
  const auto text = [&values](const char* key) {
    return values.value(QLatin1String(key)).toString().trimmed().toStdString();
  };
  config.paths.game = text("game");
  config.paths.local = text("local");
  config.paths.workshop = text("workshop");
  config.paths.config_folder = text("config");
  config.sort.use_alternative_package_ids =
      values.value(QStringLiteral("useAltIds")).toBool();
  config.sort.check_missing_dependencies =
      values.value(QStringLiteral("checkMissing")).toBool();
  config.sort.use_community_rules =
      values.value(QStringLiteral("useCommunity")).toBool();
  config.compact_mod_list = values.value(QStringLiteral("compact")).toBool();
  config.launch_args = text("launchArgs");
  config.launch_wrapper = text("launchWrapper");
  config.after_launch = static_cast<AfterLaunch>(
      values.value(QStringLiteral("afterLaunch")).toInt());
  config.launch_confirm_errors =
      values.value(QStringLiteral("confirmErrors")).toBool();
  config.launch_confirm_unsaved =
      values.value(QStringLiteral("confirmUnsaved")).toBool();
  config.launch_confirm_running =
      values.value(QStringLiteral("confirmRunning")).toBool();

  for (auto* section : m_sectionObjects) {
    if (auto result = section->apply(); !result) {
      setError(result.error().message);
      return;
    }
  }

  if (auto saved = m_ctx.configService().save(kConfigFile, config); !saved) {
    setError(saved.error().message);
    return;
  }

  auto prefs = m_app.uiPrefs();
  prefs.ui_scale = clampUiScale(
      values.value(QStringLiteral("uiScale"), prefs.ui_scale).toInt());
  prefs.skip_sort_preview =
      values.value(QStringLiteral("skipSortPreview"), prefs.skip_sort_preview)
          .toBool();
  if (auto saved = saveUiPrefs(prefs, m_ctx.configService()); !saved) {
    setError(saved.error().message);
    return;
  }

  m_app.uiPrefs() = prefs;
  m_ctx.updateConfig(config);
  m_ctx.resetProviders(config.paths);
  setError({});
  emit saved();
}

void SettingsController::cancel() { emit cancelRequested(); }

void SettingsController::setError(QString message) {
  if (m_error == message) return;
  m_error = std::move(message);
  emit errorChanged();
}

}  // namespace px::modrim
