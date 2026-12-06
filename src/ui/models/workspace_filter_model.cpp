#include "ui/models/workspace_filter_model.hpp"

#include <QVariantMap>
#include <algorithm>
#include <utility>
#include <vector>

#include "core/services/diagnostics_service.hpp"
#include "ui/theme/palette.hpp"
#include "ui/workspace_grouping.hpp"

namespace px::modrim {
namespace {
constexpr qint64 kUnfiledId = -1;

QString sourceLabel(const QString& providerId) {
  if (providerId == QLatin1StringView("core")) return QStringLiteral("Core");
  if (providerId == QLatin1StringView("steam") ||
      providerId == QLatin1StringView("downloaded"))
    return QStringLiteral("Workshop");
  if (providerId == QLatin1StringView("local")) return QStringLiteral("Local");
  return providerId.isEmpty()
             ? providerId
             : providerId.first(1).toUpper() + providerId.sliced(1);
}

QString sourceIcon(const QString& providerId) {
  if (providerId == QLatin1StringView("steam") ||
      providerId == QLatin1StringView("downloaded"))
    return QStringLiteral("steam");
  if (providerId == QLatin1StringView("core")) return QStringLiteral("grid");
  if (providerId == QLatin1StringView("git")) return QStringLiteral("git");
  return QStringLiteral("folder");
}

int sourceRank(const QString& providerId) {
  if (providerId == QLatin1StringView("core")) return 0;
  if (providerId == QLatin1StringView("steam")) return 1;
  if (providerId == QLatin1StringView("local")) return 2;
  if (providerId == QLatin1StringView("downloaded")) return 3;
  return 4;
}

// The shared Sources row for Workshop content covers both the Steam folder and
// catalog downloads, so either id selects it.
bool matchesProvider(const QString& filterId, const QString& providerId) {
  const auto workshop = [](const QString& id) {
    return id == QLatin1StringView("steam") ||
           id == QLatin1StringView("downloaded");
  };
  return workshop(filterId) ? workshop(providerId) : filterId == providerId;
}

QSet<QString> intersect(const QSet<QString>& uuids,
                        const QHash<QString, ListedModPtr>& mods) {
  QSet<QString> result;
  result.reserve(std::min(uuids.size(), mods.size()));
  for (const QString& uuid : uuids)
    if (mods.contains(uuid)) result.insert(uuid);
  return result;
}
}  // namespace

WorkspaceFilterModel::WorkspaceFilterModel(DiagnosticsService& diagnostics,
                                           WorkspaceGroupingBridge* grouping,
                                           QObject* parent)
    : QAbstractListModel(parent),
      m_diagnostics(diagnostics),
      m_grouping(grouping) {
  m_diagnosticsId = m_diagnostics.diagnosticsSummaryChanged.connect(
      [this](const auto&) { rebuild(); });
  if (m_grouping != nullptr)
    m_groupingId =
        connect(m_grouping, &WorkspaceGroupingBridge::groupingChanged, this,
                [this] { rebuild(); });
}

WorkspaceFilterModel::~WorkspaceFilterModel() {
  m_diagnostics.diagnosticsSummaryChanged.disconnect(m_diagnosticsId);
  disconnect(m_groupingId);
}

int WorkspaceFilterModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_entries.size());
}

QVariant WorkspaceFilterModel::data(const QModelIndex& index, int role) const {
  if (!index.isValid() || index.row() < 0 ||
      static_cast<std::size_t>(index.row()) >= m_entries.size())
    return {};
  const auto& entry = m_entries[index.row()];
  switch (role) {
    case Qt::DisplayRole:
    case kLabelRole:
      return entry.label;
    case kCountRole:
      return entry.count;
    case kKeyRole:
      return entry.key;
    case kSectionRole:
      return entry.section;
    case kIconRole:
      return entry.icon;
    case kIconColorRole:
      return entry.iconColor;
    case kBadgeBgRole:
      return entry.badgeBg;
    case kBadgeFgRole:
      return entry.badgeFg;
    default:
      return {};
  }
}

QHash<int, QByteArray> WorkspaceFilterModel::roleNames() const {
  return {{kLabelRole, "filterLabel"},   {kCountRole, "count"},
          {kIconRole, "iconName"},       {kBadgeBgRole, "badgeBg"},
          {kBadgeFgRole, "badgeFg"},     {kIconColorRole, "iconColor"},
          {kSectionRole, "sectionName"}, {kKeyRole, "key"}};
}

std::optional<QString> WorkspaceFilterModel::filterKeyAt(int row) const {
  if (row < 0 || static_cast<std::size_t>(row) >= m_entries.size())
    return std::nullopt;
  return m_entries[row].key;
}

int WorkspaceFilterModel::rowForFilterKey(const QString& key) const {
  for (std::size_t row = 0; row < m_entries.size(); ++row)
    if (m_entries[row].key == key) return static_cast<int>(row);
  return -1;
}

void WorkspaceFilterModel::setProviderColors(QHash<QString, QString> colors) {
  if (m_providerColors == colors) return;
  m_providerColors = std::move(colors);
  rebuild();
}

void WorkspaceFilterModel::refresh(const QHash<QString, ListedModPtr>& mods,
                                   const QSet<QString>& activeUuids) {
  m_mods = mods;
  m_active = activeUuids;
  rebuild();
}

QSet<QString> WorkspaceFilterModel::uuidsForKey(
    const QString& key, const QHash<QString, ListedModPtr>& mods,
    const QSet<QString>& activeUuids,
    const DiagnosticsService& diagnostics) const {
  QSet<QString> result;
  if (key == QLatin1StringView("active") ||
      key == QLatin1StringView("inactive")) {
    const bool active = key == QLatin1StringView("active");
    result.reserve(activeUuids.size());
    for (auto it = mods.cbegin(); it != mods.cend(); ++it)
      if (activeUuids.contains(it.key()) == active) result.insert(it.key());
    return result;
  }
  if (key == QLatin1StringView("errors")) {
    for (auto it = mods.cbegin(); it != mods.cend(); ++it) {
      if (!it.value()->valid) {
        result.insert(it.key());
        continue;
      }
      const auto summary = diagnostics.summaryFor(it.key());
      if (summary && summary->hasErrors) result.insert(it.key());
    }
    return result;
  }
  if (key == QLatin1StringView("warnings")) {
    for (auto it = mods.cbegin(); it != mods.cend(); ++it) {
      const auto summary = diagnostics.summaryFor(it.key());
      if (summary && summary->hasWarnings) result.insert(it.key());
    }
    return result;
  }
  if (key == QLatin1StringView("ungrouped")) {
    if (m_grouping == nullptr || !m_grouping->ready()) return result;
    return intersect(m_grouping->ungroupedUuids(), mods);
  }
  const auto provider = QStringLiteral("provider:");
  if (key.startsWith(provider)) {
    const QString filterId = key.sliced(provider.size());
    for (auto it = mods.cbegin(); it != mods.cend(); ++it)
      if (matchesProvider(filterId, it.value()->providerId))
        result.insert(it.key());
    return result;
  }
  if (m_grouping == nullptr || !m_grouping->ready()) return result;
  const auto folder = QStringLiteral("folder:");
  if (key.startsWith(folder)) {
    bool ok = false;
    const qint64 id = key.sliced(folder.size()).toLongLong(&ok);
    return ok ? intersect(m_grouping->folderUuids(id), mods) : result;
  }
  const auto tag = QStringLiteral("tag:");
  if (key.startsWith(tag)) {
    bool ok = false;
    const qint64 id = key.sliced(tag.size()).toLongLong(&ok);
    return ok ? intersect(m_grouping->tagUuids(id), mods) : result;
  }
  return result;
}

std::optional<QSet<QString>> WorkspaceFilterModel::matchingUuids(
    int row, const QHash<QString, ListedModPtr>& mods,
    const QSet<QString>& activeUuids,
    const DiagnosticsService& diagnostics) const {
  const auto key = filterKeyAt(row);
  if (!key || *key == QLatin1StringView("all")) return std::nullopt;
  return uuidsForKey(*key, mods, activeUuids, diagnostics);
}

void WorkspaceFilterModel::rebuild() {
  std::vector<Entry> next;

  const int total = static_cast<int>(m_mods.size());
  int activeCount = 0;
  for (auto it = m_mods.cbegin(); it != m_mods.cend(); ++it)
    if (m_active.contains(it.key())) ++activeCount;
  const QString errorsKey = QStringLiteral("errors");
  const QString warningsKey = QStringLiteral("warnings");
  const int errorCount = static_cast<int>(
      uuidsForKey(errorsKey, m_mods, m_active, m_diagnostics).size());
  const int warningCount = static_cast<int>(
      uuidsForKey(warningsKey, m_mods, m_active, m_diagnostics).size());

  const QString status = QStringLiteral("Status");
  const QString dim = paletteValue(u"TEXT_DIM");
  const auto statusEntry = [&](QString key, QString label, int count) {
    Entry entry;
    entry.key = std::move(key);
    entry.label = std::move(label);
    entry.section = status;
    entry.iconColor = dim;
    entry.count = count;
    return entry;
  };
  Entry all = statusEntry(QStringLiteral("all"), QStringLiteral("All"), total);
  all.icon = QStringLiteral("grid");
  next.push_back(std::move(all));
  Entry active = statusEntry(QStringLiteral("active"), QStringLiteral("Active"),
                             activeCount);
  active.icon = QStringLiteral("check-circle");
  next.push_back(std::move(active));
  Entry inactive = statusEntry(QStringLiteral("inactive"),
                               QStringLiteral("Inactive"), total - activeCount);
  inactive.icon = QStringLiteral("ban");
  next.push_back(std::move(inactive));
  Entry errors = statusEntry(QStringLiteral("errors"),
                             QStringLiteral("With errors"), errorCount);
  errors.icon = QStringLiteral("error");
  errors.iconColor = paletteValue(u"DANGER");
  errors.badgeBg = paletteValue(u"DANGER_BG_QML");
  errors.badgeFg = errors.iconColor;
  next.push_back(std::move(errors));
  Entry warnings = statusEntry(QStringLiteral("warnings"),
                               QStringLiteral("With warnings"), warningCount);
  warnings.icon = QStringLiteral("warning");
  warnings.iconColor = paletteValue(u"WARNING");
  warnings.badgeBg = paletteValue(u"WARNING_BG_QML");
  warnings.badgeFg = warnings.iconColor;
  next.push_back(std::move(warnings));

  // Providers are merged by display label, so the Workshop folder and its
  // catalog downloads share one Sources row.
  QHash<QString, int> perProvider;
  for (auto it = m_mods.cbegin(); it != m_mods.cend(); ++it)
    ++perProvider[it.value()->providerId];
  QStringList providerIds = perProvider.keys();
  std::ranges::sort(providerIds, [](const QString& a, const QString& b) {
    return std::pair(sourceRank(a), a) < std::pair(sourceRank(b), b);
  });
  QHash<QString, int> byLabel;  // label -> index into next
  const QString sources = QStringLiteral("Sources");
  for (const QString& providerId : providerIds) {
    const QString label = sourceLabel(providerId);
    const auto merged = byLabel.constFind(label);
    if (merged != byLabel.cend()) {
      next[merged.value()].count += perProvider.value(providerId);
      continue;
    }
    Entry entry;
    entry.key = QStringLiteral("provider:%1").arg(providerId);
    entry.label = label;
    entry.section = sources;
    entry.icon = sourceIcon(providerId);
    entry.iconColor = m_providerColors.value(providerId, dim);
    entry.count = perProvider.value(providerId);
    byLabel.insert(label, static_cast<int>(next.size()));
    next.push_back(std::move(entry));
  }

  if (m_grouping != nullptr && m_grouping->ready()) {
    const QString folders = QStringLiteral("Folders");
    Entry ungrouped;
    ungrouped.key = QStringLiteral("ungrouped");
    ungrouped.label = QStringLiteral("Ungrouped");
    ungrouped.section = folders;
    ungrouped.icon = QStringLiteral("folder");
    ungrouped.iconColor = dim;
    ungrouped.count = static_cast<int>(
        intersect(m_grouping->ungroupedUuids(), m_mods).size());
    // Folder and tag rows carry their own totals; the bridge already walked
    // the tree once, so per-row queries would only repeat that work.
    next.push_back(std::move(ungrouped));
    const QVariantList rows = m_grouping->folderRows();
    for (const QVariant& value : rows) {
      const QVariantMap row = value.toMap();
      Entry entry;
      entry.key = QStringLiteral("folder:%1")
                      .arg(row.value(QStringLiteral("id")).toLongLong());
      entry.label = row.value(QStringLiteral("name")).toString();
      entry.section = folders;
      entry.icon = QStringLiteral("folder");
      entry.iconColor = dim;
      // Same set folderUuids() returns, without a second tree walk.
      entry.count = row.value(QStringLiteral("count")).toInt();
      next.push_back(std::move(entry));
    }
  }

  if (m_grouping != nullptr && m_grouping->ready()) {
    const QString tags = QStringLiteral("Tags");
    const QVariantList rows = m_grouping->tagRows();
    for (const QVariant& value : rows) {
      const QVariantMap row = value.toMap();
      const qint64 id = row.value(QStringLiteral("id")).toLongLong();
      Entry entry;
      entry.key = QStringLiteral("tag:%1").arg(id);
      entry.label = row.value(QStringLiteral("name")).toString();
      entry.section = tags;
      entry.icon = QStringLiteral("tag");
      entry.iconColor = row.value(QStringLiteral("color")).toString();
      entry.count = row.value(QStringLiteral("count")).toInt();
      next.push_back(std::move(entry));
    }
  }

  bool sameKeys = next.size() == m_entries.size();
  for (std::size_t i = 0; sameKeys && i < next.size(); ++i)
    sameKeys = next[i].key == m_entries[i].key;
  if (!sameKeys) {
    beginResetModel();
    m_entries = std::move(next);
    endResetModel();
    return;
  }
  QSet<int> changed;
  for (std::size_t i = 0; i < next.size(); ++i) {
    const Entry& old = m_entries[i];
    const Entry& now = next[i];
    if (old.label != now.label) changed.insert(kLabelRole);
    if (old.count != now.count) changed.insert(kCountRole);
    if (old.icon != now.icon) changed.insert(kIconRole);
    if (old.iconColor != now.iconColor) changed.insert(kIconColorRole);
    if (old.badgeBg != now.badgeBg) changed.insert(kBadgeBgRole);
    if (old.badgeFg != now.badgeFg) changed.insert(kBadgeFgRole);
    if (old.section != now.section) changed.insert(kSectionRole);
  }
  m_entries = std::move(next);
  if (!changed.isEmpty() && !m_entries.empty())
    emit dataChanged(index(0), index(rowCount() - 1), changed.values());
}

}  // namespace px::modrim
