#include <QApplication>
#include <QDir>
#include <QTemporaryDir>

#include <QtQml/QQmlExtensionPlugin>

#include <catch2/catch_session.hpp>

Q_IMPORT_QML_PLUGIN(PxModRimPlugin)

// One QApplication for the whole UI test binary: Qt allows a single instance
// per process.
int main(int argc, char* argv[]) {
  QTemporaryDir tempHome;
  if (tempHome.isValid()) {
    const QDir root(tempHome.path());
    qputenv("XDG_DATA_HOME", root.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_CACHE_HOME", root.filePath(QStringLiteral("cache")).toUtf8());
    qputenv("XDG_CONFIG_HOME",
            root.filePath(QStringLiteral("config")).toUtf8());
  }
  qputenv("QT_QPA_PLATFORM", "offscreen");
  if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
  QApplication app(argc, argv);
  return Catch::Session().run(argc, argv);
}
