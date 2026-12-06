#include <QColor>
#include <QDir>
#include <QEventLoop>
#include <QImage>
#include <QSize>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

#include <catch2/catch_test_macros.hpp>

#include "ui/components/mod_preview_provider.hpp"
#include "ui/components/procedural_preview.hpp"
#include "ui/components/qml_toast_notifier.hpp"

namespace {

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

QString previewUrl(const QString& path, const QString& title) {
  return QStringLiteral("image://modpreviews/preview?path=%1&title=%2")
      .arg(QString::fromLatin1(QUrl::toPercentEncoding(path)),
           QString::fromLatin1(QUrl::toPercentEncoding(title)));
}

QVector<int> toastIds(const QmlToastNotifier& notifier) {
  QVector<int> ids;
  for (const QVariant& entry : notifier.toasts()) {
    ids.append(entry.toMap().value(QStringLiteral("id")).toInt());
  }
  return ids;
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
      provider.requestImage(previewUrl(QString{}, title), &size, QSize());
  REQUIRE(!fallback.isNull());
  CHECK(size == QSize(kDefaultWidth, kDefaultHeight));
  CHECK(fallback.size() == QSize(kDefaultWidth, kDefaultHeight));
  CHECK(fallback ==
        px::modrim::generatePreview(title, kDefaultWidth, kDefaultHeight));

  // An unreadable or missing directory behaves like an empty one.
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  const QImage missing = provider.requestImage(
      previewUrl(directory.path(), title), &size, QSize(300, 170));
  CHECK(missing == px::modrim::generatePreview(title, 300, 170));
  const QImage absent = provider.requestImage(
      previewUrl(QDir(directory.path()).filePath(QStringLiteral("nope")),
                 title),
      &size, QSize(320, 180));
  CHECK(absent == px::modrim::generatePreview(title, 320, 180));
}

TEST_CASE("toast notifier caps visible toasts at four") {
  QmlToastNotifier notifier;
  for (int i = 0; i < 6; ++i) {
    notifier.info(QStringLiteral("toast %1").arg(i), 5000);
  }
  const QVector<int> ids = toastIds(notifier);
  REQUIRE(ids.size() == QmlToastNotifier::kMaxVisible);
  // The two oldest were dropped; the newest stays last, at the bottom of the
  // stack.
  CHECK(ids == QVector<int>{3, 4, 5, 6});
  CHECK(notifier.toasts().last().toMap().value("message") == "toast 5");
}

TEST_CASE("toast notifier keeps persistent toasts over auto-dismissing ones") {
  QmlToastNotifier notifier;
  for (int i = 0; i < QmlToastNotifier::kMaxVisible; ++i) {
    notifier.info(QStringLiteral("stays %1").arg(i), 0);
  }
  notifier.success(QStringLiteral("brief"));
  const auto messages = notifier.toasts();
  REQUIRE(messages.size() == QmlToastNotifier::kMaxVisible);
  for (const QVariant& entry : messages) {
    CHECK(entry.toMap().value("message").toString().startsWith("stays"));
  }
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

  waitMs(60);
  notifier.setHovered(ids.first(), true);
  waitMs(300);
  CHECK(toastIds(notifier) == ids);

  // The pointer cannot hover two cards: entering the second resumes the first,
  // which then expires while the second stays put.
  notifier.setHovered(ids.last(), true);
  waitMs(400);
  CHECK(toastIds(notifier) == QVector<int>{ids.last()});
}

TEST_CASE("toast notifier auto-dismisses after its duration") {
  QmlToastNotifier notifier;
  notifier.success(QStringLiteral("done"), 80);
  CHECK(toastIds(notifier).size() == 1);
  waitMs(400);
  CHECK(toastIds(notifier).isEmpty());
}

TEST_CASE("mod preview provider accepts the path as the URL id") {
  QTemporaryDir directory;
  REQUIRE(directory.isValid());
  REQUIRE(QDir(directory.path()).mkpath(QStringLiteral("About")));
  QImage source(32, 32, QImage::Format_ARGB32);
  source.fill(QColor(10, 200, 90));
  REQUIRE(source.save(
      QDir(directory.path()).filePath(QStringLiteral("About/Preview.png")),
      "PNG"));

  ModPreviewImageProvider provider;
  const QString id =
      QString::fromLatin1(QUrl::toPercentEncoding(directory.path())) +
      QStringLiteral("?title=Some%20Mod");
  QSize size;
  const QImage image = provider.requestImage(id, &size, QSize(64, 64));
  REQUIRE(!image.isNull());
  CHECK(size == QSize(64, 64));
  CHECK(image.pixelColor(32, 32) == QColor(10, 200, 90));
}
