#include "ui/components/popup_parent.hpp"

#include <QEvent>
#include <QGuiApplication>
#include <QPlatformSurfaceEvent>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QWidget>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <utility>

namespace px::modrim {

namespace {

bool isPopupWindow(const QObject* object) {
  const auto* window = qobject_cast<const QQuickWindow*>(object);
  return window != nullptr && window->transientParent() != nullptr &&
         (window->type() == Qt::Popup || window->type() == Qt::ToolTip) &&
         window->inherits("QQuickPopupWindow");
}

QObject* windowPopup(const QQuickWindow* popupWindow) {
  for (const QQuickItem* child : popupWindow->contentItem()->childItems()) {
    QObject* popup = child->parent();
    if (popup != nullptr && popup->inherits("QQuickPopup")) {
      return popup;
    }
  }
  return nullptr;
}

QRect surfaceAnchor(const QQuickWindow* popupWindow) {
  const QObject* popup = windowPopup(popupWindow);
  if (popup == nullptr) {
    return {};
  }
  const auto* parentItem = popup->property("parent").value<QQuickItem*>();
  if (parentItem == nullptr || parentItem->window() == nullptr) {
    return {};
  }

  const QWindow* surfaceParent = popupWindow->transientParent();
  while (surfaceParent->handle() == nullptr &&
         surfaceParent->transientParent() != nullptr) {
    surfaceParent = surfaceParent->transientParent();
  }
  if (surfaceParent->handle() == nullptr) {
    return {};
  }

  QPoint renderOffset;
  QWindow* renderWindow =
      QQuickRenderControl::renderWindowFor(parentItem->window(), &renderOffset);
  if (renderWindow == nullptr) {
    renderWindow = parentItem->window();
  }
  const QRectF bounds = parentItem->boundingRect();
  QPointF topLeft = parentItem->mapToScene(bounds.topLeft()) + renderOffset;
  if (renderWindow != surfaceParent) {
    topLeft = surfaceParent->mapFromGlobal(renderWindow->mapToGlobal(topLeft));
  }

  // The property bypasses Qt's high-DPI conversion. Wayland surface units need
  // the application's Qt scale, not the compositor's buffer devicePixelRatio.
  bool scaleValid = false;
  qreal scale = qEnvironmentVariable("QT_SCALE_FACTOR").toDouble(&scaleValid);
  if (!scaleValid || !std::isfinite(scale) || scale <= 0) {
    scale = 1;
  }
  const qreal overlap = popup->property("overlap").toReal();
  const qreal width =
      std::max(std::abs(bounds.width() - overlap * 2), bounds.width() / 4);
  return {qFloor((topLeft.x() + overlap) * scale), qFloor(topLeft.y() * scale),
          qCeil(width * scale), qCeil(bounds.height() * scale)};
}

void anchorToSurface(QQuickWindow* popupWindow) {
  const QRect anchor = surfaceAnchor(popupWindow);
  // An empty protocol rectangle is invalid; remove a previous override rather
  // than reusing an anchor belonging to an earlier parent or popup size.
  popupWindow->setProperty("_q_waylandPopupAnchorRect",
                           anchor.isValid() ? QVariant(anchor) : QVariant());
}

}  // namespace

QuickPopupParenting::QuickPopupParenting(QObject* parent)
    : QObject(parent),
      m_wayland(QGuiApplication::platformName().startsWith(
          QLatin1String("wayland"))) {}

void QuickPopupParenting::watchAnchor(QQuickWindow* popupWindow) {
  auto it = m_anchorConnections.find(popupWindow);
  if (it == m_anchorConnections.end()) {
    it = m_anchorConnections.insert(popupWindow, {});
    connect(popupWindow, &QObject::destroyed, this, [this, popupWindow] {
      for (const auto& connection : m_anchorConnections.take(popupWindow)) {
        disconnect(connection);
      }
    });
  }
  for (const auto& connection : std::as_const(it.value())) {
    disconnect(connection);
  }
  it.value().clear();

  if (QObject* popup = windowPopup(popupWindow)) {
    connect(popup, SIGNAL(parentChanged()), this, SLOT(watchAnchors()),
            Qt::UniqueConnection);
    // QPA can reposition synchronously before delivering QWindow's Resize
    // event, so keep its override current as the anchor changes.
    const auto refresh = [popupWindow] { anchorToSurface(popupWindow); };
    auto& connections = it.value();
    for (auto* item = popup->property("parent").value<QQuickItem*>(); item;
         item = item->parentItem()) {
      connections.append(connect(item, &QQuickItem::xChanged, this, refresh));
      connections.append(connect(item, &QQuickItem::yChanged, this, refresh));
      connections.append(
          connect(item, &QQuickItem::widthChanged, this, refresh));
      connections.append(
          connect(item, &QQuickItem::heightChanged, this, refresh));
      connections.append(
          connect(item, &QQuickItem::scaleChanged, this, refresh));
      connections.append(
          connect(item, &QQuickItem::rotationChanged, this, refresh));
      connections.append(
          connect(item, &QQuickItem::transformOriginChanged, this, refresh));
      connections.append(connect(item, &QQuickItem::parentChanged, this,
                                 &QuickPopupParenting::watchAnchors));
      connections.append(connect(item, &QQuickItem::windowChanged, this,
                                 &QuickPopupParenting::watchAnchors));
    }
  }
  anchorToSurface(popupWindow);
}

void QuickPopupParenting::watchAnchors() {
  for (auto it = m_anchorConnections.keyBegin();
       it != m_anchorConnections.keyEnd(); ++it) {
    watchAnchor(*it);
  }
}

void QuickPopupParenting::refreshAnchors() {
  for (auto it = m_anchorConnections.keyBegin();
       it != m_anchorConnections.keyEnd(); ++it) {
    anchorToSurface(*it);
  }
}

bool QuickPopupParenting::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::Show) {
    if (auto* quick = qobject_cast<QQuickWidget*>(watched)) {
      if (QWindow* top = quick->window()->windowHandle()) {
        quick->quickWindow()->setTransientParent(top);
      }
    }
  }
  if (!m_wayland) {
    return false;
  }

  const bool surfaceCreated =
      event->type() == QEvent::PlatformSurface &&
      static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType() ==
          QPlatformSurfaceEvent::SurfaceCreated;
  if ((surfaceCreated || event->type() == QEvent::Show) &&
      isPopupWindow(watched)) {
    auto* popupWindow = static_cast<QQuickWindow*>(watched);
    // Show runs before QPA setVisible(), including when Qt reuses the window.
    if (m_anchorConnections.contains(popupWindow)) {
      anchorToSurface(popupWindow);
    } else {
      watchAnchor(popupWindow);
    }
  } else if (event->type() == QEvent::DevicePixelRatioChange ||
             event->type() == QEvent::ScreenChangeInternal ||
             ((event->type() == QEvent::Move ||
               event->type() == QEvent::Resize ||
               event->type() == QEvent::ParentChange) &&
              qobject_cast<QWidget*>(watched) != nullptr)) {
    refreshAnchors();
  }
  return false;
}

}  // namespace px::modrim
