#pragma once

#ifdef PX_HAS_STEAM

#include <QPointer>
#include <QUrl>

#include "ui/plugins/steam_workshop/bridge_obj.hpp"
#include "ui/plugins/steam_workshop/download_queue_model.hpp"
#include "ui/plugins/steam_workshop/plugin.hpp"
#include "ui/qml_view.hpp"

namespace px::modrim {

class SteamWorkshopController final : public QmlViewController {
  Q_OBJECT
  Q_PROPERTY(QObject* queueModel READ queueModel CONSTANT)
  Q_PROPERTY(bool hasWebEngine READ hasWebEngine CONSTANT)
  Q_PROPERTY(
      bool downloadEnabled READ downloadEnabled NOTIFY downloadEnabledChanged)
  Q_PROPERTY(QObject* webBridge READ webBridge CONSTANT)
  Q_PROPERTY(QString injectionScript READ injectionScript CONSTANT)

 public:
  static constexpr QmlViewMeta kQmlMeta{QLatin1StringView("steam_workshop"),
                                        QLatin1StringView("steam"),
                                        QLatin1StringView("Steam Workshop")};
  SteamWorkshopController(CoreContext& ctx, AppContext& app,
                          QObject* parent = nullptr);
  ~SteamWorkshopController() override;

  QUrl qmlSource() const override {
    return QUrl(QStringLiteral("qrc:/qt/qml/PxModRim/SteamWorkshopView.qml"));
  }

  QObject* queueModel() const { return m_queue; }
  bool hasWebEngine() const {
#ifdef PX_HAS_WEBENGINE
    return true;
#else
    return false;
#endif
  }
  bool downloadEnabled() const { return m_downloadEnabled; }
  QObject* webBridge() const { return m_bridge; }
  QString injectionScript() const { return m_injection; }

  Q_INVOKABLE void downloadRequested();
  Q_INVOKABLE void stopRequested();
  Q_INVOKABLE void removeItem(const QString& id);
  Q_INVOKABLE void clearQueue();
  Q_INVOKABLE void navigateHome();
  Q_INVOKABLE void navigateToUrl(const QString& text);
  Q_INVOKABLE void attachWebView(QObject* webView);
  Q_INVOKABLE static bool isSteamOrigin(const QUrl& url);

  Q_INVOKABLE void preload() override;
  void teardown() override;

 signals:
  void jsRequested(const QString& code);
  void urlRequested(const QUrl& url);
  void downloadEnabledChanged();

 private:
  void setDownloadEnabled(bool enabled);
  void runJs(const QString& code);
  void disconnectEvents();

  DownloadQueueModel* m_queue;
  SteamWorkshopUiPlugin* m_plugin = nullptr;
  PxModRimBridge* m_bridge = nullptr;
  QPointer<QObject> m_web;
  QString m_injection;
  bool m_downloadEnabled = true;
  bool m_tornDown = false;
  Event<QStringList>::Id m_badgesId = 0;
  Event<QStringList>::Id m_activeId = 0;
  Event<SidebarSync>::Id m_sidebarId = 0;
  Event<DownloadItemStatus>::Id m_statusId = 0;
  Event<bool>::Id m_busyId = 0;
  Event<QString>::Id m_uncheckId = 0;
  Event<std::monostate>::Id m_clearId = 0;
};

}  // namespace px::modrim
#endif
