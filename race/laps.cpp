// es-race-laps [OUT | --trails | --light | --beat]: times every car's reference laps on every circuit (Field.h referenceLap) for the handicap race,
// and writes them to race/assets/reference_laps.txt, which the game reads. Run it after changing the driver, the
// physics or a preset; the test "the_reference_laps_shipped_are_today's" says when it is due. About 72 pairs, 4 threads.
#include "Scenery.h"
#include "SceneryLight.h"
#include <map>
#include "CarStyle.h"
#include "Field.h"
#include "Medals.h"
#include "es/PresetIO.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

int main(int argc, char** argv) {
  using namespace race;
  if (argc > 1 && std::string(argv[1]) == "--light") {  // the daylight on the buildings' corners (SceneryLight.h), after make_buildings.py
    std::map<std::string, CarPart> parts;
    return loadScenery(ES_RACE_ASSET_DIR, parts) && saveBuildings(ES_RACE_ASSET_DIR "/buildings.light", parts) ? 0 : 1;
  }
  const std::string out = argc > 1 ? argv[1] : ES_RACE_ASSET_DIR "/reference_laps.txt";
  std::vector<std::string> cars;
  for (const auto& e : std::filesystem::directory_iterator(ES_PRESET_DIR))
    if (e.path().extension() == ".json") cars.push_back(e.path().stem().string());
  std::sort(cars.begin(), cars.end());
  if (argc > 1 && std::string(argv[1]) == "--beat") {  // the times to beat (Medals.h), alone
    struct One { std::string car; int track; float time; };
    std::vector<One> all;
    for (int k = 0; k < Track::layouts(); ++k) if (Track::layoutRaced(k)) for (const auto& c : cars) all.push_back({c, k, 0.f});
    std::atomic<size_t> at{0};
    std::vector<std::thread> four;
    for (int w = 0; w < 4; ++w) four.emplace_back([&]() {
      for (size_t i = at++; i < all.size(); i = at++) {
        std::stringstream ss;
        ss << std::ifstream(std::string(ES_PRESET_DIR) + "/" + all[i].car + ".json").rdbuf();
        std::string err;
        if (const auto cfg = es::parseConfig(ss.str(), &err)) all[i].time = timeToBeat(Track::layout(all[i].track), *cfg, all[i].car);
      }
    });
    for (auto& t : four) t.join();
    std::ofstream f(ES_RACE_ASSET_DIR "/times_to_beat.txt");
    f << "# track car seconds: a professional computer driver's, in the setup that suits the place; written by es-race-laps --beat\n";
    f.precision(2);
    f << std::fixed;
    for (const One& o : all) if (o.time > 0.f) f << o.track << " " << o.car << " " << o.time << "\n"; else std::fprintf(stderr, "%d %s does not get round\n", o.track, o.car.c_str());
    return f ? 0 : 1;
  }
  struct Job { std::string car; int track; ReferenceLap lap; };
  std::vector<Job> jobs;
  for (int k = 0; k < Track::layouts(); ++k) if (Track::layoutRaced(k)) for (const auto& c : cars) jobs.push_back({c, k, {}});
  std::atomic<size_t> next{0};
  std::mutex m;
  auto work = [&]() {
    for (size_t i = next++; i < jobs.size(); i = next++) {
      Job& j = jobs[i];
      std::stringstream ss;
      ss << std::ifstream(std::string(ES_PRESET_DIR) + "/" + j.car + ".json").rdbuf();
      std::string err;
      const auto cfg = es::parseConfig(ss.str(), &err);
      if (cfg) j.lap = referenceLap(Track::layout(j.track), *cfg, j.car);
      std::lock_guard<std::mutex> l(m);
      std::fprintf(stderr, "%s, %s: %.2f standing, %.2f flying\n", Track::layoutName(j.track), j.car.c_str(), j.lap.standing, j.lap.flying);
    }
  };
  // and the 4x4s' times round the courses made for them, in each setup that suits (trail_times.txt, beside it)
  struct Trail { std::string car; int track; Setup setup; float time; };
  std::vector<Trail> trails;
  for (int k = 0; k < Track::layouts(); ++k)
    if (Track::layout(k).trail())
      for (const auto& c : cars)
        for (Setup s : {Setup::Stock, Setup::Rally})
          if (withSetup(raceSpecFor(c), s, Cover::Earth).lowRange > 0.f) trails.push_back({c, k, s, -1.f});
  std::atomic<size_t> nextTrail{0};
  auto trailWork = [&]() {
    for (size_t i = nextTrail++; i < trails.size(); i = nextTrail++) {
      Trail& j = trails[i];
      std::stringstream ss;
      ss << std::ifstream(std::string(ES_PRESET_DIR) + "/" + j.car + ".json").rdbuf();
      std::string err;
      const auto cfg = es::parseConfig(ss.str(), &err);
      if (cfg) j.time = trailTime(Track::layout(j.track), *cfg, j.car, j.setup);
      std::lock_guard<std::mutex> l(m);
      std::fprintf(stderr, "%s, %s, %s: %.1f\n", Track::layoutName(j.track), j.car.c_str(), setupName(j.setup), j.time);
    }
  };
  const bool trailsOnly = argc > 1 && std::string(argv[1]) == "--trails";
  std::vector<std::thread> pool;
  for (int k = 0; k < 4; ++k) pool.emplace_back([&]() { trailWork(); if (!trailsOnly) work(); });
  for (auto& t : pool) t.join();
  std::ofstream tf(ES_RACE_ASSET_DIR "/trail_times.txt");
  tf << "# course car setup seconds: the computer driver's, written by es-race-laps; a car not here does not get round alone\n";
  tf.precision(1);
  tf << std::fixed;
  for (const Trail& j : trails) if (j.time > 0.f) tf << j.track << " " << j.car << " " << int(j.setup) << " " << j.time << "\n";
  if (trailsOnly) return tf ? 0 : 1;
  std::ofstream f(out);
  f << "# circuit car standing flying (seconds): written by es-race-laps\n";
  f.precision(2);
  f << std::fixed;
  int bad = 0;
  for (const Job& j : jobs) {
    if (j.lap.flying > 0.f) f << j.track << " " << j.car << " " << j.lap.standing << " " << j.lap.flying << "\n";
    else ++bad;
  }
  std::fprintf(stderr, "%zu laps written to %s, %d cars never got round\n", jobs.size() - size_t(bad), out.c_str(), bad);
  return f && !bad ? 0 : 1;
}
