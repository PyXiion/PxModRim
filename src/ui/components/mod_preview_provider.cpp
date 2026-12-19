#include "ui/components/mod_preview_provider.hpp"

#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

#include "ui/components/procedural_preview.hpp"

namespace px::modrim {

namespace {

constexpr int kDefaultWidth = 480;
constexpr int kDefaultHeight = 270;
constexpr QLatin1StringView kPreviewFile{"About/Preview.png"};
constexpr QLatin1StringView kIdPrefix{"image://modpreviews/"};

// QML passes the provider-relative id, but a full image URL is accepted too.
QString queryValue(const QUrlQuery& query, const QString& key) {
  return query.queryItemValue(key, QUrl::FullyDecoded);
}

struct PreviewRequest {
  QString path;
  QString title;
};

PreviewRequest parseRequest(const QString& id) {
  QString rest = id;
  if (rest.startsWith(kIdPrefix)) rest.remove(0, kIdPrefix.size());
  const qsizetype hash = rest.indexOf(QLatin1Char('#'));
  if (hash >= 0) rest.truncate(hash);
  const qsizetype questionMark = rest.indexOf(QLatin1Char('?'));
  const QString name = questionMark < 0 ? rest : rest.left(questionMark);
  const QUrlQuery query(questionMark < 0 ? QString{}
                                         : rest.mid(questionMark + 1));

  PreviewRequest request;
  if (name == u"preview" || name == u"preview/" || name.isEmpty()) {
    request.path = queryValue(query, QStringLiteral("path"));
    request.title = queryValue(query, QStringLiteral("title"));
  } else {
    // The design doc also spells the URL as image://modpreviews/<encoded-path>.
    request.path = QUrl::fromPercentEncoding(name.toUtf8());
    request.title = queryValue(query, QStringLiteral("title"));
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

// A single requested axis keeps the source ratio; a fully invalid request is
// the procedural banner's default ratio.
QSize sizedToRequest(const QSize& requested, int width, int height) {
  QSize target = requested;
  if (target.width() <= 0 && target.height() <= 0) {
    return QSize(width, height);
  }
  if (target.width() <= 0) {
    target.setWidth(std::max(
        1, qRound(static_cast<double>(target.height()) * width / height)));
  } else if (target.height() <= 0) {
    target.setHeight(std::max(
        1, qRound(static_cast<double>(target.width()) * height / width)));
  }
  return target;
}

}  // namespace

ModPreviewImageProvider::ModPreviewImageProvider()
    : QQuickImageProvider(
          QQuickImageProvider::Image,
          QQmlImageProviderBase::ForceAsynchronousImageLoading) {}

QImage ModPreviewImageProvider::requestImage(const QString& id, QSize* size,
                                             const QSize& requestedSize) {
  const PreviewRequest request = parseRequest(id);

  QImage image = loadPreview(request.path);
  if (image.isNull()) {
    const QSize target =
        sizedToRequest(requestedSize, kDefaultWidth, kDefaultHeight);
    image = generatePreview(request.title, target.width(), target.height());
  } else if (requestedSize.width() > 0 && requestedSize.height() > 0) {
    image = coverImage(image, requestedSize);
  } else if (requestedSize.width() > 0 || requestedSize.height() > 0) {
    const QSize target =
        sizedToRequest(requestedSize, image.width(), image.height());
    image =
        image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  }

  if (size) *size = image.size();
  return image;
}

}  // namespace px::modrim
