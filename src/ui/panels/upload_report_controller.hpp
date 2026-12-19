#pragma once

#include <QObject>
#include <QString>

#include <QCoro/QCoroQmlTask>

namespace px::modrim {
class CoreContext;
class Notifier;

// Builds the anonymized diagnostic report, uploads it to the configured paste
// service and exposes the outcome to UploadReportDialog.qml. Saving the report
// is not done here: saveToFileRequested() hands the text to the shell, which
// owns the native file dialog.
class UploadReportController : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)
  Q_PROPERTY(QString url READ url NOTIFY urlChanged)
  Q_PROPERTY(bool hasReport READ hasReport NOTIFY reportChanged)

 public:
  // `ctx` and `toast` are not owned and must outlive this object.
  explicit UploadReportController(CoreContext& ctx, Notifier* toast = nullptr,
                                  QObject* parent = nullptr);

  bool busy() const { return m_busy; }
  const QString& errorMessage() const { return m_error; }
  const QString& url() const { return m_url; }
  bool hasReport() const { return !m_report.isEmpty(); }

  // Builds and uploads the report; a no-op while an upload runs.
  Q_INVOKABLE QCoro::QmlTask upload();
  // Copies the returned link to the clipboard.
  Q_INVOKABLE void copyUrl() const;
  // Builds the report when needed, then hands its text to the shell, which owns
  // the native save dialog.
  Q_INVOKABLE QCoro::QmlTask requestSaveToFile();
  // Forgets the result and cancels an in-flight upload/save: their completion
  // sees a newer generation and discards everything they produced.
  Q_INVOKABLE void clearResult();

 signals:
  void busyChanged();
  void errorChanged();
  void urlChanged();
  void reportChanged();
  void saveToFileRequested(QString reportText);
  // The report was uploaded; `url` is the public link.
  void uploaded(QString url);
  void uploadFailed(QString message);

 private:
  QCoro::Task<QString> buildReport();
  QCoro::Task<void> uploadReport();
  QCoro::Task<void> saveReport();

  // Ignores a task whose dialog was closed or reset while it ran.
  bool stale(quint64 generation) const { return generation != m_generation; }
  void setBusy(bool busy);

  CoreContext& m_ctx;
  Notifier* m_toast;
  QString m_report;
  QString m_url;
  QString m_error;
  bool m_busy = false;
  quint64 m_generation = 0;
};
}  // namespace px::modrim
