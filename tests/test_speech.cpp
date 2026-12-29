// The co-driver's voice: the phrases shipped (race/assets/codriver.voice), when they are said (NoteReader), and how they are played (es::Speech).
#include "PaceNotes.h"
#include "es/Speech.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include <string>
#include <vector>
using namespace race;

namespace {
const char* const kVoice = ES_SOURCE_DIR "/race/assets/codriver.voice";
float rms(const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += double(x[i]) * x[i]; return float(std::sqrt(e / double(b - a))); }
}  // namespace

TEST_CASE("every_note_on_every_stage_can_be_said") {
  es::SpeechPack pack;
  REQUIRE(pack.load(kVoice));
  CHECK(pack.find("into") >= 0);
  int notes = 0;
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    if (t.kind() != TrackKind::Rally) continue;
    for (const PaceNote& n : paceNotes(t)) {
      ++notes;
      INFO(Track::layoutName(k) << ": " << n.words());
      CHECK(pack.find(spokenNote(n)) >= 0);
      if (const int g = spokenGap(n.gap)) CHECK(pack.find(std::to_string(g)) >= 0);
    }
  }
  CHECK(notes > 100);
  CHECK_FALSE(es::SpeechPack().load(ES_SOURCE_DIR "/README.md"));
}

TEST_CASE("the_notes_are_read_in_order_and_in_time") {
  es::SpeechPack pack;
  REQUIRE(pack.load(kVoice));
  for (int k = 0; k < Track::layouts(); ++k) {
    const Track t = Track::layout(k);
    if (t.kind() != TrackKind::Rally) continue;
    const CoDriver c(t);
    NoteReader r;
    // at the pace of a good drive: 24 m/s on a stage, 3 on a 4x4 course
    const float v = t.trail() ? 3.f : 24.f, dt = 1.f / 60.f;
    float talking = 0.f, least = 1e9f;
    std::vector<std::string> said;
    size_t bends = 0;
    for (float s = 0.2f; s < t.finish(); s += v * dt) {
      talking = std::max(talking - dt, 0.f);
      const auto now = r.read(c, s, v, talking > 0.f);
      if (now.empty()) continue;
      const PaceNote& n = c.notes()[bends];
      CHECK(std::find(now.begin(), now.end(), spokenNote(n)) != now.end());  // (none left out, none twice)
      for (const auto& w : now) { talking += 0.1f + pack.seconds(pack.find(w)); said.push_back(w); if (w == spokenNote(n)) least = std::min(least, (n.s - s) / v - talking); }
      ++bends;
    }
    MESSAGE(std::string(Track::layoutName(k)) << ": " << bends << " of " << c.notes().size() << " notes, the latest said " << least << " s before its bend");
    CHECK(bends + 1 >= c.notes().size());
    CHECK(least > 0.5f);
  }
}

TEST_CASE("a_note_put_back_to_is_read_again") {
  int k = 0;
  while (Track::layout(k).kind() != TrackKind::Rally) ++k;
  const Track t = Track::layout(k);
  const CoDriver c(t);
  NoteReader r;
  const float s = c.notes()[3].s - 20.f;
  const auto first = r.read(c, s, 20.f, false);
  REQUIRE_FALSE(first.empty());
  r.read(c, s + 200.f, 20.f, false);
  CHECK(r.read(c, s, 20.f, false) == first);
}

TEST_CASE("phrases_are_played_one_after_another_and_can_be_hushed") {
  es::SpeechPack pack;
  REQUIRE(pack.load(kVoice));
  es::SpeechQueue q;
  es::Speech sp;
  sp.set(&pack, &q);
  const float fs = 48000.f;
  const int a = pack.find("left 4"), b = pack.find("100");
  auto run = [&](float seconds, float under) {
    std::vector<float> L(size_t(seconds * fs), under), R = L;
    for (size_t i = 0; i + 256 <= L.size(); i += 256) sp.add(&L[i], &R[i], 256, fs, 1.f);
    CHECK(L == R);
    return L;
  };
  CHECK(run(0.1f, 0.25f)[100] == 0.25f);  // (silent: the car's sound untouched)
  CHECK(q.say(a, 0.1f));
  CHECK(q.say(b, 0.1f));
  const float whole = 0.2f + pack.seconds(a) + pack.seconds(b);
  const auto x = run(whole + 0.3f, 0.f);
  CHECK(rms(x, 0, size_t(0.09f * fs)) < 1e-4f);
  CHECK(rms(x, size_t(0.12f * fs), size_t((0.1f + pack.seconds(a)) * fs)) > 0.03f);
  CHECK(rms(x, size_t((0.22f + pack.seconds(a)) * fs), size_t(whole * fs)) > 0.03f);
  CHECK(rms(x, size_t((whole + 0.05f) * fs), x.size() - 256) < 1e-4f);
  q.say(a, 0.f); q.say(b, 0.f);
  run(0.2f, 0.f);
  q.hush();
  const auto y = run(0.5f, 0.f);
  CHECK(rms(y, size_t(0.02f * fs), y.size() - 256) < 1e-4f);
  CHECK_FALSE(sp.speaking());
  for (unsigned i = 0; i < es::SpeechQueue::kRoom; ++i) CHECK(q.say(a, 0.f));
  CHECK_FALSE(q.say(a, 0.f));  // (full: told so)
}
