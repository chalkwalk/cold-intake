#pragma once
// What a co-driver reads out on a stage: every bend's side and how tight it is, what it does further
// round, the crests between, and how far it is to the next (DESIGN §16.44). Worked out from the road.
#include "Track.h"
#include <string>
#include <vector>

namespace race {

struct PaceNote {
  enum Kind { Bend, Hairpin, Crest, Jump, Obstacle, Finish } kind = Bend;
  float s = 0, end = 0;     // where along the road it begins and ends
  int side = 0;             // + left, - right
  int grade = 0;            // a bend: 1 the tightest .. 6 flat out or nearly
  float radius = 0, turn = 0;  // its tightest (m), and how far round in all (rad)
  bool tightens = false, opens = false, isLong = false;
  TrailPart part{};         // an Obstacle: a 4x4 course's (Track::trailParts)
  int gap = 0;              // m of road from its end to the next note, in tens (0: into it)
  std::string words() const;  // "left 4 long, tightens"
};

// 1-6 by radius. Co-drivers' scales differ and are their drivers' own; these bounds are this game's (priors), so that a
// grade is about 20 km/h: at 0.6 g, 40 km/h at 20 m, 60 at 47, 80 at 84, 100 at 131, 120 at 189
int paceGrade(float radius);
std::vector<PaceNote> paceNotes(const Track&);

// Which of them to read out: from the one the car is in or coming to
class CoDriver {
 public:
  explicit CoDriver(const Track&);
  const std::vector<PaceNote>& notes() const { return notes_; }
  // the first note not yet done with at s (notes().size() if none left)
  size_t next(float s) const;
  // read out by now: near enough at this speed
  static bool due(const PaceNote& n, float s, float speedMs) { return n.s - s < 60.f + 5.f * speedMs; }

 private:
  std::vector<PaceNote> notes_;
};

// What they say of a note, in the phrases the voice has (assets/codriver.voice): the note itself, and the distance after it
std::string spokenNote(const PaceNote&);
int spokenGap(int metres);  // the nearest they would say, below it (0: nothing)

// When they say it: the notes in turn, each as it falls due and once the last is said
class NoteReader {
 public:
  // the phrases to say now, at s and this speed (none most of the time); `talking`: still at the last ones
  std::vector<std::string> read(const CoDriver&, float s, float speedMs, bool talking);

 private:
  size_t next_ = 0, last_ = size_t(-1);  // (the last one said)
  float s_ = -1e9f;
};

}  // namespace race
