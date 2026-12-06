#include <QColor>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QSize>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QVector>
#include <QWidget>

#include <catch2/catch_test_macros.hpp>

#include "ui/components/file_dialog_service.hpp"
#include "ui/components/mod_preview_provider.hpp"
#include "ui/components/procedural_preview.hpp"
#include "ui/components/qml_toast_notifier.hpp"

namespace {

using px::modrim::FileDialogService;
using px::modrim::ModPreviewImageProvider;
using px::modrim::QmlToastNotifier;

constexpr int kDefaultWidth = 480;
constexpr int kDefaultHeight = 270;

// Runs the event loop for `ms` so timers can fire.
void waitMs(int ms) {
  QEventLoop loop;
  QTimer::singleShot(ms, &loop, &QEventLoop::quit);
  loop.exec();
}

// The provider-relative id QML hands to requestImage.
QString previewId(const QString& path, const QString& title) {
  return QStringLiteral("preview?path=%1&title=%2")
      .arg(QString::fromLatin1(QUrl::toPercentEncoding(path)),
           QString::fromLatin1(QUrl::toPercentEncoding(title)));
}

// The same request spelled as a full image URL.
QString previewUrl(const QString& path, const QString& title) {
  return QStringLiteral("image://modpreviews/") + previewId(path, title);
}

QVector<int> toastIds(const QmlToastNotifier& notifier) {
  QVector<int> ids;
  ids.reserve(notifier.rowCount());
  for (int row = 0; row < notifier.rowCount(); ++row) {
    ids.append(
        notifier.data(notifier.index(row), QmlToastNotifier::kToastIdRole)
            .toInt());
  }
  return ids;
}

QString toastMessage(const QmlToastNotifier& notifier, int row) {
  return notifier.data(notifier.index(row), QmlToastNotifier::kMessageRole)
      .toString();
}

QString toastActionLabel(const QmlToastNotifier& notifier, int row) {
  return notifier.data(notifier.index(row), QmlToastNotifier::kActionLabelRole)
      .toString();
}

}  // namespace

TEST_CASE("mod preview provider serves the mod's About/Preview.png") {
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  REQUIRE(QDir(directory.path()).mkpath(QStringLiteral("About")));
  QImage source(64, 64, QImage::Format_ARGB32);
  source.fill(QColor(220, 30, 40));
  const QString file =
      QDir(directory.path()).filePath(QStringLiteral("About/Preview.png"));
  REQUIRE(source.save(file, "PNG"));

  ModPreviewImageProvider provider;
  QSize size;
  const QImage image = provider.requestImage(
      previewUrl(directory.path(), QStringLiteral("Some Mod")), &size,
      QSize(200, 100));
  REQUIRE(!image.isNull());
  CHECK(size == QSize(200, 100));
  CHECK(image.size() == QSize(200, 100));
  // The loaded preview wins over the procedural banner.
  CHECK(image !=
        px::modrim::generatePreview(QStringLiteral("Some Mod"), 200, 100));
  CHECK(image.pixelColor(100, 50) == QColor(220, 30, 40));
}

TEST_CASE("mod preview provider falls back to the procedural banner") {
  ModPreviewImageProvider provider;
  const QString title = QStringLiteral("[AV] Framework");

  QSize size;
  const QImage fallback =
      provider.requestImage(previewId(QString{}, title), &size, QSize());
  REQUIRE(!fallback.isNull());
  CHECK(size == QSize(kDefaultWidth, kDefaultHeight));
  CHECK(fallback.size() == QSize(kDefaultWidth, kDefaultHeight));
  CHECK(fallback ==
        px::modrim::generatePreview(title, kDefaultWidth, kDefaultHeight));

  // An unreadable or missing directory behaves like an empty one.
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  const QImage missing = provider.requestImage(
      previewId(directory.path(), title), &size, QSize(300, 170));
  CHECK(missing == px::modrim::generatePreview(title, 300, 170));
  const QImage absent = provider.requestImage(
      previewId(QDir(directory.path()).filePath(QStringLiteral("nope")), title),
      &size, QSize(320, 180));
  CHECK(absent == px::modrim::generatePreview(title, 320, 180));
}

TEST_CASE("mod preview provider sizes a single requested axis") {
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  REQUIRE(QDir(directory.path()).mkpath(QStringLiteral("About")));
  QImage source(80, 40, QImage::Format_ARGB32);
  source.fill(QColor(200, 180, 20));
  REQUIRE(source.save(
      QDir(directory.path()).filePath(QStringLiteral("About/Preview.png")),
      "PNG"));

  ModPreviewImageProvider provider;
  QSize size;
  const QImage wide = provider.requestImage(
      previewId(directory.path(), QString{}), &size, QSize(160, 0));
  REQUIRE(!wide.isNull());
  CHECK(size == QSize(160, 80));
  CHECK(wide.size() == QSize(160, 80));

  const QImage tall = provider.requestImage(
      previewId(directory.path(), QString{}), &size, QSize(0, 40));
  CHECK(size == QSize(80, 40));
  CHECK(tall.size() == QSize(80, 40));

  // No requested size: the real preview is returned untouched.
  const QImage original = provider.requestImage(
      previewId(directory.path(), QString{}), &size, QSize());
  CHECK(size == QSize(80, 40));
  CHECK(original.size() == QSize(80, 40));
  CHECK(original.pixelColor(40, 20) == QColor(200, 180, 20));
}

TEST_CASE("mod preview provider sizes the banner for a single axis") {
  ModPreviewImageProvider provider;
  const QString title = QStringLiteral("Banner");
  QSize size;
  const QImage image =
      provider.requestImage(previewId(QString{}, title), &size, QSize(320, 0));
  REQUIRE(!image.isNull());
  CHECK(size == QSize(320, 180));
  CHECK(image == px::modrim::generatePreview(title, 320, 180));
}

TEST_CASE("mod preview provider decodes relative ids with special chars") {
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  const QString modDir =
      QDir(directory.path()).filePath(QStringLiteral("Mod #1 & 100% тест"));
  REQUIRE(QDir(modDir).mkpath(QStringLiteral("About")));
  QImage source(40, 20, QImage::Format_ARGB32);
  source.fill(QColor(30, 90, 210));
  REQUIRE(source.save(
      QDir(modDir).filePath(QStringLiteral("About/Preview.png")), "PNG"));

  ModPreviewImageProvider provider;
  const QString id = previewId(modDir, QStringLiteral("Title & # % тест"));
  REQUIRE(id.startsWith(QStringLiteral("preview?")));

  QSize size;
  const QImage image = provider.requestImage(id, &size, QSize(80, 40));
  REQUIRE(!image.isNull());
  CHECK(size == QSize(80, 40));
  CHECK(image.pixelColor(40, 20) == QColor(30, 90, 210));
}

TEST_CASE("toast notifier caps visible toasts at four") {
  QmlToastNotifier notifier;
  for (int i = 0; i < 6; ++i) {
    notifier.info(QStringLiteral("toast %1").arg(i), 5000);
  }
  const QVector<int> ids = toastIds(notifier);
  REQUIRE(ids.size() == QmlToastNotifier::kMaxVisible);
  // Newest first: the newest toast is the bottom card of the stack.
  CHECK(ids == QVector<int>{6, 5, 4, 3});
  CHECK(toastMessage(notifier, 0) == "toast 5");
}

TEST_CASE("toast notifier keeps persistent toasts over auto-dismissing ones") {
  QmlToastNotifier notifier;
  for (int i = 0; i < QmlToastNotifier::kMaxVisible; ++i) {
    notifier.info(QStringLiteral("stays %1").arg(i), 0);
  }
  // A timed toast would be pruned immediately, so it is never inserted.
  notifier.success(QStringLiteral("brief"));
  REQUIRE(notifier.rowCount() == QmlToastNotifier::kMaxVisible);
  for (int row = 0; row < notifier.rowCount(); ++row) {
    CHECK(toastMessage(notifier, row).startsWith(QStringLiteral("stays")));
  }
}

TEST_CASE("toast notifier inserts and removes model rows in place") {
  QmlToastNotifier notifier;
  QSignalSpy inserted(&notifier, &QAbstractItemModel::rowsInserted);
  QSignalSpy removed(&notifier, &QAbstractItemModel::rowsRemoved);

  notifier.info(QStringLiteral("first"), 0);
  notifier.info(QStringLiteral("second"), 0);
  REQUIRE(inserted.count() == 2);
  for (const QList<QVariant>& args : inserted) {
    CHECK(args.at(1).toInt() == 0);
    CHECK(args.at(2).toInt() == 0);
  }
  CHECK(notifier.rowCount() == 2);

  const QVector<int> ids = toastIds(notifier);
  REQUIRE(ids.size() == 2);
  notifier.dismiss(ids.last());
  REQUIRE(removed.count() == 1);
  CHECK(removed.first().at(1).toInt() == 1);
  CHECK(removed.first().at(2).toInt() == 1);
  CHECK(notifier.rowCount() == 1);
}

TEST_CASE("toast notifier dismiss removes only the requested toast") {
  QmlToastNotifier notifier;
  notifier.warning(QStringLiteral("one"), 0);
  notifier.error(QStringLiteral("two"), 0);
  const QVector<int> ids = toastIds(notifier);
  REQUIRE(ids.size() == 2);

  notifier.dismiss(ids.first());
  const QVector<int> left = toastIds(notifier);
  REQUIRE(left.size() == 1);
  CHECK(left.first() == ids.last());

  notifier.dismiss(424242);
  CHECK(toastIds(notifier) == left);
}

TEST_CASE("toast notifier action runs once and removes the toast") {
  QmlToastNotifier notifier;
  int calls = 0;
  notifier.info(QStringLiteral("restart?"), 0, QStringLiteral("Restart now"),
                [&calls] { ++calls; });
  const int id = toastIds(notifier).first();

  notifier.triggerAction(id);
  CHECK(calls == 1);
  CHECK(toastIds(notifier).isEmpty());

  notifier.triggerAction(id);
  CHECK(calls == 1);
}

TEST_CASE("toast notifier omits action labels without a callback") {
  QmlToastNotifier notifier;
  notifier.info(QStringLiteral("plain"), 0);
  notifier.info(QStringLiteral("labelled"), 0, QStringLiteral("Go"));
  notifier.info(QStringLiteral("actionable"), 0, QStringLiteral("Retry"),
                [] {});
  REQUIRE(notifier.rowCount() == 3);
  CHECK(toastActionLabel(notifier, 0) == "Retry");
  CHECK(toastActionLabel(notifier, 1).isEmpty());
  CHECK(toastActionLabel(notifier, 2).isEmpty());
}

TEST_CASE("toast notifier pauses an auto-dismiss timer while hovered") {
  QmlToastNotifier notifier;
  notifier.info(QStringLiteral("hover me"), 200);
  const int id = toastIds(notifier).first();

  waitMs(60);
  notifier.setHovered(id, true);
  waitMs(300);
  CHECK_FALSE(toastIds(notifier).isEmpty());

  notifier.setHovered(id, false);
  waitMs(400);
  CHECK(toastIds(notifier).isEmpty());
}

TEST_CASE("toast notifier resumes a toast the pointer left for another") {
  QmlToastNotifier notifier;
  notifier.info(QStringLiteral("first"), 200);
  notifier.info(QStringLiteral("second"), 0);
  const QVector<int> ids = toastIds(notifier);
  REQUIRE(ids.size() == 2);
  const int persistent = ids.first();
  const int timed = ids.last();
  CHECK(toastMessage(notifier, 0) == "second");

  waitMs(60);
  notifier.setHovered(timed, true);
  waitMs(300);
  CHECK(toastIds(notifier) == ids);

  // The pointer cannot hover two cards: entering the other resumes the first,
  // which then expires while the persistent card stays put.
  notifier.setHovered(persistent, true);
  waitMs(400);
  CHECK(toastIds(notifier) == QVector<int>{persistent});
}

TEST_CASE("toast notifier auto-dismisses after its duration") {
  QmlToastNotifier notifier;
  notifier.success(QStringLiteral("done"), 80);
  CHECK(toastIds(notifier).size() == 1);
  waitMs(400);
  CHECK(toastIds(notifier).isEmpty());
}

TEST_CASE("file dialog service resolves save paths") {
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  const QString file =
      QDir(directory.path()).filePath(QStringLiteral("notes.txt"));
  QFile marker(file);
  REQUIRE(marker.open(QIODevice::WriteOnly));
  marker.close();

  CHECK(FileDialogService::saveBaseDirectory(file, QStringLiteral("x.txt")) ==
        directory.path());
  CHECK(FileDialogService::saveBaseDirectory(
            directory.path(), QStringLiteral("x.txt")) == directory.path());
  CHECK(FileDialogService::saveBaseDirectory(
            QString{}, QStringLiteral("x.txt")) == QDir::currentPath());
  const QString absolute =
      QDir(directory.path()).filePath(QStringLiteral("x.txt"));
  CHECK(FileDialogService::saveBaseDirectory(QString{}, absolute).isEmpty());
}

TEST_CASE("file dialog service prefers the active modal widget") {
  QWidget fallback;
  QWidget modal;
  CHECK(FileDialogService::resolveDialogParent(&fallback, nullptr) ==
        &fallback);
  CHECK(FileDialogService::resolveDialogParent(&fallback, &modal) == &modal);
  CHECK(FileDialogService::resolveDialogParent(nullptr, nullptr) == nullptr);

  QObject owner;
  FileDialogService service(nullptr, &owner);
  CHECK(service.parent() == &owner);
}
