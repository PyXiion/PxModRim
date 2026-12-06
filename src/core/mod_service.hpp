#pragma once

#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <memory>
#include <optional>
#include <variant>

#include <QCoro/QCoroTask>

#include "core/error.hpp"
#include "core/events.hpp"
#include "core/profiler.hpp"
#include "core/providers/factory.hpp"
#include "core/services/metadata_cache.hpp"
#include "core/services/startup_impact_service/service.hpp"

namespace px::modrim {

class CoreContext;

// Orchestrates mod discovery and lifecycle across a set of providers.
class ModService {
 public:
  // `ctx` is not owned and must outlive the service. Without a
  // `metadata_cache`, one is created in the config folder when the context has
  // a config service.
  ModService(CoreContext& ctx, providers::ProviderList providers,
             std::unique_ptr<services::MetadataCache> metadataCache = nullptr);

  startup_impact::StartupImpactService& startupImpact() noexcept {
    return m_startupImpact;
  }

  // Replaces the provider set.
  void resetProviders(providers::ProviderList providers);
  QHash<QString, QString> providerColors() const;

  // Starts the initial discovery and startup-impact read now, so they overlap
  // window construction. Nothing is published until reload() awaits them.
  void prefetch();

  // Reparses About.xml files when `full` is set.
  QCoro::Task<Result<void>> reload(bool full = false);

  // Available mod-list snapshots, newest first.
  QStringList getSnapshots() const;
  // Restores a snapshot to ModsConfig.xml and reloads live state.
  QCoro::Task<bool> restoreSnapshot(QString snapshotPath);
  // Persists the given active UUIDs as ModsConfig.xml.
  QCoro::Task<bool> saveActiveLayout(QStringList activeIds);

  QCoro::Task<void> close();
  // Synchronous teardown for use after the event loop has stopped.
  void closeSync();

  Event<std::monostate> modsChanged;

 private:
  struct Prefetch {
    Profiler timer;
    QCoro::Task<Result<providers::ModMap>> discovery;
    QCoro::Task<Result<std::optional<startup_impact::StartupImpactReport>>>
        impact;
  };

  QCoro::Task<Result<providers::ModMap>> discoverOne(
      providers::BaseModProvider& provider, Profiler& timer, bool forceReparse,
      providers::ScanBatch& batch);
  QCoro::Task<Result<providers::ModMap>> collect(Profiler& timer,
                                                 bool forceReparse);
  QCoro::Task<void> drainPrefetch();
  QCoro::Task<Result<void>> runRefreshPipeline(const QString& label,
                                               bool forceReparse);
  QString snapshotsDir() const;

  CoreContext& m_ctx;
  providers::ProviderList m_providers;
  std::unique_ptr<services::MetadataCache> m_metadataCache;
  startup_impact::StartupImpactService m_startupImpact;
  // Heap-stored so the running discovery coroutine keeps a valid timer
  // reference when a reload takes ownership of the prefetch.
  std::unique_ptr<Prefetch> m_prefetch;
  // Serializes ModsConfig.xml writes; they run on the thread pool.
  mutable QMutex m_saveMutex;
};

}  // namespace px::modrim
