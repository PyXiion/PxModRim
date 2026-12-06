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

  // Flattened folder tree in display order. Each row is
  // {id, name, depth, count, expanded}.
  virtual QVariantList folderRows() const = 0;
  // UUIDs filed under `folderId`; -1 is the unfiled root.
  virtual QSet<QString> folderUuids(qint64 folderId) const = 0;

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
