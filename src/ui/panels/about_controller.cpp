#include "ui/panels/about_controller.hpp"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QSysInfo>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <zip.h>

#include <pugixml.hpp>
#include <spdlog/version.h>

#include "core/version.hpp"
#include "ui/context.hpp"

namespace px::modrim {
namespace {

QStringList environmentLines() {
#if defined(__clang__)
  const QString compiler = QStringLiteral("Clang " __clang_version__);
#elif defined(__GNUC__)
  const QString compiler = QStringLiteral("GCC " __VERSION__);
#elif defined(_MSC_VER)
  const QString compiler = QStringLiteral("MSVC %1").arg(_MSC_VER);
#else
  const QString compiler = QStringLiteral("C++23");
#endif
  return {QStringLiteral("C++23 (%1)").arg(compiler),
          QStringLiteral("Qt %1").arg(qVersion()),
          QStringLiteral("%1 %2 (%3)")
              .arg(QSysInfo::kernelType(), QSysInfo::kernelVersion(),
                   QSysInfo::currentCpuArchitecture())};
}

QString buildCreditsHtml() {
  return QStringLiteral(
             "<h2>PxModRim</h2><p>Created and maintained by <b>PyXiion</b>. "
             "Licensed under GPL-3.0-or-later.</p>"
             "<h2>Inspiration</h2><p><a "
             "href='https://github.com/RimSort/RimSort'>RimSort</a></p>"
             "<h2>C++ dependencies</h2><table width='100%' cellpadding='5'>"
             "<tr><th align='left'>Library</th><th "
             "align='left'>Version</th><th align='left'>License</th></tr>"
             "<tr><td><a "
             "href='https://www.qt.io/'>Qt</a></td><td>%1</td><td>LGPL-3.0 / "
             "GPL-3.0 / commercial</td></tr>"
             "<tr><td><a "
             "href='https://qcoro.dvratil.cz/'>QCoro</a></td><td>Build-linked</"
             "td><td>MIT</td></tr>"
             "<tr><td><a "
             "href='https://pugixml.org/'>pugixml</a></td><td>%2.%3.%4</"
             "td><td>MIT</td></tr>"
             "<tr><td><a "
             "href='https://libzip.org/'>libzip</a></td><td>%5</"
             "td><td>BSD-3-Clause</td></tr>"
             "<tr><td><a "
             "href='https://github.com/gabime/spdlog'>spdlog</a></"
             "td><td>%6.%7.%8</td><td>MIT</td></tr>"
             "<tr><td><a "
             "href='https://github.com/stephenberry/glaze'>Glaze</a></"
             "td><td>5.5.4 (build dependency)</td><td>MIT</td></tr>"
             "</table>")
      .arg(QString::fromLatin1(qVersion()))
      .arg(PUGIXML_VERSION / 1000)
      .arg(PUGIXML_VERSION / 10 % 100)
      .arg(PUGIXML_VERSION % 10)
      .arg(QString::fromLatin1(zip_libzip_version()))
      .arg(SPDLOG_VER_MAJOR)
      .arg(SPDLOG_VER_MINOR)
      .arg(SPDLOG_VER_PATCH);
}

bool isWebUrl(const QString& text) {
  const QString scheme = QUrl(text).scheme().toLower();
  return scheme == QStringLiteral("http") || scheme == QStringLiteral("https");
}

}  // namespace

AboutController::AboutController(Notifier* toast, QObject* parent)
    : QObject(parent), m_toast(toast) {}

QString AboutController::appVersion() const { return px::modrim::appVersion(); }

QString AboutController::creditsHtml() const { return buildCreditsHtml(); }

QVariantList AboutController::environmentRows() const {
  return {
      QVariantMap{{QStringLiteral("label"), tr("CREATED BY")},
                  {QStringLiteral("value"), QStringLiteral("PyXiion")}},
      QVariantMap{
          {QStringLiteral("label"), tr("LICENSE")},
          {QStringLiteral("value"), QStringLiteral("GPL-3.0-or-later")}},
      QVariantMap{{QStringLiteral("label"), tr("INSPIRED BY")},
                  {QStringLiteral("value"), QStringLiteral("RimSort")}},
      QVariantMap{{QStringLiteral("label"), tr("ENVIRONMENT")},
                  {QStringLiteral("value"),
                   environmentLines().join(QStringLiteral("  •  "))}},
  };
}

QString AboutController::systemInformation() const {
  QStringList lines{QStringLiteral("PxModRim %1").arg(appVersion())};
  lines.append(environmentLines());
  return lines.join(u'\n');
}

QString AboutController::issuesUrl() const {
  return QStringLiteral("https://github.com/PyXiion/PxModRim/issues");
}

QString AboutController::projectUrl() const {
  return QStringLiteral("https://github.com/PyXiion/PxModRim");
}

void AboutController::copySystemInfo() {
  QGuiApplication::clipboard()->setText(systemInformation());
  if (m_toast) m_toast->success(tr("System info copied"));
}

void AboutController::openReportIssue() {
  QDesktopServices::openUrl(QUrl(issuesUrl()));
}

void AboutController::openProjectPage() {
  QDesktopServices::openUrl(QUrl(projectUrl()));
}

void AboutController::openLink(const QString& url) const {
  if (isWebUrl(url)) QDesktopServices::openUrl(QUrl(url));
}

void AboutController::openUploadLogs() { Q_EMIT uploadLogsRequested(); }
}  // namespace px::modrim
