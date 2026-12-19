#pragma once

// Modal dialogs as coroutines: `co_await awaitDialog<T>(args...)` shows the
// dialog and resumes with its result code and pointer. The dialog is scheduled
// for deletion, so read what you need from it before the next event-loop pass
// (the coroutine resumes synchronously from `finished`, so that holds for any
// code after the co_await).

#include <QDialog>
#include <QObject>
#include <concepts>
#include <coroutine>
#include <utility>

#include <QCoro/QCoroTask>

#include "ui/components/dialog_chrome.hpp"

namespace px::modrim {

// Resumes from inside `finished` itself. A queued resume could run after the
// dialog, and the window owning it, are gone; the coroutine must not outlive
// the emission.
class DialogFinished {
 public:
  explicit DialogFinished(QDialog* dialog)
      : m_finishedConnection(
            QObject::connect(dialog, &QDialog::finished, dialog,
                             [this](int code) { finish(code, false); })),
        m_destroyedConnection(
            QObject::connect(dialog, &QObject::destroyed, dialog,
                             [this] { finish(QDialog::Rejected, true); })) {}
  DialogFinished(const DialogFinished&) = delete;
  DialogFinished& operator=(const DialogFinished&) = delete;
  ~DialogFinished() {
    QObject::disconnect(m_finishedConnection);
    QObject::disconnect(m_destroyedConnection);
  }

  // NOLINTBEGIN(readability-identifier-naming): coroutine awaiter protocol
  bool await_ready() const noexcept { return m_finished; }
  void await_suspend(std::coroutine_handle<> waiting) noexcept {
    m_waiter = waiting;
  }
  int await_resume() const noexcept { return m_code; }
  // NOLINTEND(readability-identifier-naming)

  bool wasDestroyed() const noexcept { return m_destroyed; }

 private:
  void finish(int code, bool destroyed) {
    if (m_finished) return;
    m_code = code;
    m_destroyed = destroyed;
    m_finished = true;
    if (m_waiter) std::exchange(m_waiter, nullptr).resume();
  }

  QMetaObject::Connection m_finishedConnection;
  QMetaObject::Connection m_destroyedConnection;
  std::coroutine_handle<> m_waiter;
  int m_code = QDialog::Rejected;
  bool m_finished = false;
  bool m_destroyed = false;
};

template <std::derived_from<QDialog> T, class... Args>
QCoro::Task<std::pair<int, T*>> awaitDialog(Args&&... args) {
  auto* dialog = new T(std::forward<Args>(args)...);
  installDialogChrome(dialog);
  dialog->setModal(true);

  // Subscribe before show(), so a finish that happens immediately is not
  // missed.
  DialogFinished finished(dialog);
  dialog->show();
  const int code = co_await finished;

  if (finished.wasDestroyed()) {
    co_return std::pair<int, T*>{code, nullptr};
  }
  dialog->deleteLater();
  co_return std::pair<int, T*>{code, dialog};
}

}  // namespace px::modrim
