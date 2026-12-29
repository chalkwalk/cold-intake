#pragma once
// Work done side by side where there are threads. The browser build has none (only the sound's own), and does it at once.
#include <thread>
#include <utility>
namespace race {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
class Worker {
 public:
  Worker() = default;
  template <class F, class... A> explicit Worker(F&& f, A&&... a) { f(std::forward<A>(a)...); }
  void join() {}
  bool joinable() const { return false; }
};
#else
using Worker = std::thread;
#endif
}  // namespace race
