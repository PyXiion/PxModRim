#include "ui/components/qml_toast_notifier.hpp"

#include <QTimer>
#include <algorithm>
#include <utility>

namespace px::modrim {

namespace {
constexpr QLatin1StringView kInfo{"info"};
constexpr QLatin1StringView kSuccess{"success"};
constexpr QLatin1StringView kWarning{"warning"};
constexpr QLatin1StringView kError{"error"};
}  // namespace

QmlToastNotifier::QmlToastNotifier(QObject* parent)
    : QAbstractListModel(parent) {}

QmlToastNotifier::~QmlToastNotifier() = default;

int QmlToastNotifier::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_toasts.size());
}

QVariant QmlToastNotifier::data(const QModelIndex& index, int role) const {
  if (!index.isValid() || index.row() < 0 ||
      index.row() >= static_cast<int>(m_toasts.size())) {
    return {};
  }
  const ToastEntry& entry = m_toasts[static_cast<std::size_t>(index.row())];
  switch (role) {
    case Qt::DisplayRole:
    case kMessageRole:
      return entry.message;
    case kToastIdRole:
      return entry.id;
    case kLevelRole:
      return entry.level;
    case kActionLabelRole:
      return entry.actionLabel;
    default:
      return {};
  }
}

QHash<int, QByteArray> QmlToastNotifier::roleNames() const {
  return {{kToastIdRole, "toastId"},
          {kMessageRole, "message"},
          {kLevelRole, "level"},
          {kActionLabelRole, "actionLabel"}};
}

void QmlToastNotifier::dismiss(int id) { drop(id); }

void QmlToastNotifier::triggerAction(int id) {
  const auto found = m_indexById.constFind(id);
  if (found == m_indexById.cend()) return;
  auto action = m_toasts[static_cast<std::size_t>(*found)].action;
  drop(id);
  if (action) action();
}

void QmlToastNotifier::setHovered(int id, bool hovered) {
  const auto found = m_indexById.constFind(id);
  if (found == m_indexById.cend()) return;
  if (hovered) {
    // One pointer, one hovered card: a card the cursor left (because another
    // one now owns it) must resume even if its delegate never reports the
    // change itself.
    for (auto& other : m_toasts) {
      if (other.id == id || !other.hovered) continue;
      other.hovered = false;
      startTimer(other);
    }
  }
  ToastEntry& entry = m_toasts[static_cast<std::size_t>(*found)];
  if (entry.hovered == hovered) return;
  entry.hovered = hovered;
  if (!entry.timer) return;
  if (hovered) {
    pauseTimer(entry);
  } else {
    startTimer(entry);
  }
}

void QmlToastNotifier::info(const QString& message, int durationMs,
                            const QString& actionLabel,
                            std::function<void()> action) {
  push(message, kInfo, durationMs, actionLabel, std::move(action));
}

void QmlToastNotifier::success(const QString& message, int durationMs) {
  push(message, kSuccess, durationMs, {}, {});
}

void QmlToastNotifier::warning(const QString& message, int durationMs) {
  push(message, kWarning, durationMs, {}, {});
}

void QmlToastNotifier::error(const QString& message, int durationMs) {
  push(message, kError, durationMs, {}, {});
}

void QmlToastNotifier::push(QString message, const QString& level,
                            int durationMs, QString actionLabel,
                            std::function<void()> action) {
  const int duration = std::max(durationMs, 0);
  const bool full = static_cast<int>(m_toasts.size()) >= kMaxVisible;
  const bool hasAutoDismiss =
      std::any_of(m_toasts.begin(), m_toasts.end(),
                  [](const ToastEntry& entry) { return entry.timer; });
  // A timed toast against kMaxVisible persistent ones would be pruned the
  // moment it is inserted; skip it instead of allocating a timer nobody sees.
  if (duration > 0 && full && !hasAutoDismiss) return;

  ToastEntry entry;
  entry.id = m_nextId++;
  entry.message = std::move(message);
  entry.level = level;
  entry.action = std::move(action);
  // Without a callback the label is dead weight; the overlay hides it.
  if (entry.action) entry.actionLabel = std::move(actionLabel);
  entry.remainingMs = duration;
  if (entry.remainingMs > 0) {
    const int id = entry.id;
    entry.timer = new QTimer(this);
    entry.timer->setSingleShot(true);
    entry.timer->setInterval(entry.remainingMs);
    connect(entry.timer, &QTimer::timeout, this, [this, id] { dismiss(id); });
    entry.timer->start();
  }

  beginInsertRows({}, 0, 0);
  m_toasts.insert(m_toasts.begin(), std::move(entry));
  reindex();
  endInsertRows();
  pruneOverflow();
}

bool QmlToastNotifier::drop(int id) {
  const auto found = m_indexById.constFind(id);
  if (found == m_indexById.cend()) return false;
  const int row = *found;
  beginRemoveRows({}, row, row);
  if (QTimer* timer = m_toasts[static_cast<std::size_t>(row)].timer) {
    timer->stop();
    timer->deleteLater();
  }
  m_toasts.erase(m_toasts.begin() + row);
  reindex();
  endRemoveRows();
  return true;
}

void QmlToastNotifier::reindex() {
  m_indexById.clear();
  for (std::size_t i = 0; i < m_toasts.size(); ++i) {
    m_indexById.insert(m_toasts[i].id, static_cast<int>(i));
  }
}

void QmlToastNotifier::startTimer(ToastEntry& entry) {
  if (!entry.timer || entry.timer->isActive() || entry.remainingMs <= 0) return;
  entry.timer->setInterval(entry.remainingMs);
  entry.timer->start();
}

void QmlToastNotifier::pauseTimer(ToastEntry& entry) {
  // remainingTime() is only meaningful while the timer runs; a stopped timer
  // must keep the remainder recorded by its earlier pause.
  if (!entry.timer || !entry.timer->isActive()) return;
  entry.remainingMs = std::max(entry.timer->remainingTime(), 1);
  entry.timer->stop();
}

void QmlToastNotifier::pruneOverflow() {
  while (static_cast<int>(m_toasts.size()) > kMaxVisible) {
    // Rows are newest first, so the last auto-dismissing toast is the oldest
    // one that can go without losing anything the user can still act on; a
    // persistent toast is only the last resort.
    const auto autoDismiss =
        std::find_if(m_toasts.rbegin(), m_toasts.rend(),
                     [](const ToastEntry& entry) { return entry.timer; });
    const auto victim =
        autoDismiss == m_toasts.rend() ? m_toasts.rbegin() : autoDismiss;
    drop(victim->id);
  }
}

}  // namespace px::modrim
