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

QmlToastNotifier::QmlToastNotifier(QObject* parent) : QObject(parent) {}

QmlToastNotifier::~QmlToastNotifier() = default;

QVariantList QmlToastNotifier::toasts() const {
  QVariantList list;
  list.reserve(static_cast<qsizetype>(m_toasts.size()));
  for (const auto& toast : m_toasts) {
    list.append(
        QVariantMap{{QStringLiteral("id"), toast.id},
                    {QStringLiteral("message"), toast.message},
                    {QStringLiteral("level"), toast.level},
                    {QStringLiteral("actionLabel"), toast.actionLabel}});
  }
  return list;
}

void QmlToastNotifier::dismiss(int id) {
  if (!drop(id)) return;
  emit toastsChanged();
}

void QmlToastNotifier::triggerAction(int id) {
  const auto found = m_indexById.constFind(id);
  if (found == m_indexById.cend()) return;
  auto action = m_toasts[static_cast<std::size_t>(*found)].action;
  drop(id);
  emit toastsChanged();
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
      if (other.timer) startTimer(other);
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
  ToastEntry entry;
  entry.id = m_nextId++;
  entry.message = std::move(message);
  entry.level = level;
  entry.actionLabel = std::move(actionLabel);
  entry.action = std::move(action);
  entry.remainingMs = std::max(durationMs, 0);
  if (entry.remainingMs > 0) {
    const int id = entry.id;
    entry.timer = new QTimer(this);
    entry.timer->setSingleShot(true);
    entry.timer->setInterval(entry.remainingMs);
    connect(entry.timer, &QTimer::timeout, this, [this, id] { dismiss(id); });
    entry.timer->start();
  }

  m_indexById.insert(entry.id, static_cast<int>(m_toasts.size()));
  m_toasts.push_back(std::move(entry));
  pruneOverflow();
  emit toastsChanged();
}

bool QmlToastNotifier::drop(int id) {
  const auto found = m_indexById.constFind(id);
  if (found == m_indexById.cend()) return false;
  const auto index = static_cast<std::size_t>(*found);
  if (QTimer* timer = m_toasts[index].timer) {
    timer->stop();
    timer->deleteLater();
  }
  m_toasts.erase(m_toasts.begin() + static_cast<std::ptrdiff_t>(index));
  m_indexById.clear();
  for (std::size_t i = 0; i < m_toasts.size(); ++i) {
    m_indexById.insert(m_toasts[i].id, static_cast<int>(i));
  }
  return true;
}

void QmlToastNotifier::startTimer(ToastEntry& entry) {
  if (entry.remainingMs <= 0) return;
  entry.timer->setInterval(entry.remainingMs);
  entry.timer->start();
}

void QmlToastNotifier::pauseTimer(ToastEntry& entry) {
  entry.remainingMs = std::max(entry.timer->remainingTime(), 1);
  entry.timer->stop();
}

void QmlToastNotifier::pruneOverflow() {
  while (static_cast<int>(m_toasts.size()) > kMaxVisible) {
    // An auto-dismissing toast may be dropped without losing anything the user
    // can still act on; a persistent one is only the last resort.
    const auto autoDismiss = std::find_if(
        m_toasts.begin(), m_toasts.end(),
        [](const ToastEntry& entry) { return entry.timer != nullptr; });
    const auto victim =
        autoDismiss == m_toasts.end() ? m_toasts.begin() : autoDismiss;
    const int id = victim->id;
    drop(id);
  }
}

}  // namespace px::modrim
