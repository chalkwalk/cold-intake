#pragma once
// The guard a rally or off-road setup carries under its nose and engine (RaceCarSpec::plates): 6 mm of aluminium, shaped to each body's own underside.
#include "CarModel.h"
#include <map>
#include <string>

namespace race {

// no vertices for a car that has none to fit; axle: the front axle's place along the model (m)
CarPart makeSkidPlate(const std::map<std::string, CarPart>& car, const std::string& body, float axle);

}  // namespace race
