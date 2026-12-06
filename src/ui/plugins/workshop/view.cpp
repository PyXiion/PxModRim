#include "ui/plugins/workshop/view.hpp"

#include <QQmlContext>
#include <QQuickWidget>
#include <QVariantMap>

#include "ui/theme/palette.hpp"

namespace px::modrim::workshop {
namespace {
WorkshopCatalog& catalogOf(CoreContext& ctx) {
  return *static_cast<WorkshopCatalog*>(
      ctx.plugins().get(QStringLiteral("workshop_catalog")));
}
}  // namespace

WorkshopViewPanel::WorkshopViewPanel(CoreContext& ctx, QQmlEngine* engine,
                                     QWidget* parent, AppContext& app)
    : WorkshopViewPanel(ctx, engine, parent, app, catalogOf(ctx)) {}

WorkshopViewPanel::WorkshopViewPanel(CoreContext& ctx, QQmlEngine* engine,
                                     QWidget* parent, AppContext& app,
                                     WorkshopCatalog& catalog)
    : BaseViewPanel(ctx, engine, parent, app),
      m_controller(new WorkshopController(ctx, app, catalog, this)),
      m_qml(new QQuickWidget(engine, this)) {
  modsModel = m_controller->modsModel;
  collectionsModel = m_controller->collectionsModel;
  membersModel = m_controller->membersModel;
  m_qml->setObjectName(QStringLiteral("workshopView"));
  m_qml->setResizeMode(QQuickWidget::SizeRootObjectToView);
  m_qml->setClearColor(paletteColor(QStringLiteral("ELEVATE_0")));
  m_qml->setInitialProperties({{QStringLiteral("viewController"),
                                QVariant::fromValue<QObject*>(m_controller)}});
  m_qml->setSource(m_controller->qmlSource());
  m_root->addWidget(m_qml, 1);
}

WorkshopViewPanel::~WorkshopViewPanel() {
  // Workshop.qml bindings read the controller; the view must die while it is
  // still alive.
  delete m_qml;
  m_controller->teardown();
}

}  // namespace px::modrim::workshop
