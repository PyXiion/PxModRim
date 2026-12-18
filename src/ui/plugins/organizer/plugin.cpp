#include "ui/plugins/organizer/plugin.hpp"

#include "core/organizer/service.hpp"
#include "ui/plugins/organizer/grouping_bridge.hpp"

namespace px::modrim {

OrganizerUiPlugin::OrganizerUiPlugin()
    : UiPlugin(QStringLiteral("organizer_ui"), {QStringLiteral("organizer")}) {}

OrganizerUiPlugin::~OrganizerUiPlugin() {
  if (m_app != nullptr && m_app->workspaceGrouping() == m_bridge.get())
    m_app->setWorkspaceGrouping(nullptr);
}

void OrganizerUiPlugin::setup(AppContext& ctx) {
  m_app = &ctx;
  ctx.addRailView<OrganizerViewPanel>(0);
  auto* service = dynamic_cast<organizer::OrganizerService*>(
      ctx.coreContext().plugins().get(QStringLiteral("organizer")));
  if (service == nullptr) return;
  m_bridge =
      std::make_unique<OrganizerGroupingBridge>(*service, ctx.coreContext());
  ctx.setWorkspaceGrouping(m_bridge.get());
}

QCoro::Task<void> OrganizerUiPlugin::shutdown() {
  if (m_app != nullptr && m_app->workspaceGrouping() == m_bridge.get())
    m_app->setWorkspaceGrouping(nullptr);
  co_return;
}

}  // namespace px::modrim
