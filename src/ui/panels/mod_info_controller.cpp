#include "ui/panels/mod_info_controller.hpp"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QUrl>
#include <algorithm>
#include <utility>

#include <QCoro/QCoroTask>

#include <spdlog/spdlog.h>

#include "core/checker/sort.hpp"
#include "core/config.hpp"
#include "core/context.hpp"
#include "core/downloads/manager.hpp"
#include "core/mod_service.hpp"
#include "core/services/activation_service.hpp"
#include "core/services/diagnostics_service.hpp"
#include "core/services/sort_service.hpp"
#include "core/services/startup_impact_service/labels.hpp"
#include "ui/config.hpp"
#include "ui/context.hpp"
#include "ui/models/impact.hpp"
#include "ui/panels/startup_impact_data.hpp"

namespace px::modrim {
namespace {

using checker::EdgeOrigin;
using checker::EdgeType;
using checker::OrderExplanation;
using checker::OrderExplanationKind;

constexpr int kMaxTopIssues = 12;

QString edgeLabel(EdgeType type) {
  switch (type) {
    case EdgeType::kDependency:
      return QStringLiteral("depends on");
    case EdgeType::kLoadAfter:
      return QStringLiteral("loads after");
    case EdgeType::kLoadBefore:
      return QStringLiteral("loads before");
    case EdgeType::kIncompatibility:
      return QStringLiteral("conflicts with");
    case EdgeType::kAlternative:
      return QStringLiteral("alternative to");
  }
  return QStringLiteral("relates to");
}

QString originLabel(EdgeOrigin origin) {
  return origin == EdgeOrigin::kAboutXml ? QStringLiteral("About.xml")
                                         : QStringLiteral("community rules");
}

QString tierLabel(sort::Tier tier) {
  return QStringLiteral("Tier %1").arg(static_cast<int>(tier));
}

QString reasonText(const sort::TierAssignment& assignment,
                   const QString& anchor) {
  switch (assignment.reason) {
    case sort::TierReason::kTierConfig:
      return QStringLiteral("Tier config");
    case sort::TierReason::kCommunityLoadFirst:
      return QStringLiteral("Community rule: Load early");
    case sort::TierReason::kCommunityLoadLast:
      return QStringLiteral("Community rule: Load late");
    case sort::TierReason::kPulledByDependency:
      return anchor.isEmpty() ? QStringLiteral("Pulled by a dependency")
                              : QStringLiteral("Pulled by %1").arg(anchor);
    case sort::TierReason::kPushedByDependent:
      return anchor.isEmpty() ? QStringLiteral("Pushed by a dependent")
                              : QStringLiteral("Pushed after %1").arg(anchor);
    case sort::TierReason::kDefault:
      return QStringLiteral("Default");
  }
  return QStringLiteral("Default");
}

QString kindLabel(OrderExplanationKind kind) {
  switch (kind) {
    case OrderExplanationKind::kTierDifference:
      return QStringLiteral("tier");
    case OrderExplanationKind::kCycleFallback:
      return QStringLiteral("cycle");
    case OrderExplanationKind::kConstraintChain:
      return QStringLiteral("constraint");
    case OrderExplanationKind::kTieBreak:
      return QStringLiteral("tiebreak");
    case OrderExplanationKind::kUnrelated:
      return QStringLiteral("unrelated");
  }
  return QStringLiteral("unrelated");
}

QString urlFor(const QString& text) {
  const QUrl url(text);
  const auto scheme = url.scheme().toLower();
  return scheme == QLatin1StringView("http") ||
                 scheme == QLatin1StringView("https")
             ? text
             : QString{};
}

}  // namespace

ModInfoController::ModInfoController(CoreContext& ctx, AppContext& app,
                                     UiPrefs& prefs, QObject* parent)
    : QObject(parent), m_ctx(ctx), m_app(app), m_prefs(prefs) {
  auto& downloads = m_ctx.downloads();
  m_busyId = downloads.busyChanged.connect([this](bool) {
    syncUpdating();
    emit downloadsChanged();
  });
  m_finishedId = downloads.downloadFinished.connect([this](const auto&) {
    refreshSelected();
    rebuildHealth();
  });
  m_activeId = m_ctx.activeStateChanged().connect([this](const QStringList&) {
    m_analysisValid = false;
    refreshSelected();
    rebuildHealth();
  });
  m_modsId = m_ctx.modService().modsChanged.connect([this](const auto&) {
    m_analysisValid = false;
    refreshSelected();
    rebuildHealth();
  });
  m_diagnosticsId =
      m_ctx.diagnosticsService().diagnosticsSummaryChanged.connect(
          [this](const auto&) {
            m_analysisValid = false;
            refreshSelected();
            rebuildHealth();
          });
  m_configId = m_ctx.configChanged().connect([this](const AppConfig&) {
    m_analysisValid = false;
    if (m_mod)
      rebuildInfo(m_ctx.diagnosticsService().issuesFor(m_selectedUuid));
    rebuildHealth();
  });
  rebuildHealth();
}

ModInfoController::~ModInfoController() {
  ++m_startupToken;
  auto& downloads = m_ctx.downloads();
  downloads.busyChanged.disconnect(m_busyId);
  downloads.downloadFinished.disconnect(m_finishedId);
  m_ctx.activeStateChanged().disconnect(m_activeId);
  m_ctx.modService().modsChanged.disconnect(m_modsId);
  m_ctx.diagnosticsService().diagnosticsSummaryChanged.disconnect(
      m_diagnosticsId);
  m_ctx.configChanged().disconnect(m_configId);
}

// ── State ───────────────────────────────────────────

QString ModInfoController::previewUrl() const {
  if (m_selectedUuid.isEmpty() || !m_mod) return {};
  const auto path = m_mod->modPath();
  if (!path) return {};
  const QFileInfo preview(
      QDir(*path).filePath(QStringLiteral("About/Preview.png")));
  if (!preview.isFile()) return {};
  return QStringLiteral("image://modpreviews/") +
         QString::fromUtf8(QUrl::toPercentEncoding(m_selectedUuid));
}

QVariant ModInfoController::startup() const { return m_startup; }

bool ModInfoController::downloadsBusy() const {
  return m_ctx.downloads().isDownloading();
}

bool ModInfoController::updatingThis() const {
  const auto id = m_mod ? m_ctx.downloads().updatableId(*m_mod) : std::nullopt;
  return id && m_ctx.downloads().activeIds().contains(*id);
}

QVariantMap ModInfoController::modpackHealth() const { return m_health; }

bool ModInfoController::hasGamePath() const {
  return !m_ctx.config().paths.game.empty();
}

QString ModInfoController::packageIdOf(const QString& uuid) const {
  const auto mod = m_ctx.allMods().value(uuid);
  const auto* about = dynamic_cast<const AboutXmlMod*>(mod.get());
  return about ? about->packageId.str() : QString{};
}

QString ModInfoController::nameOfPackage(const QString& packageId) const {
  for (const auto& mod : m_ctx.allMods()) {
    const auto* about = dynamic_cast<const AboutXmlMod*>(mod.get());
    if (about && about->packageId.str() == packageId) return about->name;
  }
  return packageId;
}

bool ModInfoController::isActiveUuid(const QString& uuid) const {
  return m_ctx.activeUuids().contains(uuid);
}

std::optional<QString> ModInfoController::selectedPackageId() const {
  if (!m_mod) return std::nullopt;
  const auto pid = packageIdOf(m_selectedUuid);
  if (pid.isEmpty()) return std::nullopt;
  return pid;
}

QStringList ModInfoController::activePackageIds() const {
  QStringList pids;
  pids.reserve(m_ctx.activeUuids().size());
  for (const QString& uuid : m_ctx.activeUuids()) {
    const auto pid = packageIdOf(uuid);
    if (!pid.isEmpty()) pids.append(pid);
  }
  return pids;
}

// ── Health overview ─────────────────────────────────

void ModInfoController::rebuildHealth() {
  QVariantMap health;
  health.insert(QStringLiteral("hasGamePath"), hasGamePath());

  const auto& mods = m_ctx.allMods();
  const auto& activeUuids = m_ctx.activeUuids();
  const auto& diagnostics = m_ctx.diagnosticsService();
  const QSet<QString> active(activeUuids.cbegin(), activeUuids.cend());

  int errors = 0, warnings = 0;
  QVariantList issues;
  for (auto it = mods.cbegin(); it != mods.cend(); ++it) {
    const bool isActive = active.contains(it.key());
    const bool invalid = !it.value()->valid;
    const auto summary = diagnostics.summaryFor(it.key());
    const bool hasError = invalid || (summary && summary->hasErrors);
    const bool hasWarning = summary && summary->hasWarnings;
    if (!hasError && !hasWarning) continue;
    if (hasError)
      ++errors;
    else
      ++warnings;
    if (!isActive) continue;
    if (issues.size() >= kMaxTopIssues) continue;
    const auto mod = it.value();
    const auto* about = dynamic_cast<const AboutXmlMod*>(mod.get());
    issues.append(
        QVariantMap{{QStringLiteral("uuid"), it.key()},
                    {QStringLiteral("name"), mod->name},
                    {QStringLiteral("title"),
                     invalid    ? QStringLiteral("No About.xml: will not load")
                     : hasError ? summary->errorTooltip
                                : summary->warningTooltip},
                    {QStringLiteral("isError"), hasError},
                    {QStringLiteral("packageId"),
                     about ? about->packageId.str() : QString{}}});
  }

  const auto missing = m_ctx.sortService().resolveMissingDependencies(active);
  health.insert(QStringLiteral("totalCount"), static_cast<int>(mods.size()));
  health.insert(QStringLiteral("activeCount"),
                static_cast<int>(activeUuids.size()));
  health.insert(
      QStringLiteral("inactiveCount"),
      static_cast<int>(mods.size()) - static_cast<int>(active.size()));
  health.insert(QStringLiteral("errorCount"), errors);
  health.insert(QStringLiteral("warningCount"), warnings);
  health.insert(QStringLiteral("missingDepCount"),
                static_cast<int>(missing.size()));
  health.insert(QStringLiteral("missingDepUuids"), missing);
  health.insert(QStringLiteral("topIssues"), issues);

  health.insert(QStringLiteral("startupAvailable"), m_startupAvailable);
  health.insert(QStringLiteral("startupTotalText"), m_startupTotalText);
  m_health = health;
  emit healthChanged();
  refreshStartupTotal();
}

QCoro::Task<void> ModInfoController::refreshStartupTotal() {
  const quint64 token = ++m_startupTotalToken;
  QPointer<ModInfoController> guard(this);
  const auto averages =
      co_await m_ctx.modService().startupImpact().getAllAverages();
  if (!guard || token != m_startupTotalToken) co_return;
  double total = 0;
  if (averages) {
    for (auto it = averages->cbegin(); it != averages->cend(); ++it)
      total += it.value();
  }
  const bool available = total >= kMinSeconds;
  const QString text = available ? formatDuration(total) : QString();
  if (available == m_startupAvailable && text == m_startupTotalText) co_return;
  m_startupAvailable = available;
  m_startupTotalText = text;
  m_health.insert(QStringLiteral("startupAvailable"), m_startupAvailable);
  m_health.insert(QStringLiteral("startupTotalText"), m_startupTotalText);
  emit healthChanged();
}

// ── Selection ───────────────────────────────────────

void ModInfoController::clear() {
  ++m_startupToken;
  m_mod.reset();
  m_info = ModInfo{};
  m_selectedUuid.clear();
  m_analysisValid = false;
  m_startup.clear();
  m_startupPid.reset();
  m_startupActivePids.clear();
  emit infoChanged();
  emit startupChanged();
}

void ModInfoController::showMod(ListedModPtr mod,
                                const QList<view::ModIssueView>& issues) {
  if (!mod) {
    clear();
    return;
  }
  m_mod = std::move(mod);
  m_selectedUuid = m_mod->uuid();
  m_analysisValid = false;
  ++m_startupToken;
  m_startup.clear();
  emit startupChanged();
  rebuildInfo(issues);
  syncUpdating();
  emit downloadsChanged();
}

void ModInfoController::rebuildInfo(const QList<view::ModIssueView>& issues) {
  if (!m_mod) return;
  m_info = buildModInfo(m_ctx, *m_mod);
  updateActiveState(m_ctx.activeUuids(), m_mod->uuid(), m_info);
  updateIssues(issues, m_info.info);
  emit infoChanged();
}

void ModInfoController::refreshSelected() {
  if (m_selectedUuid.isEmpty()) return;
  const auto found = m_ctx.allMods().constFind(m_selectedUuid);
  if (found == m_ctx.allMods().cend()) {
    clear();
    return;
  }
  m_mod = found.value();
  rebuildInfo(m_ctx.diagnosticsService().issuesFor(m_selectedUuid));
  syncUpdating();
  emit downloadsChanged();
}

void ModInfoController::refresh() {
  m_analysisValid = false;
  refreshSelected();
  rebuildHealth();
}

void ModInfoController::syncUpdating() { emit downloadsChanged(); }

// ── Load order ──────────────────────────────────────

void ModInfoController::recomputeAnalysis() {
  const quint64 revision = m_ctx.sortInputsRevision();
  if (m_analysisValid && revision == m_analysisRevision) return;
  m_analysisRevision = revision;
  m_analysisValid = true;

  const auto& diagnostics = m_ctx.diagnosticsService();
  const auto activeMods = diagnostics.activeModsByPid();
  m_graph = diagnostics.constraintGraph();
  const auto& rules = diagnostics.communityRules();
  const auto& settings = m_ctx.config().sort;
  if (activeMods.isEmpty()) {
    m_analysis = sort::SortAnalysis{};
    return;
  }
  m_analysis = checker::topologicalSortWithAnalysis(activeMods, m_graph,
                                                    settings, &rules)
                   .analysis;
}

QVariantMap ModInfoController::loadOrderInfo() const {
  QVariantMap result;
  if (!m_mod) return result;
  const QString pid = packageIdOf(m_selectedUuid);
  const auto& activeUuids = m_ctx.activeUuids();
  const qsizetype position = activeUuids.indexOf(m_selectedUuid);
  result.insert(QStringLiteral("active"), position >= 0);
  result.insert(QStringLiteral("position"), static_cast<int>(position + 1));
  result.insert(QStringLiteral("total"), static_cast<int>(activeUuids.size()));
  result.insert(QStringLiteral("packageId"), pid);

  QVariantList candidates;
  for (const auto& uuid : activeUuids) {
    if (uuid == m_selectedUuid) continue;
    candidates.append(QVariantMap{
        {QStringLiteral("uuid"), uuid},
        {QStringLiteral("name"), m_ctx.allMods().value(uuid)
                                     ? m_ctx.allMods().value(uuid)->name
                                     : QString{}}});
  }
  result.insert(QStringLiteral("candidates"), candidates);
  if (pid.isEmpty()) {
    result.insert(QStringLiteral("available"), false);
    return result;
  }

  auto* self = const_cast<ModInfoController*>(this);
  self->recomputeAnalysis();
  const auto assignment =
      m_analysis.assignments.value(CaseInsensitiveStr(QStringView(pid)));
  const bool known =
      m_analysis.assignments.contains(CaseInsensitiveStr(QStringView(pid)));
  result.insert(QStringLiteral("available"), known);
  if (!known) {
    result.insert(QStringLiteral("tier"), QString{});
    result.insert(QStringLiteral("reason"),
                  QStringLiteral("Not in the active sort"));
    return result;
  }

  const QString anchor =
      assignment.anchor ? nameOfPackage(assignment.anchor->str()) : QString{};
  QString reason = reasonText(assignment, anchor);
  if (m_analysis.cycleFallback.contains(CaseInsensitiveStr(QStringView(pid))))
    reason = QStringLiteral(
        "Cycle fallback: no consistent order satisfies its rules");
  result.insert(QStringLiteral("tier"), tierLabel(assignment.tier));
  result.insert(QStringLiteral("tierIndex"), static_cast<int>(assignment.tier));
  result.insert(QStringLiteral("reason"), reason);
  return result;
}

QVariantMap ModInfoController::explain(const QString& earlier,
                                       const QString& later) const {
  QVariantMap result;
  const QString earlierPid = packageIdOf(earlier);
  const QString laterPid = packageIdOf(later);
  if (earlierPid.isEmpty() || laterPid.isEmpty()) {
    result.insert(
        QStringLiteral("summary"),
        QStringLiteral("Both mods need an About.xml to be compared."));
    return result;
  }

  auto* self = const_cast<ModInfoController*>(this);
  self->recomputeAnalysis();
  const CaseInsensitiveStr earlierId{QStringView(earlierPid)};
  const CaseInsensitiveStr laterId{QStringView(laterPid)};
  const OrderExplanation explanation =
      checker::explainOrder(m_graph, earlierId, laterId, m_analysis);

  const QString earlierName = m_ctx.allMods().value(earlier)
                                  ? m_ctx.allMods().value(earlier)->name
                                  : earlierPid;
  const QString laterName = m_ctx.allMods().value(later)
                                ? m_ctx.allMods().value(later)->name
                                : laterPid;
  QVariantList chain;
  for (const auto& edge : explanation.chain) {
    chain.append(QVariantMap{
        {QStringLiteral("fromName"), nameOfPackage(edge.source.str())},
        {QStringLiteral("toName"), nameOfPackage(edge.target.str())},
        {QStringLiteral("edgeLabel"), edgeLabel(edge.type)},
        {QStringLiteral("originLabel"), originLabel(edge.origin)}});
  }

  QString summary;
  switch (explanation.kind) {
    case OrderExplanationKind::kTierDifference:
      summary =
          earlierName +
          (explanation.earlierBeforeLater ? QStringLiteral(" loads before ")
                                          : QStringLiteral(" loads after ")) +
          laterName + QStringLiteral(": ") +
          tierLabel(explanation.earlier.tier) + QStringLiteral(" before ") +
          tierLabel(explanation.later.tier) + QStringLiteral(".");
      break;
    case OrderExplanationKind::kCycleFallback:
      summary = QStringLiteral(
          "Both are in the same tier and a rule cycle forces a fallback, so "
          "the tier config priority decides.");
      break;
    case OrderExplanationKind::kConstraintChain:
      summary = earlierName + QStringLiteral(" loads before ") + laterName +
                QStringLiteral(" through %1 rule step%2.")
                    .arg(explanation.chain.size())
                    .arg(explanation.chain.size() == 1 ? QString{}
                                                       : QStringLiteral("s"));
      break;
    case OrderExplanationKind::kTieBreak:
      summary =
          earlierName +
          (explanation.earlierBeforeLater ? QStringLiteral(" loads before ")
                                          : QStringLiteral(" loads after ")) +
          laterName +
          QStringLiteral(
              ": nothing constrains them, so the tier config priority "
              "and package ID break the tie.");
      break;
    case OrderExplanationKind::kUnrelated:
      summary = QStringLiteral(
          "No recorded tier or constraint relates these two mods; one of them "
          "is not in the active load order.");
      break;
  }

  result.insert(QStringLiteral("earlierBeforeLater"),
                explanation.earlierBeforeLater);
  result.insert(QStringLiteral("available"),
                explanation.kind != OrderExplanationKind::kUnrelated);
  result.insert(QStringLiteral("summary"), summary);
  result.insert(QStringLiteral("kind"), kindLabel(explanation.kind));
  result.insert(QStringLiteral("chain"), chain);
  result.insert(QStringLiteral("earlierTier"),
                tierLabel(explanation.earlier.tier));
  result.insert(QStringLiteral("laterTier"), tierLabel(explanation.later.tier));
  return result;
}

QVariantMap ModInfoController::explainOrderWith(const QString& otherUuid) {
  if (!m_mod || otherUuid.isEmpty()) return {};
  return explain(m_selectedUuid, otherUuid);
}

// ── Startup impact ──────────────────────────────────

QCoro::Task<void> ModInfoController::setTimeAnalytics(
    const std::optional<QString>& packageId,
    const QStringList& activePackageIds) {
  const quint64 token = ++m_startupToken;
  m_startupPid = packageId;
  m_startupActivePids = activePackageIds;
  if (!packageId) {
    m_startup = QVariantMap{{QStringLiteral("available"), false},
                            {QStringLiteral("message"),
                             QStringLiteral("Startup impact is unavailable.")}};
    emit startupChanged();
    co_return;
  }

  QPointer<ModInfoController> guard(this);
  const auto selectedPid = *packageId;
  const auto active = activePackageIds;
  auto result =
      co_await m_ctx.modService().startupImpact().snapshot(active, selectedPid);
  if (!guard || token != m_startupToken) co_return;
  if (!result || !result->report) {
    m_startup = QVariantMap{
        {QStringLiteral("available"), false},
        {QStringLiteral("message"),
         result ? QStringLiteral("No startup data recorded yet. Launch the "
                                 "game to generate it.")
                : result.error().message}};
    emit startupChanged();
    co_return;
  }

  const auto& report = *result->report;
  const auto* mod = report.find(selectedPid);
  const double own = result->selectedAvg;
  if (!mod || own < kMinSeconds) {
    m_startup =
        QVariantMap{{QStringLiteral("available"), false},
                    {QStringLiteral("message"),
                     QStringLiteral("This mod wasn't measured in the last "
                                    "recorded launch.")}};
    emit startupChanged();
    co_return;
  }

  int rank = 1;
  for (const auto& entry : report.mods) rank += entry.totalImpactS > own;
  const auto metrics = sortedMetrics(mod->metrics);
  QVariantList rows;
  for (qsizetype i = 0; i < std::min<qsizetype>(3, metrics.size()); ++i)
    if (metrics[i].second >= kMinSeconds)
      rows.append(QVariantMap{
          {QStringLiteral("label"),
           startup_impact::metricLabel(metrics[i].first)},
          {QStringLiteral("value"), formatDuration(metrics[i].second)},
          {QStringLiteral("fraction"),
           std::min(1.0, metrics[i].second / own)}});
  m_startup = QVariantMap{
      {QStringLiteral("available"), true},
      {QStringLiteral("own"), formatDuration(own)},
      {QStringLiteral("rank"), QStringLiteral("#%1 slowest of %2 mods")
                                   .arg(rank)
                                   .arg(report.mods.size())},
      {QStringLiteral("estimated"),
       !active.contains(selectedPid, Qt::CaseInsensitive)},
      {QStringLiteral("color"), impactColor(own)},
      {QStringLiteral("rows"), rows}};
  emit startupChanged();
}

// ── Commands ────────────────────────────────────────

void ModInfoController::openFolder() {
  if (m_mod && m_mod->modPath())
    QDesktopServices::openUrl(QUrl::fromLocalFile(*m_mod->modPath()));
}

void ModInfoController::openUrl() {
  if (!m_mod) return;
  const auto* about = dynamic_cast<const AboutXmlMod*>(m_mod.get());
  if (!about) return;
  if (const auto url = urlFor(about->url); !url.isEmpty())
    QDesktopServices::openUrl(QUrl(url));
}

QCoro::QmlTask ModInfoController::updateMod() { return updateModTask(); }

QCoro::Task<void> ModInfoController::updateModTask() {
  if (!m_mod) co_return;
  const auto id = m_ctx.downloads().updatableId(*m_mod);
  if (!id) co_return;
  const QStringList ids{*id};
  const auto result = co_await m_ctx.downloads().downloadMods(ids);
  if (!result)
    qWarning().noquote() << "Mod update not started:" << result.error().message;
}

void ModInfoController::selectMod(const QString& uuid) {
  emit modRequested(uuid);
}

void ModInfoController::copyText(const QString& text) {
  QGuiApplication::clipboard()->setText(text);
}

void ModInfoController::toggleDescExpanded() {
  m_prefs.desc_expanded = !m_prefs.desc_expanded;
  if (const auto saved = saveUiPrefs(m_prefs, m_ctx.configService()); !saved)
    spdlog::warn("cannot save UI prefs: {}",
                 saved.error().message.toStdString());
  emit descExpandedChanged();
}

QCoro::QmlTask ModInfoController::enableMissingDeps() {
  return enableMissingDepsTask();
}

QCoro::Task<void> ModInfoController::enableMissingDepsTask() {
  const QSet<QString> active(m_ctx.activeUuids().cbegin(),
                             m_ctx.activeUuids().cend());
  const auto missing = m_ctx.sortService().resolveMissingDependencies(active);
  if (missing.isEmpty()) co_return;
  m_ctx.activation().apply(missing, {});
  rebuildHealth();
  co_return;
}

void ModInfoController::openStartupImpact() { emit startupImpactRequested(); }

void ModInfoController::openSettings() { emit settingsRequested(); }

void ModInfoController::openSortPreview() { emit sortPreviewRequested(); }

}  // namespace px::modrim
