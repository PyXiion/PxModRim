#include "ui/components/file_dialog_service.hpp"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <QWindow>
#include <utility>

#include "ui/components/dialogs.hpp"

namespace px::modrim {

namespace {

QFileDialog* makeDialog(QWidget* parent, const QString& title,
                        const QString& initialDir) {
  return new QFileDialog(parent, title, initialDir);
}

void applyFilter(QFileDialog* dialog, const QString& filter) {
  if (!filter.isEmpty()) dialog->setNameFilter(filter);
}

}  // namespace

FileDialogService::FileDialogService(QWidget* parentWidget, QObject* parent)
    : QObject(parent), m_parentWidget(parentWidget) {}

QWidget* FileDialogService::resolveDialogParent(QWidget* fallback,
                                                QWidget* modal) {
  return modal ? modal : fallback;
}

QString FileDialogService::saveBaseDirectory(const QString& initialDir,
                                             const QString& defaultName) {
  if (!initialDir.isEmpty()) {
    const QFileInfo info(initialDir);
    return info.isFile() ? info.absolutePath() : initialDir;
  }
  if (!defaultName.isEmpty() && QFileInfo(defaultName).isRelative()) {
    return QDir::currentPath();
  }
  return {};
}

QWidget* FileDialogService::effectiveParent() const {
  return resolveDialogParent(m_parentWidget.data(),
                             QApplication::activeModalWidget());
}

QCoro::Task<std::optional<QString>> FileDialogService::pickDirectory(
    QString title, QString initialDir) {
  QFileDialog* dialog =
      makeDialog(effectiveParent(), title, std::move(initialDir));
  dialog->setFileMode(QFileDialog::Directory);
  dialog->setOption(QFileDialog::ShowDirsOnly);
  dialog->setAcceptMode(QFileDialog::AcceptOpen);
  co_return co_await run(dialog);
}

QCoro::Task<std::optional<QString>> FileDialogService::pickOpenFile(
    QString title, QString filter, QString initialDir) {
  QFileDialog* dialog =
      makeDialog(effectiveParent(), title, std::move(initialDir));
  dialog->setFileMode(QFileDialog::ExistingFile);
  dialog->setAcceptMode(QFileDialog::AcceptOpen);
  applyFilter(dialog, filter);
  co_return co_await run(dialog);
}

QCoro::Task<std::optional<QString>> FileDialogService::pickSaveFile(
    QString title, QString defaultName, QString filter, QString initialDir) {
  const QString baseDir = saveBaseDirectory(initialDir, defaultName);
  QFileDialog* dialog = makeDialog(effectiveParent(), title, baseDir);
  dialog->setFileMode(QFileDialog::AnyFile);
  dialog->setAcceptMode(QFileDialog::AcceptSave);
  if (!defaultName.isEmpty()) {
    dialog->selectFile(QDir(baseDir).filePath(defaultName));
  }
  applyFilter(dialog, filter);
  co_return co_await run(dialog);
}

QCoro::Task<std::optional<QString>> FileDialogService::run(
    QFileDialog* dialog) {
  QPointer<QFileDialog> guard(dialog);
  // A QML shell has no QWidget parent, so the picker needs an explicit
  // transient parent to stay above AppWindow and its modal dialogs.
  if (dialog->parentWidget() == nullptr) {
    dialog->winId();
    if (auto* handle = dialog->windowHandle())
      handle->setTransientParent(QGuiApplication::focusWindow());
  }
  DialogFinished close(dialog);
  dialog->open();
  const int code = co_await close;

  std::optional<QString> picked;
  if (code == QDialog::Accepted && guard) {
    const QStringList files = guard->selectedFiles();
    if (!files.isEmpty() && !files.first().isEmpty()) picked = files.first();
  }
  if (guard) guard->deleteLater();
  co_return picked;
}

QCoro::QmlTask FileDialogService::chooseDirectory(QString title,
                                                  QString initialDir) {
  return chooseDirectoryTask(std::move(title), std::move(initialDir));
}

QCoro::QmlTask FileDialogService::chooseFileToOpen(QString title,
                                                   QString filter,
                                                   QString initialDir) {
  return chooseFileToOpenTask(std::move(title), std::move(filter),
                              std::move(initialDir));
}

QCoro::QmlTask FileDialogService::chooseFileToSave(QString title,
                                                   QString defaultName,
                                                   QString filter,
                                                   QString initialDir) {
  return chooseFileToSaveTask(std::move(title), std::move(defaultName),
                              std::move(filter), std::move(initialDir));
}

QCoro::Task<QString> FileDialogService::chooseDirectoryTask(
    QString title, QString initialDir) {
  auto picked = co_await pickDirectory(std::move(title), std::move(initialDir));
  co_return picked.value_or(QString{});
}

QCoro::Task<QString> FileDialogService::chooseFileToOpenTask(
    QString title, QString filter, QString initialDir) {
  auto picked = co_await pickOpenFile(std::move(title), std::move(filter),
                                      std::move(initialDir));
  co_return picked.value_or(QString{});
}

QCoro::Task<QString> FileDialogService::chooseFileToSaveTask(
    QString title, QString defaultName, QString filter, QString initialDir) {
  auto picked = co_await pickSaveFile(std::move(title), std::move(defaultName),
                                      std::move(filter), std::move(initialDir));
  co_return picked.value_or(QString{});
}

}  // namespace px::modrim
