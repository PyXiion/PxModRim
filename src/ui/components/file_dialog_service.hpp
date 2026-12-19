#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <optional>

#include <QCoro/QCoroQmlTask>
#include <QCoro/QCoroTask>

class QFileDialog;
class QWidget;

namespace px::modrim {

// Native OS folder and file pickers as coroutines. QFileDialog is the only
// QWidget the shell may use (AGENTS.md), and the dialog is never exec()'d:
// open() returns immediately and the coroutine resumes from the dialog's
// close. A rejected pick resolves to std::nullopt.
class FileDialogService : public QObject {
  Q_OBJECT

 public:
  explicit FileDialogService(QWidget* parentWidget = nullptr,
                             QObject* parent = nullptr);

  // The next picker's parent: an active modal window must not be covered by a
  // picker parented only to the main window.
  static QWidget* resolveDialogParent(QWidget* fallback, QWidget* modal);

  // Base directory for a save picker. A file path resolves to its directory;
  // a relative default name with no directory resolves against the working
  // directory, so selectFile() does not guess a location.
  static QString saveBaseDirectory(const QString& initialDir,
                                   const QString& defaultName);

  QCoro::Task<std::optional<QString>> pickDirectory(QString title,
                                                    QString initialDir = {});
  QCoro::Task<std::optional<QString>> pickOpenFile(QString title,
                                                   QString filter = {},
                                                   QString initialDir = {});
  QCoro::Task<std::optional<QString>> pickSaveFile(QString title,
                                                   QString defaultName = {},
                                                   QString filter = {},
                                                   QString initialDir = {});

  Q_INVOKABLE QCoro::QmlTask chooseDirectory(QString title,
                                             QString initialDir = {});
  Q_INVOKABLE QCoro::QmlTask chooseFileToOpen(QString title,
                                              QString filter = {},
                                              QString initialDir = {});
  Q_INVOKABLE QCoro::QmlTask chooseFileToSave(QString title,
                                              QString defaultName = {},
                                              QString filter = {},
                                              QString initialDir = {});

 private:
  QWidget* effectiveParent() const;

  QCoro::Task<std::optional<QString>> run(QFileDialog* dialog);

  // QML cannot see std::optional in a QmlTask, so the invokables resolve to
  // the picked path, or an empty string when the picker was cancelled.
  QCoro::Task<QString> chooseDirectoryTask(QString title, QString initialDir);
  QCoro::Task<QString> chooseFileToOpenTask(QString title, QString filter,
                                            QString initialDir);
  QCoro::Task<QString> chooseFileToSaveTask(QString title, QString defaultName,
                                            QString filter, QString initialDir);

  QPointer<QWidget> m_parentWidget;
};

}  // namespace px::modrim
