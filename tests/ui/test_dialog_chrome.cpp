#include <QDialog>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QWidget>
#include <memory>

#include <QCoro/QCoroTask>

#include <catch2/catch_test_macros.hpp>

#include "ui/components/dialog_chrome.hpp"
#include "ui/components/dialogs.hpp"

namespace {

void clickClose(QDialog& dialog) {
  px::modrim::installDialogChrome(&dialog);
  auto* button =
      dialog.findChild<QPushButton*>(QStringLiteral("dialogCloseBtn"));
  REQUIRE(button != nullptr);
  button->click();
}

}  // namespace

TEST_CASE("message box close yields cancel") {
  for (const auto buttons :
       {QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel}) {
    QMessageBox box;
    box.setStandardButtons(buttons);
    clickClose(box);
    CHECK(box.result() == static_cast<int>(QMessageBox::Cancel));
  }
}

TEST_CASE("plain dialog close rejects") {
  QDialog dialog;
  clickClose(dialog);
  CHECK(dialog.result() == QDialog::Rejected);
}

TEST_CASE("awaitDialog resumes rejected when dialog is destroyed externally") {
  auto parent = std::make_unique<QWidget>();
  bool done = false;
  int code = -1;
  QDialog* returned = nullptr;
  auto task = [&]() -> QCoro::Task<void> {
    const auto [result, dialog] =
        co_await px::modrim::awaitDialog<QDialog>(parent.get());
    code = result;
    returned = dialog;
    done = true;
  }();
  QMetaObject::invokeMethod(
      parent.get(), [&] { parent.reset(); }, Qt::QueuedConnection);
  QCoro::waitFor(std::move(task));
  CHECK(done);
  CHECK(code == QDialog::Rejected);
  CHECK(returned == nullptr);
}
