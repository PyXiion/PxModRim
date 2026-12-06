#include "ui/plugins/steam_workshop/view.hpp"

#ifdef PX_HAS_STEAM

#include <QHBoxLayout>
#include <QQmlContext>
#include <QQuickWidget>
#include <QShowEvent>
#include <QVariantMap>

#include "ui/theme/palette.hpp"

namespace px::modrim {

SteamWorkshopViewPanel::SteamWorkshopViewPanel(CoreContext& ctx,
                                               QQmlEngine* engine,
                                               QWidget* parent, AppContext& app)
    : BaseViewPanel(ctx, engine, parent, app),
      m_qml(new QQuickWidget(engine, this)) {
  m_qml->setObjectName(QStringLiteral("workshopView"));
  m_qml->setResizeMode(QQuickWidget::SizeRootObjectToView);
  m_qml->setClearColor(paletteColor(QStringLiteral("ELEVATE_0")));
  m_root->addWidget(m_qml, 1);
}

SteamWorkshopViewPanel::~SteamWorkshopViewPanel() { teardown(); }

void SteamWorkshopViewPanel::ensureInitialized() {
  if (m_initialized) return;
  m_initialized = true;
  m_controller = new SteamWorkshopController(m_ctx, m_app, this);
  m_qml->setInitialProperties({{QStringLiteral("viewController"),
                                QVariant::fromValue<QObject*>(m_controller)}});
  m_qml->setSource(m_controller->qmlSource());
  m_controller->preload();
}

void SteamWorkshopViewPanel::navigateHome() {
  if (m_controller) m_controller->navigateHome();
}

void SteamWorkshopViewPanel::navigateToUrl(const QString& text) {
  if (m_controller) m_controller->navigateToUrl(text);
}

void SteamWorkshopViewPanel::preload() { ensureInitialized(); }
void SteamWorkshopViewPanel::showEvent(QShowEvent* event) {
  BaseViewPanel::showEvent(event);
  ensureInitialized();
}

void SteamWorkshopViewPanel::teardown() {
  if (!m_initialized) return;
  // The QML bindings read the controller, so unload the view before tearing it
  // down.
  m_qml->setSource({});
  if (m_controller) m_controller->teardown();
}

}  // namespace px::modrim
#endif
