#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

namespace px::modrim {
class Notifier;

// State and commands behind AboutDialog.qml, exposed to it as
// `aboutController`. Owned by the caller; no widget or dialog dependency.
class AboutController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
  Q_PROPERTY(QString creditsHtml READ creditsHtml CONSTANT)
  Q_PROPERTY(QVariantList environmentRows READ environmentRows CONSTANT)
  Q_PROPERTY(QString systemInformation READ systemInformation CONSTANT)
  Q_PROPERTY(QString issuesUrl READ issuesUrl CONSTANT)
  Q_PROPERTY(QString projectUrl READ projectUrl CONSTANT)

 public:
  // `toast` is optional and not owned.
  explicit AboutController(Notifier* toast = nullptr,
                           QObject* parent = nullptr);

  QString appVersion() const;
  QString creditsHtml() const;
  // [{label, value}] rows: creator, license, inspiration, environment.
  QVariantList environmentRows() const;
  QString systemInformation() const;
  QString issuesUrl() const;
  QString projectUrl() const;

  Q_INVOKABLE void copySystemInfo();
  Q_INVOKABLE void openReportIssue();
  Q_INVOKABLE void openProjectPage();
  // Opens http/https links from the credits; any other scheme is ignored.
  Q_INVOKABLE void openLink(const QString& url) const;
  // Asks the shell to open UploadReportDialog.
  Q_INVOKABLE void openUploadLogs();

 signals:
  void uploadLogsRequested();

 private:
  Notifier* m_toast;
};
}  // namespace px::modrim
