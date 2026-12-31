#pragma once
// The invented car makers' marks (GOALS N4: none is a real one; looked for on 2026-12-31 and none found among car makers): convex shapes, their corners
// anticlockwise in a square from -1 to 1, y up. The badges on the cars (Badges.h) and the adverts (race/assets/make_signs.py) are both drawn from these.
#include <string>

namespace race {

struct BrandMark { const char* make; const char* shapes; };

inline constexpr BrandMark kBrandMarks[] = {
    {"Tavori", "0,1 -0.276,0.42 0.276,0.42; -0.351,0.26 -0.598,-0.26 0.598,-0.26 0.351,0.26; -0.674,-0.42 -0.95,-1 0.95,-1 0.674,-0.42"},
    {"Halden", "1,-0.2 0.866,0.3 0.52,0.1 0.6,-0.2; 0.866,0.3 0.5,0.666 0.3,0.32 0.52,0.1; 0.5,0.666 0,0.8 0,0.4 0.3,0.32; 0,0.8 -0.5,0.666 -0.3,0.32 0,0.4; -0.5,0.666 -0.866,0.3 -0.52,0.1 -0.3,0.32; -0.866,0.3 -1,-0.2 -0.6,-0.2 -0.52,0.1; -1,-0.38 -1,-0.62 1,-0.62 1,-0.38; -1,-0.78 -1,-1.02 1,-1.02 1,-0.78"},
    {"Merrow", "0,-0.1 -0.12,0.38 -1,0.95; 0,-0.1 -1,0.95 -0.72,0.02; 1,0.95 0.12,0.38 0,-0.1; 0.72,0.02 1,0.95 0,-0.1; 0,-0.22 -0.26,-1 0.26,-1"},
    {"Brannock", "1,0 0.5,0.866 0.31,0.537 0.62,0; 0.5,0.866 -0.5,0.866 -0.31,0.537 0.31,0.537; -0.5,0.866 -1,0 -0.62,0 -0.31,0.537; -1,0 -0.5,-0.866 -0.31,-0.537 -0.62,0; -0.5,-0.866 0.5,-0.866 0.31,-0.537 -0.31,-0.537; 0.5,-0.866 1,0 0.62,0 0.31,-0.537; 0.34,0 0.17,0.294 -0.17,0.294 -0.34,0 -0.17,-0.294 0.17,-0.294"},
    {"Veltari", "-1,0.9 -0.1,-1 0.14,-1 -0.42,0.9; 0.24,-0.78 1,0.9 0.66,0.9 0.12,-0.45"},
    {"Fennick", "-0.95,1 -0.72,-0.02 -0.14,0.36; 0.14,0.36 0.72,-0.02 0.95,1; 0,0.3 -0.66,-0.14 0,-1 0.66,-0.14"},
};

inline const BrandMark* brandMark(const std::string& make) {
  for (const BrandMark& b : kBrandMarks) if (make == b.make) return &b;
  return nullptr;
}

}  // namespace race
