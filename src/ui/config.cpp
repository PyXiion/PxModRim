#include "ui/config.hpp"

#include <QtGlobal>
#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include <spdlog/spdlog.h>

namespace px::modrim {

namespace {

const QString kUiPrefsFile = QStringLiteral("ui_prefs.json");

// The split view must stay usable; a hand-edited or older file can carry any
// width.
constexpr int kMinPaneWidth = 160;
constexpr int kMaxPaneWidth = 4000;
constexpr std::string_view kModes[]{"tree", "order", "split"};

int clampPaneWidth(const glz::json_t& value, int fallback) {
  if (!value.is_number()) return fallback;
  const double width = value.get_number();
  if (!std::isfinite(width)) return fallback;
  return static_cast<int>(std::clamp(std::trunc(width),
                                     static_cast<double>(kMinPaneWidth),
                                     static_cast<double>(kMaxPaneWidth)));
}

}  // namespace

int loadUiScale(const ConfigService& svc) {
  const auto raw = svc.loadRaw(kUiPrefsFile);
  const auto found = raw.find("ui_scale");
  return found == raw.end() ? 100 : parseUiScale(found->second);
}

Result<UiPrefs> loadUiPrefs(const ConfigService& svc) {
  auto raw = svc.load<JsonObject>(kUiPrefsFile);
  if (!raw) {
    return std::unexpected(raw.error());
  }
  // An unusable scale must not fail the typed decode, which would replace
  // every other preference with its default.
  if (const auto found = raw->find("ui_scale"); found != raw->end()) {
    found->second = static_cast<double>(parseUiScale(found->second));
  }
  // Files from older builds lack the pane keys, and a hand-edited one can
  // carry a width or mode the split view cannot use.
  const UiPrefs defaults{};
  const std::pair<const char*, int> widths[]{
      {"sidebar_width", defaults.sidebar_width},
      {"info_width", defaults.info_width}};
  for (const auto& [key, fallback] : widths) {
    const auto found = raw->find(key);
    if (found != raw->end()) {
      found->second =
          static_cast<double>(clampPaneWidth(found->second, fallback));
    }
  }
  if (const auto found = raw->find("mods_view_mode"); found != raw->end()) {
    const bool known = found->second.is_string() &&
                       std::any_of(std::begin(kModes), std::end(kModes),
                                   [&](const std::string_view mode) {
                                     return found->second.get_string() == mode;
                                   });
    if (!known) found->second = defaults.mods_view_mode;
  }
  UiPrefs prefs{};
  const auto text = glz::write_json(*raw);
  if (!text) {
    return prefs;
  }
  if (auto error = glz::read<kJsonReadOpts>(prefs, *text)) {
    spdlog::warn("Failed to load {}: {}", kUiPrefsFile.toStdString(),
                 glz::format_error(error, *text));
    return UiPrefs{};
  }
  return prefs;
}

Result<void> saveUiPrefs(const UiPrefs& prefs, const ConfigService& svc) {
  return svc.save(kUiPrefsFile, prefs);
}

}  // namespace px::modrim
