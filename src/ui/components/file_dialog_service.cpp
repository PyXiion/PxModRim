#include "ui/components/file_dialog_service.hpp"

#include <QDialog>
#include <QFileDialog>
#include <QPointer>
#include <coroutine>
#include <utility>

namespace px::modrim {

namespace {

struct Outcome {
  int code = QDialog::Rejected;
  bool destroyed = false;
};

// qCoro(dialog, &QDialog::finished) never resumes when the dialog is destroyed
// before closing, which would strand the caller's coroutine; this awaiter
// treats destruction as a rejection.
class DialogClose {
 public:
  explicit DialogClose(QFileDialog* dialog)
      : m_finishedConnection(
            QObject::connect(dialog, &QDialog::finished, dialog,
                             [this](int code) { finish(code, false); })),
        m_destroyedConnection(
            QObject::connect(dialog, &QObject::destroyed, dialog,
                             [this] { finish(QDialog::Rejected, true); })) {}
  DialogClose(const DialogClose&) = delete;
  DialogClose& operator=(const DialogClose&) = delete;
  ~DialogClose() {
    QObject::disconnect(m_finishedConnection);
    QObject::disconnect(m_destroyedConnection);
  }

  // NOLINTBEGIN(readability-identifier-naming): coroutine awaiter protocol
  bool await_ready() const noexcept { return m_done; }
  void await_suspend(std::coroutine_handle<> waiting) noexcept {
    m_waiter = waiting;
  }
  Outcome await_resume() const noexcept { return {m_code, m_destroyed}; }
  // NOLINTEND(readability-identifier-naming)

 private:
  void finish(int code, bool destroyed) {
    if (m_done) return;
    m_code = code;
    m_destroyed = destroyed;
    m_done = true;
    if (m_waiter) std::exchange(m_waiter, nullptr).resume();
  }

  QMetaObject::Connection m_finishedConnection;
  QMetaObject::Connection m_destroyedConnection;
  std::coroutine_handle<> m_waiter;
  int m_code = QDialog::Rejected;
  bool m_done = false;
  bool m_destroyed = false;
};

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

QCoro::Task<std::optional<QString>> FileDialogService::pickDirectory(
    QString title, QString initialDir) {
  QFileDialog* dialog =
      makeDialog(m_parentWidget, title, std::move(initialDir));
  dialog->setFileMode(QFileDialog::Directory);
  dialog->setOption(QFileDialog::ShowDirsOnly);
  dialog->setAcceptMode(QFileDialog::AcceptOpen);
  co_return co_await run(dialog);
}

QCoro::Task<std::optional<QString>> FileDialogService::pickOpenFile(
    QString title, QString filter, QString initialDir) {
  QFileDialog* dialog =
      makeDialog(m_parentWidget, title, std::move(initialDir));
  dialog->setFileMode(QFileDialog::ExistingFile);
  dialog->setAcceptMode(QFileDialog::AcceptOpen);
  applyFilter(dialog, filter);
  co_return co_await run(dialog);
}

QCoro::Task<std::optional<QString>> FileDialogService::pickSaveFile(
    QString title, QString defaultName, QString filter, QString initialDir) {
  QFileDialog* dialog =
      makeDialog(m_parentWidget, title, std::move(initialDir));
  dialog->setFileMode(QFileDialog::AnyFile);
  dialog->setAcceptMode(QFileDialog::AcceptSave);
  if (!defaultName.isEmpty()) dialog->selectFile(defaultName);
  applyFilter(dialog, filter);
  co_return co_await run(dialog);
}

QCoro::Task<std::optional<QString>> FileDialogService::run(
    QFileDialog* dialog) {
  QPointer<QFileDialog> guard(dialog);
  DialogClose close(dialog);
  dialog->open();
  const Outcome outcome = co_await close;

  std::optional<QString> picked;
  if (outcome.code == QDialog::Accepted && guard) {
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
