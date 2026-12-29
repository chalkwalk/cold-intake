#pragma once
// Times to beat other than one's own: what a novice, an amateur and a professional computer driver do in this car, here. Gold is timed (timeToBeat, by
// es-race-laps, kept in assets/times_to_beat.txt); the other two are its share, by the levels' measured paces (Field::levelPace).
#include "Track.h"
#include "es/CarConfig.h"
#include <string>
#include <vector>

namespace race {

enum class Medal { None, Bronze, Silver, Gold };
const char* medalName(Medal);  // "GOLD"

struct TimesToBeat {
  float gold = 0;  // s; 0: none known
  float of(Medal) const;
  Medal earned(float best) const;  // best: 0 for none yet
  Medal next(float best) const;    // the easiest not yet earned; None with gold in hand
};

// the professional's time in the setup that suits the place: a flying lap, a stage from its start to its finish. 0: did not get round
float timeToBeat(const Track&, const es::CarConfig&, const std::string& preset);

// the file's lines, "track car seconds": the one for this car here, else none
TimesToBeat timesToBeat(const std::string& file, int track, const std::string& preset);

}  // namespace race
