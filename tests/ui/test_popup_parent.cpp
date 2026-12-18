#include <QApplication>
#include <QPointer>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QWidget>

#include <catch2/catch_test_macros.hpp>

#include "ui/components/popup_parent.hpp"

namespace {

class PopupHarness {
 public:
  PopupHarness() {
    qApp->installEventFilter(&parenting);
    host.setGeometry(70, 60, 540, 420);
    quick.setGeometry(35, 27, 440, 330);
    quick.setResizeMode(QQuickWidget::SizeRootObjectToView);
    auto* component = new QQmlComponent(quick.engine(), &quick);
    const QUrl source(QStringLiteral("inline:popup-parent.qml"));
    component->setData(R"(
      import QtQuick
      import QtQuick.Controls
      Item {
        Item {
          id: firstAnchor
          objectName: "firstAnchor"
          x: 32; y: 25; width: 82; height: 30
        }
        Item {
          id: secondAnchor
          objectName: "secondAnchor"
          x: 145; y: 100; width: 96; height: 38
        }
        Menu {
          id: menu
          objectName: "menu"
          parent: firstAnchor
          x: 0
          y: parent.height
          width: 135; height: 60
          overlap: 0
          popupType: Popup.Window
          enter: null
          exit: null
          MenuItem { text: "Launch" }
        }
        ToolTip {
          objectName: "tooltip"
          parent: firstAnchor
          x: 0
          y: parent.height
          width: 135; height: 60
          text: "Launch"
          timeout: -1
          popupType: Popup.Window
          enter: null
          exit: null
        }
        Popup {
          objectName: "nested"
          parent: menu.contentItem
          x: parent.width
          width: 90; height: 45
          popupType: Popup.Window
          enter: null
          exit: null
          contentItem: Text { text: "Nested" }
        }
      }
    )",
                       source);
    REQUIRE(QTest::qWaitFor([&] { return !component->isLoading(); }));
    INFO(component->errorString().toStdString());
    REQUIRE(component->isReady());
    QObject* root = component->create();
    REQUIRE(root != nullptr);
    quick.setContent(source, component, root);
    REQUIRE(quick.status() == QQuickWidget::Ready);
    host.show();
    quick.show();
    REQUIRE(quick.quickWindow()->transientParent() == host.windowHandle());
  }

  ~PopupHarness() { qApp->removeEventFilter(&parenting); }

  QObject* popup(const char* name) {
    QObject* result =
        quick.rootObject()->findChild<QObject*>(QString::fromLatin1(name));
    REQUIRE(result != nullptr);
    return result;
  }

  QQuickWindow* open(QObject* popup) {
    QSignalSpy opened(popup, SIGNAL(opened()));
    REQUIRE(opened.isValid());
    REQUIRE(QMetaObject::invokeMethod(popup, "open"));
    REQUIRE(QTest::qWaitFor([&] { return !opened.isEmpty(); }));
    auto* content = popup->property("contentItem").value<QQuickItem*>();
    REQUIRE(content != nullptr);
    REQUIRE(content->window() != nullptr);
    REQUIRE(content->window()->isVisible());
    return content->window();
  }

  void close(QObject* popup) {
    QSignalSpy closed(popup, SIGNAL(closed()));
    REQUIRE(closed.isValid());
    REQUIRE(QMetaObject::invokeMethod(popup, "close"));
    REQUIRE(QTest::qWaitFor([&] { return !closed.isEmpty(); }));
    REQUIRE_FALSE(popup->property("visible").toBool());
  }

  px::modrim::QuickPopupParenting parenting{qApp};
  QWidget host;
  QQuickWidget quick{&host};
};

}  // namespace

TEST_CASE("QuickWidget popup windows follow moved resized and reused anchors") {
  // The shared QApplication uses offscreen. These are real QML popup windows,
  // but only a Wayland compositor can verify native xdg_positioner placement.
  PopupHarness harness;
  const char* popupName = nullptr;
  SECTION("Menu") { popupName = "menu"; }
  SECTION("ToolTip") { popupName = "tooltip"; }

  QObject* popup = harness.popup(popupName);
  QPointer<QQuickWindow> window = harness.open(popup);
  REQUIRE(window->transientParent() == harness.quick.quickWindow());
  CHECK(window->position() == harness.quick.mapToGlobal(QPoint(32, 55)));
  CHECK(window->size() == QSize(135, 60));
  harness.close(popup);

  harness.host.move(135, 110);
  harness.host.resize(580, 450);
  harness.quick.setGeometry(54, 43, 470, 350);
  auto* secondAnchor = harness.quick.rootObject()->findChild<QQuickItem*>(
      QStringLiteral("secondAnchor"));
  REQUIRE(secondAnchor != nullptr);
  secondAnchor->setPosition(QPointF(160, 115));
  secondAnchor->setSize(QSizeF(104, 42));
  REQUIRE(popup->setProperty("parent", QVariant::fromValue(secondAnchor)));
  REQUIRE(popup->setProperty("width", 176));
  REQUIRE(popup->setProperty("height", 74));

  QQuickWindow* reopened = harness.open(popup);
  REQUIRE(window != nullptr);
  CHECK(reopened == window.data());
  CHECK(reopened->position() == harness.quick.mapToGlobal(QPoint(160, 157)));
  CHECK(reopened->size() == QSize(176, 74));
  CHECK(reopened->transientParent() == harness.quick.quickWindow());
  CHECK(harness.quick.quickWindow()->transientParent() ==
        harness.host.windowHandle());
  harness.close(popup);
}

TEST_CASE("Nested QuickWidget popup keeps its real popup transient surface") {
  PopupHarness harness;
  QObject* menu = harness.popup("menu");
  QQuickWindow* menuWindow = harness.open(menu);
  QObject* nested = harness.popup("nested");
  QQuickWindow* nestedWindow = harness.open(nested);
  CHECK(nestedWindow->transientParent() == menuWindow);
  CHECK(nestedWindow->transientParent() != harness.host.windowHandle());
  auto* menuContent = menu->property("contentItem").value<QQuickItem*>();
  REQUIRE(menuContent != nullptr);
  CHECK(nestedWindow->position() ==
        menuContent->mapToGlobal(QPointF(menuContent->width(), 0)).toPoint());
  harness.close(nested);
  harness.close(menu);
}
