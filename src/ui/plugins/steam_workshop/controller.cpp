#include "ui/plugins/steam_workshop/controller.hpp"

#ifdef PX_HAS_STEAM

#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <spdlog/spdlog.h>

#include "ui/context.hpp"
#include "ui/plugins/steam_workshop/bridge_obj.hpp"

namespace px::modrim {
namespace {
const QUrl kWorkshopUrl(
    QStringLiteral("https://steamcommunity.com/workshop/browse/?appid=294100"));

QString jsonArgument(const QJsonValue& value) {
  const auto json =
      QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
  return QString::fromUtf8(json.constData() + 1, json.size() - 2);
}

QString injection() {
  QFile js(
      QStringLiteral(":/qt/qml/PxModRim/plugins/steam_workshop/inject.js"));
  if (!js.open(QIODevice::ReadOnly)) {
    spdlog::warn(
        "Steam Workshop injection bundle is absent; browser download controls "
        "are unavailable");
    return {};
  }
  QFile css(
      QStringLiteral(":/qt/qml/PxModRim/plugins/steam_workshop/inject.css"));
  QString styles;
  if (css.open(QIODevice::ReadOnly)) styles = QString::fromUtf8(css.readAll());
  return QStringLiteral("var CSS_STYLES = %1;\n%2")
      .arg(jsonArgument(styles), QString::fromUtf8(js.readAll()));
}
}  // namespace

SteamWorkshopController::SteamWorkshopController(CoreContext& ctx,
                                                 AppContext& app,
                                                 QObject* parent)
    : QmlViewController(ctx, app, parent),
      m_queue(new DownloadQueueModel(this)),
      m_injection(injection()) {
  m_plugin = static_cast<SteamWorkshopUiPlugin*>(
      m_app.plugins().get(QStringLiteral("steamworkshop")));
  if (!m_plugin) return;
  m_bridge = new PxModRimBridge(*m_plugin, this);
  m_bridge->setObjectName(QStringLiteral("workshopBridge"));
  m_badgesId =
      m_plugin->badgesRefreshRequested.connect([this](const QStringList& ids) {
        runJs(QStringLiteral(
                  "if (window.__pxmSetInstalled) window.__pxmSetInstalled(%1)")
                  .arg(jsonArgument(QJsonArray::fromStringList(ids))));
      });
  m_activeId =
      m_plugin->activeRefreshRequested.connect([this](const QStringList& ids) {
        runJs(QStringLiteral(
                  "if (window.__pxmSetActive) window.__pxmSetActive(%1)")
                  .arg(jsonArgument(QJsonArray::fromStringList(ids))));
      });
  m_sidebarId =
      m_plugin->sidebarSyncRequested.connect([this](const SidebarSync& sync) {
        m_queue->syncFrom(sync.checkedIds, sync.statuses);
      });
  m_statusId = m_plugin->itemStatusChanged.connect(
      [this](const DownloadItemStatus& status) {
        m_queue->updateStatus(status.modId, status.status, status.bytesDone,
                              status.bytesTotal);
      });
  m_busyId = m_plugin->downloadBusyChanged.connect(
      [this](bool busy) { setDownloadEnabled(!busy); });
  m_uncheckId =
      m_plugin->uncheckModRequested.connect([this](const QString& id) {
        runJs(QStringLiteral(
                  "if (window.__pxmUncheckMod) window.__pxmUncheckMod(%1);")
                  .arg(jsonArgument(id)));
      });
  m_clearId =
      m_plugin->clearCheckedRequested.connect([this](const std::monostate&) {
        runJs(QStringLiteral(
            "if (window.__pxmClearChecked) window.__pxmClearChecked();"));
      });
  setDownloadEnabled(!m_plugin->isDownloading());
}

SteamWorkshopController::~SteamWorkshopController() { teardown(); }

void SteamWorkshopController::preload() {
  if (m_tornDown || !m_plugin) return;
  setDownloadEnabled(!m_plugin->isDownloading());
  m_plugin->syncAll();
}

void SteamWorkshopController::teardown() {
  if (m_tornDown) return;
  m_tornDown = true;
  if (m_bridge) m_bridge->setPage(nullptr);
  if (m_web) {
    QMetaObject::invokeMethod(m_web, "stop");
    m_web->setProperty("url", QUrl(QStringLiteral("about:blank")));
  }
  m_web.clear();
  disconnectEvents();
}

void SteamWorkshopController::disconnectEvents() {
  if (!m_plugin) return;
  m_plugin->badgesRefreshRequested.disconnect(m_badgesId);
  m_plugin->activeRefreshRequested.disconnect(m_activeId);
  m_plugin->sidebarSyncRequested.disconnect(m_sidebarId);
  m_plugin->itemStatusChanged.disconnect(m_statusId);
  m_plugin->downloadBusyChanged.disconnect(m_busyId);
  m_plugin->uncheckModRequested.disconnect(m_uncheckId);
  m_plugin->clearCheckedRequested.disconnect(m_clearId);
  m_plugin = nullptr;
}

void SteamWorkshopController::setDownloadEnabled(bool enabled) {
  if (m_downloadEnabled == enabled) return;
  m_downloadEnabled = enabled;
  emit downloadEnabledChanged();
}

void SteamWorkshopController::runJs(const QString& code) {
  if (!m_tornDown) emit jsRequested(code);
}

void SteamWorkshopController::downloadRequested() {
  if (!m_tornDown && m_plugin) m_plugin->requestDownload();
}

void SteamWorkshopController::stopRequested() {
  if (!m_tornDown && m_plugin) m_plugin->stopDownload();
}

void SteamWorkshopController::removeItem(const QString& id) {
  if (!m_tornDown && m_plugin) m_plugin->removeItem(id);
}

void SteamWorkshopController::clearQueue() {
  if (!m_tornDown && m_plugin) m_plugin->clearQueue();
}

void SteamWorkshopController::navigateHome() {
  if (!m_tornDown) emit urlRequested(kWorkshopUrl);
}

void SteamWorkshopController::navigateToUrl(const QString& text) {
  if (m_tornDown || text.isEmpty()) return;
  auto url = QUrl::fromUserInput(text);
  if (!url.isValid()) return;
  if (!isSteamOrigin(url)) {
    QDesktopServices::openUrl(url);
    return;
  }
  emit urlRequested(url);
}

void SteamWorkshopController::attachWebView(QObject* webView) {
  m_web = webView;
  if (m_bridge) m_bridge->setPage(webView);
}

bool SteamWorkshopController::isSteamOrigin(const QUrl& url) {
  if (!url.isValid() || url.scheme() != QLatin1String("https")) return false;
  const auto host = url.host();
  return host == QLatin1String("steamcommunity.com") ||
         host.endsWith(QLatin1String(".steamcommunity.com"));
}

}  // namespace px::modrim
#endif
