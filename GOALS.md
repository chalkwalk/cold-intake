# Cold Intake -- Goals

> Accepted by the owner, 2026-12-19 (the project becomes a simulation
> racing game), replacing the version accepted 2026-12-18. The ids of the earlier goals
> are kept; G10 and N1 were rewritten.

## What it is, and who it is for

A simulation-oriented racing game whose cars sound like their engines because the sound
comes from a physical model of each engine: layout, cylinders, firing order, pipes,
muffler, turbo, driven by the car's physics. The engine model started the project and
remains its own lab (`es-app`) and the reference everything cheaper is judged against.

For people who like to drive and to listen: free, open, native and in a browser.

## Goals

### Sound

- **G1 -- Specified, not sampled.** Every car's sound, AI cars' included, comes from a
  specification and the driving state. No recorded engine audio in the output.
- **G2 -- Diverse and plausible.** Different engines (flat-4, inline-4, V6, cross-plane
  V8, ...) sound recognisably different, and each like a real engine of that kind.
- **G3 -- One pipeline drives everything.** The car's physics (throttle, brake, clutch,
  gear, crank, load, shaft and turbo speeds) drives every sound layer.
- **G4 -- The full model is a coupled resonator network.** Each source enters the network
  where it enters the car; pipes, chambers and casings are coupled. This is the reference.
- **G5 -- Listen to each layer three ways.** Solo through the network, muted, and in the mix.
- **G6 -- Accurate first, then cheap, layer by layer.** AI cars start with a simple
  synthesised stand-in (not derived from the full model). Then each layer of the full model
  gets a cheaper parameterised version (filtered and modulated sources whose parameters come
  from the engine's specification); one that blind rounds cannot tell from the full layer
  becomes the canonical layer, and blind rounds decide what else can go. When the result is
  good and cheap enough, it voices every car, the player's included.
- **G7 -- Measured against real engines, judged blind.** Free reference recordings with
  their engine state inferred, measured on the same analysis view, and blind A/B rounds.
- **G8 -- Drivable live.** The game native; the sound app native and in the browser; the
  game in the browser if G6 and the rest make it cheap enough.
- **G9 -- Cost is visible.** CPU per sound layer and per car, and GPU frame time, are
  measured and shown, so each trade is a number.

### Driving and racing

- **G10 -- Simulation driving physics.** Chassis, suspension, weight transfer, Pacejka
  tyres with temperature and wear, drivetrain and aero. Numbers come from published
  sources first; where there are none, a value set by feel is allowed and recorded as such
  (PRINCIPLES §2).
- **G11 -- Race against AI drivers.** Single races against an AI field: the same car in
  different colours or a mix of cars, on a grid with a standing start. Cars touch with
  their real masses (solid contact, no damage yet). AI drivers drive the same physics:
  a planned racing line and speed profile per car and circuit, and a skill model (how
  close to the ideal timing, steering and grip limit they drive, and how much that varies:
  some spin, some slide and hold it, some leave time on the table), plus how much space
  they keep and how readily they avoid contact. They act only on what a driver could see:
  a window mostly ahead, a little behind.
- **G12 -- Time trial with a reference lap.** As now, plus a perfect-driver lap for every
  car and circuit, which also checks the physics and sets a ghost to chase.
- **G13 -- Weather and track state.** Rain and a drying line, rubber laid down, oil on the
  track, each changing grip where it lies.
- **G14 -- Realistic look, one engine for many kinds of racing.** Physically based light
  and surfaces (milestone 3). Circuits, ovals, rally stages and street courses should fit
  the same engine; dirt and water on the cars are wanted, weighed against time and CPU/GPU.
- **G15 -- Controls.** Keyboard and mouse steering, tested by the owner. Gamepad and
  steering wheel (with force feedback) supported from the SDL documentation, untested by
  the owner (no hardware) until someone can. Mirrors in the cockpit view only; the chase
  view already shows more than a driver sees.

## Non-goals (could do, chooses not to)

- **N1 -- Career, upgrades and multiplayer.** No career mode, car upgrades or economy; no
  online or split-screen play. A human races an AI field.
- **N2 -- Tyre, road and wind noise in the sound app.** They mask what is calibrated
  there; they live in the game, each a layer that can be muted.
- **N3 -- (Retired 2026-12-21.)** Electric and hybrid drivetrains were excluded when the
  project was an ICE-only sound lab; with a full racing game they are now in scope,
  modelled physically (motor electromagnetic harmonics, inverter PWM, gear mesh — G1/A1)
  rather than via sampled audio.
- **N4 -- Matching a specific named car exactly**, and real car or circuit names, liveries
  or likenesses. Cars and circuits are original.
- **N5 -- Full 3D/CFD acoustics or aerodynamics.** 1D waveguides and lumped elements are
  the ceiling for the sound; aero is coefficients.
- **N6 -- An engine cutaway visual, for now.**

Later, on the roadmap rather than ruled out: damage, pit stops (fuel, tyres, repairs),
qualifying, championships, and large fields (many participants).

## Anti-goals (would make it worse even if asked)

- **A1 -- Sample playback or granular loops in the output**, for any car.
- **A2 -- Unexplained or unrecorded tuning.** A sound that works only because of a magic
  constant the specification can't explain; a physics value set by feel without being
  marked as such.
- **A3 -- Audio that glitches when the game is busy.** Sound runs on its own thread; a
  dropout is a bug, not a trade-off.
- **A4 -- AI that cheats.** No catch-up speed, extra grip, or
  knowledge a driver in that seat couldn't have; a slower AI is slower because it drives
  worse, not because it is held back.

## What the first racing release means

Time trial with the reference lap (G12); single races against an AI field with solid
contact (G11); tyre temperature and wear (G10); weather and track state (G13); keyboard
and mouse steering (G15); the player's car on the full sound model and AI cars on the
stand-in (G6).
