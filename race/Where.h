#pragma once
// Where the game's files are: a folder `data` beside the program (a download), else where they were when it was built.
#include <string>

namespace race {

inline std::string& assetDir() { static std::string d = ES_RACE_ASSET_DIR; return d; }
inline std::string& carDir() { static std::string d = ES_CAR_DIR; return d; }  // (car_<body>.glb)
inline std::string& presetDir() { static std::string d = ES_PRESET_DIR; return d; }

// base: the program's own folder, with the slash at its end (SDL_GetBasePath)
void findData(const char* base);

}  // namespace race
