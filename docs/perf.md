# Performance

## 2026-12-18 — accurate tier, combustion layer only

Two machines, both with the graphics built into the processor: a laptop (Ryzen 9 5900HX, Vega 8) unless said otherwise, and "the PN50", a mini PC (Ryzen 7 4700U, Vega 7).
Short commit names (`cb2e59c`) before 2026-12-28 are of the private repository this one came from.

Machine: Ryzen 9 5900HX, quiet (load average 0.29; no model or build running).
Build: RelWithDebInfo (-O2), GCC 15, one thread, 2× network oversampling.
Command: `es-render --preset presets/P.json --drive drives/through_gears.json --cpu` (16 s of audio).

| Preset | Real-time factor | Block total (µs / 5333 budget) | Network | Combustion |
|---|---|---|---|---|
| i4_na | 22.7× | 233 | 177 | 51 |
| flat4_turbo_unequal | 28.0× | 189 | 134 | 51 |
| i6 | 20.9× | 254 | 178 | 71 |
| v6_60 | 14.6× | 364 | 289 | 70 |
| v8_crossplane | 12.3× | 433 | 338 | 89 |
| v8_flatplane | 16.2× | 327 | 232 | 90 |
| v12 | 12.4× | 429 | 299 | 124 |
| single | 57.6× | 91 | 64 | 22 |
| vtwin | 48.2× | 109 | 76 | 31 |

The worst case (cross-plane V8, V12) uses about 8% of one core. Multi-core
partitioning (DESIGN §3) is not needed for this layer; revisit when intake,
turbo, block and driveline are added.

## Browser build (2026-12-18)

- SDL3 3.2's Emscripten playback uses a `ScriptProcessorNode` (main thread;
  `SDL_emscriptenaudio.c`), so SDL is not used for sound on the web. The Synth runs
  in an Emscripten Wasm Audio Worklet instead (`app/AudioWeb.cpp`).
- Verified in headless Chrome (swiftshader): page cross-origin isolated, worklet
  started, meters update from the audio thread, idle at 868 rpm.
- Per-layer µs read 0 in the browser: the worklet scope has no high-resolution
  clock, so `steady_clock` is too coarse. Use the native build or `es-render --cpu`
  for cost numbers.

## After exhaust loss mechanisms (2026-12-18)

Junction losses, absorption and chamber bypasses (DESIGN §5.5) add series elements at
most junctions and a bypass pipe per wide element. `drives/through_gears.json`, load
average 0.96 (light): I4 14.1x, V8 cross-plane 7.7x (was 12.3x), V12 9.2x (was 12.4x).

## After the block and intake layers (2026-12-18)

`drives/through_gears.json`, load average 0.71 (light), µs per 256-sample block:

| preset | real time | total | network | combustion | block | intake |
|---|---|---|---|---|---|---|
| i4_na | 8.9x | 611 | 324 | 55 | 22 | 208 |
| v8_crossplane | 5.2x | 1027 | 612 | 98 | 29 | 285 |
| v12 | 5.3x | 994 | 460 | 137 | 38 | 358 |

The intake network runs in series with the exhaust on the audio thread. It is
independent of the exhaust within a sample, so it is the first candidate for a second
core (DESIGN §3) if headroom gets tight.

Turbo layer (same run conditions, load average 0.55): the turbo layer itself costs
6 µs per block when not fitted and 21 µs on `flat4_turbo_unequal` (9.3x real time).

## Crank speed ripple (2026-12-18)

`drives/through_gears.json`, load average 1.0 (light), µs per 256-sample block. The
crank torque (gas and reciprocating inertia per cylinder) adds 3 µs on the i4 and 9 µs
on the V12 to the combustion layer, with the volume's derivatives computed analytically
(finite differences over ±1° cost 26 and 74 µs).

| preset | real time | total | network | combustion |
|---|---|---|---|---|
| i4_na | 8.4x | 633 | 322 | 63 |
| v8_crossplane | 5.0x | 1067 | 615 | 114 |
| v12 | 5.0x | 1066 | 477 | 162 |

## Race renderer frame rate (2026-12-18)

`ES_FPS=10 ES_AUTODRIVE=1 SDL_VIDEO_DRIVER=offscreen es-race presets/v12.json` (vsync off,
`glFinish` each frame), Grand Prix circuit, full scenery (663k triangles), 1600×900, 4×
MSAA, Vega 8 (radeonsi, renoir), quiet machine: mean 8.2 ms (122 fps), median 8.2,
95th percentile 8.7, worst 9.7 ms. Headroom for 60 fps at about twice the pixels.

With the lobed broadleaf crowns (778k triangles on the Grand Prix circuit): mean 8.6 ms (117 fps), 95th percentile 9.0 ms, same conditions.

Scenery in the sun's shadow maps (2026-12-19), measured A/B in one sitting with a
browser and clangd running (load 0.9, so slower than above): mean 11.00 / 10.93 ms
with, 10.55 ms without (+0.4 ms); worst frame 24.7 against 22.9 ms, the near map's
re-render (all scenery, depth only) when the camera has moved 40 m.

Surface relief and stochastic tiling (2026-12-19): tarmac, grass, gravel and
kerbs sampled without a visible period, with bumps from each layer's height
(up to 8 taps a pixel on the tarmac, against 2). Same command, A/B in one
sitting, load 1.3 (a browser and clangd running): mean 9.86 and 10.10 ms with,
8.98 ms without (+1.0 ms); 95th percentile 10.4-10.8 against 9.6 ms.

Time of day, headlamps and floodlights (2026-12-19), same command, quiet machine:
13:30 mean 10.58 ms (95th 11.2), 23:30 with the floodlights 11.54 ms (95th 12.2).
The headlamps are evaluated by day too (~+0.5 ms on the earlier 10.0 ms).

Weather, water, oil and the car's key lights (2026-12-19), same command, quiet machine:
before the key lights (10cac69) 13:30 11.82 ms, 23:30 12.79 ms; with them and a raced-on
track 23:30 13.0-13.3 ms. The weather/water/oil shader code costs ~1.2 ms even dry (the
fragment shader's size on the Vega 8; not yet split or branched out): open.
Gentler night lighting (four faded key lights, two car shadow maps, sixteen reflected lamps):
13:30 11.50 ms; 23:30 13.14 ms dry, 14.07 ms raining (the keys fade out 40-70 m from the car;
without that fade 15.6 ms).
Uniform locations cached and the water's mean kept (not summed ~5x a frame): 13:30
11.08 ms, 23:30 12.64 ms dry, 13.84 ms raining. Of the rest of the day's rise since
10.6 ms, ~0.5 ms is the track shader's new tail (measured by cutting it out).
A race against 7 computer cars (2026-12-19, quiet machine, V12, 13:30): 14.7 ms against
11.3 ms alone; about 2 ms is their physics (each RaceCar with its EngineCore at 1 kHz;
drivers decide every 5 ms) and about 1.5 ms drawing them (beyond 25 m without interior,
suspension and brakes).
The forest stage (2026-12-19 evening, quiet machine, flat-four, autodrive from 1400 m):
14.9 ms; with the reflection cube round the car (two 128² faces a frame, scenery in 40 m
cells within ~80 m) 16.1 ms. Drawn whole, the scenery made it 21.3 ms.

Layered noise baked into a texture (2026-12-22; inline-six, 1600x900, normal quality, load 1.2, A/B in one sitting). A frame's stages are now timed on
the GPU whenever `ES_FPS` is set. The ground took 9.1 of 20 ms, and a third of that was the shader's four-octave noise, now one
read of a 2048x2048 texture (11 MB with its mips):

| case | before | after |
|---|---|---|
| alone, autodrive | 20.1 ms | 17.3 ms (57.7 fps) |
| race, 7 opponents | 24.4 ms | 21.6 ms (46.4 fps) |
| the same from the grid, the field ahead | 21.8 ms | 19.8 ms (50.5 fps) |
| the same race at 23:30 | 27.6 ms | 25.0 ms (40.1 fps) |
| forest stage from 1400 m | 22.5 ms | 21.6 ms (46.3 fps) |

What is left, in a race by day: ground 6.5 ms, the field 2.9, scenery 1.9-2.5, the reflection cube 1.7, the player's car 1.5, car shadows 1.1, sky 0.9.

Mirrors and night shading (2026-12-22, load about 1; race with 7 opponents, autodrive, inline-six):

| case | before | after |
|---|---|---|
| cockpit, 13:00 | 24.0 ms with mirrors at 512x192 | 23.4 ms (42.7 fps) at 512x192; not timed again at 384x144 |
| cockpit, 22:00 | 28.7 ms with mirrors at 512x192 | 24.9 ms (40.2 fps), mirrors 1.7 of it |
| outside, 23:30 | 25.0 ms | 23.2 ms (43.1 fps) |

Culling (2026-12-22, same settings): car parts and the track's triangles outside the view are not drawn (pictures identical). With the mirrors' cost split,
geometry was all of it (the same by day and night), so shadows were left on. Race, cockpit, inline-six:

| case | before | after |
|---|---|---|
| back of the grid, 22:00 | 24.3 ms (41.2 fps) | 23.1 ms (42.8-44.0 fps in three runs), mirrors 1.7 -> 1.3 |
| front of the grid, seven cars in the mirrors, 13:00 | 21.6 ms (46.3 fps) | 20.1 ms (49.2-50.7 fps in three runs), mirrors 3.0 -> 2.0 |

## Motion blur (2026-12-22)

i6, race of eight, normal quality, 1600x900, 6 s a run, one run each, load average 2-5
(frames a second without / with):

| view | day | night |
|---|---|---|
| chase | 46.9 / 43.2 | 44.2 / 41.5 |
| driver's seat, back of the grid | 44.7 / 40.5 | 41.9 / 37.9 |

On the GPU: 1.2 ms to resolve the depth, 0.7 ms for the two passes.

Later the same day, with cars smeared past their outlines and shadows kept sharp, and with
dirt on the player's car: the blur's passes 0.6-0.8 ms as before; the player's car 2.1 ms
caked in dirt, 1.8 ms clean. Another program was using the GPU in bursts, so only these stage
times hold: the frame rates, and a whole field dirty, are still to be measured.

## Dust plumes, and the forest race (2026-12-22)

flat4_turbo_unequal, Forest stage, race of eight, 32 s from the grid, normal quality, 13:00,
another program using one core and at times the GPU (load 2-8), one run each:

| view | no plumes | plumes | plumes on the GPU |
|---|---|---|---|
| chase | 36.5 fps | 33.1 | 1.0 ms |
| driver's seat | 33.1 | 32.8 | 0.7 ms (and ~0.3 in the mirrors) |

Those runs also counted waiting: the timer read each frame's figures at once, so the processor
and the GPU took turns. It now reads them four frames late, lets two frames queue, and gives each
stage's median and its processor time (`ES_FPS`).

**Then made faster, the same evening.** A wood is many leaves deep, and every leaf was lit before
the next covered it. The plants' depth is now drawn first (the same holes and soft edges), then
only what is seen is lit; and the plants go before the ground, which they hide much of. The
picture is the same (0.04 % of pixels differ visibly). Medians, race of eight, 13:00, normal:

| view | before | after | plants | ground |
|---|---|---|---|---|
| forest, chase | 22.2 ms GPU, 38.7 fps | 16.4 ms, 50.1 fps | 7.5 -> 4.0 ms | 6.5 -> 4.6 ms |
| forest, driver's seat | 21.1 ms, 42.6 fps | 17.0 ms, 52.5 fps | 5.9 -> 3.3 ms | 4.0 -> 2.3 ms |
| Grand Prix at night, driver's seat (i6) | 21.0 ms, 40.9 fps | 19.9 ms, 40.1 fps | 0.5 | 4.2 -> 3.8 |

(One run each, with other programs on the machine now and then: the fps are lower than a quiet
machine's, the GPU medians steadier.) `ES_NO_FIRST=1` and `ES_OLD_ORDER=1` give the old way.

With the stage's new ground (DESIGN §16.7), the same race on a quieter machine (load 2-3), one run
each: chase 16.4 ms GPU, 59.0 fps; driver's seat 17.5 ms, 57.9 fps; chase in the rain 15.4 ms,
64.1 fps. The ground's own share in the chase view: 4.6 -> 5.0 ms.

With solid trees and the thicket (DESIGN §16.8), the same race, one run each: chase 17.7 ms GPU, 54.9 fps;
driver's seat 17.9 ms, 55.2 fps.

The HUD's dials and timer (DESIGN §16.10), Grand Prix race of eight, chase, two runs each: 15.7 and 15.8 ms GPU with
it, 15.5 and 15.3 without; 60.8 and 59.4 fps against 62.4 and 62.6.

People beside the track (DESIGN §16.11), races of eight, GPU with and without them, one run each: forest chase 17.3 and
17.0 ms (55.7 and 56.8 fps); forest driver's seat at night 15.5 and 15.4; streets chase 20.4 and 20.1 (47.1 and 47.4 fps).

Car parks, gazebos and flags (DESIGN §16.12), races of eight, chase, two runs each in turn, **with another copy of the game running**
(so only the differences count): Grand Prix 16.6 and 17.0 ms GPU with, 15.6 and 15.7 without; forest 18.2 and 17.8 with, 17.7
and 19.3 without. To measure again on a quiet machine.

## In a browser, on one thread (2026-12-23)

`tools/browser-bench` times the same code natively and as WebAssembly under node (V8, as in Chrome; SIMD on, no threads). Ryzen 9 5900HX, load 6, two builds
running beside it: read the ratios, not the last digit. Means:

| | native | WebAssembly |
|---|---|---|
| full engine model, `i4_na`, a block of 256 samples (5.33 ms of sound) | 0.80 ms | 0.94 ms |
| full engine model, `v12` | 1.33 ms | 1.55 ms |
| cheap engine sound (`es/Direct.h`), either | 0.03 ms | 0.04 ms |
| seven other cars, with tyres and the way through the air | 0.22 ms | 0.29 ms |
| your own car's physics, a 60 fps frame | 0.15 ms | 0.19 ms |
| eight cars' physics and seven drivers, a frame | 1.33 ms | 1.60 ms |

A frame at 60 fps is 16.7 ms and holds 3.1 blocks. An eight-car race on one thread then spends on sound and physics:

- every car cheap: 1.0 + 1.6 = **2.6 ms**;
- your own by the full model: 3.8 to 5.7 + 1.6 = **5.4 to 7.3 ms** (four to twelve cylinders).

So the cheap sound makes an engine 25 to 40 times cheaper. On this machine even the full model fits; on one three times slower the cheap one leaves 9 ms a frame for
drawing and the full one next to nothing. Not measured: drawing in WebGL 2, and whether sound made on the drawing thread stays unbroken when a frame runs long (it
needs some 50 ms in hand). The cheap voice has the engine alone: your own car's cabin, gears and wind would come from the present layers, which are cheap already.

## The game in the browser (2026-12-24)

Chrome, headless, drawing on this machine's Vega 8 by ANGLE over OpenGL ES, 1600x813, motion blur off, quiet machine, ten seconds each. "Work" is the main thread's
own time in a frame (physics, drivers and the drawing calls; the sound is in the worklet).

| | fps | work, median / 95th |
|---|---|---|
| Grand Prix, eight cars, Normal | 48 (lowest second 44) | 8.1 / 10.3 ms |
| the same, Performance | 60 | 5.4 / 6.6 ms |
| Grand Prix, alone, from the cockpit | 48 | 5.8 / 9.0 ms |
| track 2, alone | 60 | 3.3 / 4.2 ms |
| track 3 (streets), eight cars, wet night | 40 | 6.9 / 7.6 ms |
| track 4, eight cars, v12 | 45 | 10.6 / 12.7 ms |

The native game at the same size the same morning: 68 fps alone, 58 with eight on the Grand Prix circuit (not held to the screen's 60). So the graphics processor sets
the rate, as natively, and half the thread is free. Loading takes 4 to 9 s from this machine's own disk; the files are 100 MB and the program 2.6.

What cost most was asking. ImGui saves and restores the state of OpenGL each frame, and each question (`getParameter`, `isProgram`) makes the browser wait until its
graphics process has caught up: 70 % of the thread. `web/race.html` answers from what was last set, and `race/Gl.h` keeps the uniforms the ground's program
copies: work fell from 21.8 to 8 ms a frame.

## The scenery's own program (2026-12-25)

The Harbour's street furniture, new blocks and parked cars had added 1 ms of GPU time, and a race of eight there on a wet night fell below the floor of 40 fps. Buildings
and cars shared one program, each paying for the other's hungriest path. `sceneProg_` now draws what stands beside the road, and the cars' program has lost the
buildings' parts. Every picture compared was the same to the last bit. Inline-six, 1600x900, normal, eight cars, medians of the GPU's time, two runs each (other
programs busy, load 20 to 30, so the frame rates scatter and the GPU's times are the ones to trust):

| | before | after | scenery | own car and field |
|---|---|---|---|---|
| Harbour, 13:00 | 21.7 ms | 19.6 ms (49 to 50 fps) | 5.7 -> 4.8 | 5.3 -> 4.2 |
| Harbour, 22:00, rain | 25.4 ms (39 fps) | 23.1 ms (42 to 43 fps when the processor was free) | 6.1 -> 4.2 | 6.4 -> 6.2 |

Winter stage at 22:00 before this, alone of its kind: dry 18.8 ms, snowing 19.7 ms.
A value that one program copies from another must still be in that other (`KEEP` in kFs); `tools/check-web-shaders` now fails if one is not.

## A race of eight on a quiet machine (2026-12-25, 06:50)

Inline-six, 1600x900, normal, 20 s from the grid, load 1.3 to 2.8 (no build or model; a browser open). One run each:

| | fps (mean) | median |
|---|---|---|
| Harbour, 13:00 | 47.1 | 21.4 ms |
| Harbour, 21:00, rain | 39.8 | 25.1 ms |
| Grand Prix, 13:00 | 48.1 | 21.3 ms |
| Grand Prix, 21:00, rain | 39.2 | 26.2 ms |
| Club, 13:00 | 54.3 | 20.0 ms |
| Speedway, 13:00 | 56.6 | 19.4 ms |

So a wet night with a full field lies just under the floor of 40. On the Grand Prix circuit the ground takes 9.9 ms of its 26 (8.9 by day in the rain).

The spectators took 1.0 ms, nearly all of it the 2,200 seated ones, drawn alike at any distance. Each corner is now worked out once (indices: the same picture to the last
bit, 0.15 ms less) and beyond 90 m they are 35 triangles instead of 58: 0.74 ms. The whole frame, 10 s, two runs each: 38.2 and 37.9 fps before, 38.7 and 38.6 after.

What stands beside a wet road is mirrored in it by 16 steps along each ray. A step where nothing reaches the ray now ends before its noise is worked out: the ground costs
0.65 ms less on the Grand Prix circuit (10.1 -> 9.5) and 0.3 to 0.5 on the Harbour, for the same picture (of five, four to the last bit and one with four bytes off by one).
Whole frames on that wet night scatter more than this between runs: 37.7 to 39.2 fps before and 38.4 to 38.5 after on the Grand Prix circuit, 36.6 to 39.3 and 39.4 to
40.1 on the Harbour. The floor of 40 is still not safely kept there.

## The wet ground, 2.8 ms less (2026-12-25)

Each part of the wet road was timed by leaving it out (Grand Prix circuit, eight cars, 22:00, rain; the ground 10.4 ms). The puddles, the rain's rings and splashes, the
cars' and the lamps' reflections: under 0.4 ms each. The mirroring of what stands round the road (`standing()`): 3.9 ms, and with one step along the ray instead of
sixteen still 2.4. The steps were not the cost. One call to `skyAmbient` after them was: with it the shader seems to need more registers than let the hardware
run as many pixels at once (inferred from the timings, not read from the compiler), and every pixel of the ground pays. Written out with its constants gathered up, the
same sum costs nothing to speak of. Pictures: five compared, at most 1,367 of 4.3 million bytes differ, by 7 of 255 at most.

| eight cars, 22:00, rain, 8 s, two runs each, alternating | before | after | ground |
|---|---|---|---|
| Grand Prix | 39.8, 39.8 fps | 45.1, 45.0 | 10.4 -> 7.6 ms |
| Harbour | 38.5, 38.6 | 42.9, 43.4 | 7.2 -> 5.2 ms |

Others, after: Downs 43.8, Club 47.5, speedway 45.2, Forest 44.5 (18 s), Harbour 42.0 (18 s). Blender was rendering on the processor (load 20 to 40), which now and
then cost a run its frame rate (the Harbour once 38.3, the Forest once 33.1); the graphics processor's own times held. `carsMirrored` met the same cliff earlier.

Repeated on a quiet machine (load 1.2 to 2.3, 2026-12-25 12:45), same race of eight at 22:00 in rain, 1600x900:

| Track | 20 s, twice | 60 s | 95th percentile frame, 20 s / 60 s |
|---|---|---|---|
| Harbour | 42.8, 42.9 fps | 49.3 fps | 27.1 / 27.7 ms |
| Forest | 45.4, 47.3 fps | 42.6 fps | 38.0 to 40.2 / 38.7 ms |

The mean keeps the floor of 40 in all six. The Forest's frames are uneven: its median is 20 to 21 ms, but one in twenty takes 38 ms or more.

**That was the timing, not the game** (2026-12-25): offscreen, the driver held a finished frame's commands back and sent two together, so a long wait and none took turns, on the grid with nothing moving too.
With a flush after each frame, as a window's swap does, the same race of eight in the Forest on a wet night: median 20.5 ms, 95th percentile 22.0 (27.2 in another run), against 31.9 and 41.9 without, taken in turn on a busy machine;
the means are the same within their scatter (45.3 and 48.7 fps against 41.1 and 49.2). `ES_FPS` flushes now. Older 95th percentiles in this file have the fault; the means do not.

## 2026-12-26, after the ground's light, the shadows' softer filter and the thin clouds
Graphics chip's own time a frame, 1600x900, normal quality (the chip shared with other work, which the frame rate shows and this does not): Grand Prix by day 17.3 to 18.3 ms, Forest 18.5 to 18.6, Harbour at night 21.6 (21.8 without the
ground's light on walls: no cost to be seen). With the chip free: the Grand Prix on a wet night with 7 opponents 41 fps (median 24.1 ms, 95th 25.1), the Quarry 44 (22.4, 23.8). And from a third round, the chip at 0-4% before each: Forest by day 53 and 54 fps (median 18.6 ms, 95th 19.6-21.1), Harbour at night 45 (22.4, 24.6), the Grand Prix by day 48 (19.5, 31.2).

## After the night's work (2026-12-26, 07:25)

Quiet machine (load 0.2 before the first), race of eight, normal quality, 1600x900, the first 12 s, one run each, at `95effc5`:

| track | car | hour | fps | median | 95th |
|---|---|---|---|---|---|
| Grand Prix | v8_crossplane | 14:00 dry | 50.6 | 19.5 ms | 21.5 |
| Harbour | i4_na | 14:00 dry | 47.5 | 20.6 | 23.2 |
| Speedway | v8_flatplane | 14:00 dry | 57.0 | 17.5 | 18.5 |
| Harbour | i4_na | 22:00 rain | 40.4 | 24.7 | 25.6 |
| Grand Prix | v8_crossplane | 22:00 rain | 41.3 | 23.9 | 25.7 |
| Forest | flat4_turbo_unequal, rally | 22:00 rain | 44.1 | 22.6 | 23.4 |

The longest frame of every such run (50 to 70 ms) is the timing's own first wait, not the game's. The Harbour on a wet night has no room left under the floor of 40.

## After the first blind rounds' work (2026-12-27)
Race of eight, normal quality, 1600x900, 14:00 dry, 7 or 8 s a run, old and new in turn on a quiet machine:

| track | `95effc5` | `af6113b` | with DESIGN §16.70 |
|---|---|---|---|
| Grand Prix, v8_crossplane | 52.3 fps | 41.8, 41.5 | 40.7, 41.0 |
| Forest, flat4_turbo_unequal | not run | 37.7, 37.4 | 36.0, 35.7 |

The machine is as it was (`95effc5` ran at 50.6 on 26 December). Between the first two, on the Grand Prix circuit: car shadows 0.5 -> 1.4 ms, reflections 1.8 -> 3.0, scenery 2.0 -> 2.7, the field 3.0 -> 4.5. The drivers in the cars are 0.9 ms of it
(`ES_NO_DRIVER=1`); the rest is spread over glass, paint, mirrors and buildings. In the Forest §16.70 costs 0.4 ms in foliage, 0.3 on the dusty car and 0.2 under the cars.
Detailed trees to 42 m instead of 60 saved nothing there: the cost is pixels, not triangles.

## Sealed cracks, glints, more parked cars (2026-12-27, later)

Race of eight, normal quality, 1600x900, 14:00, dry, old and new in turn: Grand Prix 40.7 and 41.0 fps (before: 41.4 and 41.1), Forest 36.6 (36.4). First tried with twice the cars and the cracks' noise looked up at every pixel, it cost 0.6 to 1.2 ms on the Grand Prix circuit.

## The enhanced pictures' details (2026-12-27, afternoon)

PN50 (`pn50-run`), race of eight, normal, 1600x900, 14:00, dry, 5 s a run, three runs each in turn, medians: Grand Prix 30.45 to 30.52 ms at `cb2e59c`, 30.58 to 30.78 with the olive needles, clumped trees, ribbed marks, trap, seams and pass's lines; Forest 32.60 to 32.75, then 32.93 to 32.95.
The ground's program written for its track (`uTrackKind`, `uCover` constant) took back the 1.4 to 2.3 ms that the snow road's lumps had cost every track. Umbrellas in rain: not timed.

Later the same day (snow's relief, grey treads, the crowd's light, tailpipes, the speedway's fence), PN50, the same race, three runs each in turn, medians, `e053c9f` against `8ca15d9`: Grand Prix 30.61 to 30.69 ms, then 30.51 to 30.63; speedway 29.69 to 29.75, then 29.64 to 29.82; Winter 31.03 to 31.12, then 31.31 to 31.43 (0.4 ms: the snow).

Rain by day with the cars' lamps in the road and their reflections spread (PN50, race of eight, `2c5c6c8` against the change, three runs each in turn, medians): Grand Prix 37.35 to 37.38 ms, then 38.51 to 38.78; Harbour 39.82 to 39.90, then 41.27 to 41.31. The 1.3 ms is the lamps' loop; the spread costs nothing measurable. Dry weather runs neither.

## Evening of 2026-12-27: grass, lamps, chipped paint, water on gravel, rain beads

PN50, race of eight, normal, 1600x900, 14:00, three runs each in turn, medians, `226abbf` against the evening's work: Downs dry 31.74 to 31.80 ms, then 32.02 to 32.09; Forest dry 33.46 to 33.56, then 34.02 to 34.15 (before the last two changes); Forest in rain 36.81 to 36.88, then 38.22 to 38.36 (the pools in the tracks, whose reflections are followed; over the whole wet road, not only the pools, it was 39.7).
Two things that cost more than they looked: contrast added in every look-up of the ground's scans took its dry program from 84 registers to 128, so 2 waves for 3, and 2 ms on every dry track (`AMD_DEBUG=stats,ps` shows them); and the road paint's chips, worked out over the whole grid and not only on its lines, 0.3 to 0.5 ms. The rain's beads on the cars' paint cannot be measured.

Same evening, this machine (one core busy with other work), race of eight at the Grand Prix, v8_crossplane, 14:00 dry, 9 s driven, that morning's build (09:21) and `fcd8500` in turn: 28.1 and 25.7 ms, then 26.7 and 24.6 (medians; 35 to 39 fps, then 37 to 40). The day's work paid for itself (car shadows 1.6 to 0.9 ms, reflections 3.5 to 2.6); there is no room under the floor of 40 here. Largest stages: ground 6.1 ms, the field 4.7, own car 3.0, scenery 2.7, reflections 2.4.
Trees' shade by degrees (a new near map each 25 m, not 40): 0.1 to 0.3 ms on the Moor, the longest frames no longer.
Dust lit through its depth, Forest dry, race of eight driven (flat4, 25 s, twice in turn): that stage 2.1 to 2.7 ms (medians); whole frames as that morning's build (09:21), 28.8 and 28.9 ms, then 29.0 and 29.0: 34 fps in both, under the floor. The bonnet's reflections from the driver's seat: 0.3 ms (Downs, roadster).

## Night of 2026-12-27: the photograph pairs

This machine (load 7 to 9 from other work, no other user of the iGPU), race of eight, flat4_turbo_unequal, 14:00 dry, 1600x900, 8 s, the evening's start (`95302fc^`) and `cd6fb70` in turn, twice each, medians: Grand Prix 30.0 and 30.7 ms, then 30.6 and 32.2; Forest 35.8 and 33.9, then 35.3 and 36.2. About 1 ms on average, near the scatter (the widest single pair, in the Forest, 2.3 ms); the means were spoilt by stalls. Browser alone: 35 fps at the Downs.
Films (`ES_VIDEO`): of 56 ms a frame ffmpeg's pipe takes 3 and the read-back 9; reading back through three pixel buffers, overlapped with the next frame, gave the same film no faster (240 frames: medians 17.3 and 17.2 s), so it was left out.

**A street's crowd, 2026-12-28** (Harbour, eight cars on the grid, 1600x900, normal; load 6 to 10): four to twelve people to a place at the fence in place of two to six.
Median frame, builds in turn, 18 runs each: about 31.6 ms before, 32.0 after. Runs of the new build froze for 0.6 to 1.0 s now and then (7 of 45, two of them told only by their mean), the old one's never, which looked like the crowd's doing.
In the last 36 runs, where it was logged, the only freeze came while another session's renderer had the GPU, and in the 34 without it there was none. **Before trusting a long frame, look for another
process on the GPU** (`pgrep`, or `renderD128` among `/proc/*/fd`), and note it for each run.

**The night of 2026-12-28, summed** (last evening's build `4002d3f^` and the night's work in turn, race of eight, 1600x900, normal, dry; load 8 to 11, the GPU to ourselves, 5 runs each, medians). Each step had
looked free, its cost lost in the browser's 26 to 38 fps; together they were not: Grand Prix 22.5 to 24.6 ms, Harbour 28.8 to 33.1, Downs 28.7 to 31.0, Forest 31.5 to 32.6. By stage, the ground was
1.5 to 1.7 ms of it on every circuit: one `smoothstep` on `vNrm` near the end of the shader took its dry program from 84 registers to 128, 2 waves for 3 (the same trap as above). A flag that was there already
did as well. The street's windows also looked the shadow up five times a pixel. After: Grand Prix 21.4 to 22.4, Harbour 28.0 to 29.4, Downs 28.8 to 30.7 (scattered: 27.7 to 31.0).
**Time a night's work against its start, natively, not only each step.**

**Graphics hang, 2026-12-28 03:22:27.** A run of `es-race` on the Harbour with `AMD_DEBUG=stats,ps` and `MESA_SHADER_CACHE_DISABLE=true` hung the GPU ("Illegal register access in command stream", kernel log), and
with a second hang by another program 23 s later the desktop session was lost. The cause is not known; the same settings had worked on the Grand Prix minutes before. Use them only when nobody has a desktop or a
render open, and run what draws as under a lock (`flock`), so that sessions take turns. A reset kills every program that is drawing: an "Aborted" may be another's hang. Look in `journalctl -k`.

Later the same night: the ground's daylight map, missing until then (DESIGN §16.70), costs 0.7 ms in the Forest (29.8 to 30.6 against 29.9 to 30.2 before it; the mirrored canyon in it nothing that shows), 0.2 at the Harbour.

At the end of that work (`5b42bd3`, same method): Grand Prix 21.4 to 22.7, Harbour 28.1 to 29.8 (scattered: 27.9 to 36.1), Forest 29.8 to 30.7. The Downs were not timed again.

At 06:55 (`93130ca`, 4 runs each, load 2, the GPU to ourselves, medians): Grand Prix 21.4 to 22.9, Downs 27.7 to 29.1, Harbour 27.8 to 30.0, Forest 29.9 to 30.8. After it a constant in the light map and the single-seater's gloves changed: Grand Prix 21.3 to 22.9, Harbour 27.9 to 29.8 (07:15).

## The cars' depth first, and plants cut to their leaves (2026-12-30)

This machine, quiet (load 1 to 2, nothing else drawing), race of eight driven, 1600x900, normal, 14:00 dry, `b604a4e` and the change in turn, median frames:
Forest (flat4_turbo_unequal, rally) 31.5 to 26.5 ms (32 to 38 fps); Grand Prix (i6) 28.9 to 25.3 (35 to 40); Downs (i4_na) 28.6 to 24.9 (35 to 40); Harbour (v8_crossplane) 32.3 to 28.4 (31 to 35).
The build of 2026-12-28 gave the Forest and the Grand Prix the same times as `b604a4e`: nothing recent had slowed them.

- Cars' solid parts, depth alone, before anything else (`Renderer::solidFirst`): 0.4 to 0.5 ms spent, about 2.4 back, half in the cars' own lighting, the rest in the trees and ground they hide.
- Other cars' corners gathered to 1.2 or 3 cm where that is under a pixel (`CoarseMesh.h`): 0.9 ms. Number plates are left as they are: their layers lie a hair apart, and one got a white rim.
- Plants' pictures on their leaves' outline and not a square (`CardOutline.h`), those on edge not drawn, each corner once: 1.2 ms in the Forest.
- Fine wear on paint not worked out where its size is under a pixel and its share is nothing: 0.2 ms.
- Not worth it: anisotropic filtering off (0.4 ms at most, and blurred), plants in another order, blades of grass drawn once, fewer reflections of plants, taking rain or cracks out of the cars' program (the driver then chose one wave for two, and it was slower).
- What is left in the Forest, ms: trees 6.7, ground 4.6, other cars 3.3, reflections 2.8, own car 2.0, shade 2.1, blur 1.8, resolve 1.5. Paint without any wear at all would give 1.4, surfaces without fine texture 0.6, distant trees left out 0.4: each changes the picture.

**A pass that draws only depth must leave out exactly what the later one does**: seats left out of far cars' colour, but not of their depth, were pale holes behind the glass. And the ground's shade looked at every depth it found, so
cars already in it darkened the road beside them twice (`drawNear` leaves their boxes out). Both came out only by comparing pictures with the build before, pixel by pixel, on a clock that is the same for both (`ES_BIN=... tools/race-shot`): do that for
any work on speed, from a television camera and in the snow as well as from behind.

## Tried and left out (2026-12-31)

- **The Harbour's solid walls without coverage from alpha**: no gain (PN50, 1600x900, three opponents, 14:00; scenery 6.5 ms at performance and 9.4 to 9.7 at normal, with and without). Without it for all scenery a frame was 1.1 ms quicker, but because the chain-link fences then hid what is behind them.
- **A whole lap** of the Grand Prix at performance, three opponents: 8,695 frames, median 12.2 ms, 95 in 100 under 17.7; one frame over 25 ms, two seconds after the start.
