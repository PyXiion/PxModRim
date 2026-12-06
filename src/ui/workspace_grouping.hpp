#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <QCoro/QCoroTask>

namespace px::modrim {

// Optional workspace capability registered on AppContext by the UI plugin that
// owns virtual folders and tags. The shell and WorkspaceView.qml only see this
// interface, so no shell header names the plugin behind it.
class WorkspaceGroupingBridge : public QObject {
  Q_OBJECT

 public:
  using QObject::QObject;

  // Whether the backing store finished loading; every query below is empty
  // until then.
  virtual bool ready() const = 0;

  // Flattened folder tree in display order, root excluded. Each row is
  // {id, name, depth, count, expanded}.
  virtual QVariantList folderRows() const = 0;
  // UUIDs filed under `folderId`; -1 is the unfiled root. Folder queries are
  // recursive.
  virtual QSet<QString> folderUuids(qint64 folderId) const = 0;
  // UUIDs of mods filed in no folder.
  virtual QSet<QString> ungroupedUuids() const = 0;

  // Tags in display order; each row is {id, name, color, count}.
  virtual QVariantList tagRows() const = 0;
  // UUIDs tagged with `tagId`.
  virtual QSet<QString> tagUuids(qint64 tagId) const = 0;
  // Tag names on `uuid`, in display order.
  virtual QStringList tagsForMod(const QString& uuid) const = 0;
  // {id, name, color} for each tag on `uuid`, in display order.
  virtual QVariantList modTagRows(const QString& uuid) const = 0;

  // Drag-and-drop commands from the workspace.
  virtual QCoro::Task<void> moveToFolder(QStringList uuids,
                                         qint64 folderId) = 0;
  virtual QCoro::Task<void> setFolderExpanded(qint64 folderId,
                                              bool expanded) = 0;

 signals:
  // folderRows() or a membership query changed.
  void groupingChanged();
};

}  // namespace px::modrim
