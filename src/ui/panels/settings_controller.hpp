#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <vector>

#include <QCoro/QCoroQmlTask>
#include <QCoro/QCoroTask>

#include "core/loading.hpp"
#include "ui/ui_prefs.hpp"

namespace px::modrim {

class AppContext;
class CoreContext;
class FileDialogService;
class SettingsSection;

// State and commands behind Settings.qml, exposed to it as `settings`. Owns
// the per-dialog plugin sections and applies the whole form on save; unlike the
// legacy QDialog panel it never opens a QWidget nor a QProgressDialog.
class SettingsController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantMap initial READ initial NOTIFY initialChanged)
  Q_PROPERTY(QVariantList sections READ sections NOTIFY sectionsChanged)
  Q_PROPERTY(
      QString communityStatus READ communityStatus NOTIFY communityChanged)
  Q_PROPERTY(bool communityBusy READ communityBusy NOTIFY communityChanged)
  Q_PROPERTY(
      int communityProgress READ communityProgress NOTIFY communityChanged)
  Q_PROPERTY(int communityProgressTotal READ communityProgressTotal NOTIFY
                 communityChanged)
  Q_PROPERTY(QString communityProgressText READ communityProgressText NOTIFY
                 communityChanged)
  Q_PROPERTY(QString cacheStatus READ cacheStatus NOTIFY cacheChanged)
  Q_PROPERTY(bool cacheAvailable READ cacheAvailable CONSTANT)
  Q_PROPERTY(bool cacheBusy READ cacheBusy NOTIFY cacheChanged)
  Q_PROPERTY(QString scaleOverrideNote READ scaleOverrideNote CONSTANT)
  Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)

 public:
  SettingsController(CoreContext& ctx, AppContext& app,
                     FileDialogService& fileDialogs, QObject* parent = nullptr);

  QVariantMap initial() const { return m_initial; }
  QVariantList sections() const { return m_sections; }
  const QString& communityStatus() const { return m_communityStatus; }
  bool communityBusy() const { return m_communityBusy; }
  int communityProgress() const { return m_communityProgress; }
  int communityProgressTotal() const { return m_communityProgressTotal; }
  const QString& communityProgressText() const {
    return m_communityProgressText;
  }
  const QString& cacheStatus() const { return m_cacheStatus; }
  bool cacheAvailable() const { return m_cacheAvailable; }
  bool cacheBusy() const { return m_cacheBusy; }
  const QString& scaleOverrideNote() const { return m_scaleOverrideNote; }
  const QString& errorMessage() const { return m_error; }

  Q_INVOKABLE void browse(const QString& key);
  Q_INVOKABLE QString localCandidate(const QString& gamePath) const;
  Q_INVOKABLE void autoDetect();
  Q_INVOKABLE QCoro::QmlTask downloadCommunityRules();
  Q_INVOKABLE QCoro::QmlTask clearCache();
  Q_INVOKABLE void save(const QVariantMap& values);
  Q_INVOKABLE void cancel();
  // Re-reads the config, prefs and plugin sections; called whenever the dialog
  // opens so edits and drafts never leak into the next session.
  Q_INVOKABLE void reload();

 signals:
  void pathPicked(const QString& key, const QString& path);
  void cancelRequested();
  // The form was validated and persisted; the shell reloads the mods and
  // closes the dialog.
  void saved();
  void communityChanged();
  void cacheChanged();
  void errorChanged();
  void initialChanged();
  void sectionsChanged();

 private:
  void rebuild();
  QCoro::Task<void> browseFor(const QString& key);
  QCoro::Task<void> downloadRules();
  QCoro::Task<void> clearImpactCache();
  void setError(QString message);

  CoreContext& m_ctx;
  AppContext& m_app;
  FileDialogService& m_fileDialogs;
  std::vector<SettingsSection*> m_sectionObjects;
  QVariantMap m_initial;
  QVariantList m_sections;
  LoadingState m_loading;
  QString m_communityStatus;
  QString m_communityProgressText;
  QString m_cacheStatus;
  QString m_scaleOverrideNote;
  QString m_error;
  int m_communityProgress = 0;
  int m_communityProgressTotal = 100;
  bool m_communityBusy = false;
  bool m_cacheBusy = false;
  bool m_cacheAvailable = false;
};

}  // namespace px::modrim
