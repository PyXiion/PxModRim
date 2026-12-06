#include "ui/components/mod_preview_provider.hpp"

#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QUrl>
#include <algorithm>
#include <utility>

#include "ui/components/procedural_preview.hpp"

namespace px::modrim {

namespace {

constexpr int kDefaultWidth = 480;
constexpr int kDefaultHeight = 270;
constexpr QLatin1StringView kPreviewFile{"About/Preview.png"};

// The provider id keeps the raw URL query, so the values are still
// percent-encoded (QML's encodeURIComponent).
QString queryValue(const QString& query, const QString& key) {
  const QString prefix = key + QLatin1Char('=');
  for (const QString& param : query.split(QLatin1Char('&'))) {
    if (param.startsWith(prefix)) {
      return QUrl::fromPercentEncoding(param.mid(prefix.size()).toUtf8());
    }
  }
  return {};
}

struct PreviewRequest {
  QString path;
  QString title;
};

PreviewRequest parseRequest(const QString& id) {
  const qsizetype questionMark = id.indexOf(QLatin1Char('?'));
  const QString name = questionMark < 0 ? id : id.left(questionMark);
  const QString query = questionMark < 0 ? QString{} : id.mid(questionMark + 1);
  PreviewRequest request{queryValue(query, QStringLiteral("path")),
                         queryValue(query, QStringLiteral("title"))};
  // The design doc also spells the URL as image://modpreviews/<encoded-path>.
  if (request.path.isEmpty() && !name.isEmpty() && name != u"preview") {
    request.path = QUrl::fromPercentEncoding(name.toUtf8());
  }
  return request;
}

QImage loadPreview(const QString& directory) {
  if (directory.isEmpty()) return {};
  const QFileInfo file(
      QDir(directory).filePath(QString::fromLatin1(kPreviewFile)));
  if (!file.isFile() || !file.isReadable()) return {};
  QImage image(file.filePath());
  return image;
}

// Fills the requested size with the source, cropping the overflowing axis. The
// result is a new image with no reader-backed paint engine, which is what makes
// it safe to hand to the GUI thread from the image loader thread.
QImage coverImage(const QImage& source, const QSize& target) {
  QImage result(target, QImage::Format_ARGB32_Premultiplied);
  result.fill(Qt::transparent);
  const double scale =
      std::max(static_cast<double>(target.width()) / source.width(),
               static_cast<double>(target.height()) / source.height());
  const QSizeF visible(target.width() / scale, target.height() / scale);
  const QRectF sourceRect((source.width() - visible.width()) / 2.0,
                          (source.height() - visible.height()) / 2.0,
                          visible.width(), visible.height());
  QPainter painter(&result);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  painter.drawImage(QRectF(QPointF(0, 0), QSizeF(target)), source, sourceRect);
  painter.end();
  return result;
}

}  // namespace

ModPreviewImageProvider::ModPreviewImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage ModPreviewImageProvider::requestImage(const QString& id, QSize* size,
                                             const QSize& requestedSize) {
  const PreviewRequest request = parseRequest(id);
  const QSize target = requestedSize.width() > 0 && requestedSize.height() > 0
                           ? requestedSize
                           : QSize(kDefaultWidth, kDefaultHeight);

  QImage image = loadPreview(request.path);
  if (image.isNull()) {
    image = generatePreview(request.title, target.width(), target.height());
  } else {
    image = coverImage(image, target);
  }

  if (size) *size = image.size();
  return image;
}

}  // namespace px::modrim
