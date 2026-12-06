#pragma once

#include <QCoro/QCoroQmlTask>

#include "core/downloads/manager.hpp"
#include "ui/plugins/downloads/model.hpp"
#include "ui/qml_view.hpp"

namespace px::modrim {

class DownloadsController final : public QmlViewController {
  Q_OBJECT
  Q_PROPERTY(QObject* model READ model CONSTANT)

 public:
  static constexpr QmlViewMeta kQmlMeta{QLatin1StringView("downloads"),
                                        QLatin1StringView("download"),
                                        QLatin1StringView("Downloads"), true};
  DownloadsController(CoreContext& ctx, AppContext& app,
                      QObject* parent = nullptr);
  ~DownloadsController() override;

  QUrl qmlSource() const override {
    return QUrl(QStringLiteral("qrc:/qt/qml/PxModRim/Downloads.qml"));
  }

  QObject* model() const { return m_model; }
  Q_INVOKABLE void stop();
  Q_INVOKABLE QCoro::QmlTask retryFailed();
  void teardown() override;

 private:
  QCoro::Task<void> retryFailedAsync();
  void disconnectEvents();

  DownloadManager& m_downloads;
  DownloadsModel* m_model;
  Event<QStringList>::Id m_batchId = 0;
  Event<DownloadItemStatus>::Id m_statusId = 0;
  Event<DownloadItemTitle>::Id m_titleId = 0;
  Event<QString>::Id m_phaseId = 0;
  Event<DownloadResult>::Id m_finishedId = 0;
  Event<bool>::Id m_busyId = 0;
  bool m_tornDown = false;
};

}  // namespace px::modrim
