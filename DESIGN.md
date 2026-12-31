# Cold Intake -- Design

> Cited as DESIGN §N. "Prior": a value no source was found for, marked as such, to be replaced when one is. The section numbers are cited throughout the
> source, so they keep their first order; two libraries were split off with theirs:
> - **§1 to §12a, the sound**: `libs/enginesound/DESIGN.md`, same numbers.
> - **The car's physics**: `libs/vehicle/DESIGN.md`; each place below says which section.

## 16. The racing game: light, weather and the road (priors)

Sources first (PRINCIPLES §2); where none was found the value is a prior, marked in
the code and listed here so it can be replaced when one is.

- **Daylight** (`race/sim/Daylight`): solar position (52°N, June), Kasten–Young air mass,
  twilight illuminance from Bond & Henderson. Prior: the exposure's adaptation
  (lux^-0.75, capped at 10 000×; under cloud by day lux^-0.97, `overcastLift`, and the sky weighs as the sun does) and the dusk sky colours.
- **Number plate lamp** (2026-12-25): a rear plate is lit whenever the lamps are on. UN regulation 4 wants a white surface there to shine with at least 2.5 cd/m² at every point, some 8 lux: that at its foot, four times as much at its top, by the lamp (a prior).
- **Headlamps**: dipped beam after R112's cut-off and kink, and after dark the main beam with it (J dips): R112
  (6.3.3) asks 40,500 cd at the middle, half of it 2.5° to a side, an eighth at 5°, and allows 215,000; here 105,000.
  Light sent back by rough ground: fitted to worn asphalt measured under a car's headlamp (39, 19 and 12 mcd/m²/lx at
  83°, 87° and 89°; https://amper.ped.muni.cz/jenik/tmp/surf_headl.pdf), wet a quarter (COST 331: 0-10 for a dry 5-30).
  Priors: the beams' spread, the same curve for gravel and grass and for every camera, an albedo of 0.12 behind the
  fit, the eye's adaptation (1.5 lux dipped, 2.7 main). Lamps cast no shadows; other cars' lamps light nothing.
- **Night stage lamps** (`LampPod`): four over the bonnet of a car on the rally setup, after dark, on with the main beam (the owner); placed by measuring
  each body's bonnet, none on the open-wheeler. Two spots and two driving lamps, 455,000 and 140,000 cd each, from a maker's
  1 lux at 675 m and 374 m (Lazer Carbon-4, 32° and 60° of spread, 6,240 raw lumens: https://www.lazerlamps.com/eu/carbon-4-spot-gen3.html).
  Priors: the beams' shapes (within that light), aim half a degree down, the eye's adaptation. One source at their middle; they weigh nothing.
- **Floodlights** (`Floodlights`): priors: 800 lux mean on the tarmac (between sports-lighting
  codes' ~500 lux and televised night races), a 40° beam, a pole every ~60 m, a third of
  the light on vertical faces; the four key lights' fades (1.5× the fifth, shadows to 1.6×
  the third) and the keys' 40–70 m fade from the car are rendering choices.
- **Wet grip** (`Surface.h` wetGrip): range from Wong (table 1.3). Priors: the fall with
  speed (to 0.52 at 130 km/h), slicks', kerbs' and grass's wet factors.
- **Water** (`TrackWater`): steady film from Gallaway et al. (FHWA 1979); 2.5 % cross-fall
  (road practice). Priors: texture depth 0.8 mm (within asphalt's 0.5–1.5), runoff 60 s,
  evaporation 0.3 mm/h, a tyre's pass removing 8 % of the texture's water; rain 6 mm/h
  (moderate on the Met Office scale).
- **Look of water**: darkening after Lekner & Dorf; water's F0 0.02. Priors: darkening
  strengths, puddle placement, ring size and rate; overcast as the CIE overcast sky with a
  fifth of the clear-day light and 3 % of the sun; rain streaks of 2 mm drops at 6.5 m/s
  (Gunn & Kinzer) in a 36 m box (count a prior); spray rate and size.
- **Oil** (`Oil`): half grip on oil (TRL PPR073: 0.41 against ~0.8). Priors: cement dust
  restoring 0.8; raced-on grime up to 8 % of a film from 4 m off the line, doubled in the
  wet. **Racing line** (`RacingLine`): least curvature within 1 m of the edges (§16.9).
- **Cross-section** (`Track::section`): circuits fall 2 % either side of a crown on the
  straights and are banked in corners in proportion to curvature, up to 5 % (Grand Prix),
  9 % (Downs) and 4 % (Club); streets keep a 2.5 % crown. Circuit rules ask for 1.5-3 % on
  straights and at most 10 % in corners, none of it adverse (FIA Appendix O, 7.5, read in a
  forum's copy). Which circuit has how much, and the 150 m radius of full banking, are priors.
- **Speedway** (`Track.cpp` Speedway): 4 km, 31 degrees in the turns, 18 in the tri-oval, 3
  on the back straight, 12 m wide, as published for the largest superspeedways. The shape,
  the turns' 290 m radius and the 80-120 m spirals are this game's own. Past the apron the
  infield evens out to one level, 0.65 m below the road's inner edge (a prior), all round.
- **Ground drawn and ground driven on** (`Terrain`): the coarse grid beyond the track is kept at
  least 4 cm under what a car can stand on, as far as the walls, by lowering a cell's corners
  each by its share (`test_race_ground`). What spans the road (`spansRoad`) is level, set from
  the highest part of the road under it, each leg reaching its own ground.
- **The ground casts shadows**: the road with its banking, the walls and the ground are drawn
  into the sun's two scenery maps, the ground three texels lower than it is so that it does not
  shade itself. Floodlights still cast only the car's shadow.
- **Banking and the car** (`RaceCar::cornerAccel`): the steering limit, stability control and
  the computer driver allow for the load a banking, dip or crest puts on the tyres and the
  slope's own share of the turn. The driver's plan lowers the tyres' friction with that load.
- **Standing tyres** stick: a 1.2e5 N/m tread spring (car tyres' lateral stiffness is 1-2e5)
  up to the grip, below 1 m/s. Before, a car parked across a slope crept down it.
- **Roughness** (`Track::roughness`): ISO 8608's spectrum from filtered white noise, two half-
  alike wheel tracks, bridged over 0.25 m. Priors: Gd(n0) 8-16e-6 m3 on circuits (class A),
  32e-6 on streets, 160e-6 on the stage (class C is centred on 256e-6).
- **Stage contours** (`Track::layout`): five crests 0.6-1.0 m high in 28 m on its straightest
  stretches, a hollow where cars land, ditches 0.45 m deep beside 38 % of the road, wheel ruts
  up to 45 mm where the picture shows them, 10 mm washboard at 0.75 m pitch before tight
  bends; 3.5 % crown, 6 % banking. All sizes are priors. The computer driver takes a crest at
  up to 1.5 times the speed that leaves the ground (a prior).
- **Gravel road** (`Surface.h` Dirt, the Forest stage): priors: 0.62 of dry asphalt's
  grip (road-friction tables give dry gravel 0.5–0.7), rolling resistance 0.025, wet 0.8.
  The stage's road is 7.5 m with a 1.5 m verge and the first trees 3 m beyond it (solid: §16.8), on a hillside of ±30 m with crests.
- **Gravel traps** (`Surface.h` Bonded, `Track::kBonded`): the bed is plain, with thin broken ridges in places
  (picture only) and swells up to 11 cm from the mean, which the car feels. Its first stretch is glued with resin so that cars
  running wide do not drag stones on to the road, as at Zandvoort in 2022 (a one-metre strip; "slippery and bumpy"; its
  roughness still slows cars: autosport.com, racefans.net). Here it reaches 3.6 m from the tarmac, three kerbs'
  width, kerb or none (the owner's estimate). Priors, no measurement found: grip 0.70 (loose 0.45, kerb 0.85), rolling
  resistance 0.03, wet 0.65, no ploughing. Its sound: the loose bed's rumble below 1 kHz without the stones' clicks, and
  2-3 dB less than tarmac above 2 kHz. A slide on it scrubs but does not squeal.
- **Loose surfaces** (`Surface.h` loose, `Tyre.h` onSurface): on gravel, grass or dirt
  the tread ploughs the surface, so the force peaks at more slip and falls little past
  it (Wong, Theory of Ground Vehicles, ch. 1-2). Priors: the peak's slip stretched by
  1 + 1.5·loose, the shape factor taken toward a flat curve; loose 1 for a gravel trap,
  0.4 for the graded stage road, 0.3 for grass. Past the peak the force turns to point straight
  against the slide (Pacejka 3rd ed., 4.3.2), over a span that is a prior. What a soft surface
  adds to rolling resistance pushes on the car, not as a brake on the wheel. Road ABS keeps its
  tarmac threshold (why it lengthens stops on gravel, by 27% in NHTSA's tests, 7-9% here); traction control and the steering limit follow
  the surface. The computer driver switches stability control off on a stage, leaves
  more room to the edge and plans 1 − loose of its braking there (priors).

### 16.1 The picture (2026-12-21)

- **Sky**: by day worked out from the air's scattering (`SkyTable`, §16.57), as radiance in the scene's own unit
  (1 = 37.9 kcd/m²: the noon sun square on gives 0.85, which is daylightAt's 101 klux over π), so sky, haze,
  reflections and the light on matte surfaces agree with no factor between them. Dusk colours stay priors. Clouds: §16.54.
- **White balance**: fixed at the noon sun and sky (`ES_WB`), so grey tarmac is grey at noon
  and evenings stay warm.
- **Ground tiling and light**: each scan is laid in hexagonal patches, each at its own offset and
  angle, blended by height (Mikkelsen, "Practical Real-Time Hex-Tiling", JCGT 2022); the packer divides out each scan's
  broad blotches and swells, which are what the eye finds repeating. The scans' own maps light them:
  normals, roughness through a GGX lobe and Karis's fitted environment term, occlusion on the sky's
  light and, by the sun's height, on the sun's (Chan 2018). Metalness is 0 throughout (stone, soil,
  bitumen, leaves), so there is no map for it.
- **Tarmac far off**: past ~10 m the stones are smaller than a pixel, and what is left on a real track runs along
  it: paver passes of differing shade, worn and stained bands, old tyre marks, the darkened groove. All are drawn
  along the road, and the noise they use is filtered anisotropically. Tone across a straight varies 4.5 % (was
  2.2 %; one photograph of Pocono, 3-9 %). Strengths, marks and their spacing are priors. Grass keeps lusher, thinner and
  dried patches far off, and clumps where the drawn tufts end; the stage's road has its ruts and gravel its swells.
  The stage's verges take the same turf; its road has pale and stony streaks, loose drifts and damp ground, and the wood's floor drifts of needles and
  moss. In rain the plants darken too (tufts 0.72, leaves 0.84, bark 0.62), and turf 0.74 where bare soil takes 0.62: all priors.
- **Ground and plants** are CC0 scans (`race/assets/textures/SOURCES.md`): `make_ground.py`
  keeps each surface's mean colour where the light was set for it and levels each normal map;
  `make_plants.py` renders scanned plant models to cut-out cards with Blender. Card proportions
  in `initFoliage` are the pictures' own.
- **What is drawn**: `pickFoliage` lists the plants in view, nearest first, trees past
  `Quality::hero` as crossed pictures alone; the verges' grass grows in 6 m cells round the eye.
  It is mown to about 6 cm (the turf trials of Lee et al., Kansas State, 2011, cut at 3.8 and 7.6), long in the half metre along a barrier; it
  takes the tone of the ground it stands in (`toneV` in the shader repeats `turfTone`), its stems in shade. The ground itself has clumps a hand
  to a pace wide, mown passes 1.9 m wide that change with the way you look, and bare soil where wheels drop off the road: widths and strengths are priors.
- **Quality** (`Render.h` `qualities()`, V in the menu): the owner's rule is 40 fps as normal's
  floor on the reference machine, performance for 60 where normal gives 40, high allowed down
  to 25. Measured at 1600x900 at the start line, cars driving (Grand Prix / Forest): performance
  76 / 62 fps, normal 56 / 45, high 41 / 34. The scene has its own 4x buffer at the quality's share of
  the window; the HUD is drawn over it at full size.

### 16.2 Mirrors (`race/sim/Mirror`, 2026-12-22)
From the driver's seat the mirrors show what is behind. Each glass is turned so that its normal halves the angle between the driver's eye and the view
it is set for (the law of reflection), and the picture is looked up along each pixel's own reflected ray, so moving the head changes the view as it
should. The interior mirror is flat; the door mirrors are convex. The scene behind is drawn small (384x144) from the glass, one mirror a frame in turn (all of them
at high quality). Priors: the door mirrors' 1.4 m radius (a search for the regulation's figure found none), how they are set (7 degrees outwards, 1 down),
the glass's reflectance (0.9). Left out: the rear window's frame and the cabin in the interior mirror, followers' headlamp
glare. A hard blow beside a door mirror takes it off (`Damage::mirrorOff`; 8 cm of crush, a prior). `ES_GRID=n` starts the player from place n on the grid, to have cars behind.
The single-seater's are set by its own bodywork instead (the owner, 2026-12-22): the rear tyre's top a quarter of the way up the visible glass, the engine
cover just caught at the inner edge; its housings stand higher, further in and turned to the driver, to be inside the picture.
What is out of view is not drawn, in the mirrors and everywhere else: car parts by their bounding spheres, the track by the 512 triangles. A mirror also
leaves out parts too fine for its picture on cars over 20 m off.

### 16.3 Racing liveries (`race/sim/Livery`, 2026-12-22)
In a race every car has a number of its own and a livery settled by the number and its paint: one of six arrangements of coloured bands, a number plate on
the doors, roof and tail (`kTails`: its place there by body; the single-seater's hangs between its rear wing's pylons, a part drawn only with a number), and sponsors' names. All of it is invented (GOALS N4); the names were not looked up in any trade mark register. The bands are worked out in the shader
from the place on the car, so they meet across panels; the rest is a 2048x2048 picture a car, painted on the CPU from a sheet of glyphs
(`race/assets/make_livery.py`), its places taken from the model's own panels. The menu's N shows liveries in races, always, as the number alone (no bands or names) or never, B changes the player's number.
A glass roof has no number on it. Checks: `ES_LIVERY=0|1|2|3`, `ES_NUMBER=n`. The arrangements, colours and sizes are priors (from the look of race photographs).

Behind the bonnet's rear edge the arrowheads stop at the top of the doors, so none climbs a
pillar; the muscle car's sit 15 cm further forward, clear of its windscreen (the owner,
2026-12-22), and its own white stripes, inlaid in the model, take the body's colour under a
livery. While driving, N switches liveries off and on.

### 16.4 Motion blur (`race/Render.cpp`, 2026-12-22)

After the frame is resolved, one pass works out from the depth how far each pixel moved
across the picture while the shutter was open, and a second averages eight samples along
that path. The world moves with the eye; each car, the nearest eight, moves with its own
body, so the car being followed stays sharp while the road streams past it; the wheels of
cars within 40 m are turned about their hubs as well. The shutter is 1/60 s whatever the
frame rate (a prior: a 180 degree shutter at 30 pictures a second); a wheel's turn is held
to 72 degrees, the gap between five spokes, and a pixel's path to 6% of the picture. A
change of camera or a car put back on the track is not blurred. A car that moves across the
picture is smeared past its own outline too. The cars' shadows go with the cars, not the
road: the ground is smeared as if they were not there (the scene's alpha keeps how far they
darken it) and each pixel's own shade put back, so a shadow keeps a sharp edge even under a car
rushing past. Not blurred on their own movement: loose parts, plants, smoke and what the
mirrors show. X switches it, in the menu
and while driving; off by default, because it costs 1.5-2.5 ms (docs/perf.md).

### 16.5 Dirt on the cars (`race/sim/CarDirt.h`, 2026-12-22)

In `libs/vehicle/DESIGN.md`, §11.

### 16.6 Dust plumes (`race/sim/DustPlume`, 2026-12-22)

Every car within 300 m raises a cloud off a dry loose road: a soft puff each 0.85 m of
road, as wide as the car's tail, rolled up by its wake, spreading, thinning and drifting on a
light breeze for 4.5-8 s. Its thickness is in proportion to the car's speed and mass, and its
size to the car's height, as dust and wakes were measured on unpaved roads (Gillies et al.
2005). A wet road raises none; a gravel trap 0.6 of the stage's road, turf 0.06, rising to 0.4 as a tyre slides on it (priors).
Priors: how thick it is to the eye, how it spreads and drifts, its life (real dust hangs for
minutes), its colour, the breeze. The puffs are lit by the sun where the scenery's shadow
lets it, brighter looking toward it, and fade into the ground; the mirrors show them. For
the picture only: the computer drivers are not blinded by it. The stones and small puffs off
the tyres (`Debris`) are still the player's car's alone. `ES_NO_DUST=1` leaves the plumes out.

**Tyre smoke** (2026-12-23) is the same cloud, paler: any car's tyre sliding on a sealed road smokes once it turns more than 22 kW into heat (its force times its sliding speed),
thicker with the power, none in the wet. The threshold is a prior, set above what a tyre loses at its cornering limit (about 15 kW at 30 m/s), so that racing alone
seldom raises any: 1-2% of the time for a pro in a petrol car, 11% in the electric one, almost never for a novice. How it spreads, rises and thins are priors too.

### 16.7 The stage's edge, and mud (`Track::roadEdge`, `Surface.h` stageGround, 2026-12-22)

Nobody builds a forest road's edge, so the stage has no line where the road stops. It wanders
between 3.35 and 4.9 m from the middle: worn wider on the inside of bends where cars cut, grown over
elsewhere, held in by a ditch. Across it gravel turns to grass over about 0.8 m, in patches, and
each tyre gets the blend of the two for its grip, rolling resistance, ploughing and looseness. The
picture and the physics use the same edge; the raggedness finer than about half a metre is each
one's own. The computer drivers' line keeps in from where the road really ends.

**Rain** softens the ground over minutes (`Game::soak`, 4 min; firms up over 30) as well as wetting
it (`wetGrip`, 0.80 on the road, as before). Soft places turn to mud: most in the gutter just past the edge
and in the ditch's bottom, some in the two ruts, none on the packed road between. The worst mud
keeps 0.7 of the wet road's grip and has 11 % rolling resistance, between the 8 % (soft rutted dirt,
100 mm deep) and 14 % (200 mm) of
[Caterpillar's table](https://www.cat.com/en_US/articles/ci-articles/rolling-resistance-factors.html),
whose 2.5 % for a firm maintained road is the stage's own dry figure. Dry, the same places hold
loose stones. Priors: mud's grip and ploughing drag, every width, how fast it softens, how the edge wanders. Not modelled:
ruts that deepen as cars pass, water that slows the car more in a puddle than beside it.

### 16.8 Trees that stop a car (`Scenery` forestTrees, `RaceCar` obstacles, 2026-12-22)

The stage's barrier stood at the first trees, 8 m from the road's middle, unseen. It is now 26 m out,
and what stops a car is the trunks: every tree drawn within reach of the road is solid, at the place
and thickness drawn. Past the bank the car drives on the forest's own ground (blended in over 12 m, with 12 cm
of unevenness). Before the barrier comes a thicket, two staggered rows of young firs 2.4 m apart, so
that the wood closes by itself and the barrier is not met: of 80 cars sent off at 22 m/s with the
throttle held, the furthest got 24.2 m.

A trunk is an upright post against the car's outline. The car's nose gives as in §17: its stiffness is
Campbell's crush slope (0.057 m per m/s) as a spring, and it hardly springs back. 14 m/s square into a
trunk crushes 0.49 m. Priors: trunk sizes, friction 0.3, the damping, the thicket's spacing.
Not modelled: trees that bend or snap (no energy figures we could confirm), branches, shrubs and
fallen logs, which a car passes through.

### 16.9 The field's levels and their lines, measured (`Field` personality, 2026-12-23)

**The line.** Until this day the "least curvature" line was in truth the *shortest*: each point was drawn to the midpoint of its
neighbours, so every driver hugged the inside of every corner, 5 m from the middle of a 12 m road (the owner saw it). It now minimises
the path's curvature squared: out wide, in to the apex, out wide. On a speedway length counts too, since the turns are nearly flat out
(without that the flat four lost 4 s a lap).

**The levels**, after the owner's model (`DriverSkill::line`): a novice keeps near the middle, for safety; an amateur goes from the
middle in to each apex, one corner at a time; a club driver tries for the racing line (0.4-0.85 of the way there); a pro holds it. Every
other trait (trust in the grip, judging it, braking, wandering, room left, aggression, defending, getting off the lights) spreads widely among
novices and narrowly among pros. The ranges are priors. An amateur starts in toward an apex 40-160 m before the corner, the further the
wider and quicker it is (the way across no tighter than half the corner itself; at a fixed 40 m they swerved into the speedway's turns).

**The plan.** At the new pace the quickest drivers slid off where a corner tightens as they brake: their plan kept 39 % of full braking
even with all the grip used for cornering. Braking while turning is now planned inside the friction ellipse (exponent 1.3, floor 10 %:
priors, the mildest tried that kept all of 32 pro and reference laps on the road, against 11 off before). It costs about 0.5 s a lap.

Flying laps in seconds, stock setup, six to eight drivers a level, each car alone (range in brackets):

| car, circuit | novice | amateur | club | pro | pro before |
|---|---|---|---|---|---|
| flat four turbo, Grand Prix | 119.2 (113.6-123.5) | 107.9 (104.9-109.9) | 100.0 (98.7-100.8) | 96.1 (95.8-96.3) | 103.0 |
| cross-plane V8, Grand Prix | 121.1 (115.9-124.2) | 109.9 (107.3-111.6) | 102.5 (101.4-103.2) | 98.7 (98.4-98.9) | 105.4 |
| i6 saloon, Grand Prix | 127.8 (122.2-131.2) | 116.5 (114.2-117.9) | 110.6 (109.6-111.3) | 107.5 (107.3-107.6) | - |
| Formula V10, Grand Prix | 72.5 (68.1-75.5) | 63.4 (61.8-64.8) | 59.8 (59.2-60.5) | 58.5 (58.3-58.6) | 62.5 |
| i4, layout 2 | 102.0 (97.0-105.3) | 89.3 (87.2-91.1) | 83.9 (82.9-84.7) | 80.8 (80.6-81.0) | 89.5 |
| two-motor EV, layout 1 | 98.8 (93.1-102.4) | 86.5 (84.0-88.2) | 80.4 (79.2-81.1) | 76.9 (76.6-77.1) | 84.6 |

A novice is about as quick as before, an amateur a little quicker, club and pro much quicker. In 165 laps on four circuits none put a
wheel off the road. On the forest stage (flat four: 318, 279, 259, 245 s; 317, 288, 271, 259 before) all but the pros leave the road less than
before; the pros put a wheel over its edge 25-30 times a lap, up to about 2 m, with no more damage than before (0.07-0.08, from landing). On the
speedway each level has kept its own line since later that day (before, all had the racing line): flat four 59.9, 58.9, 54.6, 54.6 s; V12 58.1,
57.1, 50.8, 50.9; saloon 66.1, 66.1, 65.7, 65.7: the less power, the more of it is flat out for anyone. Two faults of the drivers' plan came to light there: they
took the rise where the banking rolls in for a crest, and a move off the line was carried on into the wall where the line itself swept
out. The table's amateurs and novices are up to 1.3 s quicker since; an amateur in the Formula car put a wheel 0.2 m off in 2 laps of 8.
The handicap race's pace for each level: 1.24, 1.105, 1.035, 1.00.
A race of five sets the player against one of each (`mixedLevels`), the quickest on pole and the player at the back, so that each place
gained is a harder driver. A second one turns the grid round (the owner, 2026-12-23): novice on pole, the pro just ahead of the player, so the quick drivers come through
the slow ones and may be followed. A third is that with two novices, two amateurs and two club drivers ahead of the pro, over five laps: measured with a club driver in the player's place, 18 to 71
changes of place in the first lap, few after the second, and the novices all but a lap down at the end. The drivers do not know a car a lap ahead from a rival, which a longer race would need. Earlier faults, mended 2026-12-22: braking too gently to hold their own plan, and cutting straight back to the line.

**Racecraft** (`race/sim/Racecraft`, 2026-12-23). Every third of a second a driver imagines the next seconds of up to two dozen moves (keep the
line, close up, hang back, go by on either side now or in 1.6 s, tight or with room, cover the one behind) with the five nearest cars, by one simple picture:
power against drag, the tow, the side draft (§17.4), the speed each turn is good for. They take the one worth most: road gained, places, and
the rival's loss, less the risk. No tactic, lane or kind of track is named in it. Experience is how far ahead they think (novice 1-2 s, pro 6-8), how far out
they judge a move (8 m to 1) and how much of the air they reckon with (0.2 to 1). All of these, and the weights, are priors.
- **Risk grows** for whoever is not leading, with the square of the distance done and more the further back (the owner): they mind closeness less, value a
  place up to 2.5 times as much, and corner and brake up to 5 % and 8 % harder, never past what a pro uses. The nearest evidence found (Bothner, Kang and
  Stuart 2007, ASQ 52, NASCAR 1990-2003) is of season standings, and says that rivals close *behind* raise crashes more than those ahead: not modelled.
- **Manners**: a car's width left to whoever is alongside (one behind has a claim once its nose is past the other's middle); the one behind lifts where there
  is no room; lanes settled before a turn that takes all the grip; more gap before braking; slower in another's dirty air; on the brakes if running wide.
- **Does it emerge?** Speedway, four pros, 20 races of 3 laps: 10.4 passes a race; 4.8 without the side draft in the air, 9.4 if the drivers know nothing of
  the air, 5.2 with 1 s of foresight. Pole won 10 of 20, against 13, 14 and 15 (too few races to be sure of). In turns one pass in five went
  round the outside. Before, four pros never passed.
- **Does the risk show?** 24 races each, passes in the last third with it and without: five clubmen on Downs 1.29 and 0.92, speedway 3.04 and 3.12 (all flat
  out already), five pros on the Club circuit none either way (nothing left to find). So it is modest, and only where a driver has something in hand.
- **Known**: five pros in the turbo at the Grand Prix circuit run nose to tail, and in 7 of 30 one-lap races one ran wide in its longest corner.

**Following on bare wheels** (`Driver::decide`, 2026-12-30). A single-seater follows by the Intelligent Driver Model (Treiber, Hennecke and Helbing, *Physical Review E* 62, 1805, 2000): a = A(1 - (s*/s)^2), s* = 2 m + vT + v dv / (2 sqrt(AB)), s the gap and dv the speed they close at.
The model is for road traffic; its figures here are **priors**, set by counting damaged cars: A half the grip there is and 12 m/s2 at most, B 0.35 of it. Its free-road term is left out: the lap's own speed profile does that.
T is what the driver's move asks for (`Racecraft.cpp`), so what they mean to do and what they do are one: tucked in for a tow or a pass 0.1 s times how much they mind contact (0.26 s for the most timid, 0.14 for a bold one), down to half that as the race runs out on whoever is not leading; 0.21 times it otherwise, and 1.6 times that hanging back for a run; halved while pulling out (**priors**). The term in dv, the same for all, is what keeps them off each other.
A car counts as ahead while it is within a lane and 0.5 m across, by where both are now or by the offset either means to take; pulling out past a car with bodywork, a lane less 0.25 m (**priors**).

### 16.10 What the player reads (`race/Hud`, 2026-12-22)

Layout chosen by the owner from three mock-ups. Top right, two dials side by side, as a car's are: rev
counter (gear in it, amber from peak power, red from the redline) and speedometer; an electric car has a power dial, green
below zero for regeneration, with its charge in it. Each scale is the car's own (`DialScale`): the redline, and a
top speed worked out from full power against drag. Under them warning lights, dim while a system stands by
and lit while it works. Top centre, the lap timer: the lap, the gap to the best lap, a bar per sector (green or red against the best
lap's). Top left, the place, the order (gaps in seconds at the player's speed) and the tyres, each in the colour
of what most wants saying: red sliding, flat or far too hot; amber at its limit or hot; blue cold. Damage shows once there is some.

From the driver's seat the car's own dials work, so only the gear and speed are written out. The keys
are listed for the first 10 s and with F1, which also opens the figures (temperatures, pressures, sector bests). All of it
is sized for 1600 x 900 and scaled to the window. The start menu is drawn the same way: the cars down the left, the choices
in three groups along the bottom, each with its key. It costs about 0.4 ms a frame. Lettering: Inter Display (`race/assets/fonts`, OFL).

### 16.11 People beside the track (`race/sim/People`, 2026-12-22)

Groups of two to eight stand every 75 to 110 m: on the stage behind red and white tape, from 2.4 m off the road's own
edge and clear of the trees' crowns; on the circuits just behind the barrier. Each group takes the roomiest place in its
length of track, on a straight or the inside of a bend and not the outside, where a car that runs wide goes.

**Nobody is ever struck.** Two rules, in `People::step`, after the cars have moved:
- *They run.* Each car's path is carried on from its speed and how fast its direction swings: 2.6 s ahead for a car
  that is off the road or more than 0.3 rad across it, 1.1 s for one following the road. A person whose place is within the car's
  outline, 0.9 m and 0.45 m per second ahead of that path runs off it by the shorter way, not onto the road if the
  other way is in reach. Reaction 0.25 s, 6 m/s2, 6 m/s at most (priors: a fit adult's). They keep 3 m from a car that
  has stopped, and walk back when it is gone.
- *Whatever the car does*, a person's middle is never within 0.55 m of its outline (the car's box as it lies, on its side
  too): one who could not run clear is moved clear. This is a rule of the game, not physics.

On the circuits nobody climbs the barrier. A car through the tape leaves it on the ground. People do not affect the
cars, and loose pieces of cars pass through them. The figure is generated (`personMesh`), its limbs turned in the vertex shader; its
shadow is the figure laid along the sun's rays on level ground, so on a slope it is slightly out.
`tests/test_race_people.cpp`: 92 cars sent straight at people from 25 m at 12 and 30 m/s, and cars that chase, spin and
appear among them. `ES_NO_PEOPLE=1` leaves them out of the picture.

### 16.12 What stands with them: car parks, gazebos, flags (`Scenery`, 2026-12-22)

- **On the stage**, seven clearings 38 m long are cut into the wood (`clearings`), each on the straightest and most level
  ground of its share of the road: a row of parked cars at the back, a gazebo among them with a flag at each front corner,
  and people in front. A car can reach all of it, so it is solid: a parked car is three circles of 0.9 m, a gazebo its four legs
  and its table, a flagpole 0.05 m (`obstaclesFor`). They are rigid, as the trees are: a parked car does not move or dent.
- **On the circuits**, six car parks behind the fence, each two rows of cars, two gazebos and a marquee, where that much ground
  is clear of every stretch of track and of the buildings. The street circuit has no room for them.
- The parked cars are four light models in `scenery.sculta` (about 900 triangles; the game's own are 60,000 and more), tinted, and set
  on the slope of the ground. The flags are of nobody in particular; about one person in eleven waves one.

`tests/test_race_parked.cpp`. `ES_NO_CAR_PARKS=1` leaves the parks, gazebos and flags out (the clearings stay open).

### 16.13 The hot hatch's gears (2026-12-22)

Its old ratios were the engine lab's placeholder (3.60, 2.10, 1.40, 1.00, 0.80; final drive 4.10): with 122 bhp it runs out of power
at 124 mph, but 4th was geared for 128 mph at the limiter and 5th for 160. About 1,450 runs of the full car on a flat strip
(quarter mile, 0-100 mph, standing km) put 2nd at 2.0-2.55, 3rd at 1.45-2.0, 4th at 1.15-1.6, all within 0.3 % of the best: a flat
optimum. Within it the owner chose 5th for 130 mph at the limiter; 2nd stays, so 60 mph needs one change.
**Now 3.60, 2.10, 1.56, 1.23, 0.98**: limiter at 36, 61, 82, 104, 131 mph.

| | before | now |
|---|---|---|
| 0-60, 0-100 mph | 8.67, 26.03 s | 8.68, 25.04 s |
| quarter mile, standing km | 16.72, 30.61 s | 16.69, 30.49 s |
| 40-70 mph in 3rd | 7.9 s | 7.2 s |
| 50-80 mph in 4th | 12.7 s | 9.8 s |
| 60-90 mph in 5th | 20.2 s | 14.4 s |
| top speed | 123.4 mph | 123.6 mph |
| flying lap, computer driver: Grand Prix, club, stage | 117.88, 89.06, 273.58 s | 117.84, 88.91, 273.13 s |

For comparison, a Honda Civic Type R (EK9), a real close-ratio five-speed, has 3.230, 2.105, 1.458, 1.107, 0.848 with a 4.400 final drive
(a dealer's catalogue, goo-net-exchange.com); its spacing did as well on the strip. `tests/test_race_gears.cpp`.

**The other cars** (same day, all twelve on the same strip). Seven shared one placeholder six-speed box (3.20, 2.10, 1.50, 1.20, 1.00,
0.85; final drive 3.70) whatever their engine and wheels. Five changed:

| car | was | now | gain (computer driver's laps) |
|---|---|---|---|
| i6 saloon | gears too long, 6th never used | final drive 4.40 | 0-60 mph 8.20 to 7.66 s, km 29.35 to 28.97 s |
| flat-4 turbo | on the limiter in 6th at 161 mph | 6th 0.80 | speedway 55.92 to 54.22 s, 171 mph |
| V8 muscle car | the same at 164 mph | 6th 0.80 | speedway 55.84 to 55.39 s, 175 mph |
| V8 truck | six speeds, 6th never used | five: 3.10, 2.30, 1.75, 1.37, 1.08; 144 mph just under the redline in 5th | small: 135 mph from rest about 0.8 s sooner on the strip (40.5 to ~39.6 s) |
| V12 | 6th 218 mph at the limiter, power for 199 | 2.80, 2.05, 1.58, 1.29, 1.07, 0.90 (206 mph) | 0-60 mph 4.55 to 4.35 s, speedway 51.55 to 51.32 s |

Laps of the Grand Prix circuit moved by 0.2 s or less, but for the truck's (125.65 to 124.81 s, where a set much like it gave 126.02:
within the scatter). Freeing the lower gears of the first three as well gained up to 0.3 s on the strip and nothing on a lap, so they
keep the shared ones. The flat-plane V8, V6, single, V-twin and formula car suit their engines and stay. All values are fitted to the
simulated car, not taken from a real one.

### 16.14 The fine keys' steering speeds (2026-12-23)

The owner's scheme: keys held take the steering to a position, `,` `.` together bring it back to the centre on purpose, and letting go
lets it drift back slowly. The first speeds (0.3 s from centre to full, out and back; 0.6 s drift) did worse than the arrow keys for the
owner, and for the computer driver with its hands slowed to a choice every 50-150 ms. Now **0.40 s out, 0.25 s back or across while
held, 0.6 s drift**. Grand Prix, track setup, laps with a choice every 50 / 100 / 150 ms:

| | arrow keys | fine, before | fine, now |
|---|---|---|---|
| saloon | 113.1 / 127.8 / 138.1 s | 115.4 / 131.8 / 150.6 s | 112.5 / 119.2 / 129.5 s |
| hatch | 116.7 / 121.4 / 134.5 s | 119.0 / 133.7 / 148.0 s | 116.2 / 121.2 / 130.7 s |

Going out faster (0.2 s) was slower in most runs; a quicker drift (0.25 s) made no consistent difference. That driver reacts and does
not plan ahead, so the order means more than the times, and the speeds stay priors until the owner has driven them.
`DriverSkill::keys` re-chooses every step (238 steering presses a second in the saloon): no measure of a person.

(§16.13 and §16.14 were measured on the old, inside-hugging line. On the new one the re-geared cars' Grand Prix laps are within 0.3 s of their old
gears', but for the truck's, 0.7 s slower and as scattered as before; on the speedway all are as quick or quicker (flat four 55.90 to 54.07 s, muscle car 55.71 to
55.11, V12 51.07 to 50.83, hatch 73.29 to 72.88). The new fine-key speeds still beat the old ones in every case, and the arrows in all
but the saloon at 150 ms.)

### 16.15 What the tyres throw (`race/sim/Debris`, 2026-12-23)

Cut blades, clods and stones, and clumps of turf where a tyre slides over 2 m/s on grass; the dust of it is §16.6's. They are lit by the plants' own functions
(sun, scenery's and car's shadows, sky, floodlights, headlamps), so a clipping has the light of the turf it came from. What flies into the player's car (`bodyBox`, a
box from floor to roof) comes back out of its nearest side; the dust plumes and the rain are not drawn inside the body, nor in the cabin of a car with a roof
(`outOfCar` in the shaders). An open car lets the rain in. Priors: how much is thrown, sizes, tumbling, the colours of turf and dry soil. Only the player's car throws any.

### 16.16 The night, and what is written and lit in it (`Daylight`, `Scenery`, `Render`, 2026-12-23)

- **Moon**: full, opposite the sun, so up from dusk to dawn and low, 18 degrees at midnight; it lights everything below the sky in the sun's place, shadows included,
  once the sun is a degree down. 0.27 lux square on outside the air gives some 0.045 lux on the ground, about the 0.05-0.1 given for summer full moons at temperate latitudes
  (Kyba, Mohar & Posch 2017, "How bright is moonlight?", read only in a search's summary). Exposed for headlamps that is black, so it is drawn 40 times over and a little
  blue, for an eye's sake; the sky's own share is a quarter of the moon's light square on (priors). Under floodlights it does not show, as it should not.
- **Sky glow**: two towns' domes and a dim blue; the shape after a rural lake's sky (0.25 mcd/m2 overhead, 1-2 toward settlements: https://arxiv.org/pdf/1807.10593),
  the strength in the picture a prior. **Stars**: the 3,199 brightest by Wikidata's figures (CC0) where they stand at 52 N in June, 40 times over (a prior); clouds hide them.
- **Boards** (`make_signs.py`, `signCell`): invented advertisers (GOALS N4), START-FINISH, sectors, splits; hoardings on 6 of 15 bays of catch fence, none on the streets.
- **Crowd** (`standSeats`): a seated person in 50-90 % of a stand's seats (a prior), near ones in more triangles; one in seven raises their arms now and then.
- **Windows**: rooms drawn behind the glass by where the eye's ray meets their walls, with blinds and furniture; some lit after dark (a prior), reflections of the houses opposite.

### 16.17 Shade where things meet; turf and tarmac after photographs (2026-12-23)

- **Shade** (`Renderer::drawShade`): each pixel looks at 9 places (16 at high quality, none at performance) round it in the depth buffer, within 1.4 m, and counts what stands
  over its surface (McGuire et al. 2012, "Scalable Ambient Obscurance"); at half the picture's size, smoothed along surfaces, laid over the ground, scenery, plants and people
  before the cars, which have contact shadows of their own. Scaled so that the foot of a long wall, which sees half the sky, comes out at a half. The picture is made up
  by then, so the sun's light is darkened with the sky's: laid on at 0.75 (0.45 in the forest, whose plants carry their own), priors. About 1.8 ms on the Vega 8 for its own passes; the shade itself is 0.4 of that, the rest is getting at the multisampled depth, read where it is, a quarter of its pixels. `ES_NO_SHADE=1`, `ES_SHADE_ONLY=1`.
- **Turf**: measured on photographs of Road America (Wikimedia Commons, 52465900414 and "Nationwide Rough Driving"): over squares of 12 pixels its brightness varies 5-9% about
  the mean, saturation 0.43-0.45. Ours varied 11-16% at 0.48-0.62. Now drawn nearer to that; clumps lose their relief seen edge on, as each hides the next one's hollow.
- **Tarmac** reflects about 0.11 of the light before its rubber (it was 0.065): fresh asphalt reflects 0.05, about 0.12 after five years (LBNL-49283). Lengths dug out and
  laid again have joints run over with tar. Gravel furrows fade where a pixel is wider than a few of them.

### 16.18 Grown trees (2026-12-23)

Four more trees from CC0 scans (`make_plants.py`, SOURCES.md): two grown firs, 17 m with bare lower trunks (pines since 2026-12-26, §16.65), a stout round-crowned tree and a spreading one on several stems.
Every broadleaf had been one small flat-topped tree, every conifer a sapling enlarged. On circuits a tree's place picks its species, and heights vary by a third; in the
forest a third of the trees by the road and half those behind are these (`ForestTree::TallFir`, struck at the trunk drawn, 0.21 m at scale 1). Shares, heights and
the bark's brightness are priors. Near ones have boughs or leafy clumps in the round, far ones three crossed pictures.

### 16.19 Turf blade by blade; crowns lit as round (2026-12-23)

- **Turf** within 15 m of the eye is blades: squares of half a metre with 420 each, 3-6 cm tall and 3-5 mm wide, laid on the ground's slope, turned at random. Fewer stand with
  distance, and those left are drawn wider, so that none is much thinner than a pixel. The painted tufts, whose flat pictures showed as dark stars, now begin where the blades thin out, but for the long
  grass by the barriers. Real turf has some ten times as many: the painted ground between makes up the rest. The blades take the ground scan's own mean colour.
- **A stage's verge** has the same blades, 5-20 cm tall, from the road's edge to 3.4 m out, thinning into the wood's floor (priors). Its birches have stained bark with dashes, scars and a black foot.
- **Its colour**: in photographs (§16.17's) sunlit turf's blue is 0.33 of its green and its red 0.64, in linear light; ours was 0.20 and 0.61, now about 0.33 and 0.67, and its evenness over
  12 pixels 7-9% (5-9% in the photographs).
- **Trees** are crossed pictures, and each was lit as the flat panel it is: low sun showed them as stripes. A whole tree's picture is now lit as a round crown seen from the
  camera: its normal points out from the stem across the view and towards the eye at the middle, so the pictures agree wherever they cross.

### 16.20 Marks other days left; silt at the edges (2026-12-23)

- `OldMarks` lays rubber once, when a track is set up, with the pen the cars use (`Skids.h`): locked wheels into each corner (more, the more speed it takes off), the driven
  pair out of it, a few that ran straight on, a few spins (a car sliding to rest at 0.9 g as it turns), and launches from the grid. Where they lie follows from the
  racing line; how many, how dark and how long are priors, after photographs. A gravel stage has none. Today's marks replace them in the ring of 40,000 pieces.
- **A mark is square to the way the tyre goes**: as wide as the tyre when it rolls, as wide as its patch is long (0.15 m) when it is dragged sideways. Before, a spin's marks thinned to nothing.
- **The rivals leave marks too**, by the player's rule. Before, only the player did.
- Soil and grit lie along the last pace of the tarmac where no tyre sweeps (priors).

### 16.21 The city (2026-12-23)

- **The blocks' rows of windows and ledges stand at their storeys.** In `scenery.sculta` they had all been dropped so that the lowest stood on the ground (`z0` places the
  lowest of the copies), and the upper floors were blank walls; the hotel's and the water tower's braces likewise.
- **Shops**, one a bay: a riser, a door, goods behind the glass, some shutters down (shader); a sign with one of the invented names, and awnings (`bakeBlock`, Scenery.cpp).
- **Painted adverts** on half of the end walls that have no windows, of the same invented firms, worn so that the wall shows through (share, wear and height are priors).
  Cooling units stand on ledges, downpipes by the end piers; roofs are felt, with stair heads, plant, water tanks and aerials.
- **Walls are stained**: runs below ledges, soot in patches, splash at the foot. Shares, sizes and strengths are priors, after photographs.

- **What the big buildings hide is not shaded**: their walls' depth is drawn first (`hiders_`), before plants, ground and scenery. The picture is the same to the pixel.

### 16.22 The people's clothes (2026-12-23)

Each wears one of five tops, drawn by the shader on the one figure: a jacket open over a shirt, one zipped up, a checked shirt, a hooded top, or something with a print or a
band. Trousers have seams and worn denim, cloth folds most at elbows, waist, knees and ankles, hair has strands and an uneven edge, some faces a beard. Shares and colours are priors.
The shoulders are the torso's now, not balls on its sides. Hands are still mittens and nobody's build differs but in girth.

### 16.23 Struck boards (2026-12-23)

`sim/FallenBoard.h`: a braking board broken off its post is thrown on ahead (half the car's speed, 2.5 m/s up: priors), turns over and lies in the grass until the
reset; nothing touches it again. Boards now stand on the verge the cars drive on: they had been planted 0.3 m deep, on the terrain passing beneath it.

### 16.24 Drivers who are struck, and who are lapped (`Driver`, 2026-12-23)

**Struck**: a change of speed or turn past what tyres can give (0.4 m/s or 0.15 rad/s over a tenth of a second) is felt as a knock. Hands and feet stay as they were for the driver's reaction time, 0.17-0.22 s
for a pro to 0.30-0.40 for a novice, then they gather the car up; within 1.5 s they are ready for the next. All priors: one simulator study of steering
against sudden crosswinds was found (Wierwille and others, 1983: motion felt shortens it), without its figures.

**Lapped**: with a car half a lap or more ahead in the race within 40 m behind, they neither cover nor race it; on a straight they keep 2.5 m to one side and, once it is within 25 m, 3 m/s
slower than it. In a corner they hold their line. A pro got by an amateur in the same car in 10 s so, 69 s for a place. The player is not told when being lapped.

### 16.25 The street itself; the ground's own program (2026-12-23)

**Streets**: a dashed middle line, crossings with stop lines, iron covers and gullies, all worn (`kFs`, material 0 with `uTrackKind` 1); flagged pavement behind the walls (it had the
gravel trap's stones); old asphalt yards between the blocks, grass from 60 m on; pruned trees between the lamp posts. Spacings and wear: priors.

**Two programs**: `kFs` is compiled twice, for the ground (`GROUND`) and for everything else (`THING`). A graphics processor reserves room for the hungriest path in a program whether
or not it is taken: the street's 40 new lines had slowed the cars and houses too, 41 to 35 fps. Split: the ground's pass 7.3 to 3.5 ms, the own car 2.8 to 2.1, eight-car races on the streets 35 to 46 fps
and on Grand Prix 35 to 48 (busy machine). `useGround` copies the uniforms over, so they are set in the main program only; one that only the ground reads must be named under `KEEP`
in `kFs` (startup says so on stderr if it is not). The pictures agree but for some 100 pixels along edges.

**Gravel**: the road scan's rusty stains, half a metre across, came round again at every patch. `make_ground.py`'s `one_hue` brings each blotch to the scan's mean hue and keeps the stones; the scan, and the
gravel trap's, are now laid at their true 3 m (they were at half size, so every stone was half its width).

**The country beyond** (`race/sim/Countryside`): the hills were bare lawn from 160 m out and the trees stood evenly, as in a park. `fieldAt` divides the land into straight-sided fields some 210 m across
(what lies nearest each of a grid of scattered points): 45 % wood, the rest pasture, hay, barley and plough, four boundaries in five hedged. The terrain's colours, the near trees (22 m and 14 m grids) and
`countryPlants` (200 to 1,250 m, some 18,000 plants, thick along a wood's edge) all read it, so a wood by the track runs on up the hill. About 0.5 ms. Shares and sizes: priors.
**One sort to a wood** (2026-12-25): the trees near a circuit took their kinds one by one, so firs stood singly on lawns between tropical-looking spreading trees. A wood is now of firs (three in ten) or broadleaved, near and far alike
(`firWood`), with a few of the other; what stands in a field is broadleaved, mostly the round-crowned oak, with up to three younger trees and some scrub round it. No measurable cost. Shares: priors.

**The start**: a painted grid (`kFs`, material 0, at `Field::gridSlot`'s places); the pit building has twenty garages one can see into (eight shut, three half open), team-coloured headers, a balcony with its rail, clad
ends and plant on its roof. No shadow falls inside the garages, so their fittings are modelled dark. Under the woods: the forest scan's litter. `f_tree`'s leaves are brought to the other trees' green.

### 16.26 Blue flags and drift points (2026-12-23)

`Field::lapping` tells the player what the drivers already see: a car more than half a lap up and within 60 m behind; the HUD says so. `DriftScore` counts slides in the drift setup: from 12° between nose and
path at over 8 m/s, 100 points a second at 30° and 72 km/h, in proportion to angle (up to 60°) and speed, half as much again for each swing to the other side (up to 4 times). Straight for 0.6 s banks it; spun past 100°,
all four wheels off the road, or a blow (more than 1.5 m/s lost in a frame beyond braking) loses it. The rules are this game's own.

**The line** (`DriftZones`, 2026-12-25; circuits and streets, drift setup): each bend under 120 m radius has a red clip painted at its inside and a white zone along the outside of its way out (a long bend one on its way in too). Counted by
Formula DRIFT's judging rules of 2026 (V1.3): a zone scores by the share of it the car's wheelbase passes over while sliding, less the share filled of the metre beyond the tarmac's edge; the line is the mean over the lap. Those rules weigh line and angle alike (40 points
each), so a full zone is worth 300 points, 3 s of a slide at 30° and 72 km/h, and a clip half that; it goes with the slide it was done in. **Priors**: where the zones lie, 2.5 m wide and 12-30 m long, a clip's full marks within 0.5 m and none past 2.5 m, the paint's wear.
The computer's drifter does not aim for them (about 16 % filled round the Harbour).
**Cones** (`Cones`, 2026-12-25) stand beside each clip and behind both ends of each zone. Each is a small rigid body on twelve points: a car's body knocks it over, it tumbles, rolls, bounces off a wall unless it flies over it, and lies there until a fresh start (Enter). They cost no points
and do not slow a car. Heard as a thin plastic plate (§6.12's model). **Priors**: half a metre tall, 1.5 kg with a heavy foot, friction 0.7, bounce 0.35.

### 16.27 What a wet road mirrors (`race/sim/Standing`, 2026-12-23)

The wet road mirrored the sky alone, so it shone white under trees and between buildings. `Standing` is a map from above, 1024 squares a side over the track and 280 m round it (2–3 m a square): the height and colour of the tallest
thing in each, from the baked scenery's triangles and the plants' crowns. The ground's shader follows the mirrored ray over it in up to 16 growing steps (3 m to 300 m), reading a coarser level of the map as the steps lengthen; each coarser square
keeps the tallest of its four, so a long step misses nothing. A rough surface spreads the ray, and what it nearly meets counts in part.
- **Cost**: ground pass +0.5 ms on the streets, +1.0 ms on the grand prix circuit, in the wet only (race of eight, 1600x900).
- **Priors**: the crowns' colours and widths, the blur's width with roughness, the light on what is mirrored (sky and sun on an upright face, no shadow, no floodlight).
- **Bridges and gantries** (2026-12-24) are left off the map and mirrored by themselves, the nearest three as beams with the light under them.
- **Lit windows were tried and left out** (2026-12-24): the lit rooms (150 to 400 lux) were found on the fronts and the 16 nearest mirrored where they stand. In a street under floodlights they brighten the wet road by 1 to 4 parts in 255, and only on the
  upper floors: a shop's image falls behind the barrier.
- **Limits**: one colour a square; lamp heads are mirrored as if solid to the ground.
- OpenGL 3.3 and WebGL 2 promise a fragment shader 16 textures: the start-up check says when a program passes that.

### 16.28 Soil carried onto the road (`TrackRubber::drop`, 2026-12-23)

A wheel that has been on grass or in a trap is caked (`WheelState::tyreDirt`), and cleans itself over 60 m of tarmac. What it loses now lies on the road, in a third layer of `TrackRubber`'s cells, for every car: drawn, felt by whoever
drives over it, swept by some tens of passes and washed off by rain as the crumbs are.
- **Grip under a full cover**: 30 % less in the dry, 25 % less in the wet, from two cars on treaded tyres skidding on asphalt under coarse sand (0.55 against 0.78) and wet clay (0.47 against 0.62), read off the figures of Lambourn and Viner,
  "Friction tests on contaminated road surfaces", TRL PPR073. Their layers were thick; part of a cover takes its share (a prior). Their smooth-tyred trailer slid far worse (0.2): our slicks are not told apart.
- **Priors**: a caked tyre covers half of what it rolls over; the sweeping and washing rates; the look. One wheel's pass costs about 6 % of the grip where it rejoins.
- Computer drivers feel it and do not look out for it. A gravel stage has none.

### 16.29 Sparks, and the single-seater's floor (`race/sim/Sparks`, 2026-12-23)

In `libs/vehicle/DESIGN.md`, §11.

### 16.30 Loose stone on the stage (2026-12-23)

The stage's road was a smooth pale band from 5 m on. Its shader now strews crushed stone, 1 to 5 cm, faceted, where the wheels throw it: along the middle, at the edge and in drifts, hardly any in the tracks; drawn as long as a stone is
wider than a pixel or two, and past that as a paler tone. The four wheel tracks take the light as hollows some 3 cm deep. All priors. Cost: 0.1 ms.

### 16.31 The cars' lamps in a wet road (2026-12-23)

After dark a wet road mirrors the lamps of this car and the four nearest it within 150 m, as it does the floodlights: the pair turned toward the eye, red behind and white in front, five times as strong braking. Their strength follows how
bright the lenses are drawn times some 0.02 m² of lens, so that the image fits the lamp; the headlamps' is a prior. The other cars' brake and reversing lamps now light (`RaceCar::brakeLight`); before, only the player's did.

Night races are the slowest: eight cars in the streets took 25.9 ms a frame dry and 27.5 wet, against 21.3 by day. Switched off in turn, the four floodlights nearest the car cost 4.1 ms of it, the moon with its shadows 1.9 and the
headlamps 1.5. The floodlights are now summed in one pass over a fixed four (same picture, 1 ms less) and the moon's direct light is left out wherever floodlights burn (at most 11 levels of 255, 0.1 on average; 1.2 ms less): 23.3 dry
(43 fps), 25.6 wet (39, just under the floor of 40). Ending the floodlights' exact light nearer the car (25 to 45 m) saved only 0.15 ms and was not kept.
Of the sixteen nearest floodlights a wet pixel now goes through only those ahead of the eye (mirrors choose their own), and of the cars' lamps those within 80 m: 0.4 ms less, at most 2 levels of 255 different.

### 16.32 Stalks gone to seed (2026-12-23)

The stage's rough verge, drawn blade by blade out to 15 m, carries up to nine seed stalks in each half-metre square, 20 to 40 cm, straw-coloured, swaying, in patches some 3 m across. Not on mown turf. Sizes, numbers and tones are priors.

### 16.33 Drivers know what grip their car can use (`Driver::ownGrip`, 2026-12-23)

The pickup's computer driver, alone, hit the Harbour's walls at the same corners every lap, and the run-off's on two circuits. It planned for the tyres' nominal friction; but a tyre grips less for its load the more it carries, and a turn
moves weight to the outer pair. By the tyre's own rule the pickup (2,150 kg, centre of mass 0.72 m up) corners on 0.84 of nominal; measured, 0.83. The other eleven: 0.93 or more by the rule, 0.92 to 1.05 measured. Drivers now plan with
that share, counted from 0.93, on which their confidence was set. The pickup: no wall in 4 minutes on any of the five tarmac circuits, 10 s a lap quicker on the grand prix circuit and 17 on the second; 0.3 to 1.4 s slower on the two where it had got away with it or lost
little. The others' laps there are unchanged. (Lifting sooner when wide was tried first: it saved nothing, the car was already too fast.)

### 16.34 No two trees one green (2026-12-23)

Trees and shrubs differed only in brightness. Each now leans from dark blue-green to olive and yellow, neighbours within some 30 m alike and each a little its own, needles half as much. Priors.

### 16.35 The wood's floor (2026-12-23)

Behind the stage's verge the ground was bare. Bilberry and heather, 0.3 to 0.7 m tall, now cover about a third of it in patches some 6 m across, to 12 m or so from the road: the oak's far crown drawn small, shrinking away with distance as the ferns
do. Not in clearings. Only drawn: a car drives through them. Cover, sizes and tones are priors. Cost: 0.4 ms GPU, 0.7 ms CPU; the stage runs at 51 fps.
- **Moss** (2026-12-25): about half of a conifer wood's floor and of the stages' banks, in cushions (`woodTone`). The share is one community's, Schreber's feather moss in black spruce (US Forest Service, FEIS, read in a search's summary); colour, cushions and where it lies are priors. No measurable cost.

### 16.36 Cars in the wet road (`carsMirrored` in the ground's shader, 2026-12-23)

A wet road mirrors the five nearest cars ahead of the eye: each as two boxes, the body in its colour at tail, flank and nose (its livery's bands with it) and the cabin in dark glass, black from below, the edges blurred by the road's roughness and
the distance. 0.1 ms a frame. (First 2.5 ms: the sky's reflection called for the glass, compiled in, slowed the whole ground shader by 1.9 ms even where no car was met; the glass now takes the sky's mean.)

### 16.37 The scenery by what is in view (`drawScenery`, 2026-12-23)

The whole circuit's scenery went out as one draw, what is behind the eye too. It now goes in pieces of 128 triangles, those in view only, the nearest first, so that what they hide is not shaded: 0.9 ms less a frame in the streets, 0.65 on the
grand prix circuit, the picture the same. A struck board's pieces reach as far as it has flown. Eight cars in the streets on a wet night: 41.5 to 41.8 fps from 39.5 to 40.3, on a quiet GPU.
The big buildings' depth, drawn before all else, goes the same way: 0.4 ms for 1.0. Motion blur (off unless chosen) costs 1.3 ms: 39.5 to 39.9 fps there with it on.

### 16.38 A racing tyre's painted name (`paintedName`, 2026-12-23)

Road tyres carry their maker's name (Tarnwell, invented: GOALS N4) black on black, as moulded. A car on racing tyres, the single-seater's slicks or the track setup's semi-slicks, now has it in paint, twice round the outer sidewall and 1.8 times as
large: yellow with the single-seater's ring, white on the others. Spinning, it smears into a ring with the rest of the wheel (motion blur on).

### 16.39 The game in the browser (`race/Gl.h`, `race/sim/Threads.h`, `web/race.html`, 2026-12-24)

One source, two targets. The shaders are written once in GLSL 3.30 and turned into GLSL ES 3.00 text when compiled (`forWeb`); `tools/check-web-shaders` puts every one through
glslang without a browser. What WebGL 2 lacks: multisampled textures (the depth is resolved by a blit, so edges seen through mist take one sample's distance), 16-bit normalised formats
and three-channel float targets (half floats instead), alpha to one, timer queries (the detail setting is not measured).
- **Threads**: the game's workers run at once, in place; the sound has its own (the audio worklet), started after the first frames, since Chrome gave up on a worklet asked for just before the circuit was built.
- **Questions to WebGL** cost a wait each and are answered on the page's side (docs/perf.md).
- **Kept**: best laps and choices, in the browser's storage (IndexedDB), written every 5 s.
- **Not there**: video capture.

### 16.40 The driver's head (`race/sim/Head`, 2026-12-24)

In the cockpit view the eye was bolted to the car, so a crash had only its sound to tell of it. Now it is a head:
- **Thrown about**: a mass on a spring and damper each way, driven by the acceleration of its place in the car (turning, slopes and banking included), at 1 kHz with the car. Up and down 4.5 Hz, damped
  to a peak of about 1.25 (seat-to-head studies: 4 to 6 Hz, median 1.25); fore and aft 2 Hz, about 60 mm a g. Sideways 1.7 Hz, some 85 mm a g: passengers who sit passively are near 1 Hz and
  go 150 mm in a 0.6 g lane change ([Ghaffari 2018](https://research.chalmers.se/publication/508582/file/508582_Fulltext.pdf)); a driver holds the wheel and sees it coming (**prior**).
- **In a crash** a belt that pulls ever harder past 0.12 m (**prior**), and stops: the wheel, the headrest, the side glass, the roof. 48 km/h to rest in 0.1 s throws it 0.39 m; sled tests of belted
  occupants at that speed give 0.27 m (driver, airbag) to 0.58 m (passenger, load-limited belt) ([Forman et al. 2006](https://saemobilus.sae.org/content/2006-22-0013)). The eye dips as the body swings from the hips.
- **The view turns only in a blow** (1.5 rad a metre past the belt's slack: **prior**): the eyes hold their aim while the head sways.
- **Looking into a turn**: a racing driver's head angle follows the car's rate of turn 0.9 s later, 50 degrees for 60 degrees a second, to 45 in a hairpin
  ([Land & Tatler 2001](https://www.cis.rit.edu/pelz/lab/papers/walking/land_tatler_steering%20with%20the%20head%20the%20visual%20strategy%20of%20racing%20drivers.pdf)). So the road ahead turns it, at the speed the bend can be
  taken at, and the steering never does: tapping a key moves nothing. At most 40 degrees a second (about the fastest in their figure), eased in and out. It fades out off the road's direction and below 10 m/s; in a slide the head turns to where the
  car is going, beyond 6 degrees of slip (**prior**).
- **Two thirds of it** (`Head::kShare`; the owner, 2026-12-24, on a filmed lap: the driver looks too far round). The whole angle is what was measured, on a head with 180 degrees of sight round it; a screen shows about 60.
  It goes for both parts, the bend ahead and the slide.
- **Reversing** (`LookBack`; the owner, 2026-12-25): once in reverse and rolling back for 0.35 s the driver leans 0.2 m to the middle and looks round 170 degrees, out of the back window, in about a second; ahead again 0.2 s after
  leaving reverse (all **priors**). Not in an open racing car (belted in: the mirrors). The chase camera swings round to the front of the car with it, kept 1.2 m over the ground.
- **Open racing cars**: 30 mm either way, between the pads (**prior**).
- Menu, E: natural, gentle (half), still. Not modelled: the tilt of a driver's head into a corner, a horizon steadied by the eyes over bumps, the sound turning with the head.

### 16.41 The light off the ground beside a car (`race/sim/GroundLight`, 2026-12-24)

The sky's light on everything holds a mean ground in full sun, so a car in a street's or a wood's shade was lit from below by sun that is not there: by rough figures more than half of what reaches its shaded side. Now each car's four sides take the light of six places of ground beside them,
0.6 to 2.4 m off: the surface's own mean colour (from its scan), and the sun only where a ray to it passes what stands round the track (§16.27's map) and the car itself. The difference from the mean goes into the matte light, by how far a surface faces down and which way; a change takes some tenths of a second.
In a street's shade the low doors came out 14 levels of 255 darker, in a wood's 8, in the sun 0 to 3. 17 µs a car.
- **Limits**: cars within 40 m only; people keep the mean ground; crowns let no sun through (the map has none that do); floodlit ground is left to the fill light.
- **What stands beside the ground too** (`GroundMap`, 2026-12-25): walls, houses, furniture and trees took a mean ground in full sun. The ground's colour, height and share of sun are now held over the whole place, 512 squares a side, and each corner of a wall and each
  leaf looks up the ground on the side it faces: at a height h, 1.7 h off, within which half of what reaches a wall comes from (the view of a level plane from an upright one), and as blurred as it is far, 1.2 m to 20 m of height. The sun's share is found again, a few rows a frame, when the hour changes.
  Shaded street fronts and the lower boughs of a wood get darker; a few levels in 255 at most places. No cost measured (Forest, 19.6 and 20.6 ms a frame with it, 20.8 and 20.2 without). Since 2026-12-26 the
  floodlights' light on the ground comes back up too (their baked illuminance, held in the same map), on walls, the undersides of roofs and trees; and people who stand take the ground they stand by. Not in: people in a stand's seats (the row in front
  is what they would see), the light of windows, headlamps and street lamps on the ground
  (headlamps', worked out: some 2 to 4 lux on the road 10 m ahead, a tenth of it thrown back, 0.1 to 0.3 lux on a wall beside it: moonlight's level, so left out).

### 16.42 Grass laid down by wheels (`race/sim/PressedTurf`, 2026-12-24)

Any car's wheel lays the grass it rolls over along its way, and it stays down: cells of 0.125 m, kept for the whole track where a wheel has been. The renderer reads a 32 m window of them round the eye; each blade, stalk and tuft within 15 m sinks and is drawn out the way it lies, lighter seen from
behind and darker from ahead, as a mower's passes are. The excursions from before (`OldMarks`) have laid theirs too. A wheel that rolls now leaves next to no soil on turf; one that slides tears it as before.
- **Priors**: 85 % of the height lost, 22 % of light and dark, a lightly loaded wheel presses less.
- **Limits**: it does not rise again; past 15 m only the torn soil shows; ferns and bushes do not lie down.

### 16.43 The circuit's edges, and bark (2026-12-25)

- **Painted strip**: 2.4 m of tarmac behind each inside kerb of the grand prix circuit is painted green (`SurfaceType::Painted`), scuffed through where wheels cut across. Its grip, dry and wet, is the tarmac's: FIA standard 3503-2019 (paints for motor racing circuits, 5.7.3) wants a paint's wet skid
  resistance within -5 and +10 of the bare asphalt's beside it, on a scale where good asphalt has some 60. It is off the track by the rules: a lap with all four wheels on it does not count. Width and look: priors. (Our kerbs' paint, at 0.55 of its dry grip in the wet, is a prior from before and less than that standard asks.)
- **Stones and clods on the road** (`race/sim/Strewn`): what tyres throw, once it comes to rest on sealed ground, stays; a wheel out of a trap or off the grass drops up to 2.5 pieces a metre (1.2 of turf) over the 60 m it takes to clean itself, any car's. A wheel that goes over one flings it on.
  3000 at most; cleared by a fresh start. They are seen, not felt: the grip comes from the soil's cover (§16.28). Counts and speeds: priors.
- **Bark**: the firs' trunks are round and wear a scanned pine's bark (Poly Haven, CC0), its rust greyed. An oak with a modelled trunk and limbs in place of the picture's was tried and looked worse: a cone with poles.

### 16.44 Stages from A to B, and the co-driver (2026-12-25)

- **A to B**: a stage against the clock starts under the lights and ends at `Track::finish()`, 450 m short of the line, with the road on
  beyond it to stop in. Its records are from that standing start (`LapTimer::stage`), with three splits, a ghost and the live difference.
  The road still closes on itself, so races on it go round as before, and nothing that counts on a closed road changed.
  Earlier Forest lap times are of another distance: they stay in their own files.
- **Pace notes** (`race/sim/PaceNotes`), worked out from the road's heading: each bend's side, a grade from 1 (tightest) to 6 by its
  smallest radius, long, tightens, opens, hairpins, crests and jumps, and the metres of road to the next. The grades' bounds (20, 35,
  60, 100, 160 m) are priors: real scales are each crew's own. Shown as cards, the next call and two after it; a call comes
  60 m and five seconds ahead and goes halfway round its bend.
- **The co-driver's voice** (2026-12-25): every phrase a note is made of, 152 of them, is spoken beforehand by [Kokoro](https://huggingface.co/hexgrad/Kokoro-82M), a neural voice ("bm_george", a British man; Apache-2.0, `THIRDPARTY.md`),
  by `race/assets/make_codriver.py` into `codriver.voice` (2.6 MB), which the game only plays back. It took over from Flite on 2026-12-26 (the owner: "very low quality"). Piper, the other one at hand (`../number_please`), makes a phrase in 96 ms to Kokoro's 716 and in 152 MB of memory to 469,
  which matters only to whoever makes them; the owner chose Kokoro for its quality. George was the steadiest of four voices over 47 phrases (how long each takes against what its words should: 1.8 % apart, Piper's best 5.9 % over all of them). No recogniser has checked the words; the owner listened to a run of them and approved the voice (2026-12-26). They are put through what headset microphones pass, 300 to 5,000 Hz: sellers' figures are 300-5,000 for an [aviation one](https://personalcare.manualsonline.com/manuals/mfg/sennheiser/hme_25ka2.html?p=6) and 300-8,000
  for a [rally one](https://aerodiscount.com/en/headsets-pilot-airplane/84-racer-headset-aerobatics-or-open-canopy-aerodiscount.html), both read in a search's summary. `NoteReader` says each note as it falls due and the last one is finished, "into" where one runs into the next, and the distance after it if there is time; an obstacle
  from 15 m and five seconds off. At 24 m/s every note on the three stages is said at least 6 s before its bend. `es::Speech` plays them straight to the ears, as a helmet's earpieces do, in every view, and takes 3 dB off the car meanwhile. Measured in the rally car
  on the Forest stage: 3 to 6 dB over the car between 500 and 4,000 Hz, then raised by 3. How fast it speaks and how loud are **priors**. **C** in the menu turns it off.
- Not in: notes in a race round a stage or for the computer drivers.

### 16.45 What a stage's road is made of: gravel, tarmac, snow (2026-12-25)

A layout's `Cover` decides its road's surface, its verge, what a rally setup fits, the dust and the picture. Three stages:
the **Forest** (gravel, 6 km), the **Pass** (tarmac, 5.2 km: five hairpins one over the other, then faster bends) and the
**Winter** stage (snow, 5.6 km: fast, hardly a corner under 45 m).

- **Tarmac**: 6.4 m wide, no ruts or washboard, an edge that only frays; ditches as on gravel. Its crests are eased (0.36 to 0.6 m in
  26 m each way): with the gravel road's, cars at tarmac speeds landed on the entry to the next bend. **Cut corners**: inside every bend
  under about 140 m the verge is dragged on to the road (`Track::dragged`), thinning out over its first metre or so. Loose stone there
  takes up to a third of the grip (a prior: down to near loose gravel's own); in the rain it is a film of mud.
- **Snow**: a road 7 m wide between ploughed banks (`Track::snowbank`, 0.24 to 0.62 m over the road's edge) with deep snow beyond.
  Packed snow's grip is 0.40, as measured for winter tyres ([Lund University](https://lup.lub.lu.se/search/files/4590032/8627412.pdf)).
  With **studs** (`TyreParams::snowBite`) a rally car has 1.02 of what its gravel tyres find on gravel: Pirelli's drivers find the grip
  "similar to, or slightly more than" it, but letting go "like an on-and-off switch"
  ([Pirelli](https://www.pirelli.com/global/en-ww/race/racingspot/rally/why-tyres-matter-in-sweden-62442/)), so packed snow is less loose
  than gravel. Deep snow (0.32, dragging as a gravel trap does), the banks' sizes and wet snow (0.70 of dry) are priors.
- **What cars wear** (`withSetup`'s third argument): the rally setup on tarmac is lower and stiffer than on gravel, with a soft asphalt
  tyre (1.08 of the road tyre's grip); on snow it is the gravel car on studs. Every other car on snow, slicks included, is put on
  winter tyres. All priors but the grip above.
- **The computer drivers** keep in hand on studs what they keep on gravel (a sixth of the grip); counting on all of it, the electric car
  ended in the trees. On a loose road they plan on half their downforce: the open-wheel car hops there, and ran off the Winter stage.
  Its loose-road setup lifts its floor with its springs (70 mm in front, 50 behind). All priors.
- **The picture**: tarmac mended in lengths and cracked along its edges, a worn middle line, broken stone where it ends; snow lying in
  lumps, polished where the wheels run, on the boughs and up one side of the trunks, only firs in the wood, powder in the wake.
- Snowfall: §16.48. Not in: snow lying on cars and tents, ice, a surface that ruts or breaks up as cars pass.

### 16.46 The 4x4 courses (2026-12-25)

The **Quarry**, 1.8 km through the woods with twenty obstacles, and the **Ridge**, 2.2 km on a hillside with twenty-three, driven alone against the clock at a walk: no races, no computer driver, no reference
laps (`Track::layoutRaced`). Their cover is `Cover::Earth`, and each has its own list of obstacles (`Track::trailParts`), each a height over the
trail as a function of the metres along and across it, laid on in `Track::query`: whoops, axle twisters, climbs, rocks, gullies,
side slopes, steps, sand, ruts of mud, fords.

- **Sizes**: climbs of 25, 33 and 50 %, and one of 58 on the Ridge, gradients vehicles are proved on (the MVEE's test hills at Chertsey); a side slope of 36 %
  (US light trucks are asked for 40). These came from summaries of web searches; the pages themselves were not opened. All the
  other sizes are priors, set so that the pickup off road gets round and a road car does not.
- **A wheel on an edge**: the tyre meets the ground at the point of its circle that the ground reaches first, tried at eight places
  round its lower half, and is pushed from there toward its middle. That is what lets it climb a step or a stone. Only on this
  course: elsewhere the ground is smooth on a wheel's scale, and the foot alone is asked for.
- **Surfaces**: sand (grip 0.50, rolling resistance 0.15), mud (0.36, 0.11: between Caterpillar's 8 and 14 % for soft haul roads),
  bare rock (0.80). Priors but the mud's rolling resistance.
- **Fords**: water level between banks (`Track::fordLevel`), 0.5 to 0.7 m deep, its shores wandering by up to 1.6 m. The silt's colour and the raggedness of the woods it mirrors (and wet roads mirror) are priors. Each wheel, and the body from its floor down, pushes
  it aside with a block's drag (coefficient 1, a prior). Floating and drowning: below.
- **Off-road setup** (the rally setup on this course): springs softened to 0.8 of their frequency, 0.17 m of travel at least, anti-roll
  bars all but let go, the body 5 cm up, a mud tyre at 1.4 bar. The **pickup** is its four-wheel-drive version: both axles tied
  together, low range 2.7:1 (**V**, at walking pace only: no synchromesh), a lock for each axle (**L**). On a pad, left and right on
  the cross.
- **What gets round** the Quarry (a patient driver at 2.5 m/s, first gear): the pickup off road, in 11 minutes, or 5 at 5.5 m/s; so do the other
  two four-wheel-drive cars in this setup. As it is sold the pickup stops on the 33 % climb. Two-wheel-drive cars in this setup stop
  on the 50 % one (one at the twister before it), and the open-wheeler on the first whoops. The pickup off road gets round the Ridge too, at 4 m/s in ruts of its own (tested); as it is sold it stops on the 58 % climb. The other cars were not tried there.
- **The belly** (2026-12-25): on these courses 21 more points down the middle of the floor touch the ground. Before, only its side edges did, and a stone or a crest between the wheels went through it unfelt. Each slides at the 0.4 of the rest of the body.
  The computer's driver, every car, no winch: the electric car as sold used to get round all three; now it grounds on rocks at 83 % of the Ridge and 40 % of the Moor (it still gets round the Quarry, whose first rocks are 0.09 to 0.20 m), and the open-wheeler on the first rocks.
  Raised, on the off-road setup, the electric car still gets round all three: four driven wheels, 0.215 m under it and no intake to drown. The short 4x4 gets round all three either way, the raised pickup the first two; nothing else finishes any.
- **Signs**: the co-driver's cards show each obstacle's shape and name instead of the bends.
- **Ruts** (`Ruts`, 2026-12-25): sand and mud give way under the player's wheels, in cells of 12.5 cm. The n-th pass takes a rut to z1 n^(1/a), the multi-pass rule of forest and farm machines with a from 2 to 3 (2.5 here; read in a search's summary of
  Saarilahti's soil interaction model after Abebe, not in the papers), so the third pass makes 1.55 of the first and the eighth 2.3. A wheel that spins digs as if it had rolled as far as it slipped, and then has to climb out. The physics stands in the ruts, their walls
  included, and ground already pressed down takes up to half less work to cross. Five runs through the first sand leave 10 cm; the pickup off road still gets through. Drawn by lowering the ground's mesh and shading it from the same map, with the tread printed in the
  floor. A fresh start (Enter) levels them; R does not. **Priors**: 3 cm in sand and 3.5 in mud under 5 kN, depth with load^0.8, firm ground 22 cm down in sand and 10 below the mud's own ruts, a third of the soil heaped beside, half the drag, the darker floor.
- **Furrows elsewhere**: a gravel trap's bed and the deep snow beside a snow road keep the same map, for every car in a race. There only the height falls: the drag of sinking in is in those surfaces' rolling resistance already, so a trap stops a car in
  the same distance (tested, 106 m against 103 from 25 m/s). The mesh is too coarse there to sink, so the shader looks into the furrow instead (`intoRut`): along the eye's ray to its floor, and from there toward the sun for the shadow of its walls and of
  what is heaped beside; 0.25 ms with the screen full of trap (Vega 8, 1600x900). Beyond 29 m the old flat marks take over. Gravel's depth is what the trap's own drag asks for: the stones push about half way up the arc a wheel touches (a prior), so drag / load = tan(θ/2) and
  z = r(1 − cos θ); 0.20 to 0.36 makes 2.5 to 7 cm, taken as 5 under a road car's wheel (7 under 5 kN; it was 4). **Priors**: 16 cm at most in gravel, 9 and 20 in deep snow.
- **Mud** is thrown in clods and raises no dust.
- **The short 4x4** (`trail`, 2026-12-25): an open tub on a ladder frame, wheelbase 2.37 m, 31-inch mud tyres, two beam axles on leaf springs, low range 4:1, a lock in each axle, its lever pulled
  wherever the ground is not tarmac (`partTime`: tied axles would fight each other on a dry road). Mass, length and width as listed for the best-known car of the class ([auto-data.net](https://auto-data.net/en/jeep-wrangler-ii-tj-rubicon-4.0-i-193hp-1186));
  bore, stroke and compression of its pushrod six too ([AMC six](https://en.wikipedia.org/wiki/AMC_straight-6_engine)). Wheelbase, gear ratios and low range are from memory; the rest priors. Untuned, the engine model gives 325 Nm and 139 kW
  against 319 Nm and 142 kW (193 hp) listed. As sold it gets round the Quarry; the Ridge's 58 % climb asks for its off-road setup (tested).
- **Beam axles** (`springBase`): the springs stand inboard of the wheels, so raising one wheel works them by less: the roll stiffness an axle gives is the springs' times the square of (half their distance apart / half the track), 0.38 here.
  On the axle twister the lightest wheel then misses about 0.21 of the load it would miss with each wheel sprung alone (tested). Only the short 4x4 has it: the pickup's handling was set without it.
  The dampers stand further out, at 0.8 of half the track (a prior): as far in as the springs, the axles tramped at speed. A tall car on such axles tips before it slides, so the computer's drivers keep to 0.74 of
  half its track over the height of its middle (a prior; with 0.80 it still rolled over on the Pass). At 1.12 g by that measure it can be rolled by the player too.
- **The Moor** (2026-12-25): a third course, 3.4 km, 9 m wide, thirty obstacles over hills of its own, climbs of 9 m at 33 to 60 %, four bogs and three fords of up to 1.28 m. Ten of its obstacles have a
  gentler side, where they are 0.4 of the size (`TrailPart::easy`; the cards say "keep left" or "keep right"). The trail is levelled at every pool, so that liquid lies level. The short 4x4 off road gets round on the gentler
  lines at 3 m/s (tested in four parts); on the hard line at that speed bogs of 0.62 and 0.70 m stop every car tried. Sizes are priors. People stand back from the shores.
- **Deep mud** (`TrackHit::bog`): a liquid of 1,600 kg/m³ that yields at 500 Pa, over a firm bottom; the wheels and the body push through it, and a beam axle's housing rests on the ground between the ruts. **Priors**: no source was found
  for a bog's yield stress. A **tread packs** with mud within about 6 m rolled and throws it out above about 4.8 m/s of tread speed (weight of a lump against its hold; priors), and a packed one loses up to 0.7 of what its blocks add on
  loose ground. Low range is therefore too slow to clear a tread.
- **Deep water**: the body from its floor to its sills displaces water, a quarter at each corner, and fills slowly. Checked against full-size flood tests at UNSW as their summaries give them
  ([news](https://www.unsw.edu.au/news/2024/07/if-its-flooded-forget-it), [report](https://www.unsw.edu.au/content/dam/pdfs/engineering/civil-environmental/water-research-laboratory/publications/WRL-TR2017-07-Vehicle-Stability-Testing-for-Flood-Flows.pdf)):
  a small car of 1.05 t afloat at 0.6 m, a 4x4 of 2.5 t at 0.95. Our short 4x4 (1.7 t) still has 9 % of its weight on its wheels at 1.02 m, so ours floats a little late.
- **Drowning**: an engine whose air intake is under water, bow wave included (v²/2g, 0.35 m at most), stops, and starts again 8 s after it is clear. Turning slowly it takes no harm; past 2,200 rpm its connecting rods bend (0.6 of its power, unevenly), past 4,500 they break and it is done for (`Damage::drawWater`, with damage on). So the pickup must wade at a walk: at 2 m/s it crosses every ford of the first two courses, at 4 its own bow wave drowns it in low range. That an idling engine only stops and a fast one bends or breaks its rods: [Wikipedia, Hydrolock](https://en.wikipedia.org/wiki/Hydrolock); no figures found, so both speeds are priors. Intakes at 0.50 m, the pickup's at 0.90,
  the short 4x4's at 1.72 by a snorkel (priors).
- **The liquid's surface** (`Wake`): 64 x 64 cells of 0.25 m round the car, the linear shallow-water equations pushed by what the car displaces, drawn on the pools' own mesh with foam where it is steep; in mud the same, overdamped.
  Drawn at 0.42 of its height and foaming from a threshold set by eye. A look only: the car does not feel its waves.
- **Wet wheels** drip dry over some 15 m rolled (a prior). Until 2026-12-25 they stayed wet for ever in the physics alone (the game sets each wheel's wetness every frame, which hid it).
- **The winch** (**I**, the short 4x4 only): 40 kN, about 9,000 lb, the usual size for the class (from memory). Hooks to a trunk of at least 12 cm radius within 28 m ahead and winds in until let go or 2 m from it. The rope's stiffness, the drum's
  0.6 m/s empty and 0.15 loaded are priors. It needs no engine, so it pulls a drowned car out.
- **Tyres let down on the way** (**1**, **2**, standing still; a tenth of a bar a time, from 0.6 bar): the longer contact patch makes soft ground hold better by the square root of how much more the tyre is squashed, after the form of Turnage's mobility number
  (from memory), taken whole for sinking and half for grip (priors). In sand, 1.1 bar less gives 12.9 m/s after six seconds instead of 12.0.
- **Thrown water** (`Debris::part`): past 1.2 m/s the front wheels throw it aside at up to the car's speed, 30 to 60 degrees up; it breaks into drops and falls back (`DebrisKind::Water`). Amount and look are priors.
- **A driver for these courses** (`TrailDriver`, 2026-12-25; `ES_AUTODRIVE=lap`, for films and checks): each obstacle at its own pace (rocks, steps and gullies under 2 m/s, sand and mud at 4 to 5, the steepest climbs with a run at them), the gentler line,
  low range and its gears, the locks in at obstacles, easing off as wheels spin. Stopped, they back 16 m down and try again, harder, three times, then ask for the winch. Paces are priors. The short 4x4 off road gets round all three courses, and as sold the Quarry
  and the Ridge; the pickup off road the first two (nine and eleven minutes), and drowns in the Moor's fords. Its times are the ones to beat (`race/assets/trail_times.txt`, by `es-race-laps --trails`; shown on the timer until the
  best is quicker). No races there yet.
- **A stage's soaked edges take ruts too**: where rain has softened the gutter or ditch past a quarter, a wheel presses it as it does mud, by how soft it is there (priors), stands lower in it, and it is drawn cut, dark and wet with the tread's print. The road itself does not.
- **Set down on an obstacle** (R, or a start there) a car stood with a wheel in the ground, was thrown at its stop and broke it; it is now set down from where all four wheels are clear.
- **Its sounds** (`Splash`, layer 12; `Rolling`'s surfaces 6 to 8): water sounds by its bubbles, each ringing at Minnaert's frequency (3.26 m/s over the radius), as many of each size as counted in breaking waves
  (r^-10/3 above 1 mm, r^-3/2 below: [Deane and Stokes 2002](https://www.nature.com/articles/nature00967)), dying away by a rule from memory (van den Doel 2005). The loudness follows the power the car loses to the liquid: 1e-7 of it becomes
  sound, a third of that in mud, whose bubbles are few, large and damped. At 3 m/s the first ford takes 16 kW, 84 dB at 1 m. **Priors**: that share, the largest sizes, the number a second, everything about mud. No measurement was found of a car in a ford,
  nor of tyres on sand or mud: those two are priors by band (no tread slap, no pumped air; sand hisses). Bare rock is 4 dB(A) over a smooth road, a rough surface's figure ([TRL LR 601](https://www.trl.co.uk/uploads/trl/documents/LR601.pdf), from a search's summary). Nobody has judged them by ear.
- **Its braking**: 48 m from 100 km/h; [MotorWeek](https://www.motorweek.org/reviews/road_tests/1997_jeep_wrangler) measured 136 ft from 60 mph (44.5 m) on road tyres, a
  [brake seller](https://www.quadratec.com/products/12700_4300.htm) about 175 ft (57 m).
- Not in: rocks that shift, other 4x4s, a winch for the pickup, a rope that wraps round what it touches.
- **Rock** (2026-12-26): boulders and steps wore smooth, clean concrete's texture. They have broken faces some 0.45 m across, each leaning its own way, cracks between some of them, and earth on them, most where wheels climb. In the shading only: the shapes a wheel
  meets are as before. All priors, set by looking.

### 16.50 How high a car stands (`RaceCarSpec::raise`, 2026-12-25)

In `libs/vehicle/DESIGN.md`, §7.

### 16.51 A single-seater's downforce (`race/sim/GroundAero`, 2026-12-25)

In `libs/vehicle/DESIGN.md`, §8.

### 16.49 Glare round lamps at night (`race/sim/Glare.h`, 2026-12-25)

Part of the light entering the eye scatters inside it and lies over the picture as a veil round each lamp.

- **How bright**: Stiles and Holladay's rule, 10 E / θ² cd/m² for E lux at the eye, θ degrees off the lamp, in the CIE's form for small angles
  (10/θ³ + 5/θ² with an age term, at 30 years: [CIE collection on glare](https://cie.co.at/publications/cie-collection-glare-2002)). The 10 E / θ² was read
  in a search's summary; the small-angle coefficients are from memory and **not checked against the publication**.
- **E** is each lamp's candela toward the eye over the distance squared: headlamps and the lamp pod by the same beams that light the road, floodlights by the
  same lamps that light the circuit, tail lamps 8 cd and stop lamps 100 (within regulation 7's limits). Priors: 150 cd of stray light over a
  headlamp's cut-off, how all of them fall off to the side, the lenses' radii, and that the other cars drive dipped.
- **Drawn** as one patch a lamp (the 64 brightest) over the finished picture, after the eye's exposure, added so that it cannot pass white. It fades to nothing
  where it would be a three-thousandth of white. A lamp that is partly hidden (nine looks at the picture's depth) veils by the part in sight; one just outside the picture not at all, though a real one would.
- About 0.2 ms of the GPU's 21 in a race at night (busy machine). `ES_NO_GLARE=1` leaves it out. Mirrors show none.

### 16.50 Tail lamps (the shader's kind 14, 2026-12-25)

- **Brightness**: 8 cd running and 100 braking (regulation 7's limits are 4 to 12 and 60 to 185) from some 150 cm² of lens (a prior) are 530 and
  6,700 cd/m². In daylight a tail lamp can hardly be seen lit; a stop lamp can. After dark they are held to what the picture can show, as other lamps are.
- **Inside**: a row of reflector bowls, 58 x 50 mm and 26 mm behind the lens, a lamp in each, seen through the plastic's refraction, so they shift as the
  view does. The same on every car, and the bowls' size, depth and shading are priors.
- **Dark lenses**: amber ones signal turns, which nobody does here, and reflectors have no lamp; neither glows. Only red lenses at the back count for the glare (§16.49).
- **Fog lamps** (kind 1 of the part `fog_lights`): a bowl behind fluted glass with the bulb's cap in the middle, placed by each lamp's own extent. The shading is a prior.

### 16.51 The dials in the dashboard (`race/sim/DialFace`, 2026-12-25)

Each car's two dials carry its own scales, those of the HUD's dials (`DialScale`): revs by the thousand with red from its redline, mph, and for the
electric car the battery's power, below zero as it charges. The ticks, figures and units are flat strokes made for the car, and the needles read
the same scales; the marks every model shared are taken off as it loads. Figures shrink where a scale has many. The scale's 250 degrees and the lettering are my own.
- The single-seater has no dials: the screen in its wheel is printed with the same strokes each frame (`wheelScreen`), and turns with the wheel; the lamps above it come on in turn as the redline nears.

### 16.52 The pits (`Track::PitLane`, the ground shader, 2026-12-25)

- **Outline**: a 6 m lane that opens from the track's edge over 120 m and closes onto it over another 120, and beside it paving out to the wall
  (`paved`). Physics and shader hold the same outline, the shader for each pixel, so its edges do not follow the mesh's 2 m lengths.
- On the Grand Prix circuit and the Downs a bend puts the garages after the line, and the lane runs on past them (to 160 and 190 m). The 60 km/h limit
  still ends 40 m after the line, so that a handicap's starters from the pits lose what they did.
- **Paint and concrete**: white lines along the lane and across it where the limit begins and ends, working bays on slabs of concrete with a pair of
  marks before each garage. Sizes and stains are priors.
- Where the pits lie outside a bend with a gravel trap (the Club circuit), the trap stays and the bays give way to it.
- Between the bays and the garages stands the circuit's barrier, where the physics stops a car, and nothing else: a second wall with a mesh screen, 0.2 m before the doors, hid the garages and was taken out (2026-12-26).

### 16.53 The ends of the gravel traps (`Track::trapFrom`, 2026-12-25)

A trap is as long as its bend is tight, so it ended square across the run-off. Its track-side corners are now a quarter of an ellipse over its last 14 m, down to
the last 4 m before the wall, where the stones go on to the end of the tyres (sizes: priors). The physics and the shader use the same curve; the shader also
makes the edge ragged by up to some 0.6 m, which the physics does not know. The mesh carries the whole rectangle as gravel, with the distance to the
trap's end in its vertex colour.

### 16.54 Clouds with depth (`race/CloudDome.h`, 2026-12-25)

The clear sky's clouds were flat noise on a plane. They are now cumulus marched through as volumes, into a picture of the whole sky that is looked up each frame.

- **Shape**: a cover that comes and goes over 7 and 19 km, billows of Perlin's noise swelled by Worley's cells, their edges worn by finer cells, flat bases at 1,300 m and tops to 2,500, the denser the taller: the method of Schneider's cloud talks (SIGGRAPH 2015). Where they lie, how many (about a fifth of the sky) and how worn: **priors**, set
  against the look of real ones. Each place and hour has its own; they drift at 8.7 m/s.
- **Light**: a cloud of 0.3 g of water a m3 in 10 um drops takes out 0.045 a metre (3 LWC / 2 rho r). Toward the sun the depth is summed in six steps; light scattered many times over is a few sums, each weaker, less taken out and less pointed (Wrenninge's), set so that a thick cloud gives back about 0.8 of the sun and its base lets 0.1 to 0.15
  through, as the two-stream formula says. The sky's light on it and the haze between (a third gone each 14 km) are **priors**.
- **The dome**: 2,048 squares, stereographic, so the horizon has 0.06 degrees a texel, about a screen's pixel. It holds the sun's share, the sky's share, how far and how much shows through, so that colours follow the hour. Whole at once for a new hour or track; then made again when the car has gone 250 m under it
  or 40 s have passed, a strip a frame, and mixed in over 2 s, the old one shifted by the wind and the road meanwhile. The sky costs 0.57 ms a frame where it cost 0.89, the strips 0.3 on the mean.
- **Their shade on the ground**: the depth of cloud between each place and the sun, over 14 km round the car at 27 m a texel (the sun's half degree blurs an edge by some 15 m). The clouds keep their shape as they drift, so the picture is only slid along, and made again when the car nears its edge. Every vertex looks it up (the
  fragment shaders have no texture to spare) and all that is the sun's there is scaled by it; 0.12 still comes through, scattered (a thick base's share, above). In it the eye makes up half of what it does for an overcast (§16, `overcastLift`), over 1.5 s: **priors**. A sun under some 18 degrees shines in beneath the clouds, fully under 8: a prior,
  or evenings would be nearly all shade.
- **High thin cloud** (`cirrusShape`, `ES_CIRRUS`): ice at 9 km over a round earth, fibres drawn out along a 28 m/s wind and bent as they fall, in patches; up to 0.3 of optical depth straight up (0.03 to 0.3 is what is usually called thin and visible), more on a slant. Light meets it once, forward most of all, so it shines round
  the sun and is faint away from it. How much there is goes by place and hour, from none to most of the sky; that, the fibres' sizes and the way it scatters are **priors**. It takes nothing from the sun on the ground.
- **Not in**: the overcast of rain is as it was; the dust's and the car's reflections keep the sky's own light. The sun's heat on the road does not fall in the shade.

### 16.55 Phones: thumbs, and what a phone's graphics allow (`race/sim/Touch`, 2026-12-26)
**Textures.** OpenGL ES 3.0 promises a fragment shader 16 textures; the owner's phone (Chrome) allows 13 and refused the cars' program (16)
and the ground's (14). No program may read more (`kMostTextures`; `ES_SAMPLERS=1` counts them: do it in the browser, whose compiler also
counts what only a path never taken reads, so `surfaceText` gives each program's unused textures the name of one it uses), and no texture unit is numbered past 23. The cars' two shadow maps
are layers of one texture, and the cars' program no longer holds the ground's textures for it. Uniforms are 240 in the largest program, vertex and
fragment together (224 are promised to each alone).
**The start.** The page (`web/race.html`) runs it a step at a time and says which: the browser decodes the pictures, `es_warm` lays the circuit out, then the graphics start.
A failure is shown with what was printed, and a start that never ended is named at the next. On a phone textures are half size each way (a quarter
of the memory) and the quality starts at "performance".
The picture is drawn smaller, down to half each way, while frames come later than 36 a second, and larger again once they do not
(`FrameFit`: the median of 60 frames; a step that gains less than 5% is taken back, as it is then the processor that is late).
**Steering.** The left thumb: where it comes down is straight ahead, 62 points (some 10 mm) to either side is full, and beyond that the middle follows it,
so turning back answers at once. It sets the same share of the tyre's peak slip as a gamepad's stick. **Pedals.** The right thumb: how high it rests on a pedal is how far
that is pressed. **Gears** change by themselves by the computer drivers' rules, or are the player's; + and − beside the pedals work either way (while the gears change by themselves, a press holds the chosen one 4 s, a prior); "BACK" is reverse. The menu shows one car and one page of choices
at a time, large enough for a finger; the tyres' pressures are a row for each end, less at its left and more at its right. A second row of buttons holds what only this car or
hour has: a 4x4's LOW, LOCK and WINCH, and after dark BEAM; an electric car has REGEN+ and REGEN− in place of + and − (with the gears the player's, they do that themselves). BEAM is lit while the main beam is on. Sizes and travel are priors, for the owner's thumbs to judge.
**Turned and unfolded.** SDL stops following the canvas once the page is full screen, taking that for its own doing: the picture kept its old shape, squashed, and taps fell beside
their buttons. The page keeps the news of the full screen from it and passes on every change of the canvas (`ResizeObserver`). Taller than wide, the menu's buttons lie over the pedals, the dials
under the lap timer, and the camera opens until it sees as far across as in a window 3 wide by 4 high. A phone draws at most 2 million pixels (a prior; unfolded, the owner's has 4.5 million). Check: `TURNS="390x844 800x830"` with `tools/web-shot`.

### 16.56 Creeping at idle (`RaceCar`, `kCreepG`, 2026-12-26)

In `libs/vehicle/DESIGN.md`, §9.

### 16.57 Stills that read as photographs (2026-12-26)
The owner's aim: a still should be taken for a photograph. For now that is judged on fixed views as a perfect camera would take them (no blur, no lens),
in clear weather at midday; rain and low sun come after. `tools/still-set` draws the same seven each time.
- **The clear sky** (`SkyTable`): sunlight scattered by air (Rayleigh, Bucholtz's cross-sections) and haze (0.1 at 550 nm, Ångström 1.3), dimmed by 300 DU of ozone, at 16 wavelengths,
  with light scattered more than once after Hillaire (2020), seen through Wyman's fit of the eye (2013). A 48 x 64 table, made in some 35 ms when the hour changes. On level ground it gives
  16.8, 13.3, 6.8 and 1.9 klux with the sun at 57, 30, 10 and 2 degrees; the game's published figures are 15, 13, 8 and 1.5. It took the place of Preetham's fit, whose blue was pale and
  turned pink low down. Priors: the haze's forward lean (0.76) and whiteness (0.92), the ground's albedo (0.2); the ozone and solar tables are rounded, from memory. The white balance is
  as it was: the start line's tarmac measures 83, 83, 83 under it. (Made warmer with this sky at first, 1.055 and 0.882, it gave 85, 83, 80 and grass of saturation 0.45-0.47;
  the photographs' is 0.43-0.45, and it is 0.38-0.45 again.)
- **The trackside camera** stands 5 m up and just behind the fence, over its mesh, not looking through it. With a long lens (under 35 degrees) the drawn grass is round what it looks at, not round the camera.
- **The driver** (`DriverPose`, `race/assets/make_driver.py`): a person in a helmet, suit and gloves in every car, their hands on the rim. The arms are found from the car's eye point and steering
  wheel: two bones of a 1.75 m person's lengths (Drillis and Contini's shares of the height).
  The hold is the owner's description and marks (2026-12-27): the palm rests on the outside of the rim, which crosses the hand on a diagonal from the index finger's last joint to the little finger's knuckle. `race/assets/grip.py` solves the hold: from a relaxed hand's bends (priors, more towards the little
  finger) it finds the hand's place, every joint and the thumb together, so that all but the first bones lie on the rim with flesh pressed 2 mm flat (a prior), none goes through it, and the hand stays near the forearm's line. The index finger bends 27, 31 and 22 degrees. The ball of the thumb rests on the rim's near face, and the thumb bends round its inner side towards the middle finger's last joint. Elbows hang straight, so the forearms run within 10
  degrees of parallel and rise 39 to 55; an elbow lifts only as its hand nears the wheel's top. The hand rolls round the rim to spare the wrist, 21 to 30 degrees off straight with the wheel straight (35 in the supercar, 40 in the open-wheeler). The steering wheels came 4 cm nearer for this
  (47 cm ahead of the eye in most cars; not the supercar's or the open-wheeler's), and elbows are bent 92 to 103 degrees in most. The roll and lift are priors. An open-wheeler is held lower, by its short grips. Its cockpit has high sides up to the helmet's mouth, which hide the shoulders, and foam in a horseshoe round the helmet, 2 cm clear of it (heights are priors, fitted to our driver).
  The hands go round with the wheel to 100 degrees, past which the rim is fed through them (a prior).
  From the driver's seat the head is not drawn. A coarse set serves the shadows and anything over 4.5 m off (9 at the best quality): with the fine one everywhere, eight cars took 4 ms a frame; now
  some 0.45 (`ES_NO_DRIVER` leaves them out). Thicknesses, folds and colours are priors. Nobody shifts gear with a hand yet, and there is no co-driver.
- **Daylight in a cabin**: it comes in through the windows. Rays over the car's voxels find how much sky and how much ground each corner of the cabin sees; the wheel and the driver take it from six ways at
  the driver's chest. Glass passes 0.75; what the cabin's own surfaces pass on is worked out too (§16.59). Before, a cabin was lit as if it stood outdoors. `ES_CABIN_LIGHT=1` prints the shares.
  From the seat of a closed car, by day and dry, the exposure is up by a stop (§16.59).
- **The rally car**: bumpers that stand proud of the body, a boot lid that carries the plate, recessed fog lamps, silvered headlamps, reflectors, towing eyes, a diffuser with fins, bonnet pins, a fuel flap and aerials.
- Still giving it away: the other bodies' plainer shapes from outside, the back rows of the crowd. (Buildings: §16.58.)

### 16.58 Buildings in shade, and the crowd (2026-12-26)

A flat wall in shade is what most gave a still away: one grey from edge to edge. In a photograph it is darker under a roof, lighter near sunlit ground.

- **The daylight on a building** (`SceneryLight`): each corner of the pits, stands, tower, gantry, trucks, marquee and marshal post knows how much of the sky's light
  reaches it, how much of the open ground's, and what its own building passes on. Rays (cosine-weighted) are cast from the corner through the parts; what
  they strike sends on half and half of the sky and ground it faces, times its colour. The first two are geometry and are tested against the closed form for a square overhead.
  What the building passes on also takes 0.33 of the sun on level ground, for the part of it that stands in the sun: a **prior**.
- **It is kept in a file**, `race/assets/buildings.light` (three bytes a corner), since it takes some 3 s to work out. A shape's number goes with each part, so a file made for another model is
  refused and the light worked out at the start instead. After `make_buildings.py`, run `es-race-laps --light`; a test says if it was forgotten.
- **The models** (`make_buildings.py`, not Sculta): the light is carried by corners, so faces are divided evenly, some 2 m apart. Sculta's unions leave slivers, and dividing those
  ran to 900,000 triangles. What the game counts on (the stand's steps, the garages' spacing) is in the script's head; other sizes are **priors**. The hotel, hangar, bridge and town blocks have no such light yet.
- **The crowd**: the seated near the eye are the standing figures (§16.45) with hips and knees bent, in place of blocks. Each row gets its own share of daylight from the same rays, facing the track.
  The nearest form is 4,000 triangles a head, so at "normal" it is only for those within 8 m; up to 32 m they have 550.
- **Exposure**: at noon a third of a stop more (1.28), none in rain. The stills' brightest twentieth stood at 146 of 255 against a median of 187 in race photographs; now 152 to 172.
- **White balance**: back to the one matched to race photographs (§16.57). A warmer one, tried for a day, put the grass over the photographs' saturation.
- **What is too thin to see is left out**: a run of 128 triangles whose broadest is under 0.15 of a pixel across is not drawn.

### 16.59 Cabins (2026-12-26)

By day a cabin's roof lining and dash were near black, without shape or grain.

- **Light off the cabin itself** (`Renderer::buildModel`): what one guessed figure (0.12 of the mean of all corners, some of them on the lining's hidden upper side) stood for is now gathered. Each ray that
  strikes the cabin brings what the surface there gives back, by its own colour, of the sky, ground and sun that come in to it, in cells of 12.5 cm, three times over. The sun's patches are taken as lying
  where the sky is seen from, on the mean, not where they are at that hour. A lining's corners take the middle value of those within some 20 cm, since it is cut into long slivers. `ES_CABIN_LIGHT=1` prints the shares.
- **No trim is darker than 0.035**: a **prior**. The models' blacks gave back 0.001 to 0.007. No published figure for trim was found; a black car's paint gives back 0.05 of sunlight (Berkeley Lab).
- **Which way it comes from**: the light at the driver's chest, six ways, tells the grain and folds which side is toward the windows, and how much of the outside a sheen can mirror. Without it the grain was there and could not be seen.
- **Surfaces**: a hide's grain of 2 mm on dashes, a knit of 1 mm on linings, uneven sheen (all **priors**). The coupe's, hatch's, saloon's and pickup's linings are light grey; the others' stay dark.
- **Exposure**: a stop more from the seat of a closed car, by day and dry, in place of a quarter. The driver's views had a mean of 0.08 to 0.13 against 0.16 to 0.20 outside, so a meter that takes the mean would ask for a stop and a third.
  Against two photographs from a car's back seat at midday (Wikimedia Commons, "Driving On Tortola"): means of 0.148 and 0.114 and brightest twentieths from 0.600 and 0.495; the saloon's view has 0.148 and 0.594.
  A quarter to 0.29 of theirs is under 12 of 255, and 0.12 to 0.16 of ours: real cabins go darker still.

### 16.60 Window glass from outside (2026-12-26)

Every closed car's windows looked like black panels: the driver was hardly to be seen, and the sky not at all.

- **A bug, since 2026-12-20**: the shader told kinds of glass apart by colour, with limits for colours as the models' sources write them. The loader's are linear, so every window passed
  for a single-seater's smoked visor, 88 % opaque, and lamps' lenses for windows. The kind is now a label on the part (in place of a roughness glass has no use for).
- **What a pane mirrors is added, not averaged in.** The picture is kept as displayed, where blending by a share dims a faint reflection over a dark cabin to about a third. `paneOver` lays it on as a screen does:
  out = S + behind (1 - S) t, S the pane's own light as displayed and t = passed^(1/2.2). That is exact over black and approximate over brighter things.
- **Figures**: both faces mirror, 2F / (1 + F), 8 % straight on. A window passes 0.82 of the rest, for 0.75 in all. The sun strip 0.30, the visor 0.12 and a lamp's lens 0.95 are **priors**.
- **Not modelled**: the far side's panes, seen from behind through the near ones, neither dim nor mirror (their back faces are not drawn).

### 16.61 How much sky a place sees (2026-12-26)

In the first blind round (docs/COMPLETED.md) light "too even", with nothing passed between things, was what gave most pictures away. The sky lit the floor of a wood as it did an open field.

- **The sky's share** (`GroundMap::open`): for each of 512 x 512 places, twelve ways round, how high the tallest thing stands over the horizon on the map of tops (`Standing`, which wet roads mirror). A sky of
  even brightness loses sin² of that height each way. Worked out at the ground and 8 m up; clear of everything at 24 m. A wall at 45 degrees all round hides half, which is tested. What
  stands is taken as 0.85 solid: a **prior**.
- **What hides the sky passes some light on**: its own colour, under the sky and the sun (§16.64).
- **Who uses it**: the ground, cars, their cabins, people, grass and trees, looked up at their corners from the ground's own map (a third layer; no new texture). A leaf asks 3 m outside its place,
  since on the map a crown is solid. Buildings keep their own (§16.58). What a surface mirrors is not dimmed by it.
- **Shade under leaves**: a shadow on grass and bark let 0.45 of the sun through, on leaves too; now 0.06 and 0.22 (**priors**).
- **Wax**: needles and leaves mirror white. Facets turned every way send on a quarter of what they mirror as a matt surface would; Fresnel at half the angle from sun to eye, held at 0.12, and a
  twentieth of the sky (**priors**). Before, the sunlit crowns' brightest twentieth stood at 85 of 255, against 146 to 178 in three photographs of a Finnish stage; now about 105, and
  their saturation 0.29 from 0.44, against 0.19 to 0.22.
- **Exposure**: up to 0.55 more where no sky is seen, by the mean share within 15 m of the eye: a third of a stop in a wood (a **prior**).

### 16.62 Paint, and what it mirrors (2026-12-26)

The first blind round called the paint plastic on most cars, and rims' edges soft.

- **What it mirrors** was drawn 128 pixels to a face of the cube, 0.7 degrees each. Now 256 at normal quality and 512 at high (`Quality::reflections`), read at the mip whose pixels are as wide
  as the GGX lobe. The road is beside the car, not far off: a ray that goes down is followed to it, so a door mirrors the car's own shadow and the road's edge where they lie.
- **Other cars** mirror what stands round the player's, out to 25 m and fading by 60 (**priors**); before, only the sky.
- **Metallics** (the models' `metallic` from 0.2 up; below it a plain pigment): all flake, roughness 0.45, over a quarter of the matt colour, under the clear coat. Judged by the **flop index**,
  2.69 (L15 - L110)^1.11 / L45^0.86, how much a colour darkens from beside the glare to away from it. Reported for car metallics: [11](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/9249330)
  to [12](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/8361557), [over 22](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/10590280) at the most, and 6.5 where a
  metallic look begins. Ours, worked out from the shader's formulas: 11.5 to 13, the darkest 15 to 20; before, the rally car's blue 1.8 and the paint list's blue 5.8. The colour at 45 degrees
  is kept to within some 3 of L.
- **Alloy wheels** are lacquered the same way (that all are finished so is a **prior**).
- **Orange peel** fades out where a pixel is as wide as its ripples; under a sharp reflection it had broken into specks.

### 16.63 Finer shade: wheels and tyre walls (2026-12-26)

- **Wheels** (`WheelShade`): a rim's shade had been a formula of depth, which left the barrel as bright as the spokes. When a car is loaded its rim and disc are cast on a grid of 5 mm cells, and 48 rays go
  out from each corner of the rim: past the face is day; the arch side and the tyre are dark. Light bouncing about in the wheel (each surface giving back 0.4: a **prior**) fills it: open / (1 - 0.4 (1 - open)).
  Tested against the share of the sky seen from the bottom of a well.
- **Tyre walls**: a stack stands between two others, so the daylight between them is known exactly from the angles past its neighbours (for the row behind, past the two in front), and the sun is
  followed past the same two to find the shadow each throws. The groove between two tyres keeps 0.12 of the light, and paint sends back 0.7 of its colour (**priors**).
- **What is baked and what is not**: the shares of light (these, cabins §16.59, buildings §16.58, the sky map §16.61) hold at any hour and in any weather. Finished light and sun shadows do not, and are not baked.

### 16.64 Light passed on by the side it comes from (2026-12-26)

What hides the sky from a place had sent back its colour as if half of it stood in the sun, whichever way it faced, and the ground's share was a leaf's green even between houses.

- **`GroundMap::bounce`**: each place keeps what it sees twelve ways round (its colour, its share, how far). When the hour changes, each is lit by the side it shows: the cosine to the sun, less
  where the ground before it lies in shadow. So a red wall in the afternoon sun colours the road before it, and one in shade does not (tested). **Priors**: a wall whose foot is in shadow counts
  as 0.3 lit; a tenth comes through or round what is lit from behind.
- **Buildings** look the map up 3 m before the wall, not inside it, and count the half of the sky the wall faces. Splitting the town blocks' and hotel's faces so that their corners could carry
  light of their own (§16.58) was measured and left: at 4 m a hotel is 75,000 triangles in place of 4,600.
- The ground's shader carries the colour in slots others left free (`vCabin.y`, `vLightNear.w`, `vLightFar.w`: the sun's maps are parallel light, so w is 1): one more varying there takes 2.6 ms on the PN50.

### 16.65 Pines, and trunks in the shade (2026-12-26)

The first blind round said the trees merge into a flat background. Beside photographs of a Finnish stage two things stood out: that wood is pine and birch, ours was all fir; and its trunks are grey and rust where ours were black.

- **Pines** in place of the grown firs: Poly Haven's Pine Tree 01, two pictures and a bough cut from it. Near ones carry 28 boughs in seven whorls (they had 15). The bark goes from grey to rust 4 to 8.5 m up. The needles'
  green, the rust and its height are by eye from the photographs: priors.
- **Two errors in the shade.** A trunk asked how much sky it sees 0.9 m from its middle, inside its own tree on the map; now 3 m, as leaves do. And `skyAmbient` holds the mean ground below as well as the
  sky: §16.61 dimmed both by how open the place is, then the ground's own light (§16.41) took the whole mean off again. Everything upright in the shade was too dark: trunks, people, walls, cars. What was dimmed of the mean now goes back.
- 0.3 to 0.4 ms a frame on the PN50 (Forest, 31.2 to 31.4 ms mean behind the car, 32.1 to 32.5 from the seat). Not done: birches are few.

### 16.66 Crowns whose boughs shade each other (2026-12-26)

A whole tree's picture was lit as one smooth round crown, so a wood of them was one green wall. Now Blender renders each tree (seven of them) in plain grey under a soft lamp from the left, the right,
above and the viewer's side (`render_plants_light.py`; `s_*.png`, 512 square, 10 MB on the GPU), and the leaf shader blends the four by the squares of the sun's direction in the picture's frame. This is the six-way
lighting used for smoke, with the ambient cube's weights: undersides go dark, the far side of each clump too, and trees part from those behind.

- The pictures' own colours were taken under an even white sky, so each light is divided by the mean over all sides. What comes from behind is 0.6 of the darker side, and the sun's gain is 2.8, set so that the
  spread of light and dark nears that of photographs of such a wood: priors. Far trees' tones now lie at 49 to 111 of 255 (5th and 95th percentile), and a photograph's at 41 to 148.
- A tree's shade on itself is in the picture, so it asks the sun's shadow map from 2.5 m outside its crown, for what others throw.
- 0.3 to 0.5 ms a frame on the PN50 (Forest: 31.3 to 31.6 ms mean behind the car, 32.4 to 32.9 from the seat). Shrubs, boughs and leafy clumps are lit as before. Not done: a picture for each side of a tree; far ones are still
  three crossed pictures.

### 16.67 A gravel road's stones and edge (2026-12-26)

Against three photographs of a Finnish stage our gravel was too yellow (blue 0.75 of green; theirs 0.79 to 0.93), too even, and faded into the grass as a blur.

- **Colour**: the scan turned greyer (0.95, 1, 1.13); in the picture blue is now 0.84 of green. The quarry's and moor's earth keeps its own.
- **Stones** (§16.17's, in the shader) are larger, up to 7 cm across, there are more of them, and each throws its shadow away from the sun. Sizes, shares and the shadow's length are priors. A stone's shadow is drawn in a tree's shade too, faintly wrong.
- **Edge**: within 0.9 m of where the road ends, gravel and grass mix by the piece, 2 to 7 cm, where that is wider than a pixel.
- Nothing measurable a frame on the PN50. A third size of stone took 2 ms by itself, wherever it was drawn, and was left out.

### 16.68 Birches, lamps, mirrors, hands, tarmac (2026-12-27)

The rest of what the first blind round named that shows in a still. Shapes and shares by eye from photographs: priors.

- **Wood**: beside a stage 46 of 100 trees are pines, 22 firs, 24 birches (they were 34, 44, 14). A birch is 14 m, slim, bare for its lower half, its leaves in small clumps on steep limbs. A pine's trunk is 0.165 m in radius, not 0.21
  (`ForestTree::trunk`, struck as drawn).
- **Headlamps** were pale flat discs. `buildModel` gives each lens and bowl its own place across and up (`lights_front`, `reflectors`, piece by piece; a strip of light is left alone), and the shader makes the lens bulge, clear and dark but for what
  it mirrors and the lamp deep in it, and the bowl hollow, so that it shows the road and sky upside down.
- **Mirrors** of the rally car, coupe and GT: `mirror_m` in `common.sculta`, a flat back and a front that curves away, on a proper foot.
- **Hands**: the fingers come round the rim onto its near face. They had ended on its inner side, like a row of beads.
- **Tarmac**: the scan's texels vary by 117 % of their mean, and in the two photographs at hand with clean tarmac in front it is far smoother. Its colour is brought half way to its mean; the mean is as it was.

### 16.69 Mown turf, and cars that stand on the road under cloud (2026-12-27)

- **Mown turf**: from a trackside camera the drawn tufts (6 cm) lay on it as dark flecks, shaded at the foot as tall grass is. Short ones are now lit to the foot, and the ground's own clumps vary by 15 %, not 24 %. Brightness varies by 12.2 % of its mean
  (14.0 % before); the one photograph of a circuit's infield measured has 12.0 %. Tall grass is as it was.
- **Under cloud** cars seemed to float: the dark under them began 15 cm inside the outline, which suits a sunny day, when the sun's shadow does the rest. Now, as the sky's share of the light goes from 50 to 90 %, that gives way to the share of
  the sky the body hides (`skyHidden`, ContactShadow.h: view factors of a wall and of a slab's gap): nearly all beneath the middle, half at the sill, a quarter at a corner, 15 % a metre off. By geometry, but for the body's height (1 m) and the 5 %
  that comes in off the ground, which are priors. In sunshine and after dark nothing changes.
- **The resin beside a gravel trap** was one smooth film (roughness 0.26), a sheet of white against an evening sun. The film follows the stones: where a pixel covers several, their tilts (16 degrees rms, a prior) widen its shine to a roughness of 0.65.
- **Splashes** of raindrops were hard-edged cups, all alike. Most are now small, and each lip breaks into jets of its own (shapes: priors). **A headlamp's bowl** sees its own housing too, so that a grey sky no longer turns it solid white (how much: a prior).

### 16.70 The second blind round's notes, first part (2026-12-27)

Scores went from 5 to 7.5 (the grid) and 7.5 to 8 (the Forest from behind); six views stayed where they were. What the notes named, and the cause found for each:

- **Cars that seem to float, in sunshine too.** The dark at a tyre's foot was a patch 44 cm wide with its soft edge, under tyres up to 38 cm wide, so it hid beneath them; and §16.69's sky was only taken away under cloud. Now every tyre and body
  hides its share of the sky (`skyHidden`; a tyre as a block as wide as it is), and that share is taken from the sky's part of the light alone (`contactShade`): the sun's shadow map says how much sun is there. A fifth at noon in the open, nearly all in
  the car's own shadow. The tyre's block (0.55 of its radius long, 1.6 high) and the reach (0.42 m) are priors.
- **Ground that goes smooth.** Each mip averages four texels, so a scan was plain grey some 15 m off. `keepDetail` makes the mips when the game starts, each departing from the mean 1.32 times more than the last, up to 3 times (normals 2): priors. 160 ms at the
  start and nothing a frame; the same in the shader cost 1.4 ms. The tarmac's contrast, halved in §16.68, is back to 0.8 (a prior): the note then was of speckle close by, now of a road too even.
- **Barriers like one painted block.** A circuit's are 4 m blocks with a foot and a slope, a 2 cm gap, up to 5.5 cm out of line and 3.5 cm out of level (priors), with ends that show.
- **Trees that pop.** Over the last 0.15 of a detailed tree's reach its two forms share the pixels. The share travels in the layer's hundreds, and both the depth pass and the colour pass must ask `givesWay`, or holes open. Small plants grow in over half their reach.
- **People all watching the car.** `gazeOf`: each looks at one thing for 3 to 8 s (a car, the road, whoever is beside them, a telephone), and stands up to 86 degrees off the road; 88 % turn to a car that comes by. More ways to hold the arms. Shares are priors.
- **Dust.** On dry dirt stages the haze is three times as thick (0.0005 /m) and cars start with a film of dust, which dulls their shine. Priors. Clear air is 0.00015 (26 km of visibility; the Met Office calls 20 to 40 km very good), a town's 0.0002; all were two to two and a half times this until 2026-12-27, and lifted the blacks of what stood 100 m off toward a low sun to seven times a photograph's.
- **Shadows of poles and signs**: the fine scenery shadow map lay round the eye, so a trackside camera saw its subject and all behind it in the circuit's coarse one, where
  nothing thin shows. For a long lens it is now 280 m across and lies 60 m past the car; else 160 m, 25 m ahead of the eye. Beyond that thin things still cast nothing.

Later the same day:

- **What photographs have and the stills lack, measured**: 1.6 to 8.3 % of a photograph is near white (every channel over 0.9), of ours 0 to 0.18 %. The tone curve is not the cause (it puts a sunlit
  white of 0.8 at about 0.9), and [Gran Turismo 7's](https://blog.selfshadow.com/publications/s2025-shading-course/pdi/supplemental/gt7_tone_mapping.cpp), tried on our stills, made them flatter and greyer: not taken.
- **The sun in lacquer, glass and lamps' covers** is as wide as the sun, with a sixth of it thrown wider by dust and scratches (a prior). Glints now reach white, but they are small: the share above hardly moved. White things have to supply the rest.
- **White things**: a third of parked cars and most vans are white; every other transporter; kerbs' white is 0.68. More of them stand in the paddock and the car parks, as far as the 84 MB of baked scenery allows. Stages have groups of 5 to 8 people. Priors.
- **Cracks sealed with tar**, black squiggles along and across the road, 3 mm proud as the painted edges are. How many and how wide: priors. Looked up only where there is one, as the hairline cracks now are.
- **Lamps**: tail lamps' bowls 45 mm deep under a clear cover; headlamps slide behind theirs as one walks past (depths: priors).
- **The coupe's door** runs up into the window opening, so its outline is whole.
- **The rally car's rear window** falls straight, 35 degrees, to a fold at the boot lid; it ran out in a scoop, and the C pillars with it, for want of sections in the loft there.

From twelve of our stills turned into photographs by an image generator, and a real one (a circuit on a clear midday, Wikimedia Commons, "Brands-hatch.jpg"):

- **Contrast**: before the tone curve, colours are raised about the road's tone (0.141) to the power 1.25, each channel by itself, as a camera's own curve steepens the middle. (1.20 since the evening of 2026-12-27: the owner found it "a bit too contrasty at times".) Over sunlit road the
  photograph has the low sky at 2.4, white at 4.5 and woods at 0.20; ours had 1.55, 1.9 (a barrier) and 0.36. The sky's model was not at fault. 1.4 blacked out dark cars. It fades out between exposures of 3 and 6, for the night. A **prior**, set between those two sources.
- **Fence mesh**: matt round wire, lit as from where one stands (reflectance 0.27, a prior), and one layer of it; it was a flat mirror of the sky, drawn twice, a blue veil over what stood behind.
- **The coupe's A pillar** is 59 to 69 mm wide over the skin all the way up (91 at its foot and 26 at the roof before), its side windows' top one curve. `glaze.py` fits panes to the third degree and writes `_panesIn` itself.
- **The muscle car's front**: a crowned bumper, a square chrome frame round grille and lamps, the plate hung below, the stripes run to the edge.
- **Shadows under the cars nearest a trackside camera**: the other cars' map is placed from 8 m behind the camera on, not from 14 m behind the player's car.
- **Tail lamps in moulded sections**: red over the tail and stop lamps, amber outside, a reflex reflector along the foot, ribs 7 mm apart, one bowl and lamp behind each (`buildModel` gives each point its place on its lamp; round and
  square ones have one section; the electric fastback keeps its row of small lamps). They were a grid of glowing bowls. Where they divide, and their darkness: **priors**, after photographs.
- **Paint**: the models' colours are display values. The 4x4's orange came to 0.046 of the light and the coupe's red to 0.064; now 0.17 and 0.095 (**priors**). A shaded back gets 12 % of the open road's light, which agrees with a sum by hand.
- **Roll cages** (`race/sim/RollCage`): the six closed bodies without one of their own have it when they wear race paint: a main hoop with a diagonal, rails along the roof's edge and down inside the windscreen's pillars, side bars, crossed stays
  behind. Each point is found by a ray from the cabin's middle to the car's own skin, so it fits any body. Tested to stay under the skin and out of the driver's view ahead. Tube size and layout: priors.
- **Small stickers**: up to four behind each front wheel, two on each end of the rear bumper, one before the front wheel, two at the tail, on their own colours and up to 1.5 degrees crooked (priors). All names are invented.
- **Helmets under the roof**: the supercar's driver sat with their helmet through it; the eye is now 6.5 cm lower and 8 cm further forward (muscle car: 2 cm lower). A test measures every closed body.
- **Kerbs**: rubber dragged along the way cars go, most on the road's side, caught on the concrete's grain, heavier on some blocks; paint worn through there. **Edge lines** lose paint from the tops of the stones. **Barriers' white** is
  paint (0.70), flaked; it was bare concrete, whatever colour the wall was given. **Old tyre marks**: 3 to 14 long arcs through each bend (`layOldMarks`). Amounts: **priors**, after the pictures above.
- **Gravel traps' resin** has aged: thinner, its edge wandering over a metre, earth trodden in, loose stones flung back over it. **Turf** has straw in patches a pace or two across (`turfTone`, and the same in the tufts' `toneV`), and more bare soil
  by the tarmac. **Pine bark** gives back about 0.05 of the light, not 0.03. Amounts: **priors**, after the same pictures.
- **People at circuits**: marshals by the barrier in ones and twos, more at bends, and onlookers up to 26 m behind it, a spot every 20 m (`People.cpp`; how many: **priors**). The Grand Prix circuit has 1,127. The ground behind the barrier lies 0.3 m lower,
  so marshals show from the chest up.
- **Broad trees' bark** came green, as the leaves were tinted. In the pictures its blue is over 0.45 of its green, a leaf's under 0.4: by that the shader finds it, and gives it a grey brown and furrows (**priors**).
- **Snow stage**: the packed road has combed ridges along it, brown slush and grit in the wheels' lines, and round lumps 4 to 17 cm across at the banks' feet, each with its own shade. Snow on boughs lies in sharp-edged clumps over about
  two fifths of them, less far off, on duller needles; logs carry it on top. New snow gives back 0.70 of the light, packed 0.53 (**priors** inside the measured 0.5 to 0.9).
- **Wood's floor by a road**: within 4 to 14 m the scan keeps its light and dark but takes a dry needle's tan, with little moss (**prior**).
- **A stage is competition**: a car in rally trim on a stage wears its number and paint as in a race ("In races, on stages"; `Game::competing`).
- **The 4x4**: grey steel rims, hinge straps, hanging flaps, wings and flares of black plastic.
- **Black things' light**: the models' figures are sRGB, so rubber at 0.036 gave back 0.3 %. The loader gives rubber at least 2.8 % (USGS spectral library, a shredded road tyre: 0.0280 over the spectrum), plastic, hide and cloth
  2.4 % (black plastics 1.4 to 4 %: Unity, "Dark Dielectric Materials", 2018). Grilles, which stand for holes, stay.
- **Dust at a stage's start**: 0.30 of a film, soil 0.16, tyres 1.5 times the film (**priors**).
- **The ground's program is written for its track**: kind and cover are constants in it (`Renderer::groundFor`, one kept for each met). With the snow's lines in the one program for all, circuits took 2.3 ms more a frame on the PN50
  without a flake drawn, and the Forest 1.4; now neither is measurably slower (30.5 and 32.5 ms, as before).
- **The rally car**: a lighter mica blue (0.05 → 0.09 of the light, a **prior**: its flanks were near black), twelve single spokes, aerials 4 mm thick, a tail bowed by 15 mm (as one flat face it was shaded in creases), its number plate flat on it.
- **Crowd**: summer clothes, a third pale (**prior**). Their light is right as it is: in the roof's shade about 6 klux.
- **Cheaper**: cars go into the far shadow map in coarse forms (corners gathered by 3 cm: `castOf`), reflections show ground within 200 m, at normal quality on faces of 160 pixels.

Not done from that round: relief of kerbs, the coupe's creases, motorbikes, motorhomes and gear in the paddock.

- **Colours and contrast measured off the enhanced pictures (views 02, 03, 05, 06, 09, 11).** Patches of the same thing compared in both, in linear light, as brightness, spread, and red and blue to green. They are a
  generator's idea of a photograph, so all of it is a prior: needles more olive and near black between the boughs (red to green 0.71 → 0.85, the darkest tenth 0.33 as bright as it was); broad trees 0.6 as bright and in clumps; their bark 0.55 as bright;
  circuits' verges more straw than green; tarmac a little warmer; a trap's stone less yellow, brown earth showing where it is thin; a gravel road's bands a third weaker; dust less yellow.
- **Marks and seams.** Old tyre marks reach 0.74 of black (it was 0.60), show the tread's grooves near to, and lie on the straights too, one every 34 m. A speedway's joints have opened into ragged cracks and others cross it every few metres. A pass's road has worn edge lines, and
  its cracks go through the paint. Stones in the air get light off the pale ground beneath them (they were black). How many, how wide, how dark: priors.
- **A blue band over every catch fence** was the mesh of the posts' arms, turned to float 10 cm above them as one sheet: three wires now. Camera towers and the water tower are cross-braced.
- **Four dark paints** (muscle, roadster, gt, saloon: linear luminance 0.009 to 0.025) were near black in their own shade; each is about 1.5 to 2.5 times as light. Priors.
- **Arms.** The wheels stood 0.57 to 0.60 m ahead of the eye, so elbows were nearly straight (160 degrees). They are 9 cm nearer now, columns 10 cm longer, elbows hanging closer in. A study at the Technical University of Munich (Applied Ergonomics)
  found 95 to 120 degrees best for steering; these come out at 108 to 118 (the gt 129), by the pose's own sums. The single-seater's was right already.
- **Streets have people** behind the catch fence and before it (a prior: nine in ten 20 m lengths a side ask for one to four, seven in ten of them behind). A street's buildings are kept clear of by their own walls: the circles round them took the whole pavement.
- **The rally car**: oval cups behind its door handles, rubber mouldings, amber repeaters, bolts through the wing's end plates, cones under the aerials.
- **Umbrellas** in rain: three in four of the grown people standing idle or with folded arms (a **prior**, as are the size, 1.0 m, and the colours: near half black). Built in the world each frame, as the winch's rope is, and only for who is in the picture. No shadow: it rains.
- **Paint** has no channel under 0.01 of the light (a **prior**): reds had 0.002 of green and blue and showed no form in the sun. Over the twelve views the pictures' own figures are now near the enhanced ones': saturation 0.22 (theirs 0.23), mean brightness 0.43 (0.44), spread 0.20 (0.20).
- **Snow keeps its relief in the sun.** Verges and banks are trodden and heaped (hollows 75 and 21 cm across), the road is greyer and browner where wheels run, and full daylight lifts the exposure by 0.13 over snow, not 0.28: sunlit verges stood at 236 to 238 of 255 with a spread of 3. All **priors**, after the enhanced picture 08. How far off relief shows goes by a pixel's mean footprint; by its longest side it vanished at a glance along the ground.
- **The seated crowd's light** is taken at each row's chests, 0.4 m over the seat, facing the track (`sitterRows`; `kSitters` keeps the ten results, 0.77 of the open's in front to 0.48 at the back, and a test works them out again). Taken at the steps' edges it was 0.59 to 0.36. The stand still looks darker than in the enhanced pictures, which put sun on its front rows.
- **Tailpipes** are lined with soot from just inside the lip (chrome in there mirrored the sky); fixed rear windows have a 20 mm black seal; floodlights have two heads; roll cages are a darker grey. All **priors**.
- **A speedway's fence** is weathered zinc, matt and grey (as bare metal its posts and cables were sky blue), and its yellow line is worn to older orange and brown coats. **Priors**, after picture 05.
- **Tyres that have run** are scrubbed grey: a dry tread gives back 0.075 of the light, new rubber 0.03; wet, they are black again (a **prior**, after picture 02: its treads are some 0.45 as bright as the road, ours were 0.08).
- **The muscle car's grille** has bars and uprights before its dark bay (**priors**, after picture 11). The roadster has round amber indicators under its headlamps (**priors**, after picture 09); they do not flash. The coupe has a black rim round its rear plate and two red reflectors in the bumper (**priors**, after picture 01).
- **Rain by day**: the cars' lamps streak the wet road, as after dark; and a car's own reflection spreads with the road's roughness and the way to it (**prior**: 0.9 of the roughness; puddles as 0.12, for the drops' rings). It had been two boxes with ruled edges, which the owner took for a pasted shadow.
- **Number plates**: none in race paint on a circuit, a black panel in their place (a grid of one model had shown one number eight times); stage cars keep theirs.
- **Race paint**: black seats and trim (tan ones shone through the side windows, where a race car's are dark), a strip 0.16 m deep across the windscreen with a sponsor's name, a supplier's name over each rear wheel, and more small stickers (`Livery.cpp`; sizes and places **priors**, after Wikimedia photographs of a British touring car meeting).
- **People**: along a stage, ones to threes between the groups (four in ten places every 24 m a side, half behind a tape); a circuit's stand mostly near the fence; one in six wears a yellow waistcoat (all **priors**, after the owner's photographs).
- **Tarmac against photographs, and a trap**: a Wikimedia photograph at the same angle and lens had fine contrast 0.09 of its mean where ours had 0.17, and the scan was calmed to match (7f885e2). Wrong: it was a panning shot, its road smeared along the car's way (neighbouring pixels alike by 0.86 along, 0.62 across). Beside three still daylight pictures the road as it was agrees (0.25 and 0.27, 0.20 and 0.23, 0.21 and 0.24), so the scan's contrast and brightness are back, a little warmer (red to green 1.05). Measure texture only in pictures of things standing still.
- **Stones under a low sun** (tarmac, gravel, gravel traps): they shade each other, which neither the scans' colours nor their relief (blurred out within a few metres) hold, so the colours' spread widens as the sun sinks from 49 to 17 degrees, to 2.1 times when dry, and loose gravel darkens by a quarter, a trap by two fifths. At 7:00 a circuit's contrast went from 0.15 to 0.26 of the mean at mid distance, the hill road's at 19:00 from 0.14 to 0.26 (generated pictures: 0.32 and 0.30; **priors**).
- **A low sun and the wood beyond the wood**: a stage's trees stand in a strip some 40 m deep, and at 10 degrees the sun came in under their crowns from behind it and lit the undergrowth. Foliage now loses the sun by the length of wood it would have crossed (`throughWood`: crowns to 17 m, a bough in the way every 45 m; **priors**), less comes through the leaves (0.07 instead of 0.22 at 9 degrees), and the glow through a leaf needs the sun on it. The Pass's trees at 19:00: 0.058 to 0.030, in the picture 0.022.
- **A clear evening's exposure** makes up for the lost light as an overcast's does (`overcastLift`, 1 at midday): the photographs' roads and walls in three low-sun scenes were 1.5 to 3 times as bright as ours (generated pictures, so a guide only). The Pass's road 0.039 to 0.073 (0.081 in the picture), the Harbour's 0.027 to 0.049 (0.085).
- **A wet road**: its pools lie long and narrow in the ruts, with edges that run round the stones, and taller stones between them break the film's shine; wet fence wire is darker (0.6), so it veils less of what stands behind it (all **priors**, after photographs).
- **Dirt roads**: ridges combed along the way cars go (0.23 and 0.08 m apart), and a third size of loose stone, 3 to 6 cm, few. In the middle distance the road's contrast from pixel to pixel was 0.07 of its mean, a generated picture's of the same view 0.17; its colour was already within a few per cent (sizes: **priors**).
- **A gravel or dirt road in the rain** holds water in the wheels' tracks and along its low edges, in long ragged pools cloudy with silt; the packed tracks shine dully (priors, after the picture 03).
- **A wood's floor**: twigs and branches in three sizes (7 mm to 5 cm thick), bent, some forked, each round with its shade beside it; soaked, the litter's hollows turn black (contrast widened 2.4 times; priors, after the picture 03).
- **Crossed pictures seen on edge** drew an upright dark smear through every crown. `vFlat` hides a whole tree's picture within 6 degrees of edge on (all of it back by 17), and the other two stand for the tree. The side light in the pictures is blended by the power 3.5, not 2 (a **prior**, after pictures 09 and 11: crowns there are twice as uneven).
- **The seated crowd's light, by its parts**: a row's shares of the low sky, the ground out there and the stand (`kSitters`) are now each multiplied by its own light, at the figures' corners; all three had been the whole sky's blue. One in eight is a child, and nobody sits quite in the middle. The stand's concrete is still too bright beside them: inside, it takes the sunlit roof overhead for the ground.
- **Registers.** What a fragment shader costs on the Vega goes by how many registers it holds: over 84, two pixels' waves run at once in place of three. `AMD_DEBUG=stats,ps` (with `MESA_SHADER_CACHE_DISABLE=true`) prints them. The low sun's step took the ground's from 84 to 128 and cost 2 ms on every track, whatever the hour; written without a test or a division (`deeperGrey`) it fits again. The cars' program holds 156: one wave.
- **A gravel road's edge** is no paler than its middle: soil and needles lie among the stones there (0.36 in picture 06, ours was 0.56). In rain its sheen is too rough to show what stands round it, so reflections are followed only over its pools. **Priors.**
- **Road paint** cracks across every hand or three and chips where cracks meet (`chipped`), on the edges' lines and the grid's, and the grid's is rubbed through in patches. **Priors**, after pictures 08 and 12.
- **Needles** give back 16 % more, and redder, light: with the haze gone a wood at midday was 0.6 as bright as in picture 07. A **prior**.
- **Brake dust** lies on every rim but a clean one's display: 0.2 to 0.8 of its face, brown grey, less in rain. A black wheel had given back only what it mirrored, 0.3 as much as in pictures 04, 08 and 09; now as much (0.016 in 08). Black trim out of doors is greyed by 5 to 18 % of road dust. **Priors.**
- **A street's pavement** has two to six people every 20 m a side where it had one to four (a **prior**, after picture 08).
- **Windows by day are dark and mirror.** The rooms behind them had 0.55 of the wall's daylight at the glass and 0.10 at the back; rooms get a daylight factor of 0.02 to 0.05 on average (what BS 8206-2 asks for), so now 0.20 and 0.02. What a street's glass mirrors is a row of houses 25 m off, each with a height, a stone and dark windows of its own, the ray followed to it (sizes and shades: **priors**, after picture 05); it had been one plain sunlit wall.
- **Wet ground and wire**: wet grass keeps its dry reflectance (blades do not soak; it had been cut to 0.74, tufts to 0.72), a wet road 0.70 of its own (0.62), a soaked fence's zinc 0.35 (0.6). Against picture 01 the road now measures 0.078 (0.080 there) and the grass 0.070 (0.147: still half); the fence's veil in 02 0.094 (0.074). The street's wet road stays far darker than picture 02's, 0.048 against 0.147. **Priors**, after those pictures.
- **People beside a stage** stand at least 3.6 m from the road's edge (2.6 m for one afternoon): nearer, cars driven at them left more of them to the last rule than there were cars (161 for 150; now 143 for 146).
- **Lamps, close to**: a headlamp's bowl too wide for one lamp (the hatch's) is a row of bowls 11 cm across, where it had been one flat sheet of metal; an amber lens is upright flutes over one bowl, not the row of round lamps an electric car's tail has (sizes and shades: **priors**).
- **Mown grass stands in clumps**: green and dark at the foot, the thatch between them paler, 0.60 to 1.40 of the mean where it had been 0.85 to 1.15, over 11 cm, 38 cm and a pace; and clover and daisies in patches. At the old contrast it varied at the size of a pixel (the scan's own grain) and over metres, with nothing between, and lay like a carpet beside the verges of the real photographs E, F and K. **Priors.** No more shader registers (84 on a dry circuit).
- **A stage car starts dirty**: dust 0.50 and thrown soil 0.35 of a full coat (0.30 and 0.16), as it came there by the same roads; and what the wheels throw reaches as much higher as they are bigger (4 m a metre of radius past 0.33), so a 4x4's sides get it too. **Priors.** For the picture only.
- **A flag in the hand is slack**: its free side falls and comes in toward the stick (how far: a **prior**); it had been a flat square with folds only in its shading.
- **A lit tail lamp is a hot spot round its bulb**, 0.16 of the mean at its edges and 3.8 at the middle (0.45 and 2.6), the same light in all (its spread: a **prior**); evenly lit, a brake lamp by day was a flat red bar.
- **Rain beads on paint**: two sizes, 3 to 9 mm across, on most of it, each a dome that mirrors its own piece of sky; past some 7 m they only blur what the paint mirrors (`beaded`; sizes, share, slope and blur: **priors**, after photographs of cars in rain). A panel in the rain had been as smooth as a dry one.
- **Circuit paint chalks**: the green behind an inside kerb 0.105, 0.225, 0.138 (0.046, 0.132, 0.052), with a wheel's mark along it and fine cracks; a kerb's red 0.44, 0.130, 0.112 (0.42, 0.065, 0.050). Measured off the picture 01, where the tarmac and the pits' concrete beside them already agreed (**priors**).
- **Circuit grass is lighter and greener**: 0.180, red to green 0.84, in the view of picture 01 (0.144 and 1.08; 0.206 and 0.96 there; real photographs of verges 0.176 to 0.184, 0.6 to 0.9).
- **Photographers** in tabards stand behind a circuit's barrier, three or four together: two groups across from the grid, and at one place in fourteen round the lap (**priors**).
- **The scenery's shade no longer changes at a step** (2026-12-27): the near shadow map was drawn anew every 40 m, and a band of trees that deep went from the coarse map to the fine one in one frame (33 blocks of 16 px on the Moor at once; found by filming and looking for places that jump and stay changed). Now every 25 m, its middle 35 m ahead of the eye, and the fine map gives way to the coarse one over 15 m at a distance that goes with the camera (**priors**): 3 blocks at most. 0.1 to 0.3 ms on the Moor. In the same films the picture flickers no more than one drawn at twice the size and shrunk (3.0 against 2.7 grey levels at the Grand Prix, 3.0 against 3.3 in the forest), and the camera moves evenly.
- **Dust plumes are lit through their depth**: the sun's shadow is asked at four places through each puff, not at one sheet, on which trees' shadows cut a plume into bright balls; a fifth of the sun's light scatters into the shaded part (a **prior**). The dust is the colour of its road: grey off gravel, warm off a 4x4 course's earth (**priors**). A wheel's own dust puffs stop between 3 and 8 m/s, where the plume takes over (**prior**): drawn over it they were two grey bands. With motion blur on, dust hides the car's shadow from the blur's own account of it, which had left a white line round the shadow.
- **The bonnet's reflections from the driver's seat**: one side of the cube round the car is drawn a frame there, and in turn each came every sixth, so what a roadster's scuttle mirrors stood for five frames and jumped. Now the side that has waited longest goes next, those ahead counted up to seven times (a **prior**): every second or third frame ahead. It costs 0.3 ms from the seat (the side ahead holds the most; Downs, race of eight, 24.0 to 24.3 ms). Outside it is still two a frame in turn.
- **Side windows follow the body** (the third blind round: their edges "wavy", "distorted", "their contour vs the roof and A/C pillars don't match across the full arc"). Their top edges had been a few straight runs set by hand, and their frames cut from the skin's facets. Now `glaze.py` finds the edge where the skin turns over into the roof (leaning 63 degrees) and stands the window a constant way in from it, wider by degrees toward the rear pillar; the rear edge leans with that pillar. On the coupe, the fastback and the hatch, where that edge and the windscreen's part, the front edge stays even with the windscreen (`a_pillars_are_even` measures it). Frames are cut from the panes' own smooth surface, 2 mm proud. How wide each band is, and the rear edges' lean: **priors**, near what was there (`LOOKS`).
- **The farthest car is drawn first**, the player's in its place among them: drawn before the others, their glass had neither tint, reflections nor rain where another car stood behind it.
- **Stripes laid as tape**: arrowheads over the bonnet go straight down the flanks. Cut by one slanting plane they had swerved with every bulge of a door, and looked peeled (the third blind round). They turn at 0.66 m from the middle, about where the bonnet turns over: a **prior**.
- **The muscle car's nose** has three more sections through its last 20 cm, interpolated from those beside them: the bonnet turned down over the grille in one long facet, whose reflections broke in notches. The nose is a little fuller at its corners for it, so the grille's frame and the bumper stand 10 and 8 mm further forward there (**priors**).
- **The hatch's boot lid** ends where the tail begins to sweep out to the bumper (70.5 cm up, not 64): with the start of that curve on it, its lip looked bent up.
- **The pickup's tread blocks** follow the tyre's rounded shoulder, 6 mm outside it (a **prior**); cut square, they stood out past the sidewall like a gear's teeth.
- **The painted edge line's sides are broken too**: up to 12 mm of raggedness, bites to 34 mm (**priors**). Its wear had only thinned the paint between two ruled sides, and looked laid on. Drawn within about 3 cm a pixel; the grid's boxes are as they were.
- **Motion blur is on unless switched off** (X): without it, the owner, "you get the slow motion camera look". It costs 1.5 to 2.5 ms a frame. Stills (`ES_SCREENSHOT`) stay sharp unless `ES_BLUR=1`. The setting is saved under a new name, so an old saved "off", which was only the default, doesn't count.
- **Race paint can be kept to races**: N in the menu goes through "In races, on stages" (the default), "In races only", "Always", "Number only", "Off".
- **The hatch's front window edge** follows its windscreen too: drawn along the roof's edge it had eaten the painted A pillar (3 cm left between the panes), and the test's list of cars had lacked the hatch.
- **Adverts from a few to covered** (the owner, from the round's race photographs: "adverts over almost the whole car"). Each car of a field carries few, some or many by its number (3, 4 and 3 in ten); the player picks their own (A in the menu, `ES_ADVERTS`). Covered: stickers in four sizes, the largest first, thrown at the flanks and the front of the bonnet wherever there is bare paint, off the wheels, the doors' gaps and handles, scoops and vents, no name more than twice on a side (sizes and shares: **priors**).
- **The windscreen's foot** (nine bodies): the black panel there kept its full depth out to the wing, and its ends stood out on the shoulder as points; it now narrows to the pillar's foot, the bonnet's rear edge with it (`cowlW`, a prior). The hatch's door has a rounder front line.
- **Half a shadow under a car ahead**: with a low sun, ground over 20 m sunward of the player's car lay in front of that car's own shadow map and read as lit; it is now left to the wide map. The soft shade under a car asked the player's map alone
  whether the sun reached there, so other cars' was too weak in their own shadow; it asks the wide one too. And low sun no longer comes in by a far car's windows and out under it: a sheet at seat height stands for its inside in the wide map.
- **Lone trees** looked like cut-outs. Of a tree's three crossed pictures the two seen at once were each other's mirror image, so its trunk was symmetrical; now each reads from left to right as it is seen, and one seen
  less than 45 degrees off its edge gives way to the others. Other trees' shade fell on a flat picture in long streaks: its leaves now stand up to 1.6 m before or behind it for that. No glint from the dark between leaves, and never much more than the whole beam from a
  crown, which a low sun had bleached. Depth and limits are priors.
- **Mown grass** ended at a line some 25 m off, where the drawn tufts stop: the ground's own clumps had faded before that. They now come in four sizes, 0.4 to 6 m, each seen for as long as a pixel does not cover it (priors).
- **Shop signs, awnings, stand seats and parked cars' wheels were lit from behind**: the triangles made for them in `Scenery.cpp` were wound the wrong way round, and the shader turns a normal over where it sees a back. Signs were pastel, valances brown. `faceAsLit` winds each to its normal; test `what_is_baked_faces_the_way_it_is_lit`.
- **Brick** (`brickwork`) is 215 x 65 mm with 10 mm joints of pale mortar in stretcher bond (BS EN 772's common size), each brick a shade of its own (priors); it had been 29 x 14 cm with dark joints. **A street's walls and glass** mirror the houses and the road across it (`acrossStreet`), not an open horizon; goods in a shop's window stand in daylight.
- **The hill road's tarmac** (`uCover` 1): stones worn level with the binder (0.62 of the scan's contrast), grey, not lilac; four dark lines where wheels run and paler strips between; and in patches along them crazed cracking, cells some 13 cm across (all priors, after the photograph of pair 06). It had been one even grain.
- **Clothes and drinks**: folds are a height with a slope (they tilted the light by the noise's value, one way only): slanting creases at elbow, waist, knee and ankle, long ones between. A collar is lower at the throat than at the nape. One in seven of those idling, and two in five of those sitting, holds a cup or a can (`drink` in `drawPeople`), within 60 m. All priors.
- **Trees far and near**: a pine's picture has its bark told from its needles (redder than green) and coloured as the near form's; it was tinted with the needles, a yellow pole. The near form gives way over the last twentieth of its reach (a seventh left many trees half dissolved in a still). A pine's foot is greyer. A picture that also stands for a small shrub measures its clumps in the tree's metres both ways. (Priors, as marked.)
- **The road's sheen in shade** (`overGround`): the mirrored ray meets what stands round, at the height the baked sky share implies (share = cosine of the walls' angle, a canyon's view factor), and where the scene hides a low sun it hides the glow round it too. A street in evening shade had a golden road. No ray is traced; wet roads keep `standing`.
- **The third set of photographs** (2026-12-28): six pairs, measured region by region.
  - *What stands up of the ground* (barriers, tyre walls, banks) had no light off the ground before it, and 0.6 of the sky's, where houses and cars have all of both: a street's barrier in shade was 0.020 against the photograph's 0.086, now 0.040.
  - *The single-seater*: its screen was drawn as solid metal (a clear 3 mm plastic now, passing 0.88: a prior); its slicks had a road tyre's cuts, now grain torn across them and crumbs picked up at the shoulders; the tail's number no longer shows on other edges that look back; a front wing half as thick; a wheel with knobs, buttons, screws and labels (sizes: priors).
  - *People*: the hair came to 1.5 cm over the brow, a helmet; now a hairline some 6 cm over it. A neck 38 cm round (it was 32), shoulders sloping from its root, arms set into them and thinner; the weight on one leg, the other knee slack (measures: priors).
  - *Moss wants shade*: on a wood's floor it gives way to needles and earth where more than about half the sky is open (a prior). By a crowd's clearing the ground's red to green went from 0.84 to about 1.4 (the photograph's 1.35), on a hill road's bank from 1.09 to about 1.5 (1.59).
  - *A hill road's tarmac* is as warm as the circuits' (red to green 1.03 in the picture; it was 0.97), its middle joint open in one ragged crack (priors). *Tents and flags* have folds and creases, tents a stained foot (priors).
  - *A street* has its debris fence on the back of the wall on both sides (`fence_town`, a plain bay of its own: with the circuits' bay the scenery took 97 MB against the 84 allowed, now 79), its people close up behind it, cables and here and there a fire escape on its older fronts (the harbour is now at 83 MB of the 84 allowed), small steel panes in the brick works (`block_c`: 64 added to its glass's storeys tells the shader), and trenches filled in the road, crazed at the edge, some with iron lids (sizes, spacings: priors).
  - *A street's windows*: in the photograph an upper window shows its dust and reflections, hardly its room. So each pane has a film of dust lit as its wall is (thin on most glass; on a brick
    works' old panes 5 to 40 %, no two alike), a few are painted over, a light stands open here and there; shops have their lights on by day; the houses mirrored have windows of differing
    darkness. Shares and levels are priors.
  - *Cloth*: a tent's folds, seams and stained foot go by the place on its own cloth, which `bakeScenery` puts in each vertex (by the place in the world, heights above the sea had run them
    into stripes, like curtains); an eighth of the day comes through it, warm. Clothes are rucked in patches between the joints as well as at them, their dyes washed out by a quarter, trousers
    worn pale down the thigh. The amounts are priors.
  - *Flags* on poles wave: ripples run out along the cloth, deeper toward the free end, the troughs darker. *The single-seater's front wing* is filmed with dust on its upper faces (clean lacquer
    mirrored a blue sky), and its end plates are chipped to the carbon, mostly low and forward. Amounts and speeds are priors.
  - *People close by*: a checked shirt's squares run straight across the chest (by the turn round the body they met at the neck like a sack) and it has a buttoned front, a pocket, a collar and
    an open neck on some; skin is redder at the nose, ears and cheeks and lined with age, light reaches a little round into it, red furthest (its reach set from a few millimetres in a head of
    7.5 cm), and it has a soft sheen; the whites of the eyes are no longer the brightest thing in a face. Amounts are priors. Hands at rest have their fingers together and curled. Long hair falls in locks to ends of different heights, each head's turned in or out its own way, and shines in a band (Kajiya and Kay 1989, strands as cylinders; strength, lengths and waves are priors). Left: it does not move, and lies on no shoulder.
- **A street's opened joints.** Two of the joints between the paver's passes open into a ragged crack for some tens of metres and close again, 3 to 12 mm wide, its edges crumbling, with a branch across the lane now and then (priors, after pair 05). About 0.3 ms at the Harbour (28.0 to 29.4 ms before, 28.2 to 29.9 after, against the evening's build), the only one of these with a cost that showed.
- **Rust and tread.** Half a concrete wall's sections have rust run down from a lifting loop, widest at the top (prior, after pair 05); marks left by locked wheels are half as dark again (0.42 to 0.66 of the road's light) and near to show the tread's grooves, 35 mm apart.
- **Under a cloud** the exposure makes up for the lost light to the power 0.75, as it does for every other change of light (it was a half). The pictures 01 and 02 were taken where 0.14 of the sun came through, and the road there was printed at a third of a sunlit street's brightness; their medians went from 99 and 78 of 255 to 116 and 100 (the generated photographs' are 129 and 110). Over all six the brightest twentieth begins at 186 on average, before this, against 187 in race photographs (§16.58), so nothing else was raised. A **prior**. With a closed car's stop on top it came to 5 times the day's (3.8 before), and the sky through the windscreen went white: all of them together now stop at 3.
- **The ground had never had its daylight map.** `GroundMap` (§16.61, §16.64) went to the houses, trees, people and cars, but `shareUniforms` left its uniforms out for `setBelow` to set, and `setBelow` was called for the
  cars' program only: from 2026-12-26 roads, verges, barriers and tyre walls had the whole sky and nothing off the houses, blue in a brick street's shade. Now they have it. With it: what stands up of the ground (a barrier)
  looks at the sky before it, not that over its foot (as `aroundWall`); a road mirrors what stands beside it by its own direction, walls that rise to t across it rising to tan(e) = tan(t) sin(p) at an angle p from its way
  (taken as equally high all round, the street mirrored brick where it should the low sky); and the flat 0.6 on level ground's skylight goes to 1 as the counted shelter reaches a half, since it had stood for it (a **prior**).
  Red to blue in the street's sun 1.17 to 1.25 (generated photograph: 1.31), in the car's shadow 0.45 to 0.84 (0.51); a hill road's tree shadow 0.035 to 0.025 (0.031). Cost: some 0.7 ms in the Forest, 0.2 at the Harbour.
- **Fence wire is lit as a round rod.** It had faced the eye, and so had no sun at all wherever the sun stood ahead: a sunlit fence along the street was navy. A matt rod at an angle a between eye and sun shows (sin a + (pi - a) cos a) / pi of what it does with the sun behind one (exact, both square on to it). The mesh's size stays a prior: FIA standard 3502-2018 allows welded or woven mesh and gives no opening.
- **A slick's picked-up rubber** stands off the tread: a crumb's foot is dark, its top matt and more or less dusty (priors, after pair 02), and it is drawn as far as a pixel is 3.5 to 10 mm. It had faded out with the fine graining, under 4 mm, nearer than any outside camera stands.
- **A street's road, again**: twice the straights' tyre marks of a circuit, longer and more of them dark (`OldMarks`), drawn in 2.4 m pieces so that half the ring stays free for today's; six covers in ten stand in a square of newer tarmac with an open or sealed cut. How many and how dark: priors, after pair 05.
- **The single-seater's rims** are magnesium under a dull brown chromate coat, with a flange outside the tyre's bead that irons have rubbed bare; they had been clean blue-grey alloy that ended inside the tyre (shades and sizes: priors, after pair 02).
- **The single-seater's cockpit, again**: close to, its carbon shows 2.5 mm twill whose tows are light one way and dark the other; knobs have printed scales, labels are paper with handwriting, the paddles carbon (they were steel and mirrored a blue sky), the gloves grimed; its shift lamps are round. In picture 01 they are lit at 11 400 rpm; ours are not, rightly: the engine goes to 19 000 and they begin at 84 % of it. Sizes and strengths: priors, after pair 01.
- **The muscle car's rear bumper** is two crowned presses with a crease and bolts (it was a flat bar, which mirrored one patch of road), and its back window has a bright strip. **Chrome's edges**: a normal smoothed round an edge can point away from the eye, and mirrored the sky from underneath as a dashed white line; on metal it is now turned back until it does not (`shadeCar`).
- **The stand's ends are open**: the steps' slab on two rows of braced steel, a block wall set back in the shade under it (they were blank gables; after pair 04). Its crowd is a third as bright as in the photograph (mean 0.02 against 0.06). Looked into and left: the sitters' shares of sky and ground are as large as the steps' or larger; what is seen of people from along the track is their sides, which get about half.
- **The single-seater's gloves are sewn**: a raised seam from the crook of the thumb to the cuff, a darker panel over the knuckles with a seam under it, laid by the hand's own axes (`make_driver.py`; where the pieces meet: priors, after pair 01).
- **A street's road lights what stands beside it by its own colour**: the light map (§16.41) took 0.09 for tarmac everywhere; the Harbour's is drawn at 0.161, 0.150, 0.133 (read off the picture), so walls, barriers, people and cars there had little over half the light the road sends back. Found by drawing what the barrier reads of the map.
- **Men's necks go with their build**, 39 cm round on average (all were 36; an ANSUR II study gives 37.5 for the 5th percentile man, Chalmers publication 552208). Looked into and left, after pair 03: the length of the neck (chin at 0.87 of the height), and faces darker than hands, which are the same skin turned from the sun.
- **A raced car's paint, again.** Flakes a hand's breadth at most, grey primer with bare steel in the middle, one square of 31 cm in eight (one in four on the tail); thin scratches, most of them level; and its wheels carry 0.30 more brake dust than a road car's (`uLivery` 0.4 while the rims are drawn: under the half that means race paint). Counts, sizes and colours are priors, after pair 04. Cost: none that five runs each could show (Grand Prix, Downs).
  - *Parked cars* have black window frames, gaps round the doors and handles (`parkedTrim`, Scenery.cpp; sizes are priors), laid on the paint as flat strips while baking: as solids in
    the model they took about 420 triangles a car and put two circuits at 85 and 90 MB. Their wheels' spokes now lie as the car does on a slope; they were baked level.
  - *Raced cars' fittings* are used: chrome rippled, pitted in patches, scored and dusty (not mirrors' glass or lamps' bowls), exhaust tips burnt, lacquered carbon wings near black and mirror-like with their leading edges peppered; the single-seater's driver in pale suede gloves dark where they grip (all priors).
  - *A single-seater's joints*: nose, engine cover and pods' tops shut with 2 mm lines and quarter-turn fasteners (where: priors).
  - *Sitters in a stand* were shaded twice: their row's share of the light has the stand's shade in it, and a flat 0.8 was taken off again; now only their neighbours' and their own body's is (half as deep as in the open: a prior). It was not set by the generated pictures' brightness. *Short sleeves* on three in four of those without a jacket, when it is warm (a prior).
  - *Helmets*: where two colours meet, the triangles are cut along the line itself (`make_driver.py`, `sharpen`).
- **The roadster's dash** has a padded roll as high as its dials (`dash_roll`): trimmed to the body, 0.79 m high there, the dash left the dials' upper halves standing out of it and cut their chrome rings in two.
- **A classic wheel** (`uWoodRim`: roadster, muscle car): walnut's honey brown with grain a millimetre or two apart, satin scratched spokes (they had the road wheels' lacquer and brake dust), a boss with a groove, rubbed grey (priors, after the photograph of pair 10).
- **People at a wood's edge** are lit by the place each side of them looks out on, 5 m off, and black cloth is 0.04 to 0.05 (priors).
- **People sit** (`Person::seat`, `Belonging`): over half of the groups who watch from the grass well back from a circuit's barrier, and near half of those beside a stage, have brought folding chairs, or a rug, and some a cool box; most of them sit. They are up in half a second for a car that comes at them, and sit again once back (test `those_who_sit_get_up_for_a_car_and_sit_down_again`). Shares, sizes and times: priors.
- **Race paint has raced**: chips down to grey primer where the car meets the air, most of all low on the nose, and a grey film of rubber and brake dust behind each wheel (**priors**). Only under a livery. Also rubber rubbed along the sides, bumper corners scraped to the grey beneath, a film on the tail, and on four cars in ten two strips of tape over a front corner; how much is each car's own, by its paint.
- **Tyre walls**: the stacks stand up to 5 cm out of line, the rubber is greyed by age, with dust on the shoulders that face up and streaks under it (**priors**). They were one flat dark face.
- **Wooden steering wheels** (roadster, muscle car): laminated strips 7 mm wide, grain along the rim, varnish dulled where hands hold it (**priors**).

## 17. Damage (`race/sim/Damage`)

In `libs/vehicle/DESIGN.md`, §10.

### 17.1 Tyre temperature and wear (`race/sim/TyreHeat`)

In `libs/vehicle/DESIGN.md`, §4.

### 17.2 Wheels, travel and tyre springs (2026-12-21)

In `libs/vehicle/DESIGN.md`, §3.

### 17.3 Tyre pressure and the contact patch (`race/sim/TyrePressure.h`, 2026-12-22)

In `libs/vehicle/DESIGN.md`, §5.

### 17.4 Give in the bushes, and the slipstream

In `libs/vehicle/DESIGN.md`, §6.

### 17.5 Rubber on the road (`race/sim/TrackRubber`, 2026-12-22)
The road keeps two amounts in cells 2 m by 0.5 m: rubber laid where tyres work, and the crumbs and dust off the line. Each tyre adds rubber by
the share of its grip in use, throws crumbs 1.5-3 m aside and sweeps what it runs over; rain washes both. The menu's track state sets the start:
green (a fifth of a weekend's rubber) or raced on (all of it, most in corners and braking zones, by a point mass at 1 g on the racing line).
- **Measured** (Woodward et al., EPFW 2019, Singapore; sources in the header): a rubbered road has up to 16% less grip in the wet, two thirds of
  that by the end of practice; one spell of rain gave back about a third. So in rain the racing line is the slippery part.
- **Priors**: 4% more grip in the dry (never measured, say the same authors), the cost of the crumbs, the rates of sweeping and washing.
- At these rates a five-lap race with eight cars lays about 3% of a weekend's rubber: the starting state matters, the race's own share hardly.
- A gravel stage has none.

### 17.6 The airbag (`race/sim/Airbag`, `Damage::airbag`, 2026-12-24)

- **When** (the owner's rule): only in a blow that ends the car's run, and only from the front, within 30 degrees of straight ahead (the angles FMVSS 208 tests). A petrol car's: 0.5 m of crush, which stops a front
  engine (11 m/s into a wall; real ones fire from about 7). An electric car's: 7.2 m/s, with its contactors. With the bag the fuel is cut, wherever the engine sits.
- **Who has one**: saloon, fastback, coupe, hatch, supercar, and the flat four's body as it leaves the factory. Not the thin-rimmed classics, the bench-seated truck, open cars, or any car in the rally setup, with its harness.
- **The bag**: gas 12 ms into the blow (NHTSA's sled tests), full 25 ms later and 0.36 m deep (the tethered ones of nine filmed: [Sullivan 1992](https://archive.org/download/airbagdeployment00sull/airbagdeployment00sull.pdf)).
  **Priors**: 0.58 m across (66 litres), slack from 0.1 to 1 s, how the cloth folds.
- **The head** meets it from 0.14 m on: 0.25 m at 48 km/h, 0.41 without (Forman et al. 2006: 0.27 for drivers with a bag).
- **The seat rides the crush**: the physics stops a car at a wall in 1 to 10 ms, and the head used to be at the wheel 30 ms after the blow, before any bag. What the driver feels of a blow is now
  spread over Campbell's crush at an even deceleration (84 ms at 48 km/h).
- **The bang**, in the cabin only: 60 litres opening in a closed 3 m³ press its air up 2.8 kPa, 163 dB; published peaks are 160 to 170. Below 40 Hz it is left out (no loudspeaker here plays it), which leaves 149 dB over a crash
  of 145, so it is heard as part of it. **Priors**: the gas's hiss, 145 dB for 30 ms, and the leak, 80 ms.
- **After**: the bag hangs from the wheel until the car is repaired (G); a notice says so once the car has stopped. Not modelled: side bags, the powder in the air, the other cars' bags.

### 17.7 Rain on the glass, and the wipers (`race/sim/WetGlass`, 2026-12-24)

The player's car only.
- **How much lands**: each window by how it meets drops falling at 6.5 m/s and the car's own speed, in three sizes by Marshall and Palmer's law (1,580, 850 and 77 a m² a second at 6 mm/h). They land where and when the pane's own count says, so
  the wipers clear those that came before them and no others.
- **Each drop is a lens**: a cap that bends the view as water does (1.33), showing the street upside down from the cube of surroundings (§16). From outside only its glint is drawn.
- **Drops run** down, or with the air as the car goes faster, near 12 m/s.
- **Wipers** are fitted to each body's own glass, two blades as long as sweep the most without leaving it: 0.41 to 0.65 m, 55 to 69 % of the glass. 54 wipes a minute, as measured for a 2018 car
  ([NHTSA](https://static.nhtsa.gov/odi/ctr/9999/TRTR-645448-2018-001.pdf)), 70 when the glass catches more than twice what lands standing still; FMVSS 104 asks for two speeds, 45 or more and 15 apart. Three more wipes once the rain stops.
- **Cost**: 1.1 ms of a 21.5 ms frame, wet harbour from the driver's seat, 1920x1080, normal.
- **Priors**: a contact angle of 50 degrees, the drops' soft edge (out of the eye's focus), how fast they run and from what speed upwards, 70 wipes, the three more, drying. Not in: the film a blade leaves, dirt it smears,
  the other cars' wipers (they stay at rest).

### 17.8 Dazed by a hard blow (`race/sim/Daze`, `Synth::hurt`, 2026-12-24)

From the driver's seat, after a blow harder than 5.5 m/s into something hard (all of it from 13 m/s, or 0.8 of it whenever the airbag fires; a tyre wall counts for less, as in the crash's sound):
- **Sight** goes out of focus, each eye a little apart, and clears first: a tenth is left after 3.3 s in the hardest. A disc blur in the last pass over the picture (the HUD stays sharp), 2.5 ms at 1920x1080 on a busy GPU, nothing otherwise.
- **Hearing** goes dull 0.12 s after the blow, so that the crash is heard: a low-pass down to 450 Hz and 14 dB off. A tenth is left after 5.3 s.
- **Ringing**, a faint steady tone near 5.2 kHz, slightly apart in the two ears, 36 dB under full scale; it outlasts the dullness (the owner), a tenth left after 10.5 s.
- **Sources, weak**: that volunteers' hearing was dulled for a while by airbags, that patients' losses lie mostly above 4 kHz, and that ringing is mostly matched above 3 kHz and only a little over threshold, come from
  summaries of a search (2026-12-24); the papers behind them would not open and have not been read. In life both last minutes to days, here seconds.
- **Priors**: every time, level, pitch and threshold above, and the blur's size. The head's setting scales it all (gentle: half; still: none). `ES_DAZED=1` holds the blur, to look at or time it.

### 17.9 Steam from a burst radiator (`DustPlume::steam`, 2026-12-24)

A blow that reaches the cooling (§17: 0.25 m of crush at the engine's end, or a mid-engined car's side) lets the coolant out: white steam from under the bonnet, or from the engine cover, on any petrol car within 300 m.
- **Course**: held some 105 C under pressure, it boils off a hundredth or two of itself at once (5 K x 4.2 kJ against 2,260 kJ/kg), a burst of a second or two; then what drips on the hot exhaust goes on boiling, less and less, for 90 s.
- **Motion**: it rises at 1 to 2 m/s, being hot, and goes with the breeze, or back over the windscreen of a car still moving. An electric car's coolant never boils: none.
- **Priors**: how many puffs, how thick, how long. Not in: fire.
- **Its hiss** (`Crash::hiss`): 80 g of steam leaving at 470 m/s, falling with the pressure (time constant 1.2 s); 2e-4 of a subsonic air jet's power is heard (a NASA study, read only in a search's summary), its power going as U^8. 101 dB at 1 m at first with 12 dB kept in by the bonnet, 84 after 1.2 s; then water spitting on the exhaust, 57 dB after 20 s. Priors: the bonnet, the spitting, 28 dB kept out of the cabin.
- **Oil smoke** (`DustPlume::oil`): an engine a blow has stopped has oil on its hot exhaust. That a collision does this is on record ([vehicle fire investigators' cases](https://depts.washington.edu/vehfire/ignition/autoignition/casestudy/escort3.html), where it also caught fire); dark grey smoke from 2 s on, thickest at 12 s, gone in 3 minutes. Priors: how much, how dark, how long.

### 17.12 Rain on the road and on the other cars (2026-12-24)

- **Splashes** (`Render.cpp`, the ground's shader): the crown a drop of 2 mm or more throws up. 75 of those land on a square metre a second (Marshall and Palmer's sizes at 6 mm/h, DESIGN §6.13); each is drawn where it hides the road behind it. Priors: 60 ms, up to 25 mm high. Only on tarmac, kerbs
  and a stage's mud, within 30 m of the eye; one drawn under a car or a bridge is not left out.
- **The other cars' glass**: each rival has their own rain, drops and wipers (`WetGlass`), out of step on the grid; within 40 m. Their screens' slope is one for all. In the mirrors and further off the wipers rest.

### 17.11 Pieces that cut tyres (`Parts::hit`, 2026-12-24)

A piece on the road under the line of a car's front tyres (the rear ones, reversing) may cut the one that meets it: one time in fifty for a shard, one in eight for a wing's carbon. Both are priors. The tyre is then flat as from any other knock. It is every car's luck, the computer drivers' too; with damage off, nobody's. Window crumbs cut nothing.

### 17.12 Pieces that strike the next car (`Parts::knock`, `Damage::sameAs`, 2026-12-25)

A piece still in the air when a car meets it strikes its body where it is met; one on the road goes under, as before. It dents like a barrier hit at the speed that spends the same energy on each metre of the car's width: v sqrt(m W / (M w)), m and w the piece's weight and narrow side,
M and W the car's, then Campbell's line, whose threshold a light thing never passes. Met at 50 m/s a wing (2.9 kg) leaves 19 cm, enough to break another car's wing or crack a screen's foot; at 15 m/s nothing; a shard (0.1 kg) nothing at any speed. That the energy is shared by width
is an assumption, Campbell's line being for whole fronts; the pieces' weights are priors. The piece meets the nose (the tail, reversing), never the windscreen itself. The driver is not harmed, and the player's sight not dazed.

### 17.13 The steering wheel and the hands on it (`race/sim/Handwheel.h`, 2026-12-29)

- **How far**: 14 times the front wheels' angle on a road car, a drifting car's lock 450 degrees (**priors**); a single-seater's is a third of a turn, its hands on the grips all the way. Mercedes gives 180 degrees, the arms
  crossing, for Monaco's hairpin (mercedesamgf1.com, "Driver workload during a lap"), where the front wheels go to about 21; the usual lock is about 14 (formula1.com, on Ferrari's Monaco steering), which the same gearing makes 120. At 180 this
  car's cockpit has no room for the arms: they went 5 cm into the head pads and its sides.
- **Hand over hand** (the owner's description), worked out from where the wheel stands alone, so unwinding is the same backwards. Turning left, both hold it for the first 42 degrees; the left lets go, reaches over the right arm and has the
  wheel 19 degrees past the top as the right comes to eleven o'clock (31 past); 9 degrees later the right lets go, goes back under to its own side, and takes it again before the left, down at its own, lets go; round again every 199. Neither
  arm is carried further across than that: held to 98 degrees past the top, as it was, the right was wrung round under the left (the owner's review, 2026-12-29). The angles are the arms' clearest of a search over four cars' wheels (**priors**
  otherwise). For the last of the lock no hand is changed. A hand does not wait in the air: with the wheel turned slowly it changes over in half the way (**prior**).
- **A person's joints** (`strain` in `DriverPose.h`): a pose is priced by the wrist's bend back or in and to either side, and the forearm's twist, against where a gripping hand rests (20 degrees back, a **prior**) and the usual clinical ends of
  the joints' ways (about 70 back, 80 in, 20 to the thumb, 30 to the little finger, 80 of twist; from memory of the AAOS table, secondary pages agree but for the wrist's 60 to 80). It was once priced by the wrist's bend off dead straight
  alone, and that drew every car's elbows 9 to 14 cm inside the shoulders, with nothing to keep one from going over the top and in across the chest.
- **The two arms are planned together** (`race/sim/ArmPlan.h`), once a car, from full lock to full lock: every 4 degrees, 18 places for each elbow, from hanging just inside to a little over level outwards and no others, are priced by that, by its
  height, by the arms' depth in one another, in the chest and in the wheel, and in the car's own hard parts (doors, dash, linings, a single-seater's head pads and cockpit sides, taken from its model as distances on a 2 cm grid), and the cheapest
  way through that never jumps is kept. Crossed, the sleeves are up to 17 mm in each other for some 60 degrees of the whole turn (25 turned slowly): one arm resting on the other. In the car, nothing in most, 14 to 24 mm in the roadster's
  door and the supercar.
- **A single-seater's grips** turn in the hands by a third of the wheel's turn (a **prior**): held rigidly, the lower hand would be upside down at full lock. Its sides are 40 to 50 cm apart at the elbows and hold the shoulders in by 25 mm (a
  **prior**); an elbow still goes up to 34 mm into them, low down where they round in, and beside the shoulder at full lock.
- **How far they sit**: the elbows bend 94 to 104 degrees with the hands at a quarter to three; 90 to 120 is the usual advice (Fanatec's seating guide).
- **The small wheel** for the mouse is the wheel alone, its top marked; past a quarter turn the degrees are written in its middle, orange past half a turn.
- **How fast**: computer drivers' hands, 500 degrees a second at a standstill (a **prior**) to 1,819 from 15 m/s (the most NHTSA's test drivers touched; they held 963 for a second).

### 17.10 Glass (`Damage::glass`, `GlassCrumbs`, `labelPanes`, 2026-12-24)

- **Side and rear windows** are toughened: the metal round one bent, all of it goes at once, into crumbs. A blow to a door past 0.10 m of crush takes the window over it (and the one behind, if the dent reaches past the pillar); a roof past 0.10 m the windows on its side, past 0.20 to 0.25 all of them; the tail past 0.35 m the rear window.
- **The windscreen** is laminated: it cracks and stays. From 0.30 m of crush at the nose, cracks spread up from its lower edge on the side struck; from 0.05 m at the roof, down from the top; worse as the crush grows. Drawn in the shader, from both sides of the glass: straight cracks out from there, chords between them, the middle crushed white.
- **Which pane is which** is read off each model's sheets of glass, the foremost of each kind being the windscreen and the front windows; no model was changed.
- **Crumbs**: 7 mm, one drawn for each three, thrown out with the car's speed, skipping, lying on the road until a fresh start.
- **Dents**: what lies under a panel has too few corners to follow a dent, and stood out through it as a black patch; those points are now left out, seen from outside.
- **Priors**: every threshold (no crash figures found pane by pane), how the crumbs are thrown, the cracks' numbers and lengths. Not in: glass inside the car, wind and rain through the hole, louder sound from outside with a window gone, crumbs cutting tyres, a windscreen's cracks from an airbag or a head.

## 18. Setups (`CarStyle.h` withSetup)

Each car has up to four setups, chosen in the menu (U; **drift** has its own paragraphs below): **stock** (the spec as published
for the road car), **track** (springs ×1.3 in ride frequency, anti-roll bars ×1.5,
travel ×0.75, 20 mm lower, semi-slicks +12% grip, limited-slip differentials, a freer exhaust) and
**rally** (springs ×0.7 in ride frequency, at least 0.18 m of travel, anti-roll bars
halved, 30 mm higher, gravel tyres, limited-slip differentials). A gravel tyre's tread
bites into a loose surface (grip ×(1 + 0.5·loose)) and squirms on a sealed one
(×0.9). Dampers split their mean coefficient between bump and rebound: rebound 2× bump
stock (Dixon, The Shock Absorber Handbook: passenger cars ~2-3), 1.5× in the track and
rally setups. The rally setup has no stability control; it keeps ABS, which rally cars do
without, because a brake key cannot be eased and locked wheels do not steer. All priors after common practice (A2). The body is rigid, so a stiffer
subframe has nothing to add. The track exhaust (`withSetup(ExhaustSpec)`) changes what is behind the catalyst: no centre
silencer, a packed straight-through main one (0.30 m long if the car had that already); the bores, the catalyst and
the power stay (no measured gain was found). Full load, dB(A): i4 +6, i6 +5, V6 +15, cross-plane V8 +11.5, flat-4 +10, V12 +1.5,
flat-plane V8 +1. A reckoned static test (0.5 m, 3/4 of redline): 101-107, the V8s 112; UK circuits allow roughly 98-105. The computer cars bring the rally setup to a stage and
stock elsewhere.

**Drift** (2026-12-23; the owner: a really big slide could not be caught for want of lock). For every car but the front-driven hatch
and the formula car (`setupFits`; the menu passes over it there); in races the computer drivers never use it.
- **Lock** 55 degrees against 32: makers of steering kits claim 55 to about 70 (Wisefab, IRP; retailers' pages), with next to no Ackermann (0.1 here).
- **Drive** to the rear wheels alone, the four-wheel-drive cars' too (the electric car on its rear motor), through a differential as good as locked.
- **Tyres**: grippy fronts (+12%), rears of a harder compound: 0.88 of the front's grip, with more of the peak left once sliding (Cx 1.4, Cy 1.2), slow to overheat or wear.
- Ride frequency x1.35 front and x1.2 rear, front bar x1.5, travel x0.8, 20 mm lower, camber -4/-1, caster 7. Handbrake torque x2; pulling it opens the clutch. No stability control.
- **Traction control** (T) lets the driven wheels run 60% faster than the road and no more. Not what holds the slide: six cars tested hold it with the control off too, the flat-4 at 42 degrees instead of 32.
- **The steering's own part** (`RaceCar::steerCentre`): on every setup the wheels steer 70% of the way into a slide by themselves. Here 95%, and they aim where the
  slide will be in 0.35 s (`slideLead`), from how fast its angle is growing. That lead decides whether on/off keys can hold a slide: with everything else in place and no lead, none of the six did.

Everything but the lock is a prior: no published springs, camber, differential or tyre figures for a drift car were found. Tested by a driver on the
arrow keys (a choice each 150 ms, on what was seen 100 ms before): in at 16 m/s, a tug of the handbrake, 30 degrees held, then the other way, then let go. All ten cars
hold it, change sides within about 3 s and straighten with under 1 degree of swing past straight. The small engines (i6, V6, single, V-twin) need the gear below: in a gear too
high they fall out of the slide. Five cars held for three minutes: the rears lose 0 to 12% of their grip, the heavy electric car's 20%.

**A driver for it** (`race/sim/DriftDriver`, 2026-12-24; for films: `ES_AUTODRIVE=lap` in this setup). On the straights the usual driver, on a line 1.2 m further from the edges. For a bend they ask for an angle between the nose and the way the
car goes, up to 31 degrees by how tight the road ahead is; a tug of the handbrake if turning in does not bring it; steering for the angle through the player's own aid; throttle for the speed, less of it when the car runs wide or
turns past the angle, as tyres that spin less hold it in. Harbour in the wet: 2:13, nose out for 89% of the bends at 28 degrees on average, never more than 4 m off the middle of an 11 m road, no wall touched.
Its thirteen figures are **priors**, the best of some hundreds of sets tried in the physics on that circuit with one car; other circuits and cars are not tried, and it reacts at once, which no person does.

**The rally setup looks ahead too** (0.35 s; the owner, 2026-12-23), its steering still taking 70% of the slide within its 32 degrees of lock. Ten cars thrown sideways at
18 m/s and let go, on tarmac and gravel, by three lengths of handbrake: 1 spin in 60 against 37 without. From a bigger slide (the test's) 2 in 20 against 6.

**Races on them** (2026-12-25): against the clock, as rock and desert races are run, since a one-lane trail is no place for a grid. Three others go first, 15 s apart, a novice, an amateur and a pro, each in a car the computer driver gets round that course in
(`trail_times.txt`); the player goes last. Each is timed from the line to the finish, and the order on the screen is by how far each is behind the best time anyone has set to the same place, every 10 m, not by who is ahead on the ground.
The drivers' manners are those clubs ask for on a trail: one car at a time over an obstacle, the next held 9 m short of it; one held up for 8 s asks to come by, and if they are as quick by the clock so far, the one ahead pulls over to the right in the open and stops
until they have; a car that has stopped is gone round. In the field they winch themselves out as the player can, and are out if they roll, break down or get no further in five minutes. The 15 s, the distances, the times and the levels' speeds (0.78 to 1.08 of
the reference driver's) are **priors**. Four races run without a player (one on the Quarry, two on the Ridge, one on the Moor): all finished, none needed the rope. The pro wins: 522 s on the Quarry, 646 to 678 s on the Ridge, 986 s on the Moor; the last home
is two and a half to five minutes behind, some of it spent giving way (about 35 s a time).

### 16.47 Figures, street furniture and more kinds of block (2026-12-25)

**The people** (§16.11) have a modelled head (nose, sockets with eyes in them, brow, lips, chin, ears), hands with fingers and thumb, and one of
four builds: woman, man, heavier, child (9%, 1.12–1.44 m); shorts and skirts on dry days that are not on snow. About 4,300 triangles near by and
660 further off; face and cloth detail is worked out within 32 m. Shares, colours and proportions are **priors**.

**Two more kinds of block** (`scenery.sculta`): `block_d`, an old rendered terrace with narrow windows, a slate mansard, dormers and chimneys, each in
one of six paints; `block_e`, offices behind a curtain wall of glass, dark spandrels and aluminium fins. The fins are baked by the game (`bakeBlock`) as
strips on the outside only: cut into each other in the model they took 8,000 triangles a block, now 660. Every kind has a shade of its own.

**Along a street's kerbs**, behind the wall: traffic lights (dark: the road is closed) at the crossings, in pairs, one each way. The road's shader
draws the crossings, so `placeScenery` works out the same places from the same hash; change one and the other must follow. Between them stand bus shelters,
kiosks, advertising columns, direction boards (bars for names: no real place), benches and bins, one place in 17 m a side, each left out where a lamp
post, a tree, a stand or a marshal is in its way. Sizes and spacings are **priors**. The harbour's baked scenery went from 60 to 68 MB.

### 16.48 Snowfall on the Winter stage (2026-12-25)

The weather key gives light snow, snow and dry there, never rain: nothing is wet and the ground does not soften.

- **How far one sees**: 800 m in snow, 2 km in light snow (`snowSight`). The weather services' table has moderate snow between a quarter and three quarters
  of a mile, light above it ([NOAA's account of it](https://repository.library.noaa.gov/view/noaa/31653/noaa_31653_DS1.pdf)); the figures within those are priors. The haze is 3.9 over that.
- **Flakes** fall at 0.4 to 1.2 m/s whatever their size ([measured](https://acp.copernicus.org/articles/25/16729/2025/acp-25-16729-2025.html)), swinging, in a box
  ahead of the eye: 16 m, or 30 after dark, where the lamps light them. Sizes (4 to 12 mm) and how many are drawn are priors: a real cubic metre holds
  hundreds, and here ten at most; the rest are the haze.
- **The veil**: the headlamps' light back off the snow, summed along each line of sight (20 steps from the lamps on, at the corners of a 64 x 36 net) from the same haze, as far as what each pixel sees.
  With the lamp pod it is as bright as the road, which is why drivers dip their lamps in snow (J). Scattered alike every way: a prior.
- **On the glass** flakes melt to drops, as 1.5 mm/h of rain (a prior), and the wipers run.
- **Lying snow**: what stands along the stage (parked cars with their windows, tents, benches) wears it where it is near level; how steep a face holds it is a prior.
- Grip does not change as it snows, and no snow gathers: no source.
