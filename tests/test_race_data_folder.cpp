#include "DataFolder.h"
#include <doctest/doctest.h>
#include <chrono>
#include <fstream>

namespace fs = std::filesystem;

namespace {
struct Base {  // an empty folder of the test's own
  fs::path at = fs::temp_directory_path() / ("cold-intake-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  Base() { fs::create_directories(at); }
  ~Base() { std::error_code ec; fs::remove_all(at, ec); }
  void put(const char* name, const char* text) const { fs::create_directories((at / name).parent_path()); std::ofstream(at / name) << text; }
  std::string get(const char* name) const { std::ifstream f(at / name); std::string s; std::getline(f, s); return s; }
};
}  // namespace

TEST_CASE("data_folder_is_made_for_a_new_player") {
  const Base b;
  CHECK(fs::path(race::dataFolder((b.at / "deeper").string())) == b.at / "deeper" / "cold-intake");
  CHECK(fs::is_directory(b.at / "deeper" / "cold-intake"));
}

TEST_CASE("data_folder_of_the_old_name_is_moved_once_with_all_in_it") {
  const Base b;
  b.put("es-race/vtwin.b.lap", "a lap");
  b.put("es-race/choices.txt", "track 0");
  SUBCASE("") {}
  SUBCASE("an empty new one in the way") { fs::create_directories(b.at / "cold-intake"); }
  for (int start = 0; start < 2; ++start) {
    CHECK(fs::path(race::dataFolder(b.at.string())) == b.at / "cold-intake");
    CHECK(b.get("cold-intake/vtwin.b.lap") == "a lap");
    CHECK(b.get("cold-intake/choices.txt") == "track 0");
    CHECK(!fs::exists(b.at / "es-race"));
  }
}

TEST_CASE("data_folder_never_writes_over_laps_in_the_new_one") {
  const Base b;
  b.put("es-race/vtwin.b.lap", "old");
  b.put("cold-intake/vtwin.b.lap", "new");
  CHECK(fs::path(race::dataFolder(b.at.string())) == b.at / "cold-intake");
  CHECK(b.get("cold-intake/vtwin.b.lap") == "new");
  CHECK(b.get("es-race/vtwin.b.lap") == "old");
}
