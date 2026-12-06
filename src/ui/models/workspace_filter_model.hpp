#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QString>
#include <cstdint>
#include <optional>
#include <vector>

#include "ui/models/mod_list_model.hpp"

namespace px::modrim {

class DiagnosticsService;
class WorkspaceGroupingBridge;

// Sidebar for the unified workspace: status, source, folder and tag filters
// over the discovered mods, with the UUID set behind each row. Keys survive a
// refresh, so FilterSidebar.qml keeps its selection.
class WorkspaceFilterModel : public QAbstractListModel {
  Q_OBJECT
 public:
  enum Role {
    kLabelRole = Qt::UserRole + 1,
    kCountRole,
    kIconRole,
    kBadgeBgRole,
    kBadgeFgRole,
    kIconColorRole,
    kSectionRole,
    kKeyRole
  };
  Q_ENUM(Role)

  WorkspaceFilterModel(class DiagnosticsService& diagnostics,
                       WorkspaceGroupingBridge* grouping = nullptr,
                       QObject* parent = nullptr);
  ~WorkspaceFilterModel() override;

  int rowCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index,
                int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  // UUIDs the entry shows; nullopt for `All`, which filters nothing.
  std::optional<QSet<QString>> matchingUuids(
      int row, const QHash<QString, ListedModPtr>& mods,
      const QSet<QString>& activeUuids,
      const DiagnosticsService& diagnostics) const;
  std::optional<QString> filterKeyAt(int row) const;
  int rowForFilterKey(const QString& key) const;
  // Rebuilds labels and counts from the current mods, active order, provider
  // colors and diagnostics.
  void refresh(const QHash<QString, ListedModPtr>& mods,
               const QSet<QString>& activeUuids);

  // Provider colors come from the provider list, which the model does not own.
  void setProviderColors(QHash<QString, QString> colors);

 private:
  struct Entry {
    QString key;
    QString label;
    QString section;
    QString icon;
    QString iconColor;
    QString badgeBg;
    QString badgeFg;
    int count = 0;

    bool operator==(const Entry&) const = default;
  };

  void rebuild();
  QSet<QString> uuidsForKey(const QString& key,
                            const QHash<QString, ListedModPtr>& mods,
                            const QSet<QString>& activeUuids,
                            const DiagnosticsService& diagnostics) const;

  DiagnosticsService& m_diagnostics;
  WorkspaceGroupingBridge* m_grouping;
  QHash<QString, QString> m_providerColors;
  QHash<QString, ListedModPtr> m_mods;
  QSet<QString> m_active;
  std::vector<Entry> m_entries;
  QMetaObject::Connection m_groupingId;
  std::uint64_t m_diagnosticsId = 0;
};

}  // namespace px::modrim
