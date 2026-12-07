#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <cstdint>
#include <optional>

#include <QCoro/QCoroQmlTask>
#include <QCoro/QCoroTask>

#include "core/checker/graph.hpp"
#include "core/context.hpp"
#include "core/models/view/diagnostics.hpp"
#include "core/sort/config.hpp"
#include "core/sort/models.hpp"
#include "core/sort/tiers.hpp"
#include "ui/mod_selection.hpp"
#include "ui/panels/mod_info_data.hpp"
#include "ui/ui_prefs.hpp"

namespace px::modrim {

class AppContext;
class Notifier;
class TimeAnalyticsController;

// State and commands behind ModInfo.qml: the selected mod's metadata, the
// modpack health overview shown when nothing is selected, the load-order
// explanation, and the startup-impact breakdown. Pure QObject, no QWidget.
class ModInfoController final : public QObject, public ModInfoSink {
  Q_OBJECT

  Q_PROPERTY(QVariant info READ info NOTIFY infoChanged)
  Q_PROPERTY(QString previewUrl READ previewUrl NOTIFY infoChanged)
  Q_PROPERTY(QString description READ description NOTIFY infoChanged)
  Q_PROPERTY(bool descExpanded READ descExpanded NOTIFY descExpandedChanged)
  Q_PROPERTY(QVariant startup READ startup NOTIFY startupChanged)
  Q_PROPERTY(bool downloadsBusy READ downloadsBusy NOTIFY downloadsChanged)
  Q_PROPERTY(bool updatingThis READ updatingThis NOTIFY downloadsChanged)
  Q_PROPERTY(QVariantMap modpackHealth READ modpackHealth NOTIFY healthChanged)
  Q_PROPERTY(QVariantMap loadOrderInfo READ loadOrderInfo NOTIFY infoChanged)

 public:
  // `prefs` is not owned and must outlive the controller; `toast` is optional.
  ModInfoController(CoreContext& ctx, AppContext& app, UiPrefs& prefs,
                    QObject* parent = nullptr);
  ~ModInfoController() override;

  // ── QML state ─────────────────────────────────────
  // Invalid when no mod is selected, so QML's `info !== undefined` reads as
  // "nothing selected" rather than "an empty map".
  QVariant info() const { return m_mod ? QVariant(m_info.info) : QVariant{}; }
  QString previewUrl() const;
  const QString& description() const { return m_info.description; }
  bool descExpanded() const { return m_prefs.desc_expanded; }
  QVariant startup() const;
  bool downloadsBusy() const;
  bool updatingThis() const;
  QVariantMap modpackHealth() const;
  QVariantMap loadOrderInfo() const;
  const QString& selectedUuid() const { return m_selectedUuid; }
  bool hasSelection() const { return m_mod != nullptr; }
  // Package id of the selected mod, for the startup-impact breakdown.
  std::optional<QString> selectedPackageId() const;
  // Active mods as package ids, in load order; blank ids are skipped.
  QStringList activePackageIds() const;

  Q_INVOKABLE QVariantMap explainOrderWith(const QString& otherUuid);

  // ── ModInfoSink ───────────────────────────────────
  void clear() override;
  void showMod(ListedModPtr mod,
               const QList<view::ModIssueView>& issues) override;
  QCoro::Task<void> setTimeAnalytics(
      const std::optional<QString>& packageId,
      const QStringList& activePackageIds) override;

  // ── Commands ──────────────────────────────────────
  Q_INVOKABLE void openFolder();
  Q_INVOKABLE void openUrl();
  Q_INVOKABLE QCoro::QmlTask updateMod();
  Q_INVOKABLE void selectMod(const QString& uuid);
  Q_INVOKABLE void copyText(const QString& text);
  Q_INVOKABLE void toggleDescExpanded();
  Q_INVOKABLE QCoro::QmlTask enableMissingDeps();
  Q_INVOKABLE void openStartupImpact();
  Q_INVOKABLE void openSettings();
  Q_INVOKABLE void openSortPreview();
  // Rebuilds the health overview and the selected mod after external changes.
  Q_INVOKABLE void refresh();

 signals:
  void infoChanged();
  void descExpandedChanged();
  void startupChanged();
  void downloadsChanged();
  void healthChanged();
  void modRequested(const QString& uuid);
  void startupImpactRequested();
  void settingsRequested();
  void sortPreviewRequested();

 private:
  friend class TimeAnalyticsController;

  void rebuildInfo(const QList<view::ModIssueView>& issues);
  void syncUpdating();
  void rebuildHealth();
  QCoro::Task<void> refreshStartupTotal();
  QCoro::Task<void> enableMissingDepsTask();
  QCoro::Task<void> updateModTask();
  void recomputeAnalysis();
  void refreshSelected();
  bool hasGamePath() const;
  QString packageIdOf(const QString& uuid) const;
  QString nameOfPackage(const QString& packageId) const;
  bool isActiveUuid(const QString& uuid) const;
  QVariantMap explain(const QString& earlier, const QString& later) const;

  CoreContext& m_ctx;
  AppContext& m_app;
  UiPrefs& m_prefs;
  ListedModPtr m_mod;
  ModInfo m_info;
  QString m_selectedUuid;
  QVariantMap m_health;
  QVariant m_startup;
  std::optional<QString> m_startupPid;
  QStringList m_startupActivePids;
  quint64 m_startupToken = 0;
  quint64 m_startupTotalToken = 0;
  QString m_startupTotalText;
  bool m_startupAvailable = false;
  // Cached live sort inputs; recomputed when the context revision moves.
  quint64 m_analysisRevision = 0;
  sort::SortAnalysis m_analysis;
  checker::ConstraintGraph m_graph;
  bool m_analysisValid = false;
  std::uint64_t m_busyId = 0;
  std::uint64_t m_finishedId = 0;
  std::uint64_t m_activeId = 0;
  std::uint64_t m_modsId = 0;
  std::uint64_t m_diagnosticsId = 0;
  std::uint64_t m_configId = 0;
};

}  // namespace px::modrim
