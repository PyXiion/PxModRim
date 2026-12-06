#pragma once

#include <QObject>
#include <cstdint>

#include "ui/workspace_grouping.hpp"

namespace px::modrim {

namespace organizer {
class OrganizerService;
}

class CoreContext;

// Workspace grouping backed by the organizer plugin: virtual folders and tags
// for the shell's workspace views, without exposing organizer types.
class OrganizerGroupingBridge final : public WorkspaceGroupingBridge {
  Q_OBJECT

 public:
  OrganizerGroupingBridge(organizer::OrganizerService& service,
                          CoreContext& ctx, QObject* parent = nullptr);
  ~OrganizerGroupingBridge() override;

  bool ready() const override;
  QVariantList folderRows() const override;
  QSet<QString> folderUuids(qint64 folderId) const override;
  QSet<QString> ungroupedUuids() const override;
  QVariantList tagRows() const override;
  QSet<QString> tagUuids(qint64 tagId) const override;
  QStringList tagsForMod(const QString& uuid) const override;
  QVariantList modTagRows(const QString& uuid) const override;

  QCoro::Task<void> moveToFolder(QStringList uuids, qint64 folderId) override;
  QCoro::Task<void> setFolderExpanded(qint64 folderId, bool expanded) override;

 private:
  organizer::OrganizerService& m_service;
  CoreContext& m_ctx;
  std::uint64_t m_changedId = 0;
  std::uint64_t m_modsId = 0;
  std::uint64_t m_activeId = 0;
};

}  // namespace px::modrim
