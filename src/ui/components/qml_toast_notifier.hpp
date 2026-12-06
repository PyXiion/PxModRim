#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <functional>
#include <vector>

#include "ui/context.hpp"

class QTimer;

namespace px::modrim {

// Notifier backed by ToastOverlay.qml. Timers live here, not in QML, so hover
// pausing and the visible cap are the same for every toast; the overlay only
// renders `toasts` and reports dismissal, actions and hover back.
class QmlToastNotifier : public QObject, public Notifier {
  Q_OBJECT
  // Oldest first, so the newest card sits at the bottom of the QML stack. Each
  // entry: id, message, level, actionLabel.
  Q_PROPERTY(QVariantList toasts READ toasts NOTIFY toastsChanged)

 public:
  // Older auto-dismissing toasts beyond this many are dropped.
  static constexpr int kMaxVisible = 4;

  explicit QmlToastNotifier(QObject* parent = nullptr);
  ~QmlToastNotifier() override;

  QVariantList toasts() const;

  Q_INVOKABLE void dismiss(int id);
  Q_INVOKABLE void triggerAction(int id);
  Q_INVOKABLE void setHovered(int id, bool hovered);

  void info(const QString& message, int durationMs = 3000,
            const QString& actionLabel = {},
            std::function<void()> action = {}) override;
  void success(const QString& message, int durationMs = 3000) override;
  void warning(const QString& message, int durationMs = 4000) override;
  void error(const QString& message, int durationMs = 5000) override;

 Q_SIGNALS:
  void toastsChanged();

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
  void startTimer(ToastEntry& entry);
  void pauseTimer(ToastEntry& entry);
  void pruneOverflow();

  std::vector<ToastEntry> m_toasts;
  QHash<int, int> m_indexById;
  int m_nextId = 1;
};

}  // namespace px::modrim
