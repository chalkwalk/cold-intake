#pragma once
// The roll cage a race number brings (hatch and rally car have theirs in their models): tubes fitted inside each cabin by measuring it.
#include "CarModel.h"
#include <map>
#include <string>

namespace race {

constexpr float kCageTube = 0.021f;  // m, its radius (rules for touring cars ask for 40 to 45 mm tube)

// as CarModel.h's parts; no vertices for a body that has no closed cabin to put one in, or has its own
CarPart makeRollCage(const std::map<std::string, CarPart>& car, const std::string& body);

}  // namespace race
