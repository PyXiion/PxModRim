#pragma once

#include <QPixmap>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

class QObject;
class QQmlEngine;

namespace px::modrim {

// Serves named SVG icons to QML via image://icons/<name>?color=<hex>.
// An unknown name renders an empty SVG, so the image is transparent. Qt's
// image provider cache already memoises requestPixmap by URL and source size.
class SvgIconProvider : public QQuickImageProvider {
 public:
  SvgIconProvider();

  QPixmap requestPixmap(const QString& id, QSize* size,
                        const QSize& requestedSize) override;
};

// The one way to build a QML engine: every QML surface shares it, and it always
// carries the `icons` and `modpreviews` providers, so image://icons/… and
// image://modpreviews/… URLs resolve.
QQmlEngine* createQmlEngine(QObject* parent);

}  // namespace px::modrim
