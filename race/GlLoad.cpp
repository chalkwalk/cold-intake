// The OpenGL functions Windows' own library lacks (Gl.h). Empty elsewhere.
#if defined(_WIN32)
#include "Gl.h"
#include <SDL3/SDL_video.h>
#include <cstdio>

namespace later {
#define ES_GL_ONE(name, NAME) PFNGL##NAME##PROC name = nullptr;
ES_GL_LATER(ES_GL_ONE)
#undef ES_GL_ONE
}  // namespace later

bool loadGl() {
  bool all = true;
#define ES_GL_ONE(name, NAME)                                                                   \
  later::name = reinterpret_cast<PFNGL##NAME##PROC>(SDL_GL_GetProcAddress("gl" #name));         \
  if (!later::name) { std::fprintf(stderr, "OpenGL: no gl" #name "\n"); all = false; }
  ES_GL_LATER(ES_GL_ONE)
#undef ES_GL_ONE
  return all;
}
#endif
