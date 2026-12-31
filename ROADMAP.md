# Roadmap

Open work only. Done work: `docs/COMPLETED.md`. The sound's: `libs/enginesound/ROADMAP.md`; the physics': `libs/vehicle/ROADMAP.md`.

## Scenery and surfaces, toward photographs (the owner, 2026-12-23)
"We are getting there with the car and sky, and lighting, but not so much for the rest of the scenery and surfaces." What gives it away, in order:
- [ ] Stills that pass for photographs (DESIGN §16.57), clear midday first (the circuits' buildings and the crowd are done, §16.58; the stand's back rows are still dark; the cabins too, §16.59, but for sun patches where they fall and light through a moonroof's tint): the other cars' outsides brought to the rally car's (done, 2026-12-26); from the first blind round (docs/COMPLETED.md): how much sky each place sees (done, §16.61; not yet: what a surface mirrors dimmed by it, and the lit ground's colour on a wall beyond the mean), paint and rims (done, §16.62), then baked occlusion that is finer (wheels and tyre walls done, §16.63), light passed on by direction (done, §16.64), pines and trunks (done, §16.65), tree crowns' own depth (done, §16.66), far trees drawn from many angles, more birches (done, §16.68), a gravel road's stones and edge (done, §16.67), lamps, mirrors, hands and tarmac (done, §16.68), a circuit's grass (done, §16.69); then a second round;
      then a blind round against photographs; then rain, then early and late.
- [ ] The third blind round (scored 2026-12-27): ours 7.5 to 9, mean 8.4 (8.0 the round before, 7.7 the first); every photograph and both generated pictures 10. Done: side windows (DESIGN §16.70, its end), glass over other cars, stripes that looked peeled off a door, the creases along the front of the muscle car's bonnet, the hatch's boot lid flicking up over its bumper, the pickup's tread standing out past its sidewalls, white lines whose wear stopped short of their edges, tyre walls that looked flat, half a shadow under a car on the grid, the hatch's bonnet, wings and windscreen foot not sitting together, grass detail ending at a line, lone trees like cut-outs, shopfronts lit from behind and their giant bricks, people on chairs and rugs. Race cars' scuffs and tape are in (no oil). Left:
- [ ] The second blind round's notes (DESIGN §16.70, "Not done"): kerbs' relief, the coupe's shape, more kinds of vehicle in the paddock.
- [ ] From the ten photograph pairs (generated, so no names or badges from them; compared 2026-12-27). In all ten the photograph has more fine detail (mean luminance step 1.2 to 2.3 times ours), deeper blacks (1st percentile 0.004 to 0.040, ours 0.016 to 0.084) and brighter lights (99th 0.83 to 0.95, ours 0.73 to 0.94). By how often it shows: people in twos and threes along the fences and tape; road cracks, repairs, layered tyre marks, a broken edge with litter; rain: sheen and lamp streaks on the road, puddles in the ruts, spray, beads on paint, mud up the sides; evening: shade far too dark and flat under the trees, paint with no reflections; dirt roads: stones and ruts, not smooth sand; cockpit: worn wood, leather gloves, knitted cuffs, dials with depth. Since done (DESIGN §16.70, its end): the people, the hill road's cracks and wheel lines, the golden road in evening shade. Left: a street's road in evening shade is half as bright as the photograph's (0.036 against 0.086); verges' ferns in shade; puddles in ruts; dials with depth under glass.
- [ ] From the third set, six pairs (compared 2026-12-28, DESIGN §16.70). Left: **people close up** (faces, hands and cloth still look like a game's: the furthest off of the six); the crowd in a stand is a third as bright as the photograph's (its light was looked into, no fault found); a street's concrete in shade is still darker and bluer (red 0.042, red/blue 0.69, against 0.106 and 1.26, after the road's own colour went into the light map); its fence's mesh is closer than the photograph's (no source for the size yet, looked for twice).
- [ ] The owner, 2026-12-27: view 01 of the twelve (race start, clear midday) "at very first glance, almost read as a photo", the first still to. Its car fills a fifth of the width, a quarter of it is open sky and 4 % is foliage. The same view in rain, and close cars at midday, did not. A guess to test in the next blind round: distance and sun hide what is weak (foliage, people, bare paint close up).
- [ ] Matched photographs (the owner's idea, 2026-12-27): real photographs of the same kind of car, copied in angle and distance with `ES_SHOT` (`tools/race-shot`), for a truer blind round. Begun. Rough matches only. The first pairs show: real side windows are dark, with a sun strip across the screen, where ours show bright seats; liveries of many stickers in all sizes, following the body's lines; tarmac darker, smoother and streaked along the way they drive, where ours is pale and speckled; plain grass behind, not boards; aerials. After the stills: how it looks in motion, for most photographs of racing are of moving cars. Then eight more, six of them in `photo-or-not-v3`: act on its scores and notes first.
- [ ] Wet road markings (the owner, 2026-12-28, seen on a real road: "even when the rest of the road doesn't show any reflections, the road markings might"; to be considered, not yet asked for). Ours change the
      road's colour only (`edge` in the ground's shader); wet, they have the tarmac's own shine and standing stones. Paint fills the road's texture, so a thin film covers it whole while the stones beside it still stand
      out. To do it: keep how much paint is left at a point, and in the wet step let it reach its mirror at a far smaller depth of water, flatter, with nothing standing out of it. No new texture. Most to be seen as rain
      starts, as it dries, and at night. Also wet paint's grip on the Harbour streets (a source is needed; the circuits' paint follows the FIA's figure already).
- [ ] Rain by day, 1.3 ms for the lamps' streaks (docs/perf.md): cheaper by leaving out lamps whose streak a pixel cannot see.
- [ ] Left from the twelve enhanced stills (compared 2026-12-27, DESIGN §16.70): the roadster's race number; the coupe's creases; boot pins, plate lamps and stickers in rear windows; clearer window glass; floodlight heads in pairs; creased banners; vans, cars and photographers beyond the fences; crowd-control barriers; scuffed and chipped paint.
- [ ] How it looks in motion (the owner: "once we get the stills up to par"). Begun 2026-12-27 (DESIGN §16.70, its end): film offscreen (`ES_VIDEO`, `ES_CAMERA=tv`, `ES_BLUR=1`), then compare each frame with its neighbours: a place that flips back and forth flickers (compare with a film at twice the size, shrunk), one that jumps and stays has popped. Looked at: 20 s each of the Grand Prix, Downs, Harbour, Forest, Pass, Moor. Rain, dusk, night and the roadster's cockpit 15 s each. Not yet: people and flags close by, the other cockpits, the other cars' suspension. For the owner: motion blur is on at normal and high since 2026-12-31, off at performance (1.5 to 2.5 ms).
- [ ] Rain and low sun, as closely as midday: a first look (2026-12-27) found little wrong; umbrellas are in. Ten new scenes with prompts, most of them rain and low sun, wait for the owner to have photographs made of them; the first twelve as they look now. Then a blind round.
- [ ] Frame rate on this machine: by day with eight cars the Forest is at about 38 fps and the Harbour at 35, under the floor of 40; the Grand Prix and the Downs are right at it (docs/perf.md, 2026-12-30, with what is left to take and what each would change in the picture).
- [ ] The ground's light on walls and trees (DESIGN §16.41) leaves out what headlamps and lit windows throw on it at night (floodlights are in).

## A game people want to play (the owner, 2026-12-28)
**Before going public** (the owner: "get key features in before going public"; which ones is the agent's choice): done 2026-12-28 (docs/COMPLETED.md, "A game people want to play").
Replays, times to beat and help for beginners: done the same day. Then: controls, hear the engine, photo mode.

Asked for by the owner:
- [ ] **Controls (G15).** Keys and a gamepad's buttons and axes can be set (2026-12-30, `race/sim/Bindings.h`), with a dead zone and a softer middle for its stick. Left: pictures of the device in use in the hints (they name its buttons), a mouse's buttons, and, on the same layer:
    - [ ] Mouse steering is in (2026-12-28); how far the hand moves for full lock, how soft it is about the middle and the self-centring (`MouseSteer.h`; the first and last are settings since 2026-12-31) are priors: the owner to drive with it, and say which should be the default.
    - [ ] Gamepad: anything can be put on it, checked with a pretend one only (`#b0=1` in `ES_PRESS`). Left: rumble from the tyres, kerbs and ABS, and somebody to try it (no hardware here).
    - [ ] Steering wheel and pedals: as SDL joysticks, with force feedback from the front tyres' own aligning torque. No hardware here: needs a tester. In a browser: axes only, no force.
    - [ ] Clutch: a key opens it (2026-12-28; the gearbox still works its own besides). Left: a pedal's axis, an H-pattern gate, stalling, a missed gear, bump starts; "automatic clutch" stays the default.

- [ ] Single-seaters racing: far fewer break each other (2026-12-30, docs/COMPLETED.md): none among equals in the dry, 11 % with quick ones coming through slow ones, 15 % in the rain. Left: in the rain, a complete lift in mid-corner spins them; behind a bodied car on the tightest circuit they can wait a minute to pass; `QuickPlay.h` still offers them in the dry only.

- [ ] Names for the cars are in (`race/sim/CarName.h`, made up by the agent): the owner to say which stay.
- [ ] A dare's link could carry the ghost of the lap to beat.
- [ ] Somebody to play it on Windows and on a Mac, then a page on itch.io (the owner's to make).
- [ ] Computer drivers' mistakes: how often and how late are priors but for the ends (HEART); a source on racing drivers would settle them.

For later (the owner: "consider for future"):

Not wanted (the owner, 2026-12-28): a cup of several races.

Also wanted, after those:
- [ ] Hear the engine: R revs it in the menu, which then says what makes its sound (2026-12-28). A telephone has a button for it. Left: a door to the sound lab.
- [ ] Photo mode is in (2026-12-28). Focus too (Z). Out of a replay too (F). Left: a picture larger than the window.

## The game
- [ ] Drift scoring: the computer's drifter to aim for the zones (DESIGN §16.26). Tried 2026-12-25 and taken out: bending the point they steer for toward each zone and clip
      (by 0.4, 0.7 and all of the way, four circuits, dry and wet) filled no more of them (0 to 19 % with it or without) and lost slides and the road. It needs a line planned through the zones, with its own speeds.
- [ ] Computer drivers: measured reaction times to a knock (priors now); sliding on gravel was
      tried and taken out. They crash in a rally setup on tarmac circuits: matters only if setups can be chosen for them.
- [ ] Damage: a measured level for a wing or a board landing (blows, scrapes, glass, landings and sliding pieces are in: DESIGN §6.11, §6.12); pieces striking a windscreen (they dent a nose: §17.12); a damaged engine's sound short of
      stopping; suspension, aero and engine thresholds to calibrate.
- [ ] Rally: grip as fresh snow falls (DESIGN §16.45, §16.48; searched again 2026-12-25: reports of the first car losing time, no figure by depth).
- [ ] 4x4 (DESIGN §16.46): races with drivers in the wrong car, and more than one way round an obstacle to pass on; measured levels for a ford's splash and for tyres on sand and mud (priors now); a source for a bog's yield stress; the engine speed at which water bends a rod.
- [ ] Physics priors to calibrate (A2): each body's mass split and CoM height, tyre coefficients, ride frequencies and damping, surface grip, aero, debris rates, LSD settings.
- [ ] Levels to calibrate: tyre squeal (1 Pa at 1 m, ~0.9 kHz) against a CC0 squeal; wind; the electric drivetrain. Kerbs and wet roads: levels above 27 m/s and by water depth; other cars' kerb tones.
- [ ] For the owner: a number seen from behind on the saloon?

## Browser version of the game (G8)
- [ ] **A subtle "phasey" sound** (the owner, 2026-12-28: the flat-plane V8; 12-29: another car too, in auto play, and never when revved in the menu, so not the exhaust alone). Cars of one model often ran within 0.2 % of each other's revs (70 to 95 % of the time), which beats slowly; each rival now turns 0.4 to 1.6 % apart. That this is what was heard is not shown. The round `phasey-race-v1` asks: two races, each as it was, with that, without echoes, and the car alone. Next: read it. Other candidates measured (ripple against the car alone): echoes 3.7 dB on Harbour, 0.2 to 1.4 elsewhere; the car's own two ears 2.0 dB from behind.
  - The V8's own dip, a separate matter: order 4 falls 20 dB round 5,000 rpm (333 Hz), from the X-pipe's bend of the two banks. A delay in one path (half a period is 1.5 ms, 0.7 m of hot pipe) would move it, not take it away. The model's X mixes both banks wholly; a real one in part. No figure found for how much; SAE 2017-01-1793 (paid) measures one. **Scored 12-29: 0 out of 10 for all eight clips, "I didn't hear it at all"**, those as it was before included: the clips don't hold what was heard, so nothing is settled. Wait for it to be heard again: which car, track and view.
- [ ] The game runs in the browser (docs/COMPLETED.md, "The game in the browser"). Left before others could use it: a smaller download still (31 MB before the first picture, 11 on a telephone; 9 of cars after it; the co-driver's voice, 2 MB, and the opponents' sounds, half a MB a car, come only when a stage or a race wants them); other browsers and machines than Chrome on this one (a phone: DESIGN §16.55, its frame rate not known yet); hosting with the isolation headers.
- [ ] The interface library's questions to WebGL are answered in `web/race.html`; if ImGui gains a way not to ask, drop that.

## Performance
- [ ] What each preset aims for, and what it reaches, is in docs/COMPLETED.md ("Three presets that differ"). Normal has the full look at full size and dips below 60. Left, in this order (tried and left out: docs/perf.md): the near scenery's shadow drawn over several frames; leaner shaders for performance, the largest job. New work on the ground's shader: time it, one line can cost 3 ms.
- [ ] Multi-core partitioning (per bank or per layer) only if a layered V12 no longer runs live; today a V12 is 12× real time on one core.
- [ ] Per-layer timings in the browser read 0 (no high-resolution clock in the worklet).

## Later
- [ ] Engine visual: WebGL cutaway of pistons and turbo (N6).
