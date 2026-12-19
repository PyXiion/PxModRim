#pragma once

#include <QLatin1StringView>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <concepts>
#include <functional>

namespace px::modrim {

class AppContext;
class CoreContext;

// Class-level metadata of a QML shell view, read before the controller is
// constructed. Each QmlViewController subclass declares
// `static constexpr QmlViewMeta kQmlMeta`.
struct QmlViewMeta {
  QLatin1StringView viewId;
  QLatin1StringView iconName;
  QLatin1StringView label;
  // The download queue: the header's update button opens it, and the header
  // hides its own download progress while it is shown.
  bool listsDownloads = false;
};

// QObject base of whole-window views loaded into AppWindow.qml. Subclasses
// expose their state to QML and return the QML file to render; the window loads
// that file with the controller bound as its `viewController` initial
// property.
class QmlViewController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QUrl source READ qmlSource CONSTANT)

 public:
  QmlViewController(CoreContext& ctx, AppContext& app,
                    QObject* parent = nullptr)
      : QObject(parent), m_ctx(ctx), m_app(app) {}
  ~QmlViewController() override = default;

  virtual QUrl qmlSource() const = 0;

  // Handles the part of a `modrim://<viewId>/…` link after the view id.
  virtual void openRoute(const QStringList&) {}

  // Called when the rail reveals the view ahead of its first use, and when the
  // window closes. Views that hold resources (web profiles, streams) release
  // them in teardown().
  Q_INVOKABLE virtual void preload() {}
  // Returns true when the view took focus; AppController then falls back to the
  // mods view so Ctrl+F still lands somewhere useful.
  virtual bool focusSearch() { return false; }
  virtual void teardown() {}

 protected:
  CoreContext& m_ctx;
  AppContext& m_app;
};

using QmlViewFactory =
    std::function<QmlViewController*(CoreContext&, AppContext&, QObject*)>;

struct QmlViewSpec {
  QmlViewMeta meta;
  QmlViewFactory create;
};

template <class V>
concept QmlViewType =
    std::derived_from<V, QmlViewController> && requires { V::kQmlMeta; };

}  // namespace px::modrim
