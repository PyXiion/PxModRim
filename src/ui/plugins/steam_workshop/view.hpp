#pragma once

#ifdef PX_HAS_STEAM

#include <QUrl>

#include "ui/plugins/steam_workshop/controller.hpp"
#include "ui/views/base.hpp"

class QQuickWidget;
class QShowEvent;

namespace px::modrim {

class SteamWorkshopViewPanel final : public BaseViewPanel {
  Q_OBJECT
 public:
  static constexpr RailViewMeta kRailMeta{QLatin1StringView("steam_workshop"),
                                          QLatin1StringView("steam"),
                                          QLatin1StringView("Steam Workshop")};
  SteamWorkshopViewPanel(CoreContext& ctx, QQmlEngine* engine, QWidget* parent,
                         AppContext& app);
  ~SteamWorkshopViewPanel() override;
  void preload() override;
  void teardown() override;
  Q_INVOKABLE void navigateHome();
  Q_INVOKABLE void navigateToUrl(const QString& text);
  Q_INVOKABLE static bool isSteamOrigin(const QUrl& url) {
    return SteamWorkshopController::isSteamOrigin(url);
  }

 protected:
  void showEvent(QShowEvent* event) override;

 private:
  void ensureInitialized();

  SteamWorkshopController* m_controller = nullptr;
  QQuickWidget* m_qml;
  bool m_initialized = false;
};

}  // namespace px::modrim
#endif
