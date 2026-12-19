#pragma once

#include <QHash>
#include <QList>
#include <QObject>

class QEvent;
class QQuickWindow;

namespace px::modrim {

// Gives QQuickWidget popups a native transient surface and keeps Wayland's
// control anchors relative to that surface, including reused popup windows.
// Install on the QApplication, parented to it.
class QuickPopupParenting : public QObject {
  Q_OBJECT

 public:
  explicit QuickPopupParenting(QObject* parent);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private slots:
  void watchAnchors();

 private:
  void watchAnchor(QQuickWindow* popupWindow);
  void refreshAnchors();

  QHash<QQuickWindow*, QList<QMetaObject::Connection>> m_anchorConnections;
  bool m_wayland;
};

}  // namespace px::modrim
