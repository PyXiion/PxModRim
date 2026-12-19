#include "ui/plugins/downloads/view.hpp"

#include <QQmlContext>
#include <QQuickWidget>
#include <QVariantMap>

#include "ui/theme/palette.hpp"

namespace px::modrim {

DownloadsViewPanel::DownloadsViewPanel(CoreContext& ctx, QQmlEngine* engine,
                                       QWidget* parent, AppContext& app)
    : BaseViewPanel(ctx, engine, parent, app),
      m_controller(new DownloadsController(ctx, app, this)),
      m_qml(new QQuickWidget(engine, this)) {
  m_qml->setObjectName(QStringLiteral("downloadsView"));
  m_qml->setResizeMode(QQuickWidget::SizeRootObjectToView);
  m_qml->setClearColor(paletteColor(QStringLiteral("ELEVATE_0")));
  m_qml->setInitialProperties({{QStringLiteral("viewController"),
                                QVariant::fromValue<QObject*>(m_controller)}});
  m_qml->setSource(m_controller->qmlSource());
  m_root->addWidget(m_qml, 1);
}

DownloadsViewPanel::~DownloadsViewPanel() {
  // The QML bindings read the controller's model, so the view must die first.
  delete m_qml;
  m_controller->teardown();
}

void DownloadsViewPanel::stop() { m_controller->stop(); }

QCoro::QmlTask DownloadsViewPanel::retryFailed() {
  return m_controller->retryFailed();
}

}  // namespace px::modrim
