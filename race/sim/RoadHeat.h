#pragma once
// How warm the air and the road are at an hour of the day, for the tyres (TyreHeat). The day is Daylight's: 52 N in June.
//
// The road is a slab of asphalt whose surface takes the sun and gives heat to the air, the sky and the ground beneath: one dimension of
// conduction, run until each day repeats the last. Sun: 910 sin(h) - 30 W/m2 on level ground under a clear sky (Kasten & Czeplak 1980), and
// the share of it that scattered clouds let through, which is found so that the default hour has the 30 C the tyres were set up at.
// Air: 20 C at its warmest and 10.5 at its coldest, as June's averages in the south-east of England are (Met Office and Oxford, from
// June 2026's figures less their anomalies: 20.0 and 20.7, 10.3 and 11.1).
// Priors: asphalt's conductivity, heat capacity and darkness, the wind over it (typical values), and the snow stage's day.
#include "vehicle/TyreHeat.h"

namespace race {

AirAndRoad summerDay(float hour);                    // a dry June day; 0..24, and round again
inline AirAndRoad winterDay() { return {-3.f, -5.f}; }  // the snow stage's (its road is snow)
float sunShare();                                    // what the clouds let through (for the tests)

}  // namespace race
