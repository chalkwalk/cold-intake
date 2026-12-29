#pragma once
// Files the browser version does not hold from the start (tools/web-late: the cars' models, the other cars' sounds). web/race.html
// fetches them one by one while the game runs. Elsewhere every file is here.
#include <string>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace race {

// whether this one has come; if not, it is fetched next
inline bool fetched([[maybe_unused]] const std::string& path) {
#ifdef __EMSCRIPTEN__
  return EM_ASM_INT({ return Module.bring(UTF8ToString($0)) ? 1 : 0; }, path.c_str()) != 0;
#else
  return true;
#endif
}

}  // namespace race
