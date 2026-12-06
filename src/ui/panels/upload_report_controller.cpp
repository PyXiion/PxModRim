#include "ui/panels/upload_report_controller.hpp"

#include <QClipboard>
#include <QGuiApplication>
#include <QPointer>
#include <utility>

#include <QCoro/QCoroFuture>
#include <QCoro/QCoroQmlTask>
#include <QCoro/QCoroTask>

#include "core/context.hpp"
#include "core/providers/base.hpp"
#include "core/support/report.hpp"
#include "ui/context.hpp"

namespace px::modrim {
namespace {

QString uploadEndpoint(const CoreContext& ctx) {
  QString endpoint = QString::fromStdString(ctx.config().log_upload_endpoint);
  if (endpoint.isEmpty()) endpoint = QString(support::kDefaultUploadEndpoint);
  return endpoint;
}

}  // namespace

UploadReportController::UploadReportController(CoreContext& ctx,
                                               Notifier* toast, QObject* parent)
    : QObject(parent), m_ctx(ctx), m_toast(toast) {}

void UploadReportController::setBusy(bool busy) {
  if (m_busy == busy) return;
  m_busy = busy;
  Q_EMIT busyChanged();
}

QCoro::QmlTask UploadReportController::upload() { return uploadReport(); }

QCoro::QmlTask UploadReportController::requestSaveToFile() {
  return saveReport();
}

QCoro::Task<QString> UploadReportController::buildReport() {
  const QPointer<UploadReportController> alive(this);
  support::ReportSource source{m_ctx.gameVersion(), m_ctx.config().paths,
                               m_ctx.allMods(), m_ctx.activeUuids()};
  QString report = co_await providers::runOnPool<QString>(
      nullptr,
      [source = std::move(source)] { return support::buildReport(source); });
  if (!alive) co_return QString{};
  co_return report;
}

QCoro::Task<void> UploadReportController::uploadReport() {
  if (m_busy) co_return;
  const quint64 generation = m_generation;
  setBusy(true);
  m_error.clear();
  m_url.clear();
  Q_EMIT errorChanged();
  Q_EMIT urlChanged();

  // Nothing below may touch `this` after an await without checking `alive`.
  const QPointer<UploadReportController> alive(this);
  QString report = co_await buildReport();
  if (!alive || stale(generation)) co_return;
  m_report = std::move(report);
  Q_EMIT reportChanged();

  support::PasteUploader uploader(m_ctx.network(), uploadEndpoint(m_ctx));
  auto result = co_await uploader.upload(m_report);
  if (!alive || stale(generation)) co_return;
  setBusy(false);
  if (!result) {
    m_error = result.error().message;
    Q_EMIT errorChanged();
    Q_EMIT uploadFailed(m_error);
    co_return;
  }
  m_url = *result;
  Q_EMIT urlChanged();
  QGuiApplication::clipboard()->setText(m_url);
  if (m_toast) m_toast->success(tr("Link copied: %1").arg(m_url), 5000);
  Q_EMIT uploaded(m_url);
}

QCoro::Task<void> UploadReportController::saveReport() {
  if (m_busy) co_return;
  const quint64 generation = m_generation;
  if (m_report.isEmpty()) {
    setBusy(true);
    const QPointer<UploadReportController> alive(this);
    QString report = co_await buildReport();
    if (!alive || stale(generation)) co_return;
    setBusy(false);
    m_report = std::move(report);
    Q_EMIT reportChanged();
    if (m_report.isEmpty()) co_return;
  }
  Q_EMIT saveToFileRequested(m_report);
}

void UploadReportController::copyUrl() const {
  if (m_url.isEmpty()) return;
  QGuiApplication::clipboard()->setText(m_url);
  if (m_toast) m_toast->success(tr("Link copied"), 2000);
}

void UploadReportController::clearResult() {
  // Cancels whatever the current generation is producing: its awaits resume
  // stale and discard their outcome.
  ++m_generation;
  setBusy(false);
  const bool hadUrl = !m_url.isEmpty();
  const bool hadError = !m_error.isEmpty();
  const bool hadReport = !m_report.isEmpty();
  if (!hadUrl && !hadError && !hadReport) return;
  m_url.clear();
  m_error.clear();
  m_report.clear();
  if (hadReport) Q_EMIT reportChanged();
  if (hadError) Q_EMIT errorChanged();
  if (hadUrl) Q_EMIT urlChanged();
}
}  // namespace px::modrim
