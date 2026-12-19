#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QString>
#include <functional>
#include <vector>

#include "ui/context.hpp"

class QTimer;

namespace px::modrim {

// The toast stack model behind ToastOverlay.qml. Timers live here, not in QML,
// so hover pausing and the visible cap are the same for every toast. Rows are
// inserted and removed one at a time, newest first, so pushing or dismissing a
// toast never resets the model and surviving delegates are not recreated.
class QmlToastNotifier : public QAbstractListModel, public Notifier {
  Q_OBJECT
 public:
  enum Role {
    kToastIdRole = Qt::UserRole + 1,
    kMessageRole,
    kLevelRole,
    kActionLabelRole,
  };
  Q_ENUM(Role)

  // Older auto-dismissing toasts beyond this many are dropped.
  static constexpr int kMaxVisible = 4;

  explicit QmlToastNotifier(QObject* parent = nullptr);
  ~QmlToastNotifier() override;

  int rowCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index,
                int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  Q_INVOKABLE void dismiss(int id);
  Q_INVOKABLE void triggerAction(int id);
  Q_INVOKABLE void setHovered(int id, bool hovered);

  void info(const QString& message, int durationMs = 3000,
            const QString& actionLabel = {},
            std::function<void()> action = {}) override;
  void success(const QString& message, int durationMs = 3000) override;
  void warning(const QString& message, int durationMs = 4000) override;
  void error(const QString& message, int durationMs = 5000) override;

 private:
  struct ToastEntry {
    int id = 0;
    QString message;
    QString level;
    QString actionLabel;
    std::function<void()> action;
    QTimer* timer = nullptr;
    int remainingMs = 0;
    bool hovered = false;
  };

  void push(QString message, const QString& level, int durationMs,
            QString actionLabel, std::function<void()> action);
  bool drop(int id);
  void reindex();
  void startTimer(ToastEntry& entry);
  void pauseTimer(ToastEntry& entry);
  void pruneOverflow();

  // Newest first: row 0 is the bottom card of the visible stack.
  std::vector<ToastEntry> m_toasts;
  QHash<int, int> m_indexById;
  int m_nextId = 1;
};

}  // namespace px::modrim
