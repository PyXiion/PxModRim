#include "ui/plugins/downloads/controller.hpp"

#include <spdlog/spdlog.h>

#include "core/context.hpp"

namespace px::modrim {

DownloadsController::DownloadsController(CoreContext& ctx, AppContext& app,
                                         QObject* parent)
    : QmlViewController(ctx, app, parent),
      m_downloads(ctx.downloads()),
      m_model(new DownloadsModel(this)) {
  m_model->setBusy(m_downloads.isDownloading());
  m_batchId = m_downloads.batchStarted.connect([this](const QStringList& ids) {
    m_model->begin(ids, m_downloads.namesById(m_ctx.allMods().values()));
  });
  m_statusId = m_downloads.downloadItemStatusChanged.connect(
      [this](const DownloadItemStatus& status) { m_model->apply(status); });
  m_titleId = m_downloads.downloadItemTitled.connect(
      [this](const DownloadItemTitle& item) { m_model->setTitle(item); });
  m_phaseId = m_downloads.downloadPhaseChanged.connect(
      [this](const QString& phase) { m_model->setPhase(phase); });
  m_finishedId = m_downloads.downloadFinished.connect(
      [this](const DownloadResult&) { m_model->finish(); });
  m_busyId = m_downloads.busyChanged.connect(
      [this](bool busy) { m_model->setBusy(busy); });
}

DownloadsController::~DownloadsController() { disconnectEvents(); }

void DownloadsController::teardown() { disconnectEvents(); }

void DownloadsController::disconnectEvents() {
  if (m_tornDown) return;
  m_tornDown = true;
  m_downloads.batchStarted.disconnect(m_batchId);
  m_downloads.downloadItemStatusChanged.disconnect(m_statusId);
  m_downloads.downloadItemTitled.disconnect(m_titleId);
  m_downloads.downloadPhaseChanged.disconnect(m_phaseId);
  m_downloads.downloadFinished.disconnect(m_finishedId);
  m_downloads.busyChanged.disconnect(m_busyId);
}

void DownloadsController::stop() {
  if (!m_tornDown) m_downloads.cancel();
}

QCoro::QmlTask DownloadsController::retryFailed() { return retryFailedAsync(); }

QCoro::Task<void> DownloadsController::retryFailedAsync() {
  if (m_tornDown) co_return;
  auto ids = m_model->failedIds();
  if (ids.isEmpty()) co_return;
  auto result = co_await m_downloads.downloadMods(std::move(ids));
  if (!result)
    spdlog::warn("downloads retry not started: {}",
                 result.error().message.toStdString());
}

}  // namespace px::modrim
