#pragma once
// A car's badges: its maker's mark on the nose and the tail, and its model's name on the tail. Laid on the panel they stand on, as part of its mesh:
// they bend with it and go with it. No GL here.
#include "CarModel.h"
#include <map>
#include <string>
#include <vector>

namespace race {

struct Badge { std::string part; float x = 0, y = 0, z = 0, wide = 0, high = 0; bool letters = false; };  // where one was put (its middle, m)

// into `parts`, as loadCarModel gives them. A badge with no clear painted panel to stand on is left out
std::vector<Badge> addBadges(std::map<std::string, CarPart>& parts, const std::string& make, const std::string& model);

}  // namespace race
