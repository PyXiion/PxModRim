#pragma once

#include <utility>

#include <QCoro/QCoroQmlTask>

#include "ui/plugins/workshop/controller.hpp"
#include "ui/views/base.hpp"

class QQuickWidget;

namespace px::modrim::workshop {

class WorkshopViewPanel final : public BaseViewPanel {
  Q_OBJECT
 public:
  static constexpr RailViewMeta kRailMeta{QLatin1StringView("workshop"),
                                          QLatin1StringView("steam"),
                                          QLatin1StringView("Workshop")};
  WorkshopViewPanel(CoreContext& ctx, QQmlEngine* engine, QWidget* parent,
                    AppContext& app);
  WorkshopViewPanel(CoreContext& ctx, QQmlEngine* engine, QWidget* parent,
                    AppContext& app, workshop::WorkshopCatalog& catalog);
  ~WorkshopViewPanel() override;

  void openRoute(const QStringList& path) override {
    m_controller->openRoute(path);
  }
  void teardown() override { m_controller->teardown(); }

  QCoro::Task<void> followRoute(QStringList path) {
    return m_controller->followRoute(std::move(path));
  }
  QCoro::Task<void> load(bool append = false) {
    return m_controller->load(append);
  }
  QCoro::Task<void> selectTabAsync(QString tab) {
    return m_controller->selectTabAsync(std::move(tab));
  }
  QCoro::Task<void> openItemAsync(QString itemId, QString kind,
                                  bool record = true) {
    return m_controller->openItemAsync(std::move(itemId), std::move(kind),
                                       record);
  }
  QCoro::Task<void> filterItems(QString query, QString version, QString source,
                                QString sort, QString tag) {
    return m_controller->filterItems(std::move(query), std::move(version),
                                     std::move(source), std::move(sort),
                                     std::move(tag));
  }
  QCoro::Task<void> goBack() { return m_controller->goBack(); }
  QCoro::Task<void> retryLoad() { return m_controller->retryLoad(); }
  QCoro::Task<void> downloadItemAsync(QString itemId, QString kind) {
    return m_controller->downloadItemAsync(std::move(itemId), std::move(kind));
  }
  QCoro::Task<void> toggleActivationAsync(QString itemId) {
    return m_controller->toggleActivationAsync(std::move(itemId));
  }
  QCoro::Task<void> toggleCollectionAsync(bool only = false) {
    return m_controller->toggleCollectionAsync(only);
  }
  QCoro::Task<void> updateAllAsync() { return m_controller->updateAllAsync(); }

  Q_INVOKABLE QCoro::QmlTask refresh() { return m_controller->refresh(); }
  Q_INVOKABLE void selectTab(const QString& tab) {
    m_controller->selectTab(tab);
  }
  Q_INVOKABLE QCoro::QmlTask filter(QString query, QString version,
                                    QString source, QString sort, QString tag) {
    return m_controller->filter(std::move(query), std::move(version),
                                std::move(source), std::move(sort),
                                std::move(tag));
  }
  Q_INVOKABLE QCoro::QmlTask loadMore() { return m_controller->loadMore(); }
  Q_INVOKABLE QCoro::QmlTask retry() { return m_controller->retry(); }
  Q_INVOKABLE void openItem(const QString& itemId, const QString& kind) {
    m_controller->openItem(itemId, kind);
  }
  Q_INVOKABLE QCoro::QmlTask back() { return m_controller->back(); }
  Q_INVOKABLE QCoro::QmlTask downloadItem(QString itemId, QString kind) {
    return m_controller->downloadItem(std::move(itemId), std::move(kind));
  }
  Q_INVOKABLE QCoro::QmlTask toggleActivation(QString itemId) {
    return m_controller->toggleActivation(std::move(itemId));
  }
  Q_INVOKABLE QCoro::QmlTask toggleCollection() {
    return m_controller->toggleCollection();
  }
  Q_INVOKABLE QCoro::QmlTask activateOnlyCollection() {
    return m_controller->activateOnlyCollection();
  }
  Q_INVOKABLE QCoro::QmlTask updateAll() { return m_controller->updateAll(); }
  Q_INVOKABLE void downloadAvailable() { m_controller->downloadAvailable(); }
  Q_INVOKABLE void dismissPlan() { m_controller->dismissPlan(); }
  Q_INVOKABLE void openLink(const QString& url) { m_controller->openLink(url); }
  Q_INVOKABLE void openSettings() { m_controller->openSettings(); }
  Q_INVOKABLE void toggleFavourite(const QString& itemId) {
    m_controller->toggleFavourite(itemId);
  }

  QString tab() const { return m_controller->tab(); }
  QString backLabel() const { return m_controller->backLabel(); }
  bool configured() const { return m_controller->configured(); }
  bool busy() const { return m_controller->busy(); }
  QString error() const { return m_controller->error(); }
  QString notice() const { return m_controller->notice(); }
  QVariantMap detail() const { return m_controller->detail(); }
  bool hasDetail() const { return m_controller->hasDetail(); }
  bool pendingPlan() const { return m_controller->pendingPlan(); }
  bool canDownloadAvailable() const {
    return m_controller->canDownloadAvailable();
  }
  QString searchQuery() const { return m_controller->searchQuery(); }
  QStringList tagOptions() const { return m_controller->tagOptions(); }
  QString gameVersion() const { return m_controller->gameVersion(); }
  QStringList versionOptions() const { return m_controller->versionOptions(); }
  int updateCount() const { return m_controller->updateCount(); }
  bool planning() const { return m_controller->planning(); }

  CatalogListModel* modsModel;
  CatalogListModel* collectionsModel;
  CatalogListModel* membersModel;

 signals:
  void changed();

 private:
  WorkshopController* m_controller;
  QQuickWidget* m_qml;
};

}  // namespace px::modrim::workshop
