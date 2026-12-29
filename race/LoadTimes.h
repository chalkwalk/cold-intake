#pragma once
// checks: ES_LOAD_TIMES=1 says how long each step of the start took
#include <chrono>
#include <cstdio>
#include <cstdlib>
#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace race {
inline void loaded(const char* what) {
  static const bool on = std::getenv("ES_LOAD_TIMES") != nullptr;
  static auto last = std::chrono::steady_clock::now();
  const auto now = std::chrono::steady_clock::now();
  if (on) std::printf("load %6.0f ms  %s\n", std::chrono::duration<double, std::milli>(now - last).count(), what);
  last = now;
#if defined(__EMSCRIPTEN__)
  // (kept in the browser, so that the page can say where a start that never ended had got to)
  EM_ASM({ if (Module.reached) Module.reached(UTF8ToString($0)); }, what);
#endif
}
}  // namespace race
