#include <doctest/doctest.h>
#include "QuickPlay.h"
#include "Track.h"
#include <filesystem>
#include <set>
#include <string>

using namespace race;

TEST_CASE("quick_play_puts_a_car_where_it_belongs_and_varies") {
  std::set<int> tracks, colours;
  std::set<std::string> cars;
  int painted = 0;
  for (uint32_t seed = 1; seed <= 200; ++seed) {
    const QuickPlay q = quickPlay(seed);
    CAPTURE(seed); CAPTURE(q.car);
    REQUIRE(q.track < Track::layouts());
    CHECK(std::filesystem::exists(std::string(ES_SOUND_DIR) + "/presets/" + q.car + ".json"));
    CHECK(setupFits(raceSpecFor(q.car), q.setup));
    CHECK((Track::layoutCover(q.track) == Cover::Earth) == raceSpecFor(q.car).partTime);  // the 4x4 course: the 4x4, and only there
    CHECK(Track::layoutKind(q.track) != TrackKind::Street);
    CHECK(q.paint < int(paints().size()));
    CHECK(q.hour >= 10.f); CHECK(q.hour <= 16.f);
    tracks.insert(q.track); cars.insert(q.car); colours.insert(q.paint);
    painted += q.livery;
  }
  CHECK(tracks.size() == easyTracks().size());
  CHECK(cars.size() >= 6);
  for (const EasyTrack& e : easyTracks()) CHECK(Track::layoutRaced(e.track));  // (a race, not a crawl over rocks alone)
  CHECK(colours.size() == paints().size());
  CHECK(painted > 60); CHECK(painted < 140);
}

TEST_CASE("left_alone_the_menu_shows_every_track_with_a_car_that_belongs_there") {
  std::set<int> tracks, weathers;
  int last = 3;
  for (uint32_t seed = 1; seed <= 400; ++seed) {
    const Show w = showRace(seed, last);
    CAPTURE(seed); CAPTURE(w.play.car);
    CHECK(w.play.track != last);  // never the same twice running
    last = w.play.track;
    CHECK(std::filesystem::exists(std::string(ES_SOUND_DIR) + "/presets/" + w.play.car + ".json"));
    CHECK(setupFits(raceSpecFor(w.play.car), w.play.setup));
    CHECK((Track::layoutCover(w.play.track) == Cover::Earth) == raceSpecFor(w.play.car).partTime);
    CHECK((w.race > 0) == (Track::layoutKind(w.play.track) != TrackKind::Rally));
    CHECK(w.weather >= 0); CHECK(w.weather < 4);
    tracks.insert(last); weathers.insert(w.weather);
  }
  CHECK(int(tracks.size()) == Track::layouts());
  CHECK(weathers.size() == 4);
}
