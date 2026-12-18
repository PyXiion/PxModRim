#pragma once

#include <QCoro/QCoroQmlTask>

#include "ui/plugins/downloads/controller.hpp"
#include "ui/views/base.hpp"

class QQuickWidget;

namespace px::modrim {

class DownloadsViewPanel final : public BaseViewPanel {
  Q_OBJECT
 public:
  static constexpr RailViewMeta kRailMeta{QLatin1StringView("downloads"),
                                          QLatin1StringView("download"),
                                          QLatin1StringView("Downloads"), true};
  DownloadsViewPanel(CoreContext& ctx, QQmlEngine* engine, QWidget* parent,
                     AppContext& app);
  ~DownloadsViewPanel() override;
  Q_INVOKABLE void stop();
  Q_INVOKABLE QCoro::QmlTask retryFailed();

 private:
  DownloadsController* m_controller;
  QQuickWidget* m_qml;
};

}  // namespace px::modrim
