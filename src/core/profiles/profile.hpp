#pragma once

#include <QStringList>
#include <string>
#include <vector>

#include <glaze/glaze.hpp>

namespace px::modrim {

// NOLINTBEGIN(readability-identifier-naming): fields are JSON keys on disk
struct ModProfile {
  int schema_version = 1;
  std::string id;
  std::string name;
  std::string description;
  std::vector<std::string> active_package_ids;
  std::vector<std::string> known_expansions;
  std::string created_utc;
  std::string updated_utc;

  bool operator==(const ModProfile&) const = default;
};
// NOLINTEND(readability-identifier-naming)

// Changes applying a profile would make to the live active list. `addedNames`
// and `removedNames` line up with `addedIds` and `removedIds`; a mod that is
// not installed is shown under its package id. `resultingActiveCount` counts
// the profile's package ids that resolve to installed mods, i.e. the active
// list length after applying.
struct ProfileDiff {
  QStringList addedNames;
  QStringList addedIds;
  QStringList removedNames;
  QStringList removedIds;
  QStringList missingPackageIds;
  int resultingActiveCount = 0;

  bool operator==(const ProfileDiff&) const = default;
};

// Uuids the profile activated, plus the package ids with no installed mod.
struct ProfileApplyResult {
  QStringList appliedUuids;
  QStringList missingPackageIds;

  bool operator==(const ProfileApplyResult&) const = default;
};

}  // namespace px::modrim
