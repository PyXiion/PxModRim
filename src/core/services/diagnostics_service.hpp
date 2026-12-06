#pragma once

#include <QFuture>
#include <QHash>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <optional>

#include <QCoro/QCoroTask>

#include "core/checker/checker.hpp"
#include "core/checker/databases.hpp"
#include "core/checker/graph.hpp"
#include "core/checker/models.hpp"
#include "core/events.hpp"
#include "core/models/view/diagnostics.hpp"
#include "core/models/view/sidebar.hpp"
#include "core/profiler.hpp"
#include "core/sort/models.hpp"

class QNetworkAccessManager;

namespace px::modrim {

class CoreContext;

// Keeps the checker in step with the active mods and the rule databases, and
// publishes the diagnostics summary, the sidebar filters and the status line
// derived from it.
class DiagnosticsService {
 public:
  // `network` is not owned and must outlive the service.
  DiagnosticsService(CoreContext& ctx, QNetworkAccessManager& network);
  // Waits for a prefetched cache read that was never consumed.
  ~DiagnosticsService();

  Event<QHash<QString, view::ModDiagnosticsView>> diagnosticsSummaryChanged;
  Event<QString> statusMessageChanged;
  Event<QString> backgroundTaskChanged;
  // Optional data that had to be skipped, such as unreadable community rules.
  Event<QString> warningRaised;
  Event<QList<view::SidebarEntry>> sidebarEntriesChanged;

  // Applies cached databases and community rules, and starts a background
  // refresh of stale databases. Unreadable community rules are reported through
  // `warningRaised`; rules that are missing, disabled, empty or unreadable are
  // dropped so no stale rules survive.
  QCoro::Task<void> initialize(Profiler* timer = nullptr);

  // Reads the rule database cache files now, so the reads overlap window
  // construction. initialize() consumes them; nothing is applied or published
  // here.
  void prefetch();

  // Rebuilds the checker for the context's active mods, or for `activeUuids`.
  void rebuild(Profiler* timer = nullptr);
  void rebuild(const QStringList& activeUuids, Profiler* timer = nullptr);

  // Notifies the checker of a new active mod order.
  void reorder(const QStringList& activeUuids);

  QHash<checker::PackageId, checker::AboutXmlModPtr> activeModsByPid() const;
  const checker::ConstraintGraph& constraintGraph() const;
  const sort::CommunityRules& communityRules() const;

  // Views of every issue on a mod; empty when the mod is not active.
  QList<view::ModIssueView> issuesFor(const QString& uuid) const;
  std::optional<view::ModDiagnosticsView> summaryFor(const QString& uuid) const;
  int activeErrorCount() const;

  // Downloads stale rule databases in the background; deferred off the critical
  // startup path so initial mod loading never stalls on network setup.
  void startBackgroundRefresh();

  const QList<view::SidebarEntry>& sidebarEntries() const {
    return m_sidebarEntries;
  }

 private:
  struct ActiveCounts {
    int errors = 0;
    int warnings = 0;
  };

  ActiveCounts activeCounts() const;

  QCoro::Task<void> ensureDatabases();
  QCoro::Task<void> downloadDatabases(bool nvw, bool uti);
  // The community rules file to load, or nullopt when rules are disabled or no
  // file exists.
  std::optional<QString> communityRulesPath() const;

  static QList<view::ModIssueView> toIssueViews(
      const checker::ModDiagnostics& diag);
  static view::ModDiagnosticsView toView(const checker::ModDiagnostics& diag);

  void onCheckerDiagnosticsChanged(
      const checker::DiagnosticsByUuid& diagnostics);
  QString formatStatus() const;
  QList<view::SidebarEntry> buildSidebarEntries();

  CoreContext& m_ctx;
  checker::NoVersionWarningDb m_noVersionWarningService;
  checker::UseThisInsteadDb m_useThisInsteadService;
  checker::ModChecker m_checker;
  std::optional<QCoro::Task<void>> m_dbTask;
  std::optional<QFuture<QSet<checker::PackageId>>> m_nvwPrefetch;
  std::optional<QFuture<QHash<QString, ReplacementInfo>>> m_utiPrefetch;
  bool m_pendingRefreshNvw = false;
  bool m_pendingRefreshUti = false;
  QStringList m_lastActiveUuids;
  QHash<QString, view::ModDiagnosticsView> m_lastSummary;
  QList<view::SidebarEntry> m_sidebarEntries;
};

}  // namespace px::modrim
