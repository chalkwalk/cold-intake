#pragma once
// The lamps a rally setup carries over the bonnet after dark (RaceCarSpec::lampPod): four round ones on a bar, two that throw far (spots,
// the inner pair) and two that spread (driving lamps). Placed on each body by measuring its bonnet.
#include "CarModel.h"
#include "vehicle/Math.h"
#include <map>
#include <string>
#include <vector>

namespace race {

struct LampPod {
  CarPart part;                  // as CarModel.h's parts; no vertices where there is no bonnet to carry one
  std::vector<V3> lamps;         // each lens's middle, in the model's frame
};
constexpr float kPodRadius = 0.09f;  // (a 7 inch lamp's, with its rim)

LampPod makeLampPod(const std::map<std::string, CarPart>& car, const std::string& body);

}  // namespace race
