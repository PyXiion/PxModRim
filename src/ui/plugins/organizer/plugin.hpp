#pragma once

#include <memory>

#include "ui/context.hpp"
#include "ui/plugins/organizer/view.hpp"
#include "ui/workspace_grouping.hpp"

namespace px::modrim {

class OrganizerGroupingBridge;

class OrganizerUiPlugin final : public UiPlugin {
 public:
  OrganizerUiPlugin();
  ~OrganizerUiPlugin() override;
  void setup(AppContext& ctx) override;
  QCoro::Task<void> shutdown() override;

 private:
  std::unique_ptr<OrganizerGroupingBridge> m_bridge;
  AppContext* m_app = nullptr;
};

}  // namespace px::modrim
