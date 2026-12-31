#pragma once
// OpenGL 3.3 on the desktop, WebGL 2 in the browser: what the second lacks is made up here, so that the drawing code
// (Render.cpp) stays one.
#include <algorithm>
#include <map>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#define ES_WEB 1
constexpr GLenum kFloat3 = GL_RGBA16F;  // (three half floats cannot be drawn into there)
constexpr GLenum kFloat3Format = GL_RGBA;
inline void glMultiDrawArrays(GLenum mode, const GLint* first, const GLsizei* count, GLsizei n) {
  for (GLsizei i = 0; i < n; ++i) glDrawArrays(mode, first[i], count[i]);
}
inline void glDrawBuffer(GLenum b) { glDrawBuffers(1, &b); }
inline void glEnableSeamless() {}  // (always so there)
inline void glEnablePointSize(bool) {}
inline void glAlphaToOne(bool) {}  // (not there; what is drawn so is not blended)
#else
#if defined(_WIN32)
// Windows' own library stops at OpenGL 1.1: what came later is asked of the driver, once there is a context (GlLoad.cpp)
#include <SDL3/SDL_opengl.h>
// (names windows.h takes for itself)
#undef near
#undef far
#define ES_GL_LATER(X) \
  X(ActiveTexture, ACTIVETEXTURE) X(AttachShader, ATTACHSHADER) X(BindBuffer, BINDBUFFER) X(BindFramebuffer, BINDFRAMEBUFFER) \
  X(BindRenderbuffer, BINDRENDERBUFFER) X(BindVertexArray, BINDVERTEXARRAY) X(BlendFuncSeparate, BLENDFUNCSEPARATE) \
  X(BlitFramebuffer, BLITFRAMEBUFFER) X(BufferData, BUFFERDATA) X(BufferSubData, BUFFERSUBDATA) X(ClientWaitSync, CLIENTWAITSYNC) \
  X(CompileShader, COMPILESHADER) X(CreateProgram, CREATEPROGRAM) X(CreateShader, CREATESHADER) X(DeleteBuffers, DELETEBUFFERS) \
  X(DeleteFramebuffers, DELETEFRAMEBUFFERS) X(DeleteProgram, DELETEPROGRAM) X(DeleteRenderbuffers, DELETERENDERBUFFERS) \
  X(DeleteSync, DELETESYNC) X(DeleteVertexArrays, DELETEVERTEXARRAYS) X(DisableVertexAttribArray, DISABLEVERTEXATTRIBARRAY) \
  X(DrawArraysInstanced, DRAWARRAYSINSTANCED) X(DrawBuffers, DRAWBUFFERS) X(DrawElementsInstanced, DRAWELEMENTSINSTANCED) \
  X(EnableVertexAttribArray, ENABLEVERTEXATTRIBARRAY) X(FenceSync, FENCESYNC) X(FramebufferRenderbuffer, FRAMEBUFFERRENDERBUFFER) \
  X(FramebufferTexture2D, FRAMEBUFFERTEXTURE2D) X(FramebufferTextureLayer, FRAMEBUFFERTEXTURELAYER) X(GenBuffers, GENBUFFERS) \
  X(GenFramebuffers, GENFRAMEBUFFERS) X(GenQueries, GENQUERIES) X(GenRenderbuffers, GENRENDERBUFFERS) X(GenVertexArrays, GENVERTEXARRAYS) \
  X(GenerateMipmap, GENERATEMIPMAP) X(GetActiveUniform, GETACTIVEUNIFORM) X(GetProgramInfoLog, GETPROGRAMINFOLOG) \
  X(GetProgramiv, GETPROGRAMIV) X(GetQueryObjectui64v, GETQUERYOBJECTUI64V) X(GetShaderInfoLog, GETSHADERINFOLOG) X(GetShaderiv, GETSHADERIV) \
  X(GetUniformLocation, GETUNIFORMLOCATION) X(GetUniformfv, GETUNIFORMFV) X(GetUniformiv, GETUNIFORMIV) X(LinkProgram, LINKPROGRAM) \
  X(MultiDrawArrays, MULTIDRAWARRAYS) X(QueryCounter, QUERYCOUNTER) X(RenderbufferStorage, RENDERBUFFERSTORAGE) \
  X(RenderbufferStorageMultisample, RENDERBUFFERSTORAGEMULTISAMPLE) X(ShaderSource, SHADERSOURCE) \
  X(TexImage2DMultisample, TEXIMAGE2DMULTISAMPLE) X(TexImage3D, TEXIMAGE3D) X(TexSubImage3D, TEXSUBIMAGE3D) X(Uniform1f, UNIFORM1F) \
  X(Uniform1fv, UNIFORM1FV) X(Uniform1i, UNIFORM1I) X(Uniform2f, UNIFORM2F) X(Uniform2fv, UNIFORM2FV) X(Uniform3f, UNIFORM3F) \
  X(Uniform3fv, UNIFORM3FV) X(Uniform4f, UNIFORM4F) X(Uniform4fv, UNIFORM4FV) X(UniformMatrix3fv, UNIFORMMATRIX3FV) \
  X(UniformMatrix4fv, UNIFORMMATRIX4FV) X(UseProgram, USEPROGRAM) X(VertexAttrib1f, VERTEXATTRIB1F) X(VertexAttrib2f, VERTEXATTRIB2F) \
  X(VertexAttrib3f, VERTEXATTRIB3F) X(VertexAttrib4f, VERTEXATTRIB4F) X(VertexAttribDivisor, VERTEXATTRIBDIVISOR) \
  X(VertexAttribPointer, VERTEXATTRIBPOINTER)
namespace later {
#define ES_GL_ONE(name, NAME) extern PFNGL##NAME##PROC name;
ES_GL_LATER(ES_GL_ONE)
#undef ES_GL_ONE
}  // namespace later
#define glActiveTexture later::ActiveTexture
#define glAttachShader later::AttachShader
#define glBindBuffer later::BindBuffer
#define glBindFramebuffer later::BindFramebuffer
#define glBindRenderbuffer later::BindRenderbuffer
#define glBindVertexArray later::BindVertexArray
#define glBlendFuncSeparate later::BlendFuncSeparate
#define glBlitFramebuffer later::BlitFramebuffer
#define glBufferData later::BufferData
#define glBufferSubData later::BufferSubData
#define glClientWaitSync later::ClientWaitSync
#define glCompileShader later::CompileShader
#define glCreateProgram later::CreateProgram
#define glCreateShader later::CreateShader
#define glDeleteBuffers later::DeleteBuffers
#define glDeleteFramebuffers later::DeleteFramebuffers
#define glDeleteProgram later::DeleteProgram
#define glDeleteRenderbuffers later::DeleteRenderbuffers
#define glDeleteSync later::DeleteSync
#define glDeleteVertexArrays later::DeleteVertexArrays
#define glDisableVertexAttribArray later::DisableVertexAttribArray
#define glDrawArraysInstanced later::DrawArraysInstanced
#define glDrawBuffers later::DrawBuffers
#define glDrawElementsInstanced later::DrawElementsInstanced
#define glEnableVertexAttribArray later::EnableVertexAttribArray
#define glFenceSync later::FenceSync
#define glFramebufferRenderbuffer later::FramebufferRenderbuffer
#define glFramebufferTexture2D later::FramebufferTexture2D
#define glFramebufferTextureLayer later::FramebufferTextureLayer
#define glGenBuffers later::GenBuffers
#define glGenFramebuffers later::GenFramebuffers
#define glGenQueries later::GenQueries
#define glGenRenderbuffers later::GenRenderbuffers
#define glGenVertexArrays later::GenVertexArrays
#define glGenerateMipmap later::GenerateMipmap
#define glGetActiveUniform later::GetActiveUniform
#define glGetProgramInfoLog later::GetProgramInfoLog
#define glGetProgramiv later::GetProgramiv
#define glGetQueryObjectui64v later::GetQueryObjectui64v
#define glGetShaderInfoLog later::GetShaderInfoLog
#define glGetShaderiv later::GetShaderiv
#define glGetUniformLocation later::GetUniformLocation
#define glGetUniformfv later::GetUniformfv
#define glGetUniformiv later::GetUniformiv
#define glLinkProgram later::LinkProgram
#define glMultiDrawArrays later::MultiDrawArrays
#define glQueryCounter later::QueryCounter
#define glRenderbufferStorage later::RenderbufferStorage
#define glRenderbufferStorageMultisample later::RenderbufferStorageMultisample
#define glShaderSource later::ShaderSource
#define glTexImage2DMultisample later::TexImage2DMultisample
#define glTexImage3D later::TexImage3D
#define glTexSubImage3D later::TexSubImage3D
#define glUniform1f later::Uniform1f
#define glUniform1fv later::Uniform1fv
#define glUniform1i later::Uniform1i
#define glUniform2f later::Uniform2f
#define glUniform2fv later::Uniform2fv
#define glUniform3f later::Uniform3f
#define glUniform3fv later::Uniform3fv
#define glUniform4f later::Uniform4f
#define glUniform4fv later::Uniform4fv
#define glUniformMatrix3fv later::UniformMatrix3fv
#define glUniformMatrix4fv later::UniformMatrix4fv
#define glUseProgram later::UseProgram
#define glVertexAttrib1f later::VertexAttrib1f
#define glVertexAttrib2f later::VertexAttrib2f
#define glVertexAttrib3f later::VertexAttrib3f
#define glVertexAttrib4f later::VertexAttrib4f
#define glVertexAttribDivisor later::VertexAttribDivisor
#define glVertexAttribPointer later::VertexAttribPointer
#elif defined(__APPLE__)
#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/gl3.h>
#include <OpenGL/gl3ext.h>
#else
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#define ES_WEB 0
constexpr GLenum kFloat3 = GL_RGB16F;
constexpr GLenum kFloat3Format = GL_RGB;
inline void glEnableSeamless() { glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS); }
inline void glAlphaToOne(bool on) { if (on) glEnable(GL_SAMPLE_ALPHA_TO_ONE); else glDisable(GL_SAMPLE_ALPHA_TO_ONE); }
inline void glEnablePointSize(bool on) { if (on) glEnable(GL_PROGRAM_POINT_SIZE); else glDisable(GL_PROGRAM_POINT_SIZE); }
#endif
// after the context is made; false: the driver lacks one of them
#if defined(_WIN32)
bool loadGl();
#else
inline bool loadGl() { return true; }
#endif
// The settings one program was given, kept on this side: asking for them waits for the driver (in a browser for its
// graphics process), hundreds of times a frame.
struct UniformCopy {
  struct One { float f[16] = {}; int i = 0; bool set = false; };
  GLuint of = 0, now = 0;
  std::vector<One> kept;
  std::map<GLuint, std::vector<One>> sentTo;  // (each program its own: with one list for two, what the ground had was held back from the scenery)
  One* at(GLint l) {
    if (now != of || !of || l < 0) return nullptr;
    if (size_t(l) >= kept.size()) kept.resize(size_t(l) + 64);
    return &kept[size_t(l)];
  }
  void f(GLint l, int n, int count, const float* v) { if (l >= 0) for (int k = 0; k < count; ++k) if (One* o = at(l + k)) std::copy(v + k * n, v + (k + 1) * n, o->f); }
  void i(GLint l, int count, const int* v) { if (l >= 0) for (int k = 0; k < count; ++k) if (One* o = at(l + k)) o->i = v[k]; }
  // given to the program in use, those that changed since they were last
  template <class List> void copy(const List& list) {
    std::vector<One>& sent = sentTo[now];
    sent.resize(list.size());
    for (size_t k = 0; k < list.size(); ++k) {
      const auto& u = list[k];
      if (size_t(u.from) >= kept.size()) kept.resize(size_t(u.from) + 64);
      const One& o = kept[size_t(u.from)];
      One& was = sent[k];
      if (was.set && was.i == o.i && std::equal(o.f, o.f + 16, was.f)) continue;
      was = o;
      was.set = true;
      switch (u.type) {
        case GL_FLOAT: ::glUniform1fv(u.to, 1, o.f); break;
        case GL_FLOAT_VEC2: ::glUniform2fv(u.to, 1, o.f); break;
        case GL_FLOAT_VEC3: ::glUniform3fv(u.to, 1, o.f); break;
        case GL_FLOAT_VEC4: ::glUniform4fv(u.to, 1, o.f); break;
        case GL_FLOAT_MAT4: ::glUniformMatrix4fv(u.to, 1, GL_FALSE, o.f); break;
        default: ::glUniform1i(u.to, o.i);
      }
    }
  }
};
inline UniformCopy gUniforms;
namespace kept {
inline void useProgram(GLuint p) { gUniforms.now = p; ::glUseProgram(p); }
inline void uniform1i(GLint l, GLint a) { gUniforms.i(l, 1, &a); ::glUniform1i(l, a); }
inline void uniform1f(GLint l, float a) { gUniforms.f(l, 1, 1, &a); ::glUniform1f(l, a); }
inline void uniform2f(GLint l, float a, float b) { const float v[2] = {a, b}; gUniforms.f(l, 2, 1, v); ::glUniform2f(l, a, b); }
inline void uniform3f(GLint l, float a, float b, float c) { const float v[3] = {a, b, c}; gUniforms.f(l, 3, 1, v); ::glUniform3f(l, a, b, c); }
inline void uniform4f(GLint l, float a, float b, float c, float d) { const float v[4] = {a, b, c, d}; gUniforms.f(l, 4, 1, v); ::glUniform4f(l, a, b, c, d); }
inline void uniform1fv(GLint l, GLsizei n, const float* v) { gUniforms.f(l, 1, n, v); ::glUniform1fv(l, n, v); }
inline void uniform2fv(GLint l, GLsizei n, const float* v) { gUniforms.f(l, 2, n, v); ::glUniform2fv(l, n, v); }
inline void uniform3fv(GLint l, GLsizei n, const float* v) { gUniforms.f(l, 3, n, v); ::glUniform3fv(l, n, v); }
inline void uniform4fv(GLint l, GLsizei n, const float* v) { gUniforms.f(l, 4, n, v); ::glUniform4fv(l, n, v); }
inline void uniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const float* v) { gUniforms.f(l, 16, n, v); ::glUniformMatrix4fv(l, n, t, v); }
}  // namespace kept
#undef glUseProgram
#undef glUniform1i
#undef glUniform1f
#undef glUniform2f
#undef glUniform3f
#undef glUniform4f
#undef glUniform1fv
#undef glUniform2fv
#undef glUniform3fv
#undef glUniform4fv
#undef glUniformMatrix4fv
#define glUseProgram kept::useProgram
#define glUniform1i kept::uniform1i
#define glUniform1f kept::uniform1f
#define glUniform2f kept::uniform2f
#define glUniform3f kept::uniform3f
#define glUniform4f kept::uniform4f
#define glUniform1fv kept::uniform1fv
#define glUniform2fv kept::uniform2fv
#define glUniform3fv kept::uniform3fv
#define glUniform4fv kept::uniform4fv
#define glUniformMatrix4fv kept::uniformMatrix4fv
