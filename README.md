# Cold Intake

A racing game in which every engine is worked out from its geometry. Nothing you hear is a recording: the firing order, the pipes, the silencers and
the turbo make the sound, and the car's physics drives them.

[![Watch the trailer on YouTube: muscle coupés racing on the speedway](docs/images/trailer.jpg)](https://youtu.be/4RURgQXLcxw)

- **Thirteen cars**, from a hot hatch to a V10 single-seater, an electric fastback and a short 4x4, each with its own engine, gearbox and physics.
- **Eleven places to drive**: four circuits and a speedway, three rally stages with a co-driver, three 4x4 courses.
- **Races** against drivers who have the same car and the same physics as you, and see only what you could.
- **Any hour, any weather**: rain that dries off in a line, fog, snow, headlamps, floodlights.
- **Damage**, tyre wear and heat, mud, sparks, and wipers that need using.
- No career, no upgrades, no accounts, no real makers' names.

It is new. It has been played on Linux, and in Chrome. It starts in Firefox, and the Windows program starts under Wine; it builds and passes its quick tests on
Windows and macOS. But **nobody has played it on those yet**.

## Play

In a browser: <https://intake.chalkwalkmusic.com> (about 70 MB).

On your own machine, where it runs faster: [download it](https://github.com/chalkwalk/cold-intake/releases) for Windows, a Mac with an Apple chip, or Linux (about 100 MB). Unpack it and
start `cold-intake`. Windows and macOS warn about it, because it isn't signed; the download's page says how to get past that.

Or build it:

    git clone --recurse-submodules https://github.com/chalkwalk/cold-intake
    cd cold-intake
    cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j4
    build/race/cold-intake

That fetches about 230 MB. Building takes some minutes, most of them the tests: `cmake --build build -j4 --target es-race` leaves those out.

You need a C++17 compiler, CMake 3.22, OpenGL 3.3, and on Linux [SDL's own packages](https://wiki.libsdl.org/SDL3/README-linux). A plain laptop's graphics
will do; the settings page has a lighter picture.

| | Keys | Gamepad |
|---|---|---|
| Steer, throttle, brake | arrows, or W A S D | stick, triggers |
| Gears | A up, Z down; with W A S D: E up, Q down (past neutral: reverse) | shoulder buttons |
| Handbrake | Space | bottom button |
| View; look back | C; hold B, or Tab | top button; hold the right stick in |
| Put the car back | R | Back |
| Pause | Esc | Start |

**Q** in the menu is quick play: an easy track, and a car that suits it. [The manual](website/docs/intro.md) has the rest.

## What it is made of

| | |
|---|---|
| [chalkwalk-enginesound](https://github.com/chalkwalk/chalkwalk-enginesound) (MIT) | the engines' sound; [try it alone](https://enginesound.chalkwalkmusic.com) |
| [chalkwalk-vehicle](https://github.com/chalkwalk/chalkwalk-vehicle) (MIT) | the cars' physics |
| [chalkwalk-cars](https://github.com/chalkwalk/chalkwalk-cars) (MIT) | the cars themselves: models and their sources |
| this repository (GPL-3.0) | everything else: tracks, drivers, weather, pictures |

`DESIGN.md` says how each part works and where its figures come from. `CONTRIBUTING.md` says how to help. `THIRDPARTY.md` credits what others made.

Built by ChalkWalk with Claude (Anthropic).
