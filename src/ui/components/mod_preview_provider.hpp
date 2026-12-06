#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

namespace px::modrim {

// Serves
// image://modpreviews/preview?path=<percent-encoded>&title=<percent-encoded>:
// the mod's About/Preview.png when it exists and is readable, the procedural
// banner otherwise. requestImage runs on the QML image loader thread, so the
// provider keeps no mutable state.
class ModPreviewImageProvider : public QQuickImageProvider {
 public:
  ModPreviewImageProvider();

  QImage requestImage(const QString& id, QSize* size,
                      const QSize& requestedSize) override;
};

}  // namespace px::modrim
