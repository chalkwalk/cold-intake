#pragma once
// What a car's dials read up to (Hud.h draws them): round numbers past the redline, the top speed
// and the motors' power, with a labelled mark every `step` and a small one every `minor`.
namespace race {

struct DialScale { float lo = 0, hi = 0, step = 1, minor = 1; };

DialScale rpmScale(float redlineRpm);            // in thousands
DialScale speedScaleMph(float topSpeedMs);
DialScale speedScaleKmh(float topSpeedMs);
// a speed in what the player reads
constexpr float kMphPerMs = 2.23694f, kKmhPerMs = 3.6f;
inline DialScale speedScale(float topMs, bool kmh) { return kmh ? speedScaleKmh(topMs) : speedScaleMph(topMs); }
inline float speedRead(float ms, bool kmh) { return ms * (kmh ? kKmhPerMs : kMphPerMs); }
DialScale powerScaleKw(float peakW);             // an electric car's: below 0 is regeneration

}  // namespace race
