#pragma once
// A registration for each car, in place of the one its model carries (libs/cars, common.sculta: platetext_m): several cars of one model on a
// stage had one number between them. The same characters, straight strokes 66 mm tall, eight places 48 mm apart. No GL here.
#include "CarModel.h"
#include <cstdint>
#include <string>
#include <vector>

namespace race {

// where a model has characters: each plate's middle, facing ahead (+1) or behind (-1), and a corner to take the material from
struct PlateText {
  struct At { V3 mid; float facing; };
  std::vector<At> at;
  std::vector<float> corner;
};
PlateText plateText(const CarPart& characters);

// "AK71 HLM": a British one of the present form (two letters for the place, two figures for the half year, three letters), out of the
// characters that have no curves. The same for the same key
std::string registration(uint32_t key);

// flat strokes in CarPart's vertex layout, on every plate the model has
std::vector<float> plateStrokes(const PlateText&, const std::string& characters);

}  // namespace race
