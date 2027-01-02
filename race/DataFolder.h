#pragma once
// Where a player's laps and choices are kept: BASE/cold-intake. It was BASE/es-race up to 0.3.0, so the first start since then moves that one here.
#include <filesystem>
#include <string>
#include <system_error>

namespace race {

// the folder in `base`, made if need be; empty if it can't be. If the old one can't be moved (a file of it open, on Windows) it is used as it is,
// and moved another time. With laps in both, the new one's stand and the old one is left alone.
inline std::string dataFolder(const std::string& base) {
  namespace fs = std::filesystem;
  const fs::path now = fs::path(base) / "cold-intake", before = fs::path(base) / "es-race";
  std::error_code ec;
  if (fs::is_directory(before, ec) && (!fs::exists(now, ec) || fs::is_empty(now, ec))) {
    fs::remove(now, ec);  // (an empty one only: Windows renames onto nothing that exists)
    fs::rename(before, now, ec);
    if (ec) return before.string();
  }
  fs::create_directories(now, ec);
  return ec ? std::string() : now.string();
}

}  // namespace race
