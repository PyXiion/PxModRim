#include "ui/plugins/workshop/controller.hpp"

#include <QApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <algorithm>
#include <utility>

#include <spdlog/spdlog.h>

#include "core/context.hpp"
#include "ui/components/mod_activation.hpp"
#include "ui/context.hpp"
#include "ui/navigation.hpp"

namespace px::modrim::workshop {
using namespace workshop;
namespace {
QString idOf(const CatalogEntry& item) {
  return std::visit(
      [](const auto& value) { return QString::fromStdString(value.id); }, item);
}
QSet<QString> idsOf(const std::vector<std::string>& ids) {
  QSet<QString> result;
  for (const auto& id : ids) result.insert(QString::fromStdString(id));
  return result;
}
std::optional<QString> cursorOf(const std::optional<std::string>& cursor) {
  return cursor.transform(
      [](const std::string& value) { return QString::fromStdString(value); });
}
std::optional<QString> nonEmpty(const QString& text) {
  return text.isEmpty() ? std::nullopt : std::optional(text);
}
WorkshopCatalog& catalogOf(CoreContext& ctx) {
  return *static_cast<WorkshopCatalog*>(
      ctx.plugins().get(QStringLiteral("workshop_catalog")));
}
// The widget shell still owns the activation dialog until M3. A pure-QML shell
// has no QWidget active window, so this stays null there.
QWidget* dialogParent() { return QApplication::activeWindow(); }
}  // namespace

WorkshopController::WorkshopController(CoreContext& ctx, AppContext& app,
                                       QObject* parent)
    : WorkshopController(ctx, app, catalogOf(ctx), parent) {}

WorkshopController::WorkshopController(CoreContext& ctx, AppContext& app,
                                       WorkshopCatalog& catalog,
                                       QObject* parent)
    : QmlViewController(ctx, app, parent),
      modsModel(new CatalogListModel(this)),
      collectionsModel(new CatalogListModel(this)),
      membersModel(new CatalogListModel(this)),
      m_catalog(catalog),
      m_downloads(ctx.downloads()),
      m_favourites(catalog.favourites()) {
  if (!gameVersion().isEmpty()) m_criteria.version = gameVersion();
  refreshModIds();
  m_busyId =
      m_downloads.busyChanged.connect([this](bool) { refreshAndNotify(); });
  m_queueId = m_catalog.queueChanged.connect(
      [this](const std::monostate&) { refreshAndNotify(); });
  m_urlId = m_catalog.catalogUrlChanged.connect(
      [this](const QString&) { urlChanged(); });
  m_installedId = m_catalog.installedChanged.connect(
      [this](const std::monostate&) { installedChanged(); });
  m_favouritesId =
      m_favourites.changed().connect([this](const FavouritesState&) {
        if (m_tab == QStringLiteral("Favourites") && !m_detailData)
          showFavourites();
        else
          refreshAndNotify();
      });
  m_activeId = m_ctx.activeStateChanged().connect([this](const QStringList&) {
    refreshModIds();
    refreshAndNotify();
  });
}

WorkshopController::~WorkshopController() { teardown(); }

void WorkshopController::teardown() {
  if (m_tornDown) return;
  m_tornDown = true;
  ++m_generation;
  m_retry = {};
  m_downloads.busyChanged.disconnect(m_busyId);
  m_catalog.queueChanged.disconnect(m_queueId);
  m_catalog.catalogUrlChanged.disconnect(m_urlId);
  m_catalog.installedChanged.disconnect(m_installedId);
  m_favourites.changed().disconnect(m_favouritesId);
  m_ctx.activeStateChanged().disconnect(m_activeId);
}

QString WorkshopController::gameVersion() const {
  const auto version = m_ctx.targetVersion();
  return version == QStringLiteral("Unknown") ? QString{} : version;
}
void WorkshopController::refreshModIds() {
  auto ids = publishedIds(m_ctx);
  m_installedIds = std::move(ids.installed);
  m_activeIds = std::move(ids.active);
}
void WorkshopController::refreshAndNotify() {
  refreshRows();
  emit changed();
}

void WorkshopController::remember(const CatalogEntry& item) {
  m_items.insert(idOf(item), item);
  std::visit(
      [this](const auto& value) {
        auto tags = idsOf(value.tags);
        tags.subtract(idsOf(value.supported_versions));
        m_knownTags.unite(tags);
      },
      item);
  if (const auto* collection = std::get_if<CatalogCollection>(&item))
    if (m_favourites.contains(collection->id))
      m_favourites.remember(*collection);
}

CardContext WorkshopController::cardContext() {
  refreshModIds();
  QSet<QString> favouriteIds;
  for (const auto& item : m_favourites.items())
    favouriteIds.insert(QString::fromStdString(item.id));
  return CardContext{
      .gameVersion = gameVersion(),
      .installState =
          [this](const CatalogMod& mod) { return m_catalog.installState(mod); },
      .installedIds = m_installedIds,
      .activeIds = m_activeIds,
      .favouriteIds = std::move(favouriteIds),
      .preparingIds = m_preparing,
      .downloadingIds = m_downloads.activeIds(),
      .queuedIds = m_catalog.queuedIds(),
      .plannedMembers = m_collectionMods,
      .packId = m_detailData ? idOf(m_detailData->item) : QString{},
      .packIds = m_packIds};
}

QVariantMap WorkshopController::detailRow(const Detail& detail,
                                          const CardContext& context) {
  auto card = makeCard(detail.item, context);
  if (std::holds_alternative<CatalogCollection>(detail.item)) {
    if (card.previewUrl.isEmpty() && card.collage.isEmpty()) {
      for (const auto& member : detail.members) {
        const auto* mod = std::get_if<CatalogMod>(&member);
        if (!mod) continue;
        QString preview = QString::fromStdString(mod->preview_url.value_or(""));
        if (preview.isEmpty())
          for (const auto& image : mod->previews) {
            if (image.type == PreviewType::kImage) {
              preview = QString::fromStdString(image.url);
              break;
            }
          }
        preview = safeUrl(preview);
        if (!preview.isEmpty()) card.collage.append(preview);
        if (card.collage.size() == 4) break;
      }
    }
    bool started = false;
    for (const auto& member : detail.members)
      if (auto* mod = std::get_if<CatalogMod>(&member))
        started |= m_catalog.installState(*mod) != InstallState::kMissing;
    if (!card.queued)
      card.action =
          started ? CardAction::kCompleteDownload : CardAction::kDownloadAll;
    if (auto copies = packCopies()) {
      card.state = CardState::kInstalled;
      card.active = std::ranges::all_of(*copies, [this](const auto& uuid) {
        return m_ctx.activeUuids().contains(uuid);
      });
      if (!card.queued) card.action = CardAction::kInstalled;
    }
  }
  auto result = cardDetail(card, detail.item);
  result.insert(QStringLiteral("complete"), detail.complete);
  result.insert(QStringLiteral("warning"),
                QString::fromStdString(detail.warning));
  return result;
}
void WorkshopController::refreshRows() {
  auto context = cardContext();
  for (auto* model : {modsModel, collectionsModel, membersModel})
    model->refresh([this, &context](const CatalogCard& card) {
      return makeCard(m_items.value(card.itemId), context);
    });
  if (m_detailData) {
    context.detail = true;
    m_detail = detailRow(*m_detailData, context);
  }
}
void WorkshopController::clearDetail() {
  m_detail.clear();
  m_detailData.reset();
  m_current.reset();
  m_trail.clear();
  m_packIds.clear();
}
std::optional<QStringList> WorkshopController::packCopies() const {
  if (m_tornDown || m_packIds.isEmpty()) return std::nullopt;
  QHash<QString, QStringList> installed;
  for (auto it = m_ctx.allMods().cbegin(); it != m_ctx.allMods().cend(); ++it)
    if (auto id = it.value()->publishedFileId(); id && m_packIds.contains(*id))
      installed[*id].append(it.key());
  if (installed.size() < m_packIds.size()) return std::nullopt;
  QStringList copies;
  for (const auto& uuids : installed) {
    auto active = std::ranges::find_if(uuids, [this](const auto& uuid) {
      return m_ctx.activeUuids().contains(uuid);
    });
    copies.append(active == uuids.cend() ? uuids.front() : *active);
  }
  return copies;
}
QCoro::Task<void> WorkshopController::loadPack() {
  if (!m_detailData || m_tornDown) co_return;
  QPointer<WorkshopController> self(this);
  const int generation = m_generation;
  const QStringList collectionIds{idOf(m_detailData->item)};
  auto result = co_await m_catalog.plan(QStringList{}, collectionIds);
  if (!self || self->m_tornDown || generation != self->m_generation) co_return;
  if (!result) {
    spdlog::warn("[workshop] cannot resolve collection mods: {}",
                 result.error().message.toStdString());
    co_return;
  }
  self->m_packIds.clear();
  if (result->is_complete) {
    self->m_packIds =
        QSet<QString>(result->to_download.cbegin(), result->to_download.cend());
    self->m_packIds.unite(QSet<QString>(result->already_current.cbegin(),
                                        result->already_current.cend()));
  }
  self->refreshAndNotify();
}

QCoro::Task<void> WorkshopController::refreshView() {
  if (m_routeOpened) {
    m_routeOpened = false;
    co_return;
  }
  co_await load();
}

QCoro::Task<void> WorkshopController::load(bool append) {
  if (m_tornDown) co_return;
  if (!configured()) {
    ++m_generation;
    m_busy = false;
    emit changed();
    co_return;
  }
  clearDetail();
  auto* catalog = &m_catalog;
  if (m_tab == QStringLiteral("Discover")) {
    co_await runCached<Discover>(
        QStringLiteral("discover"), [catalog] { return catalog->discover(); },
        [this](const Discover& value) {
          const auto context = cardContext();
          modsModel->setPage(cards(value.mods.items, context),
                             static_cast<int>(value.mods.total), std::nullopt);
          collectionsModel->setPage(cards(value.collections.items, context),
                                    static_cast<int>(value.collections.total),
                                    std::nullopt);
        });
  } else if (m_tab == QStringLiteral("Favourites")) {
    ++m_generation;
    m_busy = false;
    m_error.clear();
    showFavourites();
  } else if (m_tab == QStringLiteral("Installed")) {
    if (append) {
      modsModel->setPage(cards(m_installed.nextPage(), cardContext()),
                         m_installed.total(), installedCursor(), true);
      co_return;
    }
    m_installedDirty = false;
    auto ids = m_installedIds.values();
    std::ranges::sort(ids);
    const auto fingerprint =
        QCryptographicHash::hash(ids.join(QLatin1Char(',')).toUtf8(),
                                 QCryptographicHash::Sha256)
            .toHex();
    co_await runCached<std::vector<CatalogMod>>(
        QStringLiteral("installed|") + QString::fromLatin1(fingerprint),
        [catalog] { return catalog->installedWithUpdates(); },
        [this](const std::vector<CatalogMod>& value) {
          m_installed.replace(value);
          recount();
          showInstalled();
        });
  } else {
    const bool collections = m_tab == QStringLiteral("Collections");
    auto* model = collections ? collectionsModel : modsModel;
    auto query = m_criteria;
    query.cursor = append ? model->cursor() : std::nullopt;
    const QString key =
        m_tab + QLatin1Char('|') +
        QString::fromLatin1(
            QCryptographicHash::hash(
                QJsonDocument(QJsonArray{query.query,
                                         query.tag.value_or(QString{}),
                                         query.version.value_or(QString{}),
                                         query.sort, query.limit, query.source})
                    .toJson(QJsonDocument::Compact),
                QCryptographicHash::Sha256)
                .toHex());
    if (collections) {
      co_await runCached<CatalogPage<CatalogCollection>>(
          key, [catalog, query] { return catalog->collections(query); },
          [this, model, append](const CatalogPage<CatalogCollection>& value) {
            model->setPage(cards(value.items, cardContext()),
                           static_cast<int>(value.total),
                           cursorOf(value.next_cursor), append);
          },
          !append);
    } else {
      co_await runCached<CatalogPage<CatalogMod>>(
          key, [catalog, query] { return catalog->mods(query); },
          [this, model, append](const CatalogPage<CatalogMod>& value) {
            model->setPage(cards(value.items, cardContext()),
                           static_cast<int>(value.total),
                           cursorOf(value.next_cursor), append);
          },
          !append);
    }
  }
}

void WorkshopController::showFavourites() {
  std::vector<CatalogCollection> matches;
  const auto query = m_criteria.query.toCaseFolded();
  for (const auto& item : m_favourites.items())
    if (QString::fromStdString(item.title).toCaseFolded().contains(query))
      matches.push_back(item);
  collectionsModel->setPage(cards(matches, cardContext()),
                            static_cast<int>(matches.size()), std::nullopt);
  emit changed();
}
std::optional<QString> WorkshopController::installedCursor() const {
  return m_installed.hasMore() ? std::optional(QStringLiteral("more"))
                               : std::nullopt;
}
void WorkshopController::showInstalled() {
  clearDetail();
  modsModel->setPage(cards(m_installed.visible(), cardContext()),
                     m_installed.total(), installedCursor());
  emit changed();
}
void WorkshopController::recount() {
  m_updateCount = 0;
  for (const auto& mod : m_installed.mods())
    m_updateCount += m_catalog.installState(mod) == InstallState::kOutdated;
}

QCoro::Task<void> WorkshopController::selectTabAsync(QString tab) {
  m_tab = std::move(tab);
  m_notice.clear();
  m_pending.reset();
  clearDetail();
  m_installed.resetPaging();
  co_await load();
}
QCoro::Task<void> WorkshopController::filterItems(QString query,
                                                  QString version,
                                                  QString source, QString sort,
                                                  QString tag) {
  m_criteria = CatalogQuery{};
  m_criteria.query = std::move(query);
  m_criteria.tag = nonEmpty(tag);
  m_criteria.version = nonEmpty(version);
  m_criteria.sort = std::move(sort);
  m_criteria.source = std::move(source);
  m_installed.search(m_criteria.query);
  if (m_tab == QStringLiteral("Installed") && m_installed.loaded()) {
    showInstalled();
    co_return;
  }
  if (m_tab == QStringLiteral("Discover")) m_tab = QStringLiteral("Mods");
  co_await load();
}
QCoro::Task<void> WorkshopController::retryLoad() {
  if (m_retry && !m_tornDown) {
    auto action = m_retry;
    co_await action();
  }
  co_return;
}
void WorkshopController::go(const QStringList& path) {
  m_app.navigate(buildRoute(QStringLiteral("workshop"), path));
}
void WorkshopController::selectTab(const QString& tab) { go({tab.toLower()}); }
void WorkshopController::openItem(const QString& itemId, const QString& kind) {
  go({kind, itemId});
}
void WorkshopController::openRoute(const QStringList& path) {
  // A deep link can arrive before Workshop.qml's Component.onCompleted refresh.
  // Let the route own the first load so it is not cancelled by a discover.
  m_routeOpened = true;
  followRoute(path);
}
QCoro::Task<void> WorkshopController::followRoute(QStringList path) {
  if (m_tornDown || path.isEmpty()) co_return;
  const QStringList tabs{QStringLiteral("Discover"), QStringLiteral("Mods"),
                         QStringLiteral("Collections"),
                         QStringLiteral("Favourites"),
                         QStringLiteral("Installed")};
  if (path.size() == 1) {
    for (const auto& tab : tabs)
      if (tab.compare(path.front(), Qt::CaseInsensitive) == 0) {
        co_await selectTabAsync(tab);
        co_return;
      }
  } else if (path.size() == 2 &&
             (path.front() == QStringLiteral("mod") ||
              path.front() == QStringLiteral("collection"))) {
    co_await openItemAsync(path[1], path[0]);
    co_return;
  }
  m_routeOpened = false;
  spdlog::warn("[workshop] unknown route {}",
               buildRoute(QStringLiteral("workshop"), path).toStdString());
}
QCoro::Task<void> WorkshopController::openItemAsync(QString itemId,
                                                    QString kind, bool record) {
  m_packIds.clear();
  QPointer<WorkshopController> self(this);
  auto* catalog = &m_catalog;
  co_await runCached<Detail>(
      QStringLiteral("detail|") + kind + QLatin1Char('|') + itemId,
      [catalog, itemId, kind] { return fetchDetail(*catalog, itemId, kind); },
      [this, itemId, kind, record](const Detail& value) {
        const auto ref = std::pair(kind, itemId);
        if (m_current != ref) {
          if (m_detail.isEmpty())
            m_trail.clear();
          else if (record && m_current)
            m_trail.emplace_back(
                m_current->first, m_current->second,
                m_detail.value(QStringLiteral("title")).toString());
        }
        m_current = ref;
        m_detailData = value;
        remember(value.item);
        auto context = cardContext();
        context.detail = true;
        m_detail = detailRow(value, context);
        context.detail = false;
        membersModel->setPage(cards(value.members, context),
                              static_cast<int>(value.members.size()),
                              std::nullopt);
      });
  if (self && !self->m_tornDown && kind == QStringLiteral("collection") &&
      self->m_current == std::pair(kind, itemId))
    co_await self->loadPack();
}
QCoro::Task<void> WorkshopController::goBack() {
  if (m_tornDown) co_return;
  if (!m_trail.empty()) {
    auto [kind, itemId, title] = m_trail.back();
    QPointer<WorkshopController> self(this);
    co_await openItemAsync(itemId, kind, false);
    if (self && !self->m_tornDown &&
        self->m_current == std::pair(kind, itemId) && !self->m_trail.empty()) {
      self->m_trail.pop_back();
      emit self->changed();
    }
    co_return;
  }
  ++m_generation;
  clearDetail();
  m_error.clear();
  m_busy = false;
  emit changed();
  if (m_tab == QStringLiteral("Favourites"))
    showFavourites();
  else if (m_tab == QStringLiteral("Installed") && m_installedDirty)
    co_await load();
}

QCoro::Task<void> WorkshopController::toggleActivationAsync(QString itemId) {
  if (m_tornDown) co_return;
  QStringList copies, active;
  for (auto it = m_ctx.allMods().cbegin(); it != m_ctx.allMods().cend(); ++it) {
    if (it.value()->publishedFileId() != itemId) continue;
    copies.append(it.key());
    if (m_ctx.activeUuids().contains(it.key())) active.append(it.key());
  }
  if (copies.isEmpty()) co_return;
  auto* parent = dialogParent();
  if (active.isEmpty()) {
    const QStringList only{copies.front()};
    co_await applyActivation(m_ctx, parent, only, QStringList{});
  } else {
    co_await applyActivation(m_ctx, parent, QStringList{}, active);
  }
}
QCoro::Task<void> WorkshopController::toggleCollectionAsync(bool only) {
  auto copies = packCopies();
  if (!copies) co_return;
  QStringList disable;
  const bool allActive = std::ranges::all_of(*copies, [this](const auto& uuid) {
    return m_ctx.activeUuids().contains(uuid);
  });
  for (const auto& uuid : m_ctx.activeUuids()) {
    auto mod = m_ctx.allMods().value(uuid);
    if (!mod) continue;
    auto id = mod->publishedFileId();
    if (id && ((only && !copies->contains(uuid)) ||
               (!only && allActive && m_packIds.contains(*id))))
      disable.append(uuid);
  }
  auto* parent = dialogParent();
  if (!only && allActive)
    co_await applyActivation(m_ctx, parent, QStringList{}, disable);
  else
    co_await applyActivation(m_ctx, parent, *copies, disable);
}
QCoro::Task<void> WorkshopController::downloadItemAsync(QString itemId,
                                                        QString kind) {
  QStringList mods;
  QStringList collections;
  if (kind == QStringLiteral("mod")) mods.append(itemId);
  if (kind == QStringLiteral("collection")) collections.append(itemId);
  co_await download(mods, collections);
}
QCoro::Task<void> WorkshopController::updateAllAsync() {
  QStringList ids;
  for (const auto& mod : m_installed.mods())
    if (m_catalog.installState(mod) == InstallState::kOutdated)
      ids.append(QString::fromStdString(mod.id));
  if (!ids.isEmpty()) co_await download(ids, QStringList{});
}
void WorkshopController::queuePlan(const DownloadPlan& plan) {
  m_catalog.enqueue(plan);
  m_notice = queuedNotice(plan.to_download.size());
}
QCoro::Task<void> WorkshopController::download(QStringList ids,
                                               QStringList collections) {
  if (m_tornDown) co_return;
  QPointer<WorkshopController> self(this);
  m_notice = QStringLiteral("Preparing download…");
  m_pending.reset();
  ++m_planning;
  auto requested = QSet<QString>(ids.cbegin(), ids.cend());
  requested.unite(QSet<QString>(collections.cbegin(), collections.cend()));
  m_preparing.unite(requested);
  refreshAndNotify();
  auto result = co_await m_catalog.plan(ids, collections);
  if (!self || self->m_tornDown) co_return;
  --self->m_planning;
  self->m_preparing.subtract(requested);
  self->refreshAndNotify();
  if (!result) {
    self->m_notice = QStringLiteral("Could not prepare the download: ") +
                     result.error().message;
    emit self->changed();
    co_return;
  }
  for (const auto& collection : collections)
    self->m_collectionMods[collection] =
        QSet<QString>(result->to_download.cbegin(), result->to_download.cend());
  if (!result->is_complete) {
    self->m_pending = *result;
    self->m_notice = incompletePlanNotice(*result);
  } else if (result->to_download.isEmpty())
    self->m_notice = QStringLiteral(
        "All available mods are already installed and up to date.");
  else
    self->queuePlan(*result);
  emit self->changed();
}
void WorkshopController::downloadAvailable() {
  if (m_tornDown) return;
  auto plan = std::exchange(m_pending, std::nullopt);
  if (plan && !plan->to_download.isEmpty()) queuePlan(*plan);
  emit changed();
}
void WorkshopController::dismissPlan() {
  m_pending.reset();
  m_notice.clear();
  emit changed();
}
void WorkshopController::openLink(const QString& url) {
  if (!safeUrl(url).isEmpty()) QDesktopServices::openUrl(QUrl(url));
}
void WorkshopController::openSettings() {
  m_app.navigate(buildRoute(QString(kSettingsViewId)));
}
void WorkshopController::toggleFavourite(const QString& itemId) {
  const auto found = m_items.constFind(itemId);
  if (found != m_items.cend())
    if (const auto* collection = std::get_if<CatalogCollection>(&*found))
      m_favourites.set(*collection, !m_favourites.contains(collection->id));
}
QCoro::Task<void> WorkshopController::urlChanged() {
  if (m_tornDown) co_return;
  clearDetail();
  m_error.clear();
  m_notice.clear();
  m_pending.reset();
  m_items.clear();
  m_knownTags.clear();
  for (auto* model : {modsModel, collectionsModel, membersModel})
    model->setPage({}, 0, std::nullopt);
  co_await load();
}
QCoro::Task<void> WorkshopController::installedChanged() {
  if (m_tornDown) co_return;
  m_installedDirty = true;
  refreshModIds();
  recount();
  refreshAndNotify();
  if (m_tab == QStringLiteral("Installed") && !m_busy && !m_detailData)
    co_await load();
}
QString WorkshopController::backLabel() const {
  return QStringLiteral("Back to ") +
         (m_trail.empty() ? m_tab : std::get<2>(m_trail.back()));
}
QStringList WorkshopController::tagOptions() const {
  auto tags = m_knownTags.values();
  std::ranges::sort(tags);
  tags.prepend(QStringLiteral("All tags"));
  return tags;
}
QStringList WorkshopController::versionOptions() const {
  QStringList versions{QStringLiteral("All versions")};
  if (m_criteria.version) versions.append(*m_criteria.version);
  for (const auto& version : {QStringLiteral("1.6"), QStringLiteral("1.5"),
                              QStringLiteral("1.4"), QStringLiteral("1.3")})
    if (!versions.contains(version)) versions.append(version);
  return versions;
}

}  // namespace px::modrim::workshop
