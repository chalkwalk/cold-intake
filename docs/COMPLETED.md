# Completed

Done roadmap items and what they found, newest first.

## A computer that falls behind (2027-01-01)

- **The fault:** in a picture that took longer than 50 ms the cars were stepped through 50 ms and the rest was dropped, but the lap's clock and its recording were given all of it. In the owner's lap of that day pictures took up to 1.2 s on a straight: 4.8 s were added to it, and played back the car all but stops.
- **Now the time is made up** (`Game::catchUp`): a long picture is driven as the frames of 1/60 s it should have been, with the controls as they are, so that the car, the gearbox, the others, the clocks and the recording go on as they would have. On a straight that costs nothing; in a bend it may be the wall. Up to 2 s a picture (a prior).
- **What is not made up is held:** car and clocks stand still together, past those 2 s, and once the work has taken half the time there was to make up. Held for more than 0.1 s, a best lap says so in the menu. Loading, and the first three pictures after it, are never made up.
- A second of a race of eight is worked out in 0.06 s here. The whole game, stopped three times for 1.2 s while pulling away, went 104 m from the first stop to the third, and 46 m before this.

## The data folder has the game's name (2027-01-01)

- Laps and choices are kept in `cold-intake`, no longer `es-race` (`DataFolder.h`). The first start moves the old folder, in the browser's storage too. With laps in both, the new folder's stand and the old one is left alone; an old one that can't be moved is used where it is.

## Names for the cars, and engines on the front page (2026-12-31)

- **Each car has a make and a model** (`sim/CarName.h`), the model by its engine's size: six invented makes, looked for on 2026-12-31 and none found among car makers. Its engine is beside it, and in the menu its weight, the model's own peak power and a line on how it drives.
- **Badges** (`sim/Badges`): the maker's mark (`sim/BrandMark.h`) on nose and tail, the model's name on the tail, laid on the panel's own mesh so that they bend and go with it. A place is looked for near where one usually is: one painted panel, clear of lamps, plate and gaps. Chromium in relief, 3 to 4 mm tall: a height map made from the outline, turned into mesh (2.2 mm squares, 7 to 11 thousand triangles a car) with a normal at each corner, and the paint round its foot darkened by its share of the sky. (Flat shapes looked painted on; a normal-map decal would have had no outline or shadow of its own, and needed a texture more.) Nothing at the tail may be hidden by what stands beside it (the 4x4's spare wheel). The single-seater has a mark on its nose only. Four of the twelve adverts are the makers', with the same marks.
- **The site's front page plays seven engines** (`tools/site-sounds`: `es-render` with the game's presets; each turned up or down as a whole to one loudness, nothing else done to it). 120 kB each, fetched when asked for.
- **A link to the game, a dare's too,** shows a title and a picture where it is shared. The words are the same for every dare: the page is a file, and cannot know which one was asked for.

## Races worth repeating (2026-12-31)

- **At the end of a race** a card: the place, the time, the gap and to whom, the best lap with its medal, and the drivers whose pace that was. From it: race again, against quicker or slower drivers, at the next circuit, watch the race, a photo. It comes 3 s after the last car is home, or 8 s after the player (priors); a car still out is counted as coming home at the speed it has kept up ("some 18 s"). `sim/RaceEnd.h`. The player's pace is kept (half of what it was, half the last race's) and shown at the drivers in the menu.
- **A plain race** has its laps (2 to 20), its opponents (1 to 7) and the player's place on the grid as rows of the menu. The race with seven opponents was a kind of its own and is this one with seven.
- **A car alongside** is marked at that side of the picture; a **yellow flag** for a car standing within 250 m.
- **Drivers miss a braking point** now and then (`Driver::missedPoint`): 0.04 % of them for a pro to 0.7 % for a novice, up to five times that with somebody on their tail. The two ends are HEART's (Williams 1986), an industrial method; for racing no figures were found, so the levels between, the pressure and how late (0.8 to 1.4 s) are priors. In races of three laps a field missed one to three. They arrive 2 to 5 m/s too fast and run up to 2 m wide, which leaves the inside open, and lose no time over a lap that can be measured: these drivers keep grip in hand. The reference driver misses none, so no reference lap changes.

## Faults in the picture (2026-12-31)

- **Wet roads at night** had black pools and hard streaks: the rings of rain are a roughness beyond 4 to 15 m, a pool's edge is softer, and floodlight at a low angle is hidden by the road's own texture.
- Lamps no longer shine through buildings at performance. Skid marks no longer mirror a second time.
- **Number plates** differ from car to car (`sim/NumberPlate`), six adverts stand along a row before one repeats, and the electric car's screen shows the circuit, where it is on it, and its charge.

## Three presets that differ (2026-12-31)

- **Performance** holds 60 even where the picture suffers: 0.75 of the window, 2 samples, no motion blur, and smaller still (to 0.7 of that) while the graphics are late. **Normal** is the full look at full size: 2 samples in place of 4 (the owner's idea: antialiasing rather than size; 4 to 5 ms less, and hard to tell but on wire fences). **High** aims at a steady 30 here: full size and 4 samples in place of 1.25 and 4, mirrored surroundings at 256 in place of 512.
- What cars mirror: one side of six a frame, two at high.
- **`FrameFit`** follows the graphics' own time for each frame on a computer (`Renderer::graphicsMs`, a few frames late); on a telephone and in browsers the time between frames, as before. With its own time told it need not prove that a smaller picture was quicker: the view changing from one second to the next had fooled it back up. A picture made smaller is enlarged with its edges given back (`kCrisp`).
- PN50, 1600x900, three opponents, 14:00 (this machine takes about 0.8 of these), median ms: performance 17 to 21 before it makes itself smaller, about 15 to 18 after; normal 27 (Forest), 31 (Harbour), 26 (Grand Prix); high 35, 39, 34.
- **Processor**: which plants are drawn is chosen by whole squares where it can be (the same plants: hash of 541 frames on three circuits; 3.0 to 1.5 ms in the Forest, 4.7 to 3.4 at the Grand Prix, on a busy machine); umbrellas 1.0 to 0.5 ms; the settings shared between programs are kept on our side everywhere, not only in browsers (130 to 6 microseconds each time).
- Two runs of the same race differ by some 80 pixels in 230,000 at the Grand Prix. So did builds before this.

## Controls and the first minutes (2026-12-31)

- **W A S D** is a layout of its own (gears on E and Q) beside the arrows (gears on A and Z). Nobody chooses: the last driving key pressed says it (`Bindings::meant`). W and S had driven with the arrows' set, where A shifts up and D did nothing.
- **Starting again** in a race is held for a second, and begins the race again: a tap threw it away, and left a time trial without the others. The time of day, the weather and the oil are not changed in a race.
- **The mouse's wheel** is straight again whenever the car is put back or starts again; it had stayed turned. Its reach (three) and a self-centring (off, light, firm: priors) are settings, for the owner to drive with.
- Settings in the pause menu; volume (kept), full screen (F11), km/h or mph (by the player's country at first), all the keys on F1 and a short line at the start, clear of the map. A gamepad's D-pad up dips the lamps.
- Quick play is always a race (not the Quarry alone), and in a race on a circuit the others have the track setup if the player has: they had the stock one, 2 to 3 % slower.
- The lights at the start are one small row: the gantry's own can be seen.

## The processor's work (2026-12-31)

- Found by sampling the main thread in races on the PN50. A tyre's peak slip was searched for in forty steps each time the ground changed, 42 % of the main thread on gravel; it is solved now (`Tyre.cpp`), within 0.33 % of the slip searched for and no less grip. Seven opponents' physics on the Forest stage: 6.8 to 2.1 ms for each 16.7 ms of racing, on tarmac 1.65 to 1.45. The people beside the track each asked the road which way they face at every step: once now, and each car's path is worked out once for all of them (three times quicker, every place and pose the same to the bit). Where everyone is on the track is looked up every 5 ms, as was meant, not every 1. Laps and medals moved by 0.05 % on average.

## Single-seaters in traffic and in the rain (2026-12-30)

- Seven single-seaters on five circuits, races not used in the tuning; hurt (damage over 0.3) of 140 cars, before and after: quick ones coming through slow ones 57 and 15, a field in the rain on slicks 74 and 21, equal drivers in the dry 7 and 0. The races take no longer (the last car home 2 to 10 % sooner).
- The cause was the motorway's concertina. They followed under a speed cap, so each car in a queue went between full throttle and hard braking, more than the one ahead of it had, until the last ran into somebody. More room, earlier braking and a pedal kept
  short of locking did not cure it, and more room alone may have made it worse. Now they follow by the Intelligent Driver Model (Treiber et al. 2000), which gives an acceleration (`Racecraft` still picks the moves). It works against the grip there is, so the same law serves in the rain.
- They also look across at where they and the car ahead are going, not only where they are: many were hit while a pass was planned but not begun.
- That alone left one behind a hatchback for good: it pulled half out and sat there. Against a car with bodywork, once going, they now need only its width and a hand's. On the tightest circuit it still took up to a minute behind some cars (17 to 19 s before).
- Other cars drive as they did; the reference laps and medal times did not change.
- At first every driver kept the same 0.2 s, whatever they meant to do or were like. Since 2026-12-31 the gap is their move's and their nature's: behind the same car a timid one keeps 0.35 s, a bold one 0.24, and the timid one 0.23 at the end of a race.
  Hurt of 140, the same gap for all and their own, on other seeds: mixed 9 and 8, rain 16 and 19, equal 0 and 0; the median race takes as long. A steeper difference between natures hurt more in the rain (23 against 12), so it stays small.

## Quicker frames (2026-12-30)

- A race of eight by day takes 3.6 to 5 ms a frame less: Forest 32 to 38 fps, Grand Prix and Downs 35 to 40, Harbour 31 to 35 (docs/perf.md, its end, with what was tried and what is left). The cars' solid parts are drawn first as depth alone, so what they hide is not lit;
  other cars have fewer corners from where the rest would be under a pixel; plants' pictures are cut to their leaves.
- The picture is meant to be the same. 25 views compared with the build before (eight tracks, all the bodies, rain, night, a dented car): the cars and road differ in a few pixels; trees differ faintly (light is taken at a picture's corners, which have moved), most among snowy boughs.

## Keys and buttons to choose (2026-12-30)

- `race/sim/Bindings.h`: 29 actions, two keys and two of a gamepad's each; the keys by their place (scancodes), named as printed on the keyboard they have. The fine keys have a set of their own. One input does one thing: given to another, it leaves what had it, and the page says so. Escape, and a gamepad's Start, always pause.
- The page: M in the menu, or Keys under Settings. Only what differs from the start is kept, in `keys.txt`. The line of keys at the bottom, and "Enter: start again", are made from what is set, and name the gamepad's buttons when that was used last.
- A stick now starts from nothing at the edge of its dead zone (8 % of its way, 0 to 40), where it had jumped to 8 %; it can be softer about the middle. A gamepad unplugged pauses the game; before, it was never noticed.
- W and S were by place and A and Z by letter, so on a French keyboard one key was throttle and gear down at once; all are by place now.
- Checked with SDL's virtual gamepad (`ES_PRESS="1:#b0=1 2:#a5=1 3:#off"`), not with a real one.

## A challenge that is the same for everybody (2026-12-30)

- `race/sim/Challenge.h`: a place, a car in its setup, an hour and the weather. Today's comes from the player's own date by arithmetic written out there (no library's random numbers, which differ from system to system), so no server: each of the
  first eight tracks once in eight days, one day in about four wet; not the 4x4 courses, whose tries take ten minutes. A test holds one day's by name: changing the choosing would give copies of the game already out another lap.
- Y in the menu, or the third button. Its best lap has a file of its own (`challenge.<text>.lap`, the last thirty kept), since the car's record there may be from other weather; quicker than that too, it is saved as both. The hour, the weather and the oil cannot be changed on the way. The player's own choices come back at the menu.
- After a lap alone, the pause menu makes a link (`play/?challenge=2.i6.1.1550.0.8342`: track, car, setup, hour, weather, time in hundredths), copied, or handed to a telephone's sharing sheet; opened, it goes straight to that lap with the friend's time to beat. A damaged link opens the menu.
- The time in a link is not proof: anyone can write another. Different versions of the game may also drive slightly differently.

## Lost downloads in the browser (2026-12-30)

- A download that broke off left the page at "Loading" for ever: the compiler's loader tells only the console. Everything is now fetched by `steady` in `web/race.html`: broken off, or 20 s without a byte, a file is asked for again (after 1, 2, 4, 8 and 15 s)
  and goes on from where it was; then the page says the connection was lost, and a click starts over. `tools/check-lost-downloads` (after `tools/build-wasm`; under 2 minutes, no GPU) breaks every file once, stalls some, and withholds the data.

## A race watched again (2026-12-30)

- **The whole race** (`race/RaceTape.h`, `Game::play`, `watch`, `follow`; the owner's yes): from the pause menu, by the trackside cameras or from behind any car, with photos, four times as fast while Space is held.
  Nothing about where the cars were is kept. A tape holds how the race was started (the seed) and, for each frame, the keys, the frame's length and the boost the sound gave; a new Game driven by it does the race
  over again. The same to the last bit in `tests/test_race_tape.cpp`: with crashes, in the rain, on a 4x4 course, whichever car is watched and at another frame rate. About 4 kB a second at 60 frames a second.
- So everything a driver can do that changes the race has to be on the tape. **A new control on `Game` that moves the car must be noted there** (a `Moment`'s field, or an `Act`), or the replay goes its own way.
- What is only seen (dust, spray, sparks, crumbs of glass, the finest shadow, the reflections) is worked out round the car watched, not the player's.
- Not kept between sittings: another build may step otherwise, and there would be no telling.
- **Drivers** in the menu is grey where the kind of race settles it, and I does nothing there (it had changed the level unseen).
- Touch screens have buttons while watching; any tap had ended it, so no photo could be taken.

## What the owner found in an evening's play (2026-12-29)

- **A logo** (2026-12-29; the owner's design): `race/assets/logo.svg`, drawn by hand from their picture. `logo.png` is it drawn 1024 wide for the game's splash (after changing the SVG draw it again, clear pixels keeping their neighbours' colour); the page and the site use the SVG itself (`website/static/img/logo.svg`, a copy). `icon.svg` is a simpler one for small sizes, repeated in `web/race.html`.
- **Television cameras that filmed their own towers** (2026-12-29): the picture went plain grey for up to a second as a camera took over (25 s and 39 s into the trailer's footage). The lens is 0.3 m past the tower's front side panel, and where the track bends round behind it looked back through that panel: 377 of the 1859 places the Grand Prix circuit's towers were thought to see, 227 of 1343 on the Downs. `tvClear` now counts towers' panels, a camera's own too. Cameras also keep 10 m from any mast (18 on four tracks stood nearer, most at 2.8 m, where a long lens sees 0.3 to 0.7 m across); this was the first guess, and did not cure the grey.
- **Television cameras** (`race/sim/Television.h`, was `televisionEye`): the view was chosen anew each frame. A lap of Harbour had 51 cuts, 17 of them under half a second. Posts are now placed where they see the most track
  past trees, buildings, boards and the ground; a shot is held 3 s at least, and left only for a post that sees the car. No shot is shorter on any of the 11 tracks. The car is hidden for none of the time on most, 1.4 % on Harbour, 3.8 % at the
  most on the Pass. Circuits' cameras stand on the towers that were there to be seen; stages' have none.
- **Hands on the wheel** (`race/sim/Handwheel.h`): past the first half turn the hands stood still and the rim went on. Now they go hand over hand, as the owner described it. The mouse's small wheel is
  the car's own, turned as far as it is, the degrees in its middle past a quarter turn. The single-seater turns a third of a turn at the most, never letting go.
  At first the arms went through each other, a wrist bent 98 degrees, and the single-seater's hands stopped at 100 degrees and held nothing (the owner's review): both arms are now planned together (DESIGN 17.13). Planned so, they still did what no person's can (elbows inside the shoulders, one up and in across the chest, a hand wrung round under the other arm; the owner's third review): each joint now has a person's limits, a hand lets go at eleven o'clock, and a single-seater's grips turn in the hands. One cause was a shortcut in the planner that let arms already priced high go through each other nearly free.
  Then the single-seater's went into its head pads and cockpit sides, and the roadster's into its door (the second review): the plan now knows the car's parts, and the single-seater's lock is 120 degrees, not Monaco's 180.
- **Steering jumped to its end at the start**: at a walk the computer drivers steered by a formula that asked for full lock; and nothing limited their hands. Now 500 degrees a second at a standstill, rising to the 1,819 that
  test drivers touched (NHTSA) at 15 m/s. Held to 500 at any speed, 11 of the 39 pairs of car and stage no longer got round (a slide wants more); tarmac laps were the same.
- **Door mirrors** come off a hard blow beside them (8 cm of crush) or a roll, and fall on the road; from the driver's seat the picture in it goes too.
- **Grounding at dusk**: with the sun low a car's shade keeps 46 % of the light (at 13:00, 24 %), so contact shadows are truly fainter then. But the tyres were as bright at the road as at the top. The light left in the gap
  between tread and road is now worked out (`tyreOpen`: 1 - exp(-3 h/r)). Low and high detail were alike in this.
- **Cars of one model** beat against each other: see ROADMAP, the phasey sound.
- **The menu**: with a track chosen by Tab its name stands where the loading's words come, whatever page is open; keys pressed during loading are dropped. Auto play's line has the hour and weather.
- An electric car with one pedal, foot off: 60 to 0 mph in 12.8 s (0.21 g), track setup 10.4 s (0.26 g); the owner timed about 11 s. Unchanged.

## Smaller things (2026-12-28, evening)

- **A film is driven whole but drawn only where it is used** (`ES_VIDEO_KEEP`; `tools/film-highlights` takes the pieces from `tools/highlights.txt`): nine scenes are 383 s, the film 108. A second is drawn either side of each piece. Against the same scenes drawn whole: the sound is the same to the bit; the picture differs by what is remade on a clock or at the first drawing (reflections on the car, grain in the grass), 43.8 dB at the worst, not to be seen.
- **A film's race is the same each time it is made** (seed 1; `ES_SEED`: another): refilmed, the speedway had had other cars, and a cut fell on a change of camera
- **A telephone's REV button**, held; what the menu says of the engine runs over as many lines as it needs there.
- **F while a lap is watched again** stops it for a photo, and Esc lets it go on.
- **A photo's blur is the photographer's** (the owner: from the cockpit, F, and the place was a blur where the car should have been). The camera is held still, turned after the car, or carried along beside it (the only way until now); or nothing is blurred. X, or its button. The car's shadow is smeared with it, the ground under it left as sharp as it was (the picture keeps how far a car's shade darkens each place); while driving the picture is the same to the pixel.
- **Nothing waves in a photo**: people's arms, flags, leaves and rain had a clock of their own that ran on while the game stood still. 0.8 s apart in photo mode 0.01 % of the picture differs, 12 % before. Clouds still drift.
- **What the wheels throw up is shaded by the car**: the dust plumes read only the scenery's shadows, and neither they nor the debris knew of the sky a car hides. Now the car's own shadow at four depths, its floor's solid angle off the sky (exact, for a rectangle), and a twentieth of the sun left in its shade (a prior; under trees a fifth). Other cars' dust the same: by day their shadows' map (one texel 5 cm), and each puff finds the nearest of the eight cars closest to the eye for the sky it hides. Seen on the pickup's dust on the Ridge; at night only the sky's part.
- **Cars touch where they are drawn.** The owner saw bumpers and mirrors pass through each other. Contact is a rectangle from above, as before, but it was centred on the centre of gravity and of a rounded size: 0.3 m of the rally car's tail, 0.2 m of the hatch's and 0.8 m of the single-seater's nose stood outside it. Now `outlineOf` has each body's nose, tail and side as drawn (a single-seater's side is across its wheels), for cars and for walls, and a test holds them to the models. Drivers take another car's true width as in their way, not 1.9 m for all (with that left, one race of 18 on the Club circuit ended in a pile-up; then none of 12). Door mirrors (7 to 19 cm a side) still stand outside it and can overlap.
- **Another circuit shows that it is loading** (the owner: "a pause that leaves you wondering if the game has frozen"). Its name and a moving bar over the last picture, while the circuit, ground and scenery are worked out on another thread
  (`meanwhile` in `main.cpp`, `Renderer::meanwhile`); what goes to the graphics chip still holds the bar a moment. The ground is made four lots at a time: 5.7 to 1.8 s on the Moor (PN50, one run each, not a quiet-machine benchmark). The pictures equal the
  old ones on three circuits (2 pixels of one differ). In the browser the page's own bar moves instead, by the compositor. `ES_LOADING_SHOT=file.ppm`: a picture of it.
- **The menu's sections are gone between by left and right on their names** (`MenuWalk`: up and down stay in a section); a race is shown after 15 s alone, not 60.
- **Mouse, pedals on QWER and ASDF**: a fourth control scheme. In both mouse schemes the mouse alone steers (left and right did too), and a small steering wheel under the lap timer shows where it holds it.
- **The lamps' light in falling snow no longer lies over the car** (the owner: "a strange hexagonal lens flare beam"). It was a coarse net hung 7 m from the eye, which cut through a car seen from behind. Now each pixel takes the light gathered up to
  its own distance, read after the cars are drawn (`drawNear`: the shade's own distances are from before them).
- **Road left sharp behind a leaning car in the motion blur**: the car's box ended 4 cm over the road at a height fixed on the body, which squats and rolls. It ends over the plane the tyres stand on (`roadUnderCar`).
- **The browser's one-off `glUniform1i` warning**: `uBodyR`, a 3x3 matrix for the drops on the car's windows, was handed to the ground's program as a whole number. Nothing drawn there reads it; it is no longer handed on. `INJECT=file.js tools/web-shot` found it.

## Before going public (2026-12-29)

- **A clone is 220 MB, not 650**: the JSON library is carried as its one header (its repository's documentation branches were 176 MB, twice over), and the physics library's own copy of the sound library is not fetched here.
- **The Windows program from CI starts under Wine** (software drawing, a virtual screen): the menu's picture is Linux's, its folder is `%LOCALAPPDATA%\es-race`, it ends cleanly. Not driven.
- **Firefox** 162 starts it from the built site without isolation headers (`tools/firefox-shot`), as Chrome does (`SITE=` in `tools/web-shot`).
- **A first visit fetches the game once** (it began, then threw that away when the page loaded itself again for the isolation headers; Firefox could show "It could not start" for a moment), and a forced reload no longer says that the browser will not do (`web/isolate.js`).

- **On Windows a better lap never replaced the saved one** (`std::rename` does not replace a file there), and the game did not start from a folder with an accent in its name (a user's own name, say): its manifest now asks for UTF-8 (`race/windows`). It has an icon, and no console window behind it. Shown under Wine, before and after. The build server's list named the lap timer's tests wrongly, so they had never run there.
- **It starts without a sound device**, and what stops it from starting is said in a window, not only on a terminal.
- **Damaged or newer save files**: every choice is kept within what this version has; a best lap's file that is cut short or altered is refused (one could ask for gigabytes); the choices are written aside and put in place at one stroke, as the laps were.

- **Memory and undefined behaviour checked**: the game over every circuit, stage and course, the menu, photo mode and the tests (all but the longest races) under AddressSanitizer and UBSan. One finding, in a test (a pointer into a temporary), mended. Then thirty sessions of random keys, clicks and mouse, up to 70 s each: nothing. And a race, the menu and a wet stage under ThreadSanitizer: only the AMD driver library's own warnings.
- **A field of single-seaters no longer breaks itself up** (`Driver.cpp`). They reached the flag, but a third had lost a wing or a wheel against each other. They followed 1.7 m behind a car that brakes at 4 g; pressed the pedal as hard for a small difference in speed as a road car's driver may; and went by with 5 cm between bare wheels. Now they leave room for the speed about to be shed, press by how hard the car stops, brake as the closing gap asks, and leave bare wheels 0.35 m (all priors). Hurt, of all that started (two or three laps, five circuits): equal drivers in the dry 33 of 105 before, 9 of 140 now, and on fresh seeds, none of them used in the tuning, 48 of 336 before and 7 now (one lap, four circuits); quick drivers starting behind slow ones 68 of 105, now 46; in the rain on slicks 43 of 70, now 33. Lap times are the same; the other cars as they were. They are back in the races shown at the menu, in the dry.

## An electric car's pedal, and going back for a checkpoint (2026-12-29)

The owner's account of such a car, which the search for a published pedal map or a force for each level did not better.
- **The accelerator asks for a speed** (`EngineCore::coastPedal`): a quarter of it is a quarter of the top speed, and the difference from the car's own speed drives or brakes. Q, W, E and R settle at 38, 75, 113 mph and the limiter (before, any
  pedal past its first 6 % drove, at any speed). The computer drivers' pedal is translated (`RaceCar::pedalFor`): their laps changed by under 0.1 s on the circuits, 0.3 on the Forest.
- **Levels**: 1 is the saloon's engine braking (0.077 g against its 0.078 in second, drag and all), 3 and one pedal 0.20 g, 0.25 in a track setup, 2 between. All but one pedal end by 10 mph. The brake pedal: the motors to 0.6 g, 0.35 under ABS, as
  before, the discs now coming in by degrees. The battery starts at 80 %, not 90, where it took back two thirds of its power.
- **Back from Coast at a stand**: the shift keys change the level there too; reverse wants the brake held, or comes after One pedal.
- **Tab through the circuits without waiting for each** (the owner's): the menu shows the next one's name at once, and it is brought when no other has been asked for in 0.7 s; Drive brings it straight away, and coming back to the one that stands brings nothing.
- **F3 takes a photo whatever the controls** (the owner: with the fine keys F is the brake, and there was no key left for it).
- **A missed checkpoint or finish can be gone back for**, and crossed on the road either way (`LapTimer`); the clock runs on. A lap's missed finish can be made good until the next lap's first checkpoint. The screen says so.

## Focus in photo mode (2026-12-28)

Z (a gamepad's top button, a button on the screen) opens the lens by steps from everything sharp to f/1.8. `PhotoCamera::spread` is a thin lens on 36 x 24 film, focused on the point looked at; `kFocusFs` gathers each
pixel's disc from the picture and its depth in one pass (after Gustafsson 2018), 90 samples while aiming and 600 for the picture taken. Lamps stand as discs. Looked at by day, on a wet evening through a fence, and with
the movement blurred. `ES_PHOTO="round,up,nearer,mm"` places the camera for a check.

## The cars in a repository of their own (2026-12-28)

`chalkwalk-cars` (MIT, private for now) holds the twelve bodies' sources, models and scripts; the game reads it as the submodule `libs/cars`. All twelve were rebuilt from it byte for byte. `tools/run-tests` had said "620 of 620 passed" of a run
with failures (it counted those run; its exit code was right): it says "run", then "none failed" or which.

## Television's sound, broken windows, a chase view that looks into bends (2026-12-28, evening)
The owner's: a film's sound changed oddly at its cuts; "for the TV view, maybe it should be camera perspective audio". `libs/enginesound/DESIGN.md` §7 and §7.4.
- **Trackside** (replays, films): the player's car is heard from the camera, as the others were, with their Doppler shift. It had been heard from 5 m behind it whatever the camera.
- **Found**: the others' pitch was 2 % flat when passing at 50 m/s (the delay was taken from where a car is, not where it was). Put right for all.
- **A broken window**, from the seat of a closed car, lets in the wind and the cars on its side. It had changed nothing but the crash's own noise.
- **Follow view**: nearer, and turned by the driver's own head (`Head::into`), 0.6 of it by swinging round the car.
- **Its loudness** (`es::Broadcast`): the first form was very quiet, and the race shown at an idle menu was at a third of the volume by a choice of ours. Now a boost for each camera's distance, a compressor, the limiter.
- **A rattle as fast cars went by** (the owner, of the film): the delay's history was counted in blocks, and once a picture one block is short. `test_beside` moves its cars as a game does now, once a picture and in uneven
  calls; it had moved them smoothly, and passed.
- **Snow and grass that looked crude** were mostly the motion blur's: ground that soft tyres sink into was taken for the car and left sharp under it, and each blade's own shade was put back sharp. Then the
  particles: powder snow, streaks along their flight, finer soil, and the other cars' too (they had thrown nothing).
- **The stage's map** past the finish was only its dark edging, lost against a dashboard: grey now.
- **A crash on a stage** can be filmed (`ES_WRECK`, no lap needed): the film ends with one, at night, from the seat.
- **The film's cuts** (`tools/cut-highlights`): half a second of overlap at each; a scene that only changed camera goes straight on.

## The third set's six pairs (2026-12-28, 01:00 to 08:00)
Six stills beside the photographs generated from them (DESIGN §16.70, its end). Most differences were of wear and clutter; what else they turned out to be:
- **The ground too dark and blue in shade**: its program had never been given the daylight map (`uBelow`) after 12-26 22:12, because `shareUniforms` skips those names. Barriers and banks are now lit by the road before them too.
- **A navy fence in the sun**: its wire was shaded as a sheet facing the eye, so it had no sun whenever the sun stood ahead. A round rod's share is exact and cheap.
- **A street's walls and barriers short of light**: the light map took every tarmac for a circuit's (0.09); the Harbour's road is drawn at 0.16. Drawing what a wall reads of the map showed it in one picture.
- **A white dashed line under chrome bumpers**: edge normals turned from the eye mirrored the sky from underneath.
- **A washed-out view from closed cars under cloud**: three exposure lifts multiplied to 5; together they now stop at 3.
- **Slicks that looked new**: the picked-up rubber was there but faded out under 4 mm a pixel, nearer than any outside camera stands.
- **A stand's crowd too dark**: shaded twice.
- **A night's work that each looked free** cost up to 4 ms together, most of it one `smoothstep` that took the ground's shader from 84 registers to 128 (docs/perf.md).
- **Not faults, after a look**: faces darker than hands (same skin, turned from the sun); long necks (their girth was wrong, not their length).
- **Wear and life added**: open-ended stands on braced steel, brown magnesium rims, a carbon and printed-label cockpit, sewn gloves, a pressed chrome bumper, squares of newer tarmac round covers, chipped and flaked race paint, brake dust, dusty wings, rust, opened paving joints, darker tyre marks with tread, dusty shop windows, fire escapes, a crowd at the street's fence, checked shirts, long hair in locks, flags that wave.

## The photograph pairs, one by one (2026-12-27, night)
Our stills beside the photographs made from them, and what each difference turned out to be (DESIGN §16.70, its end):
- **Bleached shop signs**: not the sky mirrored too strongly but triangles wound backwards, whose normals `gl_FrontFacing` turned away (`faceAsLit`, with a test).
- **A golden road in shade**: the rough sheen mirrored the sunset through the houses (`overGround`).
- **Yellow poles in the woods**: a pine's picture had its trunk tinted with its needles. **Trunks like sieves**: the change between near and far forms lasted a seventh of the range; a twentieth is enough.
- **Shrubs striped like bar codes**: a fault made the same evening: clumps measured in the tree's metres across and the world's up, for an oak drawn half a metre tall.
- **Folds in cloth** had tilted the light by the noise's value, not its slope.
- **Right as they were**: the milky evening windscreen and brown bonnet (warm clouds mirrored at a raked angle), and people dark under trees (their light is about 12 % of the sun's; the tone curve does the rest).

## Hands on the wheel, tyre walls, the hatch's pillar, adverts (2026-12-27, late evening)
The driver's palms rest on the rim, which crosses the hand on a diagonal, with elbows hanging (DESIGN §16.57). Fingers used to be set wrapped round the rim, square to it, which forced the wrist outwards and the elbow up; now each joint bends until it meets the rim.
The hatch's A pillar had been lost when its side window was redrawn; the pillar test had not listed the hatch, and now does. Blur on by default, contrast 1.20, race paint in races only by choice, adverts in three levels.

## From the owner's ten pictures and matched photographs; motion begun (2026-12-27, evening)
Streets, grass, lamps, dirt, flags, rain's beads, circuit paint, photographers, lit dust: DESIGN §16.70 (its end), timings docs/perf.md. Found on the way:
- The full check had not rebuilt `es_tests` between 15:52 and 16:56, so the suite passed on old code; rebuilt, one test failed (people beside a stage stood too near the road), fixed in `7cbe566`. Build the tests before trusting them.
- A photograph taken while panning has a smoother road than the road is: the tarmac had been calmed to match one, and was put back.
- Two dust systems were drawing at once, the older over the newer. Found by painting the newer one a plain colour.
- Round `photo-or-not-v3` built and scored by the owner: ours 7.5 to 9, mean 8.4 (8.0 and 7.7 before); every photograph and both generated pictures 10.
- From its notes (DESIGN §16.70, its end): nine bodies' side windows drawn from the roof's edge and the pillars (`race/assets/glaze.py BODY`); cars drawn farthest first, so glass covers the cars behind it; arrowhead stripes straight down the doors; three more sections in the muscle car's nose; the hatch's boot lid shut higher; the pickup's tread blocks rounded over the shoulder; the edge line's sides broken by wear. The first windows followed the roof alone and failed `a_pillars_are_even` on the coupe and fastback (a pillar up to 16 cm wide): their front edge now goes with the windscreen. Drawing order timed, Grand Prix, race of eight: 26.2 and 25.1 ms a frame against 27.8 and 25.5 before, with another job on the machine: no cost seen.

## The enhanced pictures, gone through twice (2026-12-27)
DESIGN §16.70, from "Later the same day" to its end. Tail lamps, stickers, roll cages, rubbered kerbs, tyre marks, traps, snow, needles, broad trees, verges, a speedway's seams, a pass's lines, people on the streets, bent arms, umbrellas, paint. Found on the way:
- White lines and run-off kept the first track's width when the track was changed in the menu; the speedway's menu camera went under the banking; the mesh on the catch fences' arms floated as a blue band; cars far from the player's threw no shadow.
- A pattern on one track slowed all of them (2 ms): the ground's program is now written for each track.
- What gives a picture away is measurable: the same patch in both, in linear light (brightness, spread, red and blue to green). Trees were too blue, too even and too bright; the camera's curve and the sky were right.
0.2 to 0.3 ms a frame on the PN50.

## Second blind round, continued (2026-12-27)

Glints, whites, sealed cracks, deeper lamps, the coupe's door, the rally car's rear window, more parked cars and people: DESIGN §16.70, "Later the same day". Found: the missing near-white of photographs is mostly missing white things, not missing glints.

## The second blind round's notes, first part (2026-12-27)
DESIGN §16.70. Cars sit on the ground in sunshine, ground keeps its grain into the distance, barriers are separate blocks, trees no longer pop, spectators look about, dusty stages. 0.4 ms a frame on the Grand Prix circuit and about 1 ms in the Forest (docs/perf.md).
The timing found that the work of 26 December had already taken the Forest under 40 fps.

## Mown turf, and cars that stand on the road under cloud (2026-12-27)
DESIGN §16.69. Circuit grass without dark flecks; under cloud and in rain the ground is darkened under and beside a car by the share of the sky it hides. No cost measured, in clear weather or rain. Raindrops splash raggedly; headlamps keep their depth under cloud. The resin by a gravel trap no longer glares white in a low sun.

## Birches, lamps, mirrors, hands, tarmac (2026-12-27)
DESIGN §16.68. More and taller birches, headlamps with lenses and hollow bowls, rounded door mirrors, hands that close round the wheel, tarmac without its speckle. 0.3 to 0.5 ms a frame on the PN50 (Forest).

## A gravel road's stones and edge (2026-12-26)
DESIGN §16.67. Greyer gravel, larger stones that throw shadows, and an edge that thins out into the grass by the piece. Nothing measurable a frame on the PN50.

## Crowns whose boughs shade each other (2026-12-26)
DESIGN §16.66. Whole trees lit from Blender renders of the same tree under four lamps, by where the sun stands. 0.3 to 0.5 ms a frame on the PN50.

## Pines, and trunks in the shade (2026-12-26)
DESIGN §16.65. The Forest's and the winter stage's grown firs are pines, as in photographs of such stages; trunks, people and walls in the shade are no longer near black, after two errors in how the shade was worked out. 0.3 to 0.4 ms a frame on the PN50.

## Light passed on by the side it comes from (2026-12-26)
DESIGN §16.64. Sunlit walls colour the street before them, by the hour; buildings lit by the street they face, not by a place inside them. No cost a frame on the PN50 (37.5 ms GPU; an extra varying for it had taken 2.6).

## Finer shade: wheels and tyre walls (2026-12-26)
DESIGN §16.63. Rims dark behind their spokes, by rays when the car is loaded; tyre stacks that shade each other. Nothing measurable a frame on the PN50 (37.7 ms both), 27 ms more to load a car.

## Paint, and what it mirrors (2026-12-26)
DESIGN §16.62. Metallic paint that darkens away from the light, under a lacquer that mirrors sharply; lacquered wheels; other cars mirror their surroundings.
On the PN50's grid 1.1 ms of a frame (36.6 to 37.8 ms GPU), 0.6 of it the larger reflections.

## How much sky a place sees (2026-12-26)
DESIGN §16.61. Woods and streets are dark where the sky is hidden, leaves have a sheen, and the exposure opens up among trees. On the PN50 at 1920x1080 the grid's
GPU time went from 37.3 to 36.6 ms: the first version added 2.7 ms, all in the ground, which now looks the map up once and
carries it where a car has its cabin's shares; and other cars' shadows are looked up only where a car stands between (`uFarBox`).

## The first "photograph or not?" round, and shadows (2026-12-26)
Seventeen pictures scored blind by the owner, 0 to 10: six photographs, each 10; eleven of ours, 5 to 8.5, mean 7.7. What gave ours away, most often first:
light too even, with nothing passed between things (named in eight of the eleven); paint like plastic and rims without sharp edges; shadows; tarmac, gravel and tyre walls without depth; the mirrors' shape; hands that do not hold the wheel. Shrubs, people, haze and the far stand were praised.
- **Half a shadow under the car ahead on the grid**: only the 14 m round the player's car had cars' shadows. By day the map's second layer now holds the other cars over 96 m.
- **No shadow from the inside mirror**: it was left out of the shadow pass whenever the mirrors were drawn live. (At 13 h on the start line it falls on the passenger's seat, out of the driver's view.)
- **Shadows began 6 cm off a surface**: 1.6 cm now, so door mirrors and wings shade what is beside them. The wipers' shadow still does not show on the dash from the seat.

## Television cameras clear of buildings (2026-12-26)
On the Downs' start line the television view was the inside of a building: posts kept clear of trees only. `televisionEye` (race/sim/Scenery) now asks for a line with neither a tree nor a building in it, trying the other side of the track, then right behind the barrier, when its own side has none; `test_race_stage_cameras` walks every layout in 25 m steps. A speedway's outside posts stood behind the catch fence and looked through it: they are now 15 m up, over it.
The bodies reworked on 2026-12-26 cost no frame time: a race's grid 35.5 ms and the driver's seat 38.7 ms on the PN50, before and after (that grid's four cars; not every body was timed).

## The coupe's and the truck's outsides (2026-12-26)
No reference pictures. The coupe: tail lamps that taper inwards with the reverse lamp inside them (they were square blocks beside), a shaped intake and diffuser, shorter exhausts. The truck: a fine mesh with one chrome bar for a slatted grille, lamps in bright bowls with a smaller amber corner, narrower tail lamps, rounded bumpers, shorter exhausts. The fastback, the 4x4 and the single-seater were looked at beside them and left as they are.

## The supercar's and the hatch's outsides (2026-12-26)
Toward their reference pictures. The supercar: a side scoop that sweeps back to a narrow foot, flat mirrors, gunmetal wheels, a deeper orange. The hatch: clear headlamps for dark ones with amber only at their corners, tapered openings, a deeper lip, a black roof spoiler, gunmetal wheels. The roadster was close enough already.

## The V12 coupe's outside (2026-12-26)
No reference picture: worked from the same faults as the saloon and the muscle car had. An oval mouth with a mesh for a box of chrome slats, brake ducts that narrow, tail lamps that taper toward the plate, an arched diffuser, shorter exhausts, a splitter that follows the nose, satin wheels.

## The muscle car's outside (2026-12-26)
Toward its reference pictures: flat deep chrome blades for tube bumpers with uprights, pewter spokes, a hollowed flank under the shoulder, a greyer green, exhausts that end at the valence.

## The saloon's outside (2026-12-26)
Toward the reference pictures: near-black navy, a crease along the shoulder over a hollowed flank, a dark grille, shaped intakes with dark surrounds, dark five-spoke wheels with yellow calipers, flat door mirrors for balls; then two larger projectors a side, each cupped by a light bar, tail lamps that taper toward the plate, an arched diffuser with the exhausts inside it. Still plain: the boot's square shut lines, the slab of the arch flares seen from ahead.

## Window glass from outside (2026-12-26)
The fourth step (DESIGN §16.60). What it found: not a matter of shading but a fault, six days old: limits written for one kind of colour were met by another, and every window was drawn as a smoked visor.

## Cabins (2026-12-26)
The third step toward stills that pass for photographs (DESIGN §16.59): the light that a cabin's own surfaces pass on, grain that the windows' light picks out, light linings in the ordinary cars, a stop more exposure from the seat.
What it found: working the light out properly made the cabins darker, not lighter. The blacks in the models gave back under 1 % of the light, and a roof lining is truly some 1/30 as bright as the road: the rest was exposure.

## Buildings in shade, and the crowd (2026-12-26)
The second step (DESIGN §16.58): the pits, stands, tower, gantry, trucks and marquees modelled anew, each corner knowing its daylight; seated people with real figures; a third of a stop more at noon; and the
white balance put back to the one matched to photographs, after the owner found the colours too strong. What it found: Sculta's slivers cannot carry light by corners. The test for faces that flicker had never been asked of the pits,
stands or trucks, and all three failed it. Timed on the idle PN50, where runs agree to 0.2 ms: the grid went from 32.8 to 35.2 ms a frame, the stands costing most of it; in front of a stand, 44.5 to 46.2. The first
crowd there took 10 ms more, from figures of 4,000 triangles.

## Toward stills that pass for photographs: the first step (2026-12-26)
The owner's aim (DESIGN §16.57), judged on seven fixed views in clear midday light. Done: a clear sky worked out from the air's scattering in place of a fitted one; the trackside camera over the fence, with grass where
its lens looks; a driver in every car, with hands on the wheel; daylight that reaches a cabin through its windows; the rally car's bumpers, boot lid, lamps and fittings. What it found: a cabin lit as if outdoors was the
main thing that made the driver's view look drawn, and a real one is much darker than the road. The driver at first took 4 ms a frame with eight cars, all of it small triangles nobody could see; a coarse set brought it to 0.45.
`race/assets/check_panels.py` runs its checks four at a time and can check one part (`--only`): 7 to 11 s a body.

## Cars creep at idle (2026-12-26)
The owner's idea: in gear with the feet off the pedals, a car edges forward (DESIGN §16.56). Every engine settles at the speed its idle and first gear give and none stalls; the revs dip by up to a
fifth as the clutch bites. The single-seater stands, and the electric car creeps except in one pedal. The reference laps were run again: 29 of 104 lines changed, most by hundredths of a second and the most by 0.24 s in 233 (the new ones are kept).

## A phone turned and unfolded, numbers on every tail, two supercharged cars (2026-12-26)
The owner's answers after the night. **The phone**: turned or unfolded it kept its old picture, squashed (DESIGN §16.55); now it follows, has a layout for a tall screen, and + and − beside the pedals whoever changes the gears.
It ran under 20 fps on the owner's phone (Pixel 10 Pro Fold), some 10 unfolded; at most 2 million pixels are drawn now, which may help unfolded; no more on a phone's speed for the present (the owner).
**Numbers** (§16.3): the tail's was missing on the single-seater, the 4x4 and the pickup, half behind a lamp on the roadster and yellow on yellow on the hatch. It has a plate of its own on every car, and the livery can be the number alone.
**Superchargers** (§6.16) on the V6 coupe and the muscle coupe, fitted to published boosts. Their reference laps are new.

## Furrows one can see into (2026-12-26)
The owner missed the dents in gravel. They were the same on a phone and on the desktop, at every quality: in a circuit's trap they were only shaded on flat ground, and from behind the car the stones' own look hid them. (Only the 4x4 courses' ground sinks.)
They are deeper, as the trap's drag asks, and drawn as hollows with the sun's shadow in them (DESIGN §16.46, "Furrows elsewhere"); a snow stage's too. No reference lap changed.
The owner's phone after its fixes: 20 to 24 fps held sideways alone, down to 17 in a race of three opponents.

## The address, undefined-behaviour and thread checkers (2026-12-26)
Two builds of one's own (`build-san-$USER`: `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"`; `build-tsan-$USER`: `-fsanitize=thread`; the same in
`CMAKE_EXE_LINKER_FLAGS`; the graphics driver's own threads need a suppressions file). Address and undefined behaviour: four races of 20 s and all 145 test jobs, nothing in the game or the engine; four
test files handed layers a null network, and the test that counts allocations left out the no-throw `new`. Leaks were not looked for. Threads: two races, the synth's tests and a session that changed car
every 40 frames, and track and race besides: one fault, the lab's layer switches (mute, solo, level), plain variables read by the sound's thread; now atomic. `cars_and_switches_changed_while_the_sound_runs` keeps watch.

## Dents that keep a car's layers in order (2026-12-26)
At a dent number plates broke into shards and what lies under the paint cut through it: the dent moves a mesh's corners alone, so a plate of two triangles
and the bumper under it went different ways, and pixels that lagged by 2 cm were thrown away. Three changes: a dented car's outside gets a mesh with no edge over 12 cm
(plates 5 cm; `splitLongEdges`), made a few parts a frame once it is struck; which layer is in front is judged by where it was before the dent; and nothing is thrown away.
An undamaged car is drawn as before (at most 6 pixels of a picture differed) at the same cost; fine from the start, a race of eight cost 1.5 ms a frame more. A struck car costs 0.5 ms.

## Marshals' huts out of the buildings, grass off the pit lane's line (2026-12-26)
Four marshals' huts stood in a grandstand or the garages: the test that no two things share a place had no size for them. They have one, and are put a little farther along where a building stands.
Grass was asked for by its patch's middle alone and grew over the pit lane's edge line; it keeps its own width off now (`Track::besidePitLane`).

## The garages can be seen (2026-12-26)
A stepped line ran along the pit building above its doors. It was the top of a mesh screen: a pit wall with a screen on it stood 0.2 m before the garages (left from before there was a pit lane).
Only the drawing had it, so it is gone; the barrier that stops a car stands where it did.

## Ribbed metal without rings, and grain in the snow (2026-12-26)
Under the pit building's roof, and in its garages, the ribbed sheet showed rings of bright dashes. It was the sky mirrored in the ribs' edges, some 2 cm wide,
which a pixel farther off either caught or missed (found by taking the relief and the tone away one at a time; keeping the sun off faces turned from it changed nothing, and was taken out).
The relief now fades into roughness as a pixel grows wider than an edge. Snow near the eye had no relief finer than 11 cm and looked out of focus:
it has a grain of 2 cm clumps within some metres (size and steepness are priors).

## The rest of the thumbs' controls (2026-12-26)
Tyre pressures in the phone's menu, and buttons for the headlamps' beam and the electric car's regeneration (DESIGN §16.55). Tried with taps on an emulated telephone in headless Chrome, not on the owner's.

## In the browser, sounds only when wanted (2026-12-26)
The co-driver's voice (1.8 MB) left the pack that is fetched before the first picture, and it and the opponents' engines are fetched only when a stage or a race asks (`tools/web-late`, `web/race.html`). Seen in headless Chrome: a plain start brings
neither, a stage the voice, a race the one engine it needs.

## The gantry in a wet road (2026-12-26)
A puddle mirrored the start gantry as one solid black bar. It now shows a board, a half-open steel truss and its legs, and so do the checkpoints' (`standing()` in `race/Render.cpp`; sizes from `scenery.sculta`, how open the truss is a prior); a checkpoint's board is yellow there too.

## The other cars' shifts and crackle (2026-12-26)
Other cars now bang through their full-throttle shifts, and the supercar crackles off the throttle, as the player's own do (DESIGN §6.10). Both had been heard as a quiet closed throttle or not at all.
And another car's turbo now vents its boost as the driver lifts off.

## The road's warmth by the hour (2026-12-26)
Air and road temperatures now follow the hour (DESIGN §17.1), so tyres run cooler at night: a lap is 0.4-0.5 s slower before dawn, the same in the evening.

## Seats and pillars (2026-12-26)
The 4x4's driver sat so high that the wheel and dials fell off the picture: the eye is 8 cm lower and 10 further back (`CarStyle`, a prior). The hatch's pillar lining, which bulged halfway up, tapers into the roof. Soil on the strip under the speedway's wall lies at the
wall's foot, as on the apron's edge.

## The windows' surround, inside (2026-12-26)
From the driver's seat the front pillar's edge against the side window was ragged: the skin's own faceted inner side, seen where the opening is cut. Nine bodies have a `window_ring`, a smooth band 25 mm deep that follows the glass
(a copy in each body's file, for the glass is each body's own). The formula, roadster and trail have no such frame.

## The speedway's fence and apron (2026-12-26)
Wire mesh seen aslant covers more, its wires as thick as ever and closer together: a catch fence closes up down a straight (every chain-link fence; from its geometry). Soil from the verge lay over the whole of the speedway's apron
and its grass ended at a knife's cut, both measured from the road's edge and not from where the tarmac ends (`Track::pavedHalf`).

## Rock that looks like rock (2026-12-26)
The 4x4 courses' boulders and steps: broken faces, cracks, and earth carried onto them (DESIGN §16.46).

## A smaller download for the browser (2026-12-26)
The textures left the game's own file (48 MB -> 19): the page fetches them beside it, and a telephone a set half the size each way (`tools/web-textures`, `web/race.html`).
A file that does not come is named on the page. The cars' models but the chosen one, and the engines' sounds as other cars (14 MB, `tools/web-late`) come once the game runs, one it asks for next
(`race/sim/Fetched.h`); until a car is here the player's shape stands in for it, unpainted, and its sound is silent. Before the first picture: 33 MB on a PC and 13 on a telephone, of 51.
(A fetch that waits, a synchronous XMLHttpRequest, was tried and failed in the game's page though not in a bare one: not understood, and not used.) `NET=20 tools/web-shot` imitates a slow connection.

## Sun through the leaves, and the ground whole at the start (2026-12-26)
- Shadow edges showed a weave, and small gaps in the leaves came out as grids of dots (three by three; worse at "high", whose map is twice as fine and was sampled at the coarser one's
  spacing). The same nine samples are now placed and weighted as a smooth tent five texels wide ([Castaño, "Shadow Mapping Summary, part 1"](http://the-witness.net/news/2013/09/shadow-mapping-summary-part-1/), 2013).
  Cost, old and new by turns, 1600x900, normal, on a shared machine (load 17-23): Grand Prix 20.70 -> 20.74 ms, Forest 23.97 and 23.67 -> 24.23 and 25.41 ms.
- The ground's mesh stopped up to a row short of the lap's end: on the Ridge a dark bar half a metre wide lay across the road at the start, where the ground was missing. A last row now lies on the first (tested on every track).
- A stage road's patches and streaks were cut off along a line there: their pattern now runs there and back, so that it meets itself.

## The game on a phone (2026-12-26)
The owner's phone stopped at "Building the circuit". The page had nothing to say; once it showed what had been printed: "FRAGMENT shader texture image units count
exceeds MAX_TEXTURE_IMAGE_UNITS(13)", for the cars and the ground. Fixed, with progress and failures shown, lighter pictures on phones, and touch controls: DESIGN §16.55.
Tried in Chrome on the PC with a phone's screen and emulated fingers. With a processor five times slower the start took 33 s before, nothing shown.

## A quicker start (2026-12-25)
Natively, on a busy machine, the Grand Prix circuit's first picture came after 6.3 s and now after 2.7, the Forest's after 5.9 (it was 8.9 part way through this work). A circuit, its country, scenery and wood were each worked out up to five times, by all who wanted them: kept now (`laidOut`, `Track::layout`). Textures are read four at a time. The large
shaders are sent off before all else and asked after when wanted (`startShaders`): in a browser they held it up for 3.7 s. `ES_LOAD_TIMES=1` says how long each step took.

## High thin cloud (2026-12-25)
Fibres of ice cloud above the cumulus, more or less of them by place and hour (DESIGN §16.54).

## The other cars echo too (2026-12-25)
Their two loudest echoes each, off the same walls as the player's own (DESIGN §7.5).

## Clouds shade the ground (2026-12-25)
Their shadows drift over the track and the country beyond, the sun goes in when one passes before it, and the eye adapts partly (DESIGN §16.54). The sky moves as the car goes under it.

## A hitch every 200 m (2026-12-25)
When the squares of grass kept in memory passed their limit, all were thrown away and the field round the car was worked out again in one frame: some 70 ms on the grass circuits. Now only those left behind go (`forgetFar`, Render.cpp). Found with `ES_FPS_LONG=ms` beside `ES_FPS`, which says when and where each longer frame came.

## Clouds with depth (2026-12-25)
Cumulus marched through as volumes, into a dome looked up each frame; cheaper than the flat ones (DESIGN §16.54). The co-driver's voice is packed for the browser too.

## The car echoes off buildings, and traction control is heard (2026-12-25)
Image sources behind the faces of houses, stands and concrete (DESIGN §7.5); traction control leaves out cycles (DESIGN §6.1.1).

## Walls and trees lit by the ground beside them (2026-12-25)
By its colour and whether the sun reaches it (DESIGN §16.41).

## Flying pieces harm the car that meets them (2026-12-25)
A wing in the air dents what runs into it (DESIGN §17.12). Sliding pieces and falling boards were found to be heard already.

## A supercharger, as an option of the engine model (2026-12-25)
A Roots blower's torque, belt drag and whine (DESIGN §6.16). No car has one yet.

## The co-driver speaks (2026-12-25)
Pace notes are read out on the stages and 4x4 courses, over the intercom (DESIGN §16.44), by a synthesiser that was already on this machine.

## Races on the 4x4 courses (2026-12-25)
**P** in the menu, on a 4x4 course: three others sent off 15 s apart, the player last, the best time wins (DESIGN §16.46). The drivers wait for each other at the obstacles, pull over for someone quicker and go round one that has stopped.

## Gear changes, blips, the limiter and anti-lag are heard (2026-12-25)
The sound was never told of any of them (DESIGN §6.1.1): changes up were heard at full load, blips as an engine cut off, and the limiter not at all. Each engine now changes up its own way, the rally car bangs on its limiter and between gears, and set up for a stage it has anti-lag, which the physics feels too.

## A car's belly touches the ground on the 4x4 courses (2026-12-25)
The owner asked for courses that want the right car, and to get there by feeling the ground under the car, not by changing the courses. The floor touched only along its side edges, so rocks between the wheels passed through it. Every car's result, before and after: DESIGN §16.46, "The belly". The menu now calls the short 4x4 "4WD".

## A single-seater's downforce follows the ground (2026-12-25)
The owner's thought: much of it comes from the low floor and the front wing, so uneven ground should cost it. It varied with the springs' squash alone and never looked at the gap; the gravel setup stood it 5 to 7 cm higher and cost it nothing.
Now `GroundAero`: front wing, floor (six places) and rear wing apart, the first two by the gap to the ground under them. Of what it has standing on a flat road it keeps 1.10 to 1.18 round the circuits (it sinks at speed), 0.83 on the Forest stage and 0.82 on Winter.
Circuit laps are within 0.2 s of what they were, the Pass 1.3 s slower, the two loose stages within 0.3 s; an 80 m circle at its limit goes from 2.9 to 3.5 g (published: 3.5 to 4.5). A lost front wing leaves the floor working. The other cars, with a tenth of its downforce or less, keep the old small effect, now with their setup's height in it.

## Setups stand a car higher or lower (2026-12-25)
The owner's find: on the 4x4 course the EV's bumper broke in the track setup and not in the off-road one, which looked just as low. Every drawn part hung from the centre of gravity's height, so raising that moved nothing to be seen, and the
floor that strikes the ground was guessed from the tyre (the pickup's 178 mm, drawn at 330).
- `RaceCarSpec::bodyUp` (`raise()`): the body drawn, the floor, the hull in water, the seat and the lamps all go with it. Track and drift 20 mm down, gravel 30 up, 4x4 course 50 up (the pickup 70); priors. A single-seater is not lowered.
- Floors and noses are the models' own undersides, measured; `test_race_ride_height.cpp` holds them to the models.
- The bumper's lip strikes the ground on its own account, with little help from the plates (0.3 to 0.4 of a blow: priors). Over the Quarry's rocks at 6 m/s the EV in the track setup is dented 12 cm and sheds five pieces, in the off-road one 4 cm and one; at 3 m/s
  it is not marked, at 9 the raised one breaks its bumper too.
- The plates are drawn (`SkidPlate`), shaped to each body's underside. On the low cars they are hidden behind the splitter from most places.
- The old floors, too low, had been catching the rally cars as they landed. Without that the suspension bent, so rally and off-road dampers got the hydraulic bump stops their notes claimed (`hydraulicStops`), and the computer's drivers take jumps more slowly:
  about 1% on the two jumping stages. Reference laps and the 4x4 courses' times made again. The roadster, in the tests' simple driver's hands, now puts a wheel on the verge once more on the Forest stage.

## Looking back while reversing (2026-12-25)
The owner's idea. In reverse and rolling back for a third of a second, the chase camera swings round to the front of the car and looks back over it, and in the cockpit the driver leans to the middle and looks over the shoulder, out of the
back window; ahead again once out of reverse (`LookBack` in `race/sim/Head`; the times, the 170 degrees and the 0.2 m lean are priors). Rolling back in a forward gear, as after a spin, turns nothing. An open racing car's driver, strapped in,
keeps to the mirrors. Also with the head's movement set to still: it is a view, not a sway. Steering is not mirrored: left still turns the wheels left, which from the front takes the car to the right of the picture.
`ES_AUTODRIVE=reverse` shows it.

## Lit snow at night no longer burnt out (2026-12-25)
On the Winter stage at night the lamp pod turned the road ahead flat white. The exposure took the lamps' light as falling on gravel; snow sends back about four times as much. It now counts the lamps three times over on a
snow stage (a prior), so the ruts and banks show; what the lamps don't reach is darker for it. Daylight is unchanged.

## Fords in the rain are water again (2026-12-25)
Soaked ground's mud was painted over the fords and bogs of the 4x4 courses (their water's code read as a very deep ditch), so in rain a ford was a flat brown sheet between straight edges. Seen in a film of the computer's driver, who also
winched up the Moor's 60 % climb there: three runs, the rope, over the top.

## Window nets (2026-12-25)
The last of the race photographs' list. A closed car in the track setup has a net behind the driver's window (`RaceCarSpec::windowNet`), woven into the pane by the glass shader:
webbing 25 mm wide, 95 mm apart (priors). It stays when the window breaks. Not drawn from the driver's own seat, where the side glass is not drawn either.

## An engine that drowns turning fast bends its rods (2026-12-25)
DESIGN §16.46, "Drowning". Wade slowly, or in neutral at idle, and it only stops.

## The browser version's download, 104 MB to 44 (2026-12-25)
`tools/web-textures` packs each texture as two JPEGs at quality 92, its colours and its fourth channel (75.5 MB to 30.4; 0.7 to 6.5 of 255 rms, the grass's normals the worst), and
`Textures.cpp` joins them. Then the models zipped (`tools/web-models`, 27 MB to 10): 44 MB in all. The native game keeps the PNGs. The web build needs Python with Pillow. Checked in Chrome: it loads, draws and plays.
**Found on the way**: since the scenery got a program of its own (`2b0e9eb`, that morning) the browser drew pits, stands, lamps and gantries as blank shapes: `Gl.h` kept one list of what it had sent for both programs.
Now one each. The shader check only compiles, so `tools/web-shot` takes a picture in headless Chrome: look at one after changing how things are drawn.

## Times to beat on the 4x4 courses; ruts in a stage's soaked edges (2026-12-25)
Both in DESIGN §16.46. The driver's times: Quarry 8:42, Ridge 10:48, Moor 17:03 in the short 4x4 as sold. The ruts cost no frame time that could be measured
(Forest in rain, best of three alternating runs, busy machine: 22.2 ms before, 22.4 after).

## A computer driver for the 4x4 courses; water thrown aside (2026-12-25)
`TrailDriver` takes the short 4x4 round all three, and backs off, tries again and winches when stuck (DESIGN §16.46). Front wheels throw water in a ford.
Found on the way: **R** on an obstacle could break a wheel (the car was set down with it in the ground); the winch chose trees beside the car, which dragged it off the trail, and now prefers one ahead.

## The sounds of water, mud, sand and rock (2026-12-25)
Water rings by its bubbles, as loud as the power the car loses in it; mud gulps; sand, mud and rock roll with sounds of their own (they borrowed gravel's, grass's and tarmac's). Mostly priors, not judged by ear. DESIGN §16.46.
The mixer now lists every layer: crash, rain and gearbox could not be muted.

## Deep mud, deep water, the Moor, a winch (2026-12-25)
Bogs that hold a car, treads that pack and clear, cars that float and engines that drown; a third 4x4 course with a gentler and a harder line; a winch (I) and tyres let down on the way (1, 2). DESIGN §16.46.
Found on the way: a wheel that had been in water stayed wet for ever in the physics tests; a pool on a slope tipped cars over its edge, so the trail is level there; a spectator stood waist-deep in a ford.
The tests that go through every car had never included the short 4x4; they do now.

## A short 4x4 (2026-12-25)
A car made for the courses: an open tub on a ladder frame, two beam axles on leaf springs, low range 4:1, an untuned pushrod six that lands within 2 % of its listed figures (DESIGN §16.46).
Found on the way: with the dampers as far inboard as the springs the axles tramped (wheels leaving the road at 35 m/s) and the computer driver rolled it over on the Pass; the dampers stand further out now,
its roll stiffness is shared between the axles, and a driver keeps a car on beam axles well short of tipping. The other twelve cars' reference laps are unchanged.

## A wet night's race keeps 40 frames a second (2026-12-25)
The Grand Prix circuit 39.8 -> 45 fps, the Harbour 38.5 -> 43: one sum in the wet road's mirror, written shorter, saves 2.8 ms of the ground's 10.4 for the same picture
(docs/perf.md, "The wet ground, 2.8 ms less").

## The electric car's regeneration, in levels, down to one pedal (2026-12-25)
The owner: the dial shows strong regeneration, the car hardly slows. The dial was right (114 kW at 50 m/s), but on 2.2 t that is about 0.12 g: the battery's charge
scaled the torque, when it limits power. Now five levels on the shift keys, one-pedal driving, 0.35 g of regeneration kept under ABS (it was none), and
one limit for lift-off and pedal together (they added up to 316 kW of a possible 251 at the battery). Found on the way: the motors "recovered" braking in neutral. DESIGN §6.6.

## Cones at the drift zones; the sun in the glass (2026-12-25)
DESIGN §16.26. Also: the sun's reflection filled a whole rear window with white; it is now its own small disc with a faint haze (`kFs`, glass). The posters on advertising columns and bus shelters were mirror images. Rear number plates are lit at night.

## Woods of one sort round the circuits (2026-12-25)
DESIGN, "The country beyond". Firs in fir woods, broadleaved trees in clumps with scrub at their feet; lone firs on lawns are gone.

## The formula car's wheel has a working screen (2026-12-25)
It was a blank teal panel. It shows the gear, the speed, the engine speed and a bar of it that turns red at 94 % of the redline (`wheelScreen` in DialFace;
layout and that figure my own). The seven lamps above it, always lit until now, come on in turn from 84 to 99 % of the redline (priors).

## The Harbour's offices stand on stone (2026-12-25)
Their street level was the tower's near-black frame, one dark slab by day. The piers between the shops and the end walls are now faced in pale stone (`block_e_foot`
in scenery.sculta), and the fins above are plain aluminium: they had worn the texture of corrugated sheet, which glittered.

## Gravel traps with rounded ends (2026-12-25)
They ended in a ruler-straight cut from kerb to wall. Now a ragged curve, the same for the wheels as for the eye (DESIGN §16.53).

## Pits that look like pits (2026-12-25)
The lane was a strip of dirty tarmac through grass, ending in square steps, with the kerbs' green paint across its exit and grass up to the garages. It now has a
proper way in and out, white lines and concrete bays before the garages, which on two circuits it had stopped short of (DESIGN §16.52).

The control tower had been a second pit wall since the scenery was first made: Sculta stores a box that is another box stretched as that box's mesh with a
scale, and the loader did not read scales. Its cab hung in the air, and on the Club circuit the wall lay across the pit lane and the kerb. The loader reads
scales now and refuses what it cannot read (rotations, mirrored parts).

## Figures on the dashboard's dials (2026-12-25)
The dials had the same bare marks in every car, and the speedometer's needle ended at 300 km/h whatever the car. Now each has its own figures, red zone and
units (DESIGN §16.51). Found on the way: the wear of the Harbour's painted adverts (below) had also fallen on every billboard and the start gantry, which read
"TART FINIS". A test now tells boards from painted walls.

## Tail lamps with something behind the lens (2026-12-25)
They glowed evenly in full sun, up to eight times brighter than a real one. Now they have the regulation's candela, so by day one sees the lens and its
reflectors, and the stop lamps coming on (DESIGN §16.50).
Amber lenses and reflectors, which had glowed with them, stay dark, and the fog lamps, blank discs before, have a bowl behind fluted glass.

## Glare round lamps at night (2026-12-25)
Lamps were flat white shapes after dark. Headlamps, the lamp pod, tail lamps and floodlights now have the veil the eye sees round them, by the rule
measured for glare on roads (DESIGN §16.49). About 0.2 ms of the GPU in a race.

## Painted adverts on end walls (2026-12-25)
The Harbour's houses had tall end walls with nothing on them. Half of those without windows (a prior) now carry an old painted advert, one of the game's own made-up firms, bleached and flaked so that the wall shows through.

## Moss on the conifer woods' floor (2026-12-25)
The stages' banks and the ground under their trees were bare soil with tufts standing alone on it. Moss now covers about half, in cushions (Schreber's feather moss is reported to cover half the floor of one kind of black
spruce wood: [US Forest Service, FEIS](https://research.fs.usda.gov/feis/species-reviews/plesch), read in a search's summary). Its colour, cushions and where it lies are priors. The broadleaved woods round the circuits keep their dead leaves.

## A second 4x4 course (2026-12-25)
The Ridge: 2.2 km on a hillside, twenty-three obstacles, a climb of 58 %. Its fords and the Quarry's have wandering shores, darker water, and trees with gaps in what they mirror. Obstacles and hills are now each course's own. Tried and left out the same night: the computer's drifter led along the marked
drift line. Its line bent through the zones and its style searched anew, it filled 31 % of them against 16, but held the slide 57 % of the way (the test asks for 60).

## Ruts in the 4x4 course's sand and mud (2026-12-25)
DESIGN §16.46. They deepen pass by pass and where a wheel spins; the car's physics and the picture read the same map (`race/sim/Ruts`). Mud no longer raises dust. Gravel traps and deep snow keep furrows too, from every car.

## Zones and clips for drifting; a speedway's catch fence (2026-12-25)
DESIGN §16.26: the line judges ask for, painted on the road and counted by the published rules. The speedway's fence stands on its wall, 6.4 m high and curved in over
the track, with its cables (`bakeOvalFence`; the height and bend are priors after photographs), where a low one stood back on the grass: 14 MB less scenery too.

## Parked cars with wheels, pillars, mirrors and plates; snow lying on them (2026-12-25)
DESIGN §16.48. About 1,300 triangles a car; the spokes are baked by the game (`bakeWheels`). Found on the way: points taken from a list already gone drew
white sheets over the whole park while every test passed; one now holds a parked car's corners within its own size.

## Snowfall, and the tyres' hush on snow (2026-12-25)
DESIGN §16.48, §6.8. Found on the way: flakes near a chase camera are above the beams, so at night most of what shows is the light the snow throws back.

## Spectators' faces and hands, street furniture, two more kinds of block (2026-12-25)
DESIGN §16.47. Found on the way: thin fins that cross, joined into one solid, cost ten times the triangles of the same fins laid on.

## A 4x4 course (2026-12-25)
The Quarry: twenty obstacles in 1.8 km, low range and locks for the pickup, wheels that meet an edge by their round front, fords,
sand, mud and rock (DESIGN §16.46). Found on the way: with the wheel's foot alone asked for, a step was a jump in the ground's
height; the forest floor's 4 m grid stood over the trail in the dips until it was pushed under it, as at the circuits.

## A tarmac stage and a snow stage (2026-12-25)
DESIGN §16.45. The gravel road's crests, taken at tarmac speeds, landed cars on the entry to a bend and put the computer driver off
by 22 m: a paved road's are longer now. Gantries on stages stood on the terrain's grid rather than the stage's own ground.

## Stages from A to B, and pace notes (2026-12-25)
DESIGN §16.44.

## The engine block calibrated; pistons, valves and injectors knock (2026-12-25)
DESIGN §6.4: one measured engine's third octaves and its total within about 1 dB(A).

## The gearbox is heard (2026-12-25)
DESIGN §6.15.

## Painted strips, stones on the road, bark (2026-12-25)
DESIGN §16.43.

## The light off the ground beside a car; grass laid down by wheels (2026-12-24)
DESIGN §16.41, §16.42.

## Rain on the ground, the other cars' wipers, bridges in the wet road (2026-12-24)
Bridges, and why lit windows are left out: DESIGN §16.27. The rest: DESIGN §6.13 (the sound round the car, from a university's two months of measurements) and §17.12 (splashes, rivals' glass).

## The steam's hiss, oil smoke, pieces that cut tyres (2026-12-24)
DESIGN §17.9 and §17.11; the last of the crash work as it was asked for. Left out, should it be wanted: fire, glass in the cabin, wind and rain through a broken window, other cars' misfires.

## Sliding pieces, falling boards, a misfiring engine (2026-12-24)
DESIGN §6.12 and §6.14. Checked by driving a car at 20 m/s into a board in the game's own code: 103 dB 5 m off as it leaves its post, then its landing, its slide, and silence. A damaged six came out 9.5 dB louder unweighted: the half orders below 150 Hz, not bangs.

## Breaking glass (2026-12-24)
Side and rear windows go to crumbs, the windscreen cracks and stays; each has its sound. DESIGN §17.10 and §6.11. The frame cost could not be told from the noise (GPU 27 to 29 ms before and after, wet harbour from the seat, on a busy machine). Found on the way: a side hit showed a black patch, the door's inner parts standing out through the dent; and `uFloodOn` is declared for every shader by the builder.

## Steam from a burst radiator (2026-12-24)
First of the crash work the owner asked for ("maybe smoke coming from engine compartment"). DESIGN §17.9. Drawn with the dust, so it costs nothing until it is there.

## Stars free to give away; T and G shift on the fine keys (2026-12-24)
The stars now come from Wikidata (CC0) by their HR numbers: 3,199 to magnitude 5.6, against the old table none missing to 4.5 but Mira, which varies. 80 or so with no visual magnitude there are reckoned from their other colours, to
some 0.2 to 0.5. Looked at and left: Hipparcos and Gaia (no commercial use), HYG (share-alike), and pages of NASA's and the Naval Observatory's lists that would not open. Fine keys: T up, G down, Space the handbrake too, U traction, Enter
the standing start (in both schemes; G still does it with the arrows). "Plain paint" is now "Off".

## Flickering buildings; the harbour's stands dug out of its blocks (2026-12-24)
The owner saw walls flicker (z-fighting) in the harbour film. The end walls' windows stood 10 or 15 mm from the wall's own face, shop pictures 5 mm: with the near plane at 0.16 m the depth buffer cannot tell 15 mm apart past some 200 m.
Now 30 mm or more, and no windows in the two blocks' ends where they had been behind the wall. Looking for faces in one place found worse: **the harbour's pits, tower and all three stands stood inside city blocks**, put up
first and never asked again. The blocks now step back behind them. The crowds thus uncovered cost 1 ms at the start line; the plain figures now begin at 35 m, not 55, for 0.6. Also a tower in the Club circuit's pits, a marquee among parked cars, and camera towers in the hairpin stands. Tests: `plansMeet` for every pair of
buildings, and the gaps between a building's faces. Left as they were: the fence's mesh 8 to 15 mm from its posts, stripes 20 to 25 mm out on boards and transporters.

## Dazed by a hard blow; a mid-engined car's engine (2026-12-24)
Sight blurs and hearing dulls for some seconds after a hard blow, and the ears ring a little longer (the owner's idea). DESIGN §17.8. And a mid-engined car's engine is no longer hurt by a blow to its nose (a slip of a sign, and a
test that took either direction): its tail stops it, its sides reach the radiators, where both models have their intakes. The supercar's airbag still cuts the fuel after a hard blow to the nose.

## A computer driver who drifts; the head turns two thirds as far (2026-12-24)
Asked for a filmed drift lap of the harbour. DESIGN §18 ("A driver for it"), §16.40. What made the difference between hitting walls and none: throttle off when the car runs wide of its line, and no handing back to the straight-line
driver until the car goes where it points. Crashing it on purpose was the hard part: the setup's steering catches every spin, so for the wreck the driver holds the wheel on.

## Rain heard and seen from the driver's seat (2026-12-24)
Rain on the roof and glass makes its sound (DESIGN §6.13), lies on the windows as drops, and is wiped off by wipers that move (§17.7). Found on the way: **paint and glass had been mirroring the sky alone**. The cube of the
car's surroundings was drawn every frame, but drawing the trees and signs left another texture unit chosen, so it was bound where nothing read it: pictures were the same to the pixel with it switched off. One line; the
time was already being spent. No test draws a picture, so nothing would catch it again (check: `ES_NO_REFL=1` must change one).

## The airbag (2026-12-24)
The owner: it should fire only in a blow that leaves the car inoperable. DESIGN §17.6. Found on the way: the physics stops a car in a few milliseconds, so the head reached the wheel sooner than any bag could fill; it now rides
the crush. And a sign slip in the damage of mid-engined cars (ROADMAP). The bang is right by its pressure but hardly told from the crash, which already plays near full scale.

## The pillar between the doors, moved behind the driver (2026-12-24)
Saloon, rally car, fastback and truck: it stood 0.2 to 0.3 m ahead of the driver's eye, across the view into left-hand bends. Moved back 0.24 to 0.32 m, with the doors' cut, handles and strips;
the saloon's and fastback's seats 6 and 4 cm forward, to the 0.60 m from the wheel the others have. The truck now reads as an extended cab. No parts overlap (`check_panels.py`).

## The driver's head, and reference laps shipped (2026-12-24)
The owner: being in a crash is more than its sound; the head should shake, be pulled by the Gs, and look into turns without making keyboard players dizzy. DESIGN §16.40. The last came free: the measured
head follows the road 0.9 s ahead, not the wheel, so keys cannot shake it (tapping them left it turning at 4 degrees a second at most). Found by looking sideways: the pillar between the doors stands ahead of the driver's
eye in the four-door bodies (ROADMAP).
The handicap race's reference laps are now a file (`race/assets/reference_laps.txt`, two numbers a car and circuit, by `es-race-laps`), so nobody waits for them and the browser has that race too; a test
times three of them again and fails when they are out of date.

## The game in the browser (2026-12-24)
The trial the roadmap asked for (G8), and the whole game came with it: every circuit tried, weather, night, races of eight, cockpit and mirrors, sound by the full engine model, 40 to 60 fps in Chrome on
this machine, 5 s to load locally, a 100 MB download. DESIGN §16.39, docs/perf.md. Tried only in headless Chrome here: no other browser or computer, and the sound was
measured (running, no gap in the pieces looked at), not listened to.

## Thud and bending in a crash (2026-12-24)
The owner: the rebuilt crash still sounded "like some crackles", "bending" and "thud" missing. Measured against real ones, it was clicks only and flat to 4 kHz. Now the front's stop shakes the body, members fold a
length at a time (a pulse that slides down in pitch), and the clicks are the small part. They also leaked rumble below their own tones; mended. Length and spectrum
fitted to ten IIHS crash tests outside and one on board. DESIGN §6.11. The search: NHTSA's crash films on the Internet Archive that were tried are silent; a public
domain derby film (Trumansburg 2008) has sound, but engines cover its blows.

## A crash that sounds like one (2026-12-24)
The owner: hitting a wall sounded "very odd, like a little crunch". Rebuilt against a recorded crash, and let through the limiter. DESIGN §6.11.

## Painted names on racing tyres (2026-12-23)
DESIGN §16.38.

## Scenery drawn by what is in view; wet night streets above 40 fps (2026-12-23)
DESIGN §16.37.

## Cars mirrored in the wet road (2026-12-23)
DESIGN §16.36.

## Pieces of cars heard landing (2026-12-23)
DESIGN §6.12.

## Undergrowth in the stage's wood (2026-12-23)
DESIGN §16.35.

## Trees of many greens; wet streets at night a little faster (2026-12-23)
DESIGN §16.34, §16.31.

## The pickup's driver no longer hits the walls (2026-12-23)
DESIGN §16.33.

## Stalks gone to seed on the stage's verge (2026-12-23)
DESIGN §16.32.

## Cars' lamps in a wet road; the other cars' brake lamps (2026-12-23)
DESIGN §16.31. Night races draw 2 ms a frame faster.

## Loose stone and wheel tracks on the stage's road (2026-12-23)
DESIGN §16.30.

## Sparks, and a floor that no longer drags (2026-12-23)
DESIGN §16.29. Counting the rubbing for the sparks showed the formula car's floor on the road for two thirds of a lap.

## Other cars' slides and crashes are heard (2026-12-23)
DESIGN §6.11. The same layers as the player's, at the car's own distance.

## Soil carried back onto the road (2026-12-23)
DESIGN §16.28. The tyres' dirt used to vanish; now it lies on the road and costs the next car grip. The figures: TRL PPR073.

## Wet roads mirror trees and buildings (2026-12-23)
DESIGN §16.27. Before, a wet road mirrored only the sky and shone white in a wood.

## A crash is heard (2026-12-23)
DESIGN §6.11. Until now hitting anything was silent.

## Blue flags for the player, drift points; the starting grid, the pit building (2026-12-23)
DESIGN §16.25, §16.26.

## Woods, hedges and fields round the circuits; the stage's gravel without its stains (2026-12-23)
DESIGN §16.25.

## The street's markings, pavement and trees; the main shader split in two (2026-12-23)
DESIGN §16.25. Before adding to a big shader, look at what the other passes pay.

## Drivers react to a knock, and let a lapping car by (2026-12-23)
DESIGN §16.24.

## Kerbs and wet roads heard; boards lie where they fall (2026-12-23)
DESIGN §6.8, §16.23. Two wheels on a kerb must not start half a ridge apart: they cancel. The boards stood 0.3 m too deep.

## The people's clothes (2026-12-23)
DESIGN §16.22.

## The city's blocks (2026-12-23)
DESIGN §16.21: windows on every floor (a fault in the model put them all too low), shops, signs, awnings, roofs, stains. Race of eight on the street, two runs each: 38.3 and 38.4 fps
before, 36.6 with the new city, 42.9 and 42.4 once hidden walls and ground are no longer shaded (it had been under the 40 fps floor).

## Exhaust gas as hot as measured at high load (2026-12-23)
DESIGN §6.1.1: the gas keeps its enthalpy through the valve. 935 to 1045 K at 0.85 load on the road engines (measured: 1025–1150). It decides only what
lights in the exhaust; steady sound is unchanged. An ignition cut still does not bang on the road engines.

## Marks on the road (2026-12-23)
DESIGN §16.20. Grand Prix: 2,868 points of old rubber on the road, 33 off it, at six corners and the grid. Found on the way: rivals left no marks, and a car sliding sideways hardly any.

## Turf blade by blade, round crowns (2026-12-23)
DESIGN §16.19. The owner: "the grass looks a bit weak". Race of eight, Grand Prix, before and after, two runs each: 44.7 and 44.8 fps, then 44.9 and 43.6.
The shade's depth is no longer copied out before it is read: 0.4 ms a frame less.

## The other cars are heard: the direct sound model (2026-12-23)
DESIGN §6.10. The rest of the field was silent. Each rival now has an engine sound without pipes or waves, taken from the full model by `es-render --direct`, and is heard from
where it is: distance, delay and so Doppler, the air's loss of highs, two ears, muffled by a closed cabin as the player's own car is.
- **Cost**, a 256-sample block of 5,333 us: about 26 us an engine against some 1,000 for the full model; seven rivals with their paths to the ear 220 us.
- **Likeness** to the full model at steady speeds and loads between the table's own (i4, V8, flat-four turbo): level mostly within 1.5 dB, thirds of an octave 1 to 2.5 dB rms.
  Not yet judged by ear in blind rounds, and transients (lift-off pops, shifts) are not in it.
- **Found on the way**: folding the sound by time smeared it, because the crank runs up to 8 degrees ahead and behind as each firing differs; it is folded by the crank's angle, and
  the voice wanders likewise. Blending strengths alone between loads was 5-7 dB too loud near load 0.35, where the flow through the exhaust valve turns round and the pulse
  nearly vanishes: loads now blend with their phases, speeds without.

## Grown trees (2026-12-23)
DESIGN §16.18. No measurable cost, two runs each, before and after: race of eight on the Grand Prix circuit 43.8 and 43.4 fps, then 44.2 and 43.7; the forest stage
49.5 and 51.6, then 50.1 and 49.8. (The figures first written here were of the menu's showroom.)

## Shade where things meet; turf and tarmac after photographs (2026-12-23)
DESIGN §16.17. The owner: the scenery and surfaces are not yet photographic. Measured against photographs, our verges were twice as blotched and a third too saturated, and
the road half as bright as asphalt a few years old. A line across the road was a patch of newer tarmac with a hard edge: it now has a tarred joint. Race of eight, Grand Prix, two
runs each: 43.8 and 43.4 fps with the shade and the new surfaces, 52.1 and 51.7 before them; the forest stage 49.5 and 51.6, against 58.5 and 57.0. (Figures first
written here, 51-59 fps, were of the menu's showroom: `ES_FPS` stayed in the menu unless a car was named. It no longer does.)

## The rally setup catches big slides (2026-12-23)
DESIGN §18. The steering aims where the slide will be in 0.35 s, as in the drift setup. 60 runs thrown sideways and let go: 1 spin against 37. The computer drivers'
stage time does not suffer (243.8 s in the flat-4 test).

## A drift setup, and tyre smoke (2026-12-23)
DESIGN §18, §16.6. The owner: the rally setup drifts a bit but snaps back and rocks, and a really big slide cannot be caught for want of lock. A test driver on the rally setup
showed the lock running out: the cross-plane V8 on full opposite lock at 50 degrees of slide, then round. A fourth setup: 55 degrees of lock, rear drive, a locked differential, hard rears.
More lock alone did not do it: the keys then swung the car from side to side, until the steering looked ahead at where the slide was going.
The snap back itself did not show in the tests of letting go (under 1 degree past straight in the rally setup), so its cause is not known. The look-ahead
in the rally setup kept more cars from spinning (V6 and flat-plane V8 at 0.2 s, the cross-plane V8 only at 0.35 s); not adopted there, the owner to say.

## Seven in the way (2026-12-23)
DESIGN §16.9. The owner: two novices, two amateurs, two club drivers and a pro, then the player, over five laps. A seventh choice under Race. Tried first, six races on four
tracks: nobody out, most cars marked, the pro in front between early in the first lap and early in the second on the road circuits; on the speedway the tow keeps all together.

## A reversed grid (2026-12-23)
DESIGN §16.9. The owner: one driver of each level, but novice on pole and the player last, behind the pro. A sixth choice under Race in the menu. In four races of three
laps (Grand Prix and Club circuits, the player's car parked) the four had turned their order right round within the first lap, in 6 to 12 passes, with nobody out.

## Grass thrown up, the cabin kept clear, and moonlight (2026-12-23)
DESIGN §16.15, §16.16. The owner: particles show inside the car on grass and gravel; the grass ones look luminous; should the moon light the night a little? What the tyres
threw had no contact with the car, so what left the front wheels flew back through the cabin (a test shows it does without the body in the way, and never with it); the
rain fell in there too. The bits were round dots in full sun wherever they were, the car's own shadow included. Now cut blades that tumble, clods, stones and torn clumps
of turf, under the same light, shadows and lamps as the plants; a sliding tyre on dry grass also raises a little dust. The moon is full and lights whatever the sun does by day.

## Boards, crowd, windows, night sky (2026-12-23)
DESIGN §16.16. Four details that still looked weak. Boards, banners and arches were blank: twelve invented advertisers, start, sector and split banners, and hoardings on the
catch fence. The crowd was a flat pattern: now seated people on the stand's own steps. City windows were flat panes: now rooms behind glass, some lit at night. The
night sky was black: now the glow of two towns, the moon, and 3,249 real stars in their places. The old window shader ignored the hour and glared white at night.

## Grass (2026-12-23)
The owner: the grass is probably the weakest-looking element. What was wrong: 14 tufts a square metre, each a pale ankle-high clump standing alone on smooth grey-green
ground, a visible edge where they stopped, and a soil stripe of even width along every road. Now: about three times as many tufts, narrower and mown short, coloured by
the ground they stand in; stems shaded (their straw-coloured feet drew a bright line under each one); fewer with distance, so that they fade rather than stop, at 24 m
instead of 18; the ground greener, with clumps in relief and mown passes; worn soil ragged along the road's edge. Low sun shines through the turf instead of off it, which had
bleached it. Longer grass along the barriers, and the ground now reaches their feet: there was a dark gap under them. Dry, wet, low sun and night looked at.
Frames, before and after, the first six seconds of a race on a quiet machine: speedway 65.7 and 65.2 a second, Grand Prix 60.7 and 58.3.

## Each car's own cabin (2026-12-23)
The owner: per-car cabins. Nine closed cars shared one dash, binnacle and pair of dials in different colours; each now has its own, from a second part of the cabin kit
(`common.sculta`): the hatch's square eighties dash and open shelf; the coupe's three tubes round a large rev counter, with a screen; the muscle car's flat wood face; the
grand tourer's leather with twin tubes, toggles and an open gate; the supercar's bare carbon wing and shell seats; the rally car's switch panel, trip meter, tall levers,
belts and cage; the saloon's wood band, clock and wide screen; the truck's bench and column lever; the electric car's single pane of glass. Dials may differ in size
(`dialPlaces`). The small dials' needles and the screens' maps do not move. Types of dash, not copies of any one car's. Frame time in the cockpit unchanged.

## Banking faults on the speedway (2026-12-23)
DESIGN §16 (Speedway, Ground). The owner: the car sank into the infield, an arch cut through the banking, the car's shadow lay alone on the grass. Three faults with one
root, things placed as if the road were flat: the drawn grass was up to 0.8 m over the ground the car drove on (and up to 0.3 m on the circuits' run-off); arches
stood on the level ground, 8 m under the banking's top edge; and the road and walls cast no shadow, so the car's fell through them. Frame time: no difference beyond the runs' spread.

## Lamp pod for night stages (2026-12-23)
DESIGN §16. Four lamps over the bonnet of any car on the rally setup, after dark, on any track (the owner's choice), so the computer's cars have them on a stage;
none on the open-wheeler; J puts them out with the
main beam. The dipped beam no longer starts at a hard line ahead of the bumper. Frame time unchanged within the runs' spread.

## Light under the clouds, and main beam (2026-12-23)
DESIGN §16. The owner: the stage too dark in rain, the headlamps too short. The cloud's light was right (16 klux) but the exposure held back as for an evening, and
ground and plants took only 0.7 of the sky. The lamps were dipped beams only, and the road sent back far too little of a grazing light (3 times a matte
surface's; worn asphalt, as measured, some 10 at 87 degrees and 18 at 89). Both mended; J dips, and a blue BEAM light shows the main beam.

## Wet grass that matches, and the stage's far ground (2026-12-23)
DESIGN §16. The owner: tufts too pale in the rain. The ground darkened when wet and the plants did not know it was raining; now both do, and turf darkens less than soil.
The stage's verge, wood floor and road had been left out of the far-off detail; they have it now. Frame time on the stage and in the rain: within 1 ms, about the runs' own spread.

## Side drafting, and drivers who think ahead (2026-12-23)
DESIGN §16.9 (Racecraft), §17.4. The owner: side drafting, then judgement about using it to win, with risk growing as the race runs out for those not leading.
Passing had been all but impossible: a driver off the line gave up 2 % of speed a metre even on a straight, and followed half a second back.
Most of the work was manners: the first version passed freely and crashed in half its races. In the last 90 trial races, on five circuits, 7 had a car hurt or off the road, and every car finished.

## Each level's own line on the speedway; grass that keeps its detail (2026-12-23)
DESIGN §16.9, §16. The owner: the pro on the best line there too, the less experienced on simpler ones. It showed up two faults of the drivers' plan: braking for the
banking's rise as for a crest, and a passing move carried on into the wall at a turn's end. Both mended, and 13 of 14 trial races there were clean.
Grass was flat green past the drawn tufts; now it has patches and clumps to the horizon (about 0.6 ms a frame).

## Gravel traps without the waves, their edge glued (2026-12-23)
DESIGN §16. The owner: the raked waves were far too regular. The bed is now plain, unevenly deep, with thin broken ridges in places; its first 3.6 m
from the tarmac is glued with resin: darker, shiny, with a grip and a sound of its own.

## Tarmac that keeps its detail far off (2026-12-23)
DESIGN §16.1. The owner: the detail stops too near and turns to blurred grey. The metre-scale variation was faint, and its noise texture had no
anisotropic filtering, so it averaged out along the view. Now bands, paver passes, tyre marks and a worn groove run along the road.
Costs about 0.8 ms a frame (69.8 to 66.2 fps, saloon on Grand Prix at 1600x900).

## The computer drivers' line and levels (2026-12-23)
DESIGN §16.9. The racing line was the shortest path, not the straightest: every driver hugged the inside of every corner. The true line is
about 7 s a lap quicker on Grand Prix, so the drivers' braking plan was mended to match. Novices now keep to the middle, amateurs go in to the apex, club drivers
try for the line and pros hold it; novices vary widely, pros hardly at all. Reference laps are timed again.

## The fine keys' steering speeds (2026-12-23)
DESIGN §16.14. Held keys go out in 0.40 s and come back in 0.25 s (both were 0.3); the slow drift on release stays. The owner is to try it.

## Five more cars' gears (2026-12-22)
DESIGN §16.13. All twelve cars checked on the drag strip: shorter gearing for the i6 saloon, a taller 6th for the flat-4 turbo and the
muscle car, five speeds for the truck, a closer box for the V12. Their handicap reference laps are timed again.

## The hot hatch's gears (2026-12-22)
DESIGN §16.13. The owner: 3rd a little too long, 4th a lot. Shorter 3rd, 4th and 5th, from drag-strip runs: 50-80 mph in 4th takes
9.8 s, not 12.7. The handicap race's stored reference laps are timed again.

## Parked cars, gazebos, marquees and flags (2026-12-22)
DESIGN §16.12. 47 cars in seven clearings on the stage, 134 to 157 on each circuit but the streets. Found on the way: drawing the tape set a
vertex attribute the scenery counts on to zero, so since the people went in the stage's arches and posts had
no light but the sun's; fixed. The scenery's size test counted trees the game no longer bakes; it now measures
what is baked (at most 46 MB, limit 48).

## People near the road (2026-12-22)
DESIGN §16.11. 410 on the stage, 117 to 249 on the circuits. They run from a car that heads for them and can never be run
over. In 92 cars sent straight at them nobody came within 0.55 m of a car; the last rule had to move someone in 53
person-frames. A lap down the middle of the stage at 25 m/s makes nobody run.

## Dials, a lap timer and warning lights (2026-12-22)
DESIGN §16.10. The owner: the HUD was not in keeping with the picture. The text panel became a car's dials, a
timer, the race order and warning lights; its figures are behind F1. Checks: `ES_DETAILS=1`, `ES_SIZE=2560x1440`, `ES_LAPS=1`.
The start menu followed, in the same style. Not changed: the sound mixer.

## A novice below the amateur, and a race against one of each (2026-12-22)
DESIGN §16.9. The old novice is now the amateur; the new novice is about 9 % slower a lap. A new race kind
puts one driver of each level against the player. The handicap race's stored reference laps are timed
again (the drivers' firmer braking had changed them, and the stored ones were not renewed then).

## Solid trees, and drivers' levels that differ (2026-12-22)
DESIGN §16.8, §16.9. The owner: the stage's unseen barrier just ahead of the trees broke the illusion. It is
18 m further back and the trees themselves stop the car. A car on its side slipped between the thicket's
firs until contact used the car's level outline, however it lies.
The owner: novice, club and pro seemed alike. They were: pros ran over the grass at the Grand Prix's last corner
on most laps and were slower than club drivers. A test now holds the order. `ES_OFF_ROAD=turn,speed` sends the car off the road for pictures.

## The stage's ragged edge, and mud (2026-12-22)
DESIGN §16.7. The owner: the stage's road stopped at a line, and rain changed nothing but its grip.
The edge now wanders and is a mixture, for the tyres too; rain makes mud, most of it in the gutter
and the ditch. The driver test counts one trip over the patchy edge once (until 20 m clear of it).

## Forest frame rate, trackside cameras, taller door mirrors (2026-12-22)
A forest race went from 39-43 to 50-52 fps (docs/perf.md: depth first for the plants). The
stage's trackside cameras were placed by a list of trees that were not the ones drawn, so some stood
inside a crown; the wood is now one list (`Scenery.h` forestTrees) for the picture and the cameras,
and each of the 50 posts is the clearest spot within 40 m (`stagePosts`; tested). Every road car's
door mirrors are 1.5 times as tall, housing and glass (the owner; the roadster's also a third wider).

## Dust plumes behind every car (2026-12-22)
DESIGN §16.6. Third on the photo study's list. Before, only the player's tyres raised dust, in
small puffs. 0.7-1.0 ms on the GPU in a forest race (docs/perf.md).

## Dirt on the cars; the blur's shadows and passing cars (2026-12-22)
DESIGN §16.4, §16.5. Soil and dust collect on the body off the tarmac and rain washes them
off. With blur on, a car's shadow no longer smears with the road under it, and a car crossing
the picture smears past its own outline (checked from beside the track, and from a parked car
as the field drove by). `ES_DIRT=soil,dust,washed` (0..1) dirties the car for a check.

## Motion blur; the stripes put right (2026-12-22)
DESIGN §16.3, §16.4. Blur on X, off by default: 1.5-2.5 ms a frame, and at night from the
driver's seat it takes a full race under 40 fps. Reading the depth straight from the
multisampled buffer, to save copying it, cost as much in the blur's own passes. The muscle
car's arrowhead moved 15 cm forward and its inlaid stripes painted over; no stripes on the
pillars; N switches liveries while driving.

## Numbers and liveries (2026-12-22)
First on the photo study's list (DESIGN §16.3). 0.2-0.5 ms a frame with eight cars (46.1 against 47.1 fps by day, 43.0 against 43.3 at night, one run each); a
field's liveries take 0.14 s to paint as the race loads. Found on the way: a texture sampler left on unit 0 beside one of another type made the driver refuse every draw, with no
message; the first five frames now report OpenGL errors.

## Working mirrors, and night frames (2026-12-22)
The interior and door mirrors show the road and cars behind from the driver's seat, on all the bodies (DESIGN §16.2). To pay for them and bring the night race
from the cockpit back over 40 fps: each floodlight's light is worked out once a pixel instead of twice, lamps behind a surface and the sun's shadow
at night are skipped (pictures identical to the pixel), and one face of the reflection cube is drawn a frame in the cockpit, not two. Times: docs/perf.md.

## Rubber on the road (2026-12-22)
The racing line rubbers in, is seen and felt, and turns slippery in rain (DESIGN §17.5). It replaces the grime formula and streaks that were drawn
along a sine wave rather than the line. Cost: 0.35 ms a frame (19.6 against 19.2 ms, raced-on Grand Prix circuit, inline-six, autodrive; it includes
the tyre walls, gravel and edge lines of the same day).

## Tyre pressure (2026-12-22)
Each tyre has a pressure that rises with its temperature and changes its spring, stiffness, contact length, rolling resistance and grip (DESIGN §17.3).
Half a bar over against half a bar under on the hatchback: it sits 4.3 mm higher and coasts from 20 m/s to 15.47 rather than 15.39 m/s in 6 s.
Front and rear pressures are chosen in the menu and shown on the screen. The tyre's own spring and wheel hop were already in (§17.2).

## Tyre walls, gravel furrows, edge lines (2026-12-22)
From the owner's drive and a look at race photographs. The shader follows the ray to round stacks of
tyres, two rows deep. The gravel's furrows are warped by noise at two scales. The road's edge lines, hidden under the kerbs since they were made, show.
Cost: 0.8 ms facing a tyre wall close to, 0.1-0.2 ms from the road (1600x900, load average about 2). `ES_EYE=s,lateral,height,s,lateral,height` places a camera for checks.

## Borrowed code replaced (2026-12-22)
Three features had been translated from LibreCorsa's AGPL code; they were rewritten from published sources or removed, and none of that code is in this repository. The slipstream is now the momentum missing
from the wake of the car ahead (`wakeDeficit`: 25% of the drag saved at 10 m, 18 at 20, 7 at 50, more behind a bigger car); the bushes' give comes
straight from the tyres' forces; the tyre's separate "flash" skin temperature is gone, since the tread's own heat (TyreHeat) already costs grip.

## Tyre roar in closed cabins (2026-12-22)
The tyres alone made 77 dB(A) in the cabin at 130 km/h, as loud as the worst small hatches measured. They now come through the floor
(DESIGN §7) and make 68-69; the whole car 70-73 at a cruise (the flat-plane V8 76). At full throttle in third at 100 km/h every petrol engine
leads the tyres by 11 dB(A) or more. Open cars and the outside views are unchanged. Nobody has listened.

## Sound through the structure; the electric car is track-built (2026-12-22)
- In the driver's seat the engine is now heard through its mounts and the road through the suspension (DESIGN §6.9, layer "structure").
  A four and the flat-plane V8 boom at twice engine speed (about 90 dB, 74-80 dB(A)); sixes, the V12 and the cross-plane V8 are smooth. Road
  rumble is 60-63 dB in the 63 and 125 Hz octaves at 80 km/h, 11-15 more on gravel. The mounts' and body's figures are priors. Nobody has listened.
- The electric car (after the Ioniq 6 N, which is sold track-ready: the owner) had softer springs than the default sports car: now 2.2/2.3 Hz,
  the track setup's damping, and tyres of a supercar's grip (peak 1.15, was 1.12). The track setup adds only semi-slicks and a lower ride. Priors.

## Track exhaust; tyres heard on grass and gravel (2026-12-22)
- The **track** setup now fits a freer exhaust (DESIGN §18): +5 to +15 dB(A) at full load on cars with chambered or turbo silencers, +1-1.5 on
  the V12 and flat-plane V8, which were straight-through already. Two V8s would fail most circuits' noise test.
- **Rolling noise off the tarmac** was missing (owner). Gravel and the rally road are 3 dB(A) louder than tarmac (measured), rougher and with
  single stones; grass 3 quieter (prior) and duller (DESIGN §6.8).
- The V10's preset said `"muffler": "none"`, which the code did not know and read as a packed silencer. It has none now, and is louder; an
  unknown name in a preset is an error.
Nobody has listened to any of it.

## The exhaust answers the throttle (2026-12-22)
The owner found tyres drowning the engines at speed. The tyres were right; the exhausts were not: most hardly got louder with load, and the V12 and
flat-4 got 6-8 dB *quieter*. No one cause (DESIGN §5.3, 5.5, 6.1, 6.1.2): the exhaust valve shut too early and squeezed the gas to 2-3.6 bar at
TDC at any load; it passed 40 % too little mass at full load; at high revs and light load the cylinder overfilled; the gas temperature was an
unsourced formula, up to 300 K out; and the tailpipe's jet noise was missing. Now light to full load is +2.7 to +12.7 dB(A) over the rev range
in the road cars. Also found: retarding the spark did not heat the exhaust (the pops map only crackled because of the overfilling); the catalyst put its
heat in the passing gas and lit the tailpipe; an engine swapped in mid-stroke clicked. Tried and switched off: wave steepening
(DESIGN §5.6). My first explanation, steepening, was wrong. Costs ~8 % more processing. Nobody has listened to it.


## The electric car's power fades at speed (2026-12-22)
It held 478 kW to its top speed and reached 150 mph in 15 s; the car it follows takes ~18.5 (owner). One number, fitted (DESIGN §6.6):
full power to 13,400 rpm, then falling as 1/speed. 0-100 km/h (3.36 s) and 0-100 mph (6.8 s, against 7.1) are untouched.
Its limiter now fades the drive out over 157-162 mph, where it cut within 1.5 mph.

## Damage of its own for the electric car (2026-12-22)
It broke like a front-engined petrol car. Now (DESIGN §17): a crash that would fire the airbags cuts the high voltage; a broken corner
puts that axle's motor out (0-4 s of full pedal: 114 km/h whole, 77 without the front motor, 44 without the rear); lost coolant tells
only after ~4 minutes; the floor can be struck; the sides crush 0.22 m at 32 km/h as two tested cars' did. Undamaged it drives as before to the metre:
0-100 in 3.36 s, and five minutes of the computer driver on each circuit trips nothing (motors at most 89 C).
Found on the way, and older than this: with the **rally** setup the computer driver hits the wall on circuits 0, 1 and 3 (the game never
pairs them: ROADMAP).

## A closed cabin (2026-12-21)
In the cockpit view, the nine bodies with a roof now shut the driver in: 17 dB quieter to 1.6 kHz and ~47 at 10 kHz (measured
cars: 15-20 and 50), with reflections that die in 0.075 s (DESIGN §7). The roadster and the single-seater stay open. At 100 km/h
and full power the seat hears 73 dB in the electric car, 76-85 in the petrol ones, about what the chase view does, so the volume is not
touched. The engine leads the tyres inside the four-cylinder (76 against 73 dB) where the tyres lead outside (72 against 83). No car
leans more than 2.2 dB to one ear. The first set of reflection paths leaned 9 dB at 500 Hz; the present one was picked by
calculation. Not in: sound through the structure. Nobody has listened to it.

## Races run faster (2026-12-21)
A race had never been timed: at normal quality on the Harbour ~32 fps with 3 opponents, ~30 with 7. Now ~38 with 7 (alone: 44-47),
on a machine others were using; **still just under the 40 floor**. Three changes, all with the same results to the bit:
- a car's shared corners are sent once (indexed), and cars out of view are not drawn (six pictures identical);
- physics 26 -> 9 us a step for every car: the nearest-point search steps over samples that cannot be nearer, and a
  tyre's peak slip is remembered, not searched for ~9 times a step (18 drives on six circuits identical).
Leaving out opponents' cabins and suspension from 14 m rather than 40 saved nothing. Night costs ~5 ms on the Harbour (2 elsewhere), rain nothing;
skipping the headlamp beam where it lights nothing saved under 0.5 ms, so it was not kept.

## Rolling tyre noise; both ears hear everything (2026-12-21)
A `rolling` layer with the EU road noise method's levels and spectrum for a car's tyres (DESIGN §6.8): 72 dB(A) at 7.5 m
at 50 km/h, 86 at 130. It covers the electric car's motor outside and is louder than the four-cylinder there from ~100 km/h.
Eight bands filtered from one noise cancelled where they met (3 dB low overall, 11 dB dips): each has its own.
The owner heard the cabin almost hard panned: the intake was in the left ear alone. The listener is now a head with two
ears (DESIGN §7); the intake leans 0-6 dB. The cockpit view then listened
from the engine bay, where a turbo still leant 14 dB; its ear is now at the driver's eye (`ListenerPos::Cabin`): the turbo
leans 2 dB and the whole mix at most 1.2 in eight cars. Most engines are 6-10 dB quieter there than in the bay.

## Wind noise (2026-12-21)
A `wind` sound layer, one source at each windscreen pillar, from the car's own air speed (slower in another car's wake) and
drag area (more once panels are crumpled). Loudness goes as speed to the 6.3 in power, the far-field law of ten cars in a wind
tunnel (SAE 2015-01-1531, read in the abstract only); its 100 Hz-3 kHz band slides up with speed; ~4% gusts. The level, 84 dB
at 1 m a side at 130 km/h, is a prior: no measured figure was found, and nobody has listened to it yet. From the chase view at
130 km/h it is 68 dB beside the electric car's 30 at full power, the four-cylinder's 73 and the V12's 89. Silent in the sound
app (N2).

## Wheels with mass; computer drivers sliding tried and taken out (2026-12-21)
The owner asked whether the travel was too long, so the wheels kept the ground unrealistically. Rally travel was: 0.32 m in all at
the front, now about 0.27. More important, a wheel had no mass and followed the ground exactly. Each is now a mass between the
suspension and its tyre's spring (DESIGN §17.2), and lands, hops and hangs in its own time.

Computer drivers holding a slide on gravel (`d413457`) were taken out again. That commit went in with a failing test and
claimed a 0.2-1.4% gain. The gain came from cutting corners: wheels were over the edge 7-14 times on the stage against 2-4
without. Held to the line the laps were no quicker, and most cars still slid under 9 degrees nearly all the time.

## Ground without repeats, lit by its own maps (2026-12-21)
The owner saw tiling on the tarmac and gravel that did not answer the light. The old method cross-faded shifted
copies of a scan, all one way up, so its blotches lined up in bands: now hexagonal patches turned at random, with
the blotches divided out. The gravel did have roughness and normal maps, but every normal map's y was
upside down (correlation with its own height -0.6 to -0.9, now positive and tested), and one fixed highlight ignored the
roughness. Same frame time as before, old against new under the same load (24.0 against 23.5 ms).

## Tyre temperature and wear, deeper damage (2026-12-21)
DESIGN 17 and 17.1. Found on the way: rolling over counted as one blow however far the car went; drivers flew
the stage's jumps at up to 46 m/s and, once landings did harm, bent every car's rear; a stock road car could not
finish the stage until its driver kept it on the ground (264 s against 250 s in rally trim).

## The environment: scans, a true sky, quality levels (2026-12-21)

- Every ground texture was synthetic. Replaced by CC0 scans (Poly Haven, ambientCG), and the drawn
  leaf cards by pictures rendered from CC0 plant models. The texture test caught that the
  gravel scan's normal map leans 25 degrees to one side; the packer levels them all.
- The sky was drawn 2.5 times too bright against the sunlit ground. An earlier fix had scaled
  only the light it casts (`kSkyLight` 0.4), so the sky, the haze and every reflection stayed
  washed out. Now one radiance does for all (DESIGN §16.1).
- The whole circuit's plants were drawn every frame, on the stage tens of thousands. Now only those in
  view, which paid for grass on the verges and per-plant car shadows.
- Night on the Forest stage was black: the camera exposed for floodlights the stage hasn't got.
  Plants ignored headlamps and floodlights altogether; they share the ground's lamp code now.
- Chain-link wire was 10 mm thick; it is 3.4 mm.
- Tarmac: wandering dark lines replaced by paver joints and hairline cracks.
- Three quality levels, V in the menu, `ES_QUALITY=0..2` for checks.

## Banked roads, the speedway and the rebuilt Forest stage (2026-12-21)

- Every road has a cross-fall: crowned straights, banked corners, eased verges (DESIGN §16). The terrain,
  scenery, barriers, start line, cameras, grid and the computer driver follow it.
- **Lakeshore speedway** (track 5): a 4 km tri-oval, 31 / 18 / 3 degrees. The saloon is flat out all the way round
  (65 s), pressed to 1.7 times its weight; the formula laps in 44 s at 325 km/h.
- **Forest stage**: five jumps, ditches, ruts, washboard, ISO 8608 roughness. Six cars drive it clean in 257-273 s
  and are airborne for 0.4-0.7 s over every crest.
- Found on the way: wheel camber was measured to the horizon, not the road; a parked car crept down a cross-slope
  (tyres had no static friction); stage marker posts floated at twice their height; the lap's length
  was summed in single precision and lost 4 m on the speedway.
- Best laps go to new files (`.b.lap`); the old ones are kept but no longer read.
- Not modelled: rain runs off to a fixed 2.5 % cross-fall whatever the banking.

## Electric fastback (2026-12-21)

- Preset `ev_dual_motor`, body `fastback`: 2.2 t, two motors, 478 kW, 770 N·m, one gear. With published inputs and
  no tuning to the result: 0-100 km/h 3.33 s (published 3.2-3.4), top 254.5 km/h (257), Grand Prix lap 98.3 s (hatch 119.9 s).
- Sound from the real drivetrain only (DESIGN §6.6). Not yet compared with a recording: the orders are
  the geometry's, the levels are priors.
- Lift-off and pedal regeneration, battery charge, heat and power limits; the HUD shows charge, temperature and power.
- Reshaped the same evening after the owner's review: an even A-pillar (8-9 cm) in one curve into the roof rail,
  one domed roofline (10 cm higher over the rear doors and the rear screen; 1.57 m tall), and half the length behind the rear arch (71 -> 35 cm; 4.56 m overall).
- Tests in `tests/test_motor.cpp`; `a_pillars_are_even` now covers the body too..

## The review's faults, and steering in the gravel trap (2026-12-21)

- **Steering reversed in the gravel trap** (owner). Three causes: a sliding tyre's force was split by normalised
  slip instead of opposing the slide; the gravel's ploughing drag braked the wheels instead of pushing on the car;
  and the locked clutch's solve left the brakes and that drag out, so in gear it stalled the driven wheels (the
  hatch's fronts locked, and a locked wheel does not steer). Every surface now turns the way it is steered.
- **Overturned cars** lie on the ground (14 body points with friction); before, they fell through it.
- **Brakes**: ABS holds the peak slip instead of dumping and refilling; torque suits each car. 100-0 km/h: truck
  71.6 -> 44.5 m, saloon 48.8 -> 39.3, muscle 49.0 -> 39.9, roadster 47.7 -> 33.0. On a gravel road ABS is 6-9%
  longer than locked wheels (was 50-60%; NHTSA measured up to 27%).
- **Hill starts**: with traction control, hatch, muscle and truck now climb away on 40%. Without it their driven
  wheels still spin and they slide back, as a full throttle would.
- **Formula**: 7th gear can be selected.
- Smaller: stock tyres and wheel inertia per car, driveline losses, no tread heat from sliding stones, dust picked up
  on the gravel road, the handbrake frees the centre differential, no stability control in the rally setup
  (ABS stays there: without it a brake key locks the fronts, and a keyboard driver left the stage 14-18 times).
- Two old tests changed: the grass test measured speed x yaw rate, which reads high in a spin, and now measures the
  acceleration across the path (grass 0.56 of tarmac). The lap tests are one case per car and circuit, to run in parallel.
- Checks: 68 jobs, all pass. Old best laps no longer compare: braking and stock grip have changed.

## Car models, fourth pass: interiors, roadster, formula (2026-12-21)

- **Interiors** on all ten, from one kit in `common.sculta` ("cabin kit"): hooded dials with lit marks
  and working needles (tachometer left, speedometer right), vents, centre stack, pedals, lever,
  door cards, lined pillars, mirror, four steering wheels. Each car has its own colours and trim.
- **Roadster**: clear windscreen (it drew nearly black), polished headlamp bowls, barred grille, wing vents,
  sill strips, wood fascia, pleated seats. The body's shape is unchanged.
- **Formula**: higher, blunter nose, lower engine cover without the fin, grooved tyres, bargeboards,
  winglets, chimneys, carbon-lined cockpit, headrest, shift lights; the wing-end lamps are gone.
- **Renderer**: `Render.cpp` poses the needles, lights the cabin a little more, and from the driver's seat draws
  the car's depth first. Same pixels (0 difference, two cars), and the cockpit view fell from 18.0 to 14.3 ms.
  Also fixed: after drawing other cars, the player's own wheel sizes were lost.
- Checks: C++ suite 46,477 assertions, 0 failed; analysis tests pass; `check_panels.py` 0 overlapping on all ten.
  Club, `i6`, 1600x900 offscreen, load 0.7-1.5, against `7c1ced7`: chase 13.6 -> 14.2 ms, cockpit 17.0 -> 14.3 ms.
- `ES_CAMERA=cabin` shows the whole cabin..
- Open: the owner's verdict; the formula car's front and rear wings are still of a later era than the rest.

## Car models, third pass (2026-12-21)

After the owner's verdict on the second pass (odd side windows, hatch too long and low, truck
suspension floating, mostly number plates). `docs/car-specs.md` now says what each car is.

- **Side windows** redrawn on all eight closed cars, by `race/assets/glaze.py`: one band
  parallel to the roof, smooth panes, slim gloss or bright frames, gloss pillars.
- **Hatch**: about 5 cm taller and 16 cm shorter, taken from the tail. **Supercar**: tail 12 cm shorter.
- **Truck**: solid axles, leaf springs, ladder frame and driveline. `Render.cpp` poses
  `axle_front`, `axle_rear` and `leaf` from the wheel positions when a body has them, and
  then leaves out the wishbone parts. The physics is unchanged (still independent corners).
- **Flanks**: coupe, muscle, GT and rally have their own section below the shoulder; the
  hatch and saloon could not take a crease (`shell()` folds in the nose) and got door strips.
- **Lamps**: dark reflectors, bright projectors; slimmer arches; denser saloon grille.
- Wheels unchanged (the owner likes them). Roadster and formula unchanged.
- Checks: C++ suite 46,477 assertions, 0 failed; analysis tests pass; `check_panels.py` 0 overlapping on
  all ten. Club (track 2, `i6`, 1600x900 offscreen, load 1.3-3.1, three alternating runs): `7c1ced7`
  14.8 ms, now 15.2 ms; the truck 15.3 ms. Forest not timed again.
- `tools/race-shot` has two new cameras, `ref_low_rear` and `ref_low_front`, for the underside.
- Lesson: `a_pillars_are_even` caught 16-18 cm A-pillars, as the new frames sat behind the old glass
  edge. A door's front shut line must stay ahead of its window's front corner.
- Open: interiors still plain; the roadster and formula not revisited; the owner's verdict.
- Glass inner faces need `mat("hidden", faces="front")` and `faces="bottom"` on separate panes: they
  drew as dark shards.

## Car models, second pass (2026-12-21)

All ten bodies reworked, archetypes, wheelbases, tracks and driver positions unchanged.
.

- **Shape**: hatch, coupe, muscle, saloon, GT and rally got upright flanks under one
  shoulder line, and fuller ends. Every body but the truck and formula has turned
  arch flares (`flare_m`) in place of a scaled copy of the skin.
- **Wheel kit** in `common.sculta`: `tyre_m`, `barrel_m`, `spoke_m`/`spokes_m`/`twins_m`,
  `hub_m`, `rotor_m`, `caliper_m`. Each car has its own design; the roadster keeps wires.
- **Detail**: registration plates (`platetext_m`, invented numbers), bolstered seats, tubular
  chrome bumpers (muscle, roadster), chrome window seals (saloon, GT), truck lamps and markers.
- **Renderer, cars only**: tread, sidewall and disc mapping take each wheel's own sizes
  (`uWheel`); lighter glass; prism pattern under a clear coat on tail lamps; `caliper` and
  `lacquer` materials (`kMatLacquer`).
- **Build**: `build.sh` and `check_panels.py` run the Sculta MCP server through
  `sculta_eval.py`, as the `sculta` command-line binary is gone. Rebuilding the old coupe
  that way gave the shipped file byte for byte. A failed build leaves the old `.glb` alone.
- `check_panels.py`: 0 overlapping on all ten. It had counted `tyre_rear`/`rim_rear`, which
  sit at their pivots like the front pair, as overlaps; they are now left out.
- Triangles per car: 20-49k before, 27-60k after. Frame times: old against new, three alternating runs each (1600x900, offscreen Vega 8,
  load 1.3-3.6): Club (track 2, `i6`) 14.7 -> 15.0 ms; Forest (track 4, flat-4) 19.2 -> 19.7 ms,
  over the 16.6 ms target as it was before.
- Lesson: `shell()` fails ("inverts offset faces") when section points or stations crowd
  together; spread the points along the flank, or move the station a few centimetres.
- Open: interiors are still plain; the saloon's and rally's arches stand proud of the nose
  seen from the front; the owner's verdict.

## Fine keyboard control (2026-12-19)

The owner's scheme (`race/sim/FineKeys`, L in the menu): Q W E R set the throttle's depth
(20/45/70/100%), A S D F the brake's, and M , . / hold the steering at -1, -1/3, +1/3, +1
of the tyres' peak slip; the target is the mean of the keys held, so two adjacent keys give
the level between (seven from four) and releasing one of a pair falls back to the other.
The pedals and wheel move at a foot's or hand's speed (throttle 0.15 s in, 0.3 s out;
brake 0.25 s in, 0.1 s out; steering 0.3 s to full lock, 0.6 s back to centre when let go;
priors). Gears Space/V, handbrake B, reset Backspace, mixer F2. An overlay shows the keys
the keyboard reports, to check it sees the chords. Tests: levels, chords, slews.

## Time of day, lights, weather, water and oil (2026-12-19)

- **Time of day** (`race/sim/Daylight`, H): solar position at 52°N in June, Kasten–Young air
  mass, sky illuminance from Bond & Henderson's twilight table; exposure adapts to the light.
- **Headlamps**, always on: a dipped beam shaped after R112 (cut-off, kink); road retroreflection 3× (prior).
- **Floodlights** (`race/sim/Floodlights`): a pole every ~60 m round each circuit, baked to a ground
  light map with a mean of 800 lux on the tarmac (prior between sports-lighting codes and televised
  night races); the darkest metre of a lap stays above 240 lux. Night frame 11.5 ms (day 10.6 ms).
- **Wet grip** (`Surface.h` wetGrip): wet asphalt 0.72 → 0.52 of dry with speed (Wong, Theory of Ground
  Vehicles, table 1.3, for the range); slicks less. 60 m circle: dry 1.04 g, wet 0.66, wet on slicks 0.46.
- **Water on the road** (`race/sim/TrackWater`, K: dry / rain starting / raining / drying): rain fills the
  texture, Gallaway et al.'s (FHWA 1979) steady film above it, runoff, evaporation, and tyres drying a line.
  Grip per tyre and the shader's gloss and puddles read the same field. Overcast sky (CIE overcast), rain
  streaks (2 mm drops at 6.5 m/s, Gunn & Kinzer), spray.
- **Oil** (`race/sim/Oil`, O): half the grip (TRL PPR073: 0.41 at the lowest against ~0.8 clean), dusted 0.8 (prior).
- Open: oil is placed, not dropped by a failing car; the water's evaporation and tyre share are priors.

## Open-wheel car; surface relief and no visible tiling (2026-12-19)
- Open-wheel single-seater of the 3.0 L V10 years (`presets/formula_v10.json`,
  `race/assets/formula.sculta`): 72-degree V10, 96 x 41.4 mm, even firing every 72
  degrees, 19,000 rpm; `EngineSpec::peakBmepAt` puts the full-load mean pressure's
  peak at 0.8 of the redline (0.6 for every other engine), for ~670 kW at 18,500 rpm.
  605 kg, ClA 4.4, CdA 1.25, slicks, no stability control (`RaceCarSpec::esc`; the
  class never had it). Tests: 0-100 km/h 3.35 s, 0-200 5.8 s, 327 km/h; 2.0 g at
  ~80 km/h, 3.7 g at ~200 km/h. The steering aid and stability control now judge
  grip from weight plus downforce (`RaceCar::gripAccel`); they had capped this car
  near 2 g. Its contact occlusion uses the floor's outline. The owner's first laps:
  1:23 (a spin from overdriving turn 1).
- Tarmac: its look was ~90% sky reflection (albedo ~0.02 under a smooth-surface
  Fresnel reaching 0.55 at grazing), so its texture barely showed. Now albedo ~0.045
  (fresh asphalt 0.05, aged 0.10-0.15; Pomerantz et al., LBNL-43442) and a
  roughness-damped Fresnel (roughness 0.85): near the car about as bright as before,
  the far road much darker, the aggregate visible.
- Every surface layer carries its height in alpha; tarmac, grass, gravel, kerbs and
  barriers are bumped from it (depths are priors: aggregate 4 mm, sward 12 mm).
  Tarmac, grass, gravel and kerbs are sampled by stochastic tiling (Quilez 2017,
  technique 3): no tile period shows.
- Kerb blocks each painted a little differently, chipped to the concrete, dirty
  joints. Barriers have materials of their own: painted concrete in 3 m sections
  (joints, dirt low down, tyre scuffs), stacked tyres with rounded treads and holed
  tops, and the belt with bolted strips. +1.0 ms a frame (docs/perf.md).

## Contact shadows, sky light, tyre noise onset, Ackermann, LSDs, debris (2026-12-19)
Owner's notes after the panelled bodies: the shadow under the car too light, ambient
too high ("part of the cartoony look"), tyres scrubbing in corners, dirt off the track.
- Contact shadow and ambient occlusion (`race/sim/ContactShadow`): a quad on the ground
  under the body (its footprint, clear for 15 cm in, full from 45 cm: the owner's
  figures) with an opacity at each corner from that corner's height, and one under each
  tyre from its single gap, turned with it. The sun's shadow map still gives the cast
  shadow.
- Sky light: the sky pass is drawn for the eye, and projected as it was it gave level
  ground 42% of its light; clear sky at 57° sun gives ~20% (Erbs, Klein & Duffie 1982).
  Its upper half now counts 0.4: 22% on the car, 16% on the track, sun to shade ~6.5:1.
- Squeal from 0.95 of the grip peak (was 0.75); the scrub noise and skid marks need the
  slip past the peak (they followed slip speed, which a fast corner within the grip
  reaches: 5° at 30 m/s slides the patch 2.6 m/s).
- Ackermann per car (0.7 road, 0.4 supercar and roadster) and limited-slip
  differentials (clutch-type and torque-sensing, per kind of car; the saloon open):
  powering out of a tight turn, a V8's inner rear spins 36 rad/s over the outer with an
  open diff, 5 with its LSD.
- Debris (`race/sim/Debris`): grass, soil and dust off grass; stones and dust off gravel,
  thrown with the tyre's speed and slip, falling, resting, fading. Rates are priors.

## Afterfire (2026-12-19)
The placeholder (random noise bursts at the collector, a `richness` knob) is gone.
Each engine now states its fuel system and control in its preset, with a source:
carburettors for the muscle V8s and the roadster's single and V-twin, port injection
with overrun cut for the hatch and saloons, direct injection for the V12, a crackle
map (50° overrun retard) for the flat-plane supercar, an ignition-cut limiter for the
rally flat-4. Each cycle's unburnt fuel, oxygen and temperature leave the cylinder as
a parcel that the new `Afterburn` carries down the exhaust; it lights where it is
flammable and burning or hot enough, and pops as a volume source sized by its heat
(DESIGN §6.1.1). Findings:
- Burned gas holds a trace of stoichiometric mixture (0.7 % of the fuel); without the
  limiting-oxygen rule every cycle popped. With it a steady engine is silent.
- A late spark alone left nothing at EVO until the burn slowed with expansion (flame
  speed along the isentrope); now a 50° retard leaves cycles burning into the header.
- A stock injected engine lifts off silently. A carburettor's wall film floods the
  overrun charge past the rich limit for ~0.5 s: ~80 misfires, ~160 pops with a hot
  exhaust, a tenth of the heat cold.
- A pop in the header first blew up the network: the valve-noise model read the
  injected flow as flow through the valve (now `valveExtFlow` is excluded).
- The ignition-cut limiter does not bang yet: the model's exhaust gas is ~200 K cooler
  than port measurements (ROADMAP).
- Dilution now lengthens light-load burns: at idle 40–80 Hz −3 dB, 2.6–5 kHz −1.5 dB on
  the i4; elsewhere within 0.7 dB. The 142 earlier tests pass; 8 new ones.

## Panelled hatch (2026-12-19)
The owner saw overlapping pieces on the bodies and asked for a more structured way to
model them. The hatch was one lofted shell with the glass, roof, pillars (tubes) and
bumpers as separate solids laid over it, each placed by eye: `check_panels.py` found 34
overlapping pairs (the glass loft even enclosed the seats). Now (`race/assets/hatch.sculta`):
- One skin, bumpers included, hollowed to a 12 mm wall (`shell`).
- Panels are the wall inside a box shrunk by half a 5 mm gap: bonnet, front bumper, wings,
  doors, tailgate, rear bumper; what is left (sills, pillars, roof, rear quarters) is
  `body`. Windows are the wall inside window outlines; lamps are the wall inside lamp
  outlines, set back 8 mm in a dark housing, with a shut gap round them, so the body forms
  their openings (owner: the old lamps looked "pasted on"). Add-ons (mirrors, spoiler,
  splitter, handles, exhaust) are cut out of the wall; the interior is kept 4 mm inside it.
- The wall's inside faces are dark trim (`faces="cavity"`); the glass's inside faces are
  material `hidden`, which the loader skips, so the cockpit sees out
  (`panelled_glass_shows_only_its_outer_face`: 0.7% of the glass area faces the cabin, the
  cut edges; 38% without it). Drawn shut lines are off for the hatch (the gaps are real).
- `check_panels.py hatch`: 25 parts, 86 pairs touching, 0 overlapping.

## Panelled bodies, all six (2026-12-19)
After the hatch (below), the coupé, muscle car, supercar, saloon and roadster were rebuilt
the same way: one loft hollowed to a 12 mm wall, panels as wall regions with 5 mm gaps,
lamps, plates, grilles and intakes as regions or recesses of the wall, add-ons cut from it.
Each has its own character in that frame: the muscle car's chrome bumper bands, stripes
(cut from the panels with a 1 mm gap, so no shared faces) and pillarless hardtop; the
supercar's carbon roof panel, lamps sunk into the lid's slope, side intakes and slotted
engine cover over a dark engine block; the saloon's four doors and quarter lights; the
roadster's cockpit opening with a leather rim and round lamps in chrome bezels.
`check_panels.py`: 0 overlapping parts on every body. Lessons for the sculta source:
- A part that shares faces with another (a liner on the cavity's boundary, a skirt cut
  exactly by the skin) can defeat the overlap check's boolean ("could not intersect"):
  keep such parts a few mm off (`_inside`, or the skin moved 3 mm).
- A plan-view lamp region reaches down through the body; the housing behind it must be
  limited, or it runs into the arch liner.
- A standalone slab of glass (the roadster's screen) needs its cockpit face hidden by its
  box tag: for a box rotated about y, the −x face is tagged `left`.
The shader's painted shut lines and `CarStyle::Shuts` are gone; the tyre clearance test
now takes every part of every body (the old interiors' boxes reached into the wheels).

## Detail textures (2026-12-19)
After the owner pointed at another project's F1 models (procedural carbon twill, clear
coat with flake), the cars got detail maps: `race/assets/make_textures.py` makes nine
tileable 1024² layers from scratch (carbon twill, plastic grain, brushed steel, leather,
cloth, clear-coat orange peel, tyre sidewall with an invented brand and size code, tread,
drilled and scored disc), each an albedo and roughness multiplier and a normal map;
`race/sim/Textures` loads them with stb_image (vendored, public domain) into one texture
array; the shader projects them triplanar in the part's own frame, or round the axle
(tyre, disc), and blends the normal map in. Materials map to layers by name (trim,
underbody, interior → plastic; seat → leather; headliner → cloth; steel → brushed).
Orange peel is stored ten times steeper than it is drawn: an 8-bit normal cannot hold a
0.004 tilt. `ES_CAMERA=wheel` frames the left front wheel for close checks.

## Fixed charge trim per cylinder (2026-12-19, overnight)
Each cylinder now burns a fixed, slightly different charge (`CombustionParams::
cylinderTrim`, a 2% standard deviation drawn once from the seed, on its own random
stream so the cycle-by-cycle draws are unchanged): air distribution between runners
measured 1–3% on a V6 (SAE 630485), and injector flow tolerance up to ±5% (US 7,926,330).
Test `cylinders_differ_by_a_fixed_charge_trim`. Effect on the i4 against the Rover free
rev (`orders.py`, half and odd orders re the firing order): ≤1 dB, so it is not what
keeps the model's half orders 5–10 dB under the reference's at 2000–3000 rpm.

## Manifold fill time from the plenum and engine flow (2026-12-18, overnight)
The manifold pressure followed the throttle with a fixed 50 ms lag. It now fills and
empties at the rate the cylinders draw on the plenum, from the mean-value model's
dp/dt = (RT/V)(m_throttle - m_cylinders) (Hendricks and Sorenson, SAE 900616) with the
throttle choked: tau = 120 V / (eta_v Vd rpm), eta_v 0.85, V the preset's plenum
(`IntakeSpec::plenumVolume`). The default plenum is 1 L per litre of displacement (`defaultIntake`), so tau is the
same for every default engine: 167 ms at 850 rpm, 47 ms at 3000, 24 ms at 6000. Test
`manifold_fill_time_follows_plenum_volume_and_speed`; `idle_holds` still passes.

## Live delta to the best lap (2026-12-18, overnight)
Beside the lap time, the HUD shows how far ahead (green) or behind (red) the best lap
the car is at this point of the lap, all the time rather than only at the splits: the
best lap's poses carry their distance round the lap (recorded with it, or for a record
loaded from disk, from the track), and the delta is this lap's time minus the best's at
the same distance (`live_delta_compares_with_the_best_lap_at_the_same_distance`). Not on
a standing lap or a void one. The screenshot check also prints where the car is across
the track and on what surface.

## Burn length and spark timing from rpm (2026-12-18, overnight)
The Wiebe burn was a fixed 50° from 8° before TDC at every speed (50% burned at 18°
ATDC: retarded). Now its length follows rpm (40.3° at 2000 rpm, ∝ rpm^0.2, so 10–90%
burned in ~20° as MIT 2.61 lecture 9 gives) and the spark is at MBT (50% burned 8° ATDC,
SAE 2012-01-0902); each cycle's burn length varies, so slow cycles burn late. Measured
from the cylinder pressure (P·V^γ): 10/50/90% at −0.5/8.0/16.8° (1000 rpm), −1.7/8.0/18.0°
(2000), −3.1/8.1/20.0° (5000) (`burn_is_phased_at_mbt_and_lengthens_with_speed`).
Sources and what is still a prior: DESIGN §6.1. Against the old timing, rendering
`drives/through_gears.json`: 200 Hz–1 kHz up 2.8 dB (i4) and 1.1 dB (cross-plane V8),
other bands within 0.6 dB (the higher peak pressure the block layer radiates); that band
is the one still short of the references.

## Standing start (2026-12-18, overnight)
G (gamepad X/west) puts the car on the line under five red lights, one a second, going
out 0.2–3 s after the fifth (`race/sim/StartLights`). The car is held on full brakes
while they show (rev it if you like); the lap is timed from lights out, and the launch
panel shows the reaction (0 if the throttle was already down) and 0–60 mph. A standing
lap is timed and shown but never becomes the best lap, ghost or a best sector; the laps
after it are flying laps as usual (`test_race_start`, `test_race_laptimer`).

## Tyre walls (2026-12-18, overnight)
A tyre wall (one row of stacks, 0.6 m, belted blue and white) stands in front of the
barrier on the outside of every gravel corner: 468 m on the Grand Prix circuit, 540 m on
the Downs, 1188 m on the club circuit. The track reports it (`TrackHit::tyres`); the car
crushes into it on a soft spring with damping both ways (5e4 N/m, 3e4 N·s/m; it pushes,
never pulls) before the hard wall behind: square into it at 15 m/s the car comes back at
0.7 m/s, against 6.9 m/s off the bare wall (`test_race_tyrewall`). Priors, not calibrated.

## Crank speed ripple; checkpoints, track limits, tachometer (2026-12-18)
The crank turns unevenly within each cycle (first of the engine-sim ideas): the
combustion layer gives the crank torque, Σ gauge pressure·dV/dθ plus the
reciprocating inertia −m·ω²·x′·x″ (0.63 kg per cylinder at 86 mm bore, ∝ bore³), and
the vehicle adds its ripple about the cycle mean, over the crank's own inertia, to the
crank angle the layers read (the mean speed still comes from the driveline, or the race
car's physics). Peak-to-peak per cycle at idle: i4 4.3% (~37 rpm at 850, inside the
20–60 rpm band misfire detection works with), single 27%, V8 2.9%; i4 at 4000 rpm full
load 0.8% (`test_crank_ripple`). `block_layer_in_synth` measured its mute tail too soon:
the listener rings down over ~80 ms, by −72 to −92 dB at 53 ms depending on where in the
cycle the mute falls; it now measures at 85 ms. The volume and its two derivatives come
from one analytic evaluation (`cylinderVolumeSlope`); the ripple costs 3 µs per block on
the i4 and 9 µs on the V12 (`docs/perf.md`).
Race: a checkpoint gantry over each sector line; a lap counts only if every checkpoint
and the finish were crossed with a wheel on tarmac or kerb (otherwise "void", shown in
the HUD; the next lap starts as usual). A tachometer scaled to each engine: red band from
the limiter, amber shift zone from peak power. The lap driver laps every body round the
Downs (123–138 s) and the club circuit (106–120 s) without going off. The pit building,
pit wall, tower and grandstands slide along the track until their whole footprint clears
every stretch's run-off (owner: on the club circuit the pit building stood in the road
by the start); `test_race_model` checks every building's footprint on every layout.

## Race test bed: circuits, bodies, paint; the single's gearbox and misfires (2026-12-18)
Two more circuits (`Track::layout`: the Downs, 3.7 km; a club circuit, 2.4 km), chosen
in the menu with Tab; records per car and circuit; the renderer rebuilds the circuit's
meshes (`Renderer::setTrack`). Two more bodies: a four-door saloon (i6, V6) and an open
roadster (single, V-twin; 620 kg). Ten paints (solid and metallic) per car, kept with
the last choices in `choices.txt`. The supercar's front arches tightened (0.35 m, they
broke through the bonnet). `build.sh` now fails on a model error. Overrun fuel cut-off
has a reinstatement speed (cut above 1.4x idle, fuel back below 1.15x): the single was
cutting and refiring cycle by cycle near the threshold, heard as misses. The single is a
four-speed (2.8, 2.09, 1.56, 1.16): fifth reached only 2 m/s more than fourth; top gear
now ends at the limiter near top speed. Grass texture sampled at three scales and angles.
Then, on the owner's request for a third more power: the single became a 690-class road
single (bore 105 mm, 693 cc) with a new preset field `peakBmep` (1.30 MPa; the class makes
~74 N·m, ~1.35 MPa; other engines keep 1.1 MPa): 43.1 → 57.5 hp at 7350 rpm. Heat release
in the combustion layer scales with it. Gears re-spaced to 2.8, 2.01, 1.45, 1.04 (fourth
reaches 42.5 m/s near the limiter). The HUD has a fixed width (it jumped with its text).

## Race test bed: a game shell, landscape and less cartoony look (2026-12-18)
A car menu at start (every preset with its body, drive and best lap; the car shown
turning on the grid), Esc back to it. Best laps, splits and the best lap's ghost are
kept per car in `$XDG_DATA_HOME/es-race` (`LapTimer::saveBest`, refused for another
circuit layout); the ghost is the best lap. Rolling hills from ~120 m outside the
circuit out to 1.6 km (up to ~80 m, slopes < 30%); landmarks: a 13-floor glass hotel
behind the main grandstand, an airfield hangar, a water tower, wind turbines on the
hills. Trees rebuilt from scattered tiers and clumps (pines, broadleaves, bushes).
Asphalt: aggregate at two scales and angles, resurfaced patches, sealed cracks, rubber
on the line, a grazing sky sheen. ACES tone mapping; haze at an 11 km visibility
(it was ~4 km); grass less saturated; paint flake and road grime; a crowd dressed as
crowds are. Scenery is 663k triangles, 91 MB.

## Race test bed: handling under braking, gravel, lamps, timing aids, sky (2026-12-18)
Owner: the cars rocked left and right under braking and couldn't be caught; laps should
go under 200 s. A keyboard-style test driver (`tests/test_race_lap.cpp`: tapped
steering, brake held to 2 m/s under target, a 0.3 s yaw lead) now laps every body in
134–151 s with no offs, ESC on or off. What it took: ABS let wheels past their peak slip
(threshold −0.15 against a 0.131 peak); no brake-force distribution (added EBD, and a
bias from geometry, front weight + h/L); steering compliance, 1.5°/g (Gillespie ch. 6,
1–2°/g typical), which gives a road car's understeer margin; load-dependent cornering
stiffness (Pacejka pKy2 = 2); the counter-steer aid only beyond 3° of body slip, at 70%;
traction control on combined grip, modulated, by slip speed at low speed; ESC (outer
front brake, against oversteer only, ~8% of a lap); engine drag control, and the
automated clutch opening while ABS works (the overrun locked a corner's unloaded inner
wheel through the open diff).
Owner: in the gravel 3rd hardly moved. Three driveline faults: rolling resistance
applied outside the wheels' implicit update pinned them at walking pace; the clutch
relocked at zero slip and threw the engine's torque away; the launch clutch bit on its
own capacity and bogged the engine at ~1900 rpm. Gravel's rolling resistance (0.2) is
kept: 3rd now creeps out (2.2 m/s after 6 s), 2nd and 1st drive out.
Brake, tail, running and reversing lamps (reversing lenses added to each body); a
mini-map; split times at thirds of the lap with deltas to the best lap; a ghost of the
last lap (`race/sim/LapTimer`). Sky with clouds and sun, its cube map lighting and
reflecting on the car. The barriers' flicker (coplanar faces) is fixed. The S-kink at
2.8 km (a 12.7 m-radius left between two rights) is smoothed to an 82 m sweep.

## Race test bed: a car per engine, more scenery (2026-12-18)
Four bodies, picked per engine (`race/sim/CarStyle`, which also gives the physics spec):
the coupé (flat-4 AWD; inline-6, V6, single and V-twin RWD), a hot hatch for the inline-4
(FWD, 1180 kg, 62% front, wheelbase 2.50 m), a muscle coupé for the cross-plane V8s (RWD,
1650 kg, 2.75 m, chrome bumpers, twin headlamps, stripes, bonnet scoop) and a mid-engined
supercar for the flat-plane V8 and the V12 (RWD, 1450 kg, 42% front, 2.65 m, louvred
engine cover, side intakes, wing). Each body's wheelbase and track match its arches (a test
finds no body vertex inside a tyre; a 0.2 m mismatch puts 213 there). The supercar
oversteered with a held key at 35 m/s on equal tyres (rear slip past 80% of peak); real
mid-engined cars run staggered tyres, so the spec now has a rear tyre width (305/245, nominal
load scaled with it): rear slip 6.1°, body slip 5.5°, 0.99 g. Each body has its own inertia
box. Scenery: start gantry with lights, footbridge with an advert panel, countdown boards
before corners, camera towers at apexes, pit wall with screen, paddock (seven
transporters, four marquees), 29 floodlights; shader detail for concrete, advert panels
(invented, no real names), the crowd on the stands and foliage. `ES_START_S` starts the
headless checks anywhere round the lap.

## Race test bed: ABS, car detail, scenery (2026-12-18)
Owner: tight left-handers with gravel outside slide even when slowing a lot. The track's
surfaces and the car are symmetric (tests); the tight corners are mostly left-handers (a
14 m hairpin, 32–55 m), and braking while turning in locked the unloaded inside front
(slip −1). ABS added (on): worst slip −0.23, still cornering. Car: front and rear bumpers
(intake, fog lights, splitter lip, diffuser), shaped headlights, body-colour pillars, round
mirrors; shader detail per material (clear coat, shut lines and handles, tyre tread and
sidewall, carbon twill, brushed alloy, honeycomb grille, sun strip). Scenery: 1112 trees,
4.45 km of catch fence (alpha-to-coverage chain link), pits, tower, three grandstands,
marshal posts, billboards, baked into one mesh. Ground relaxed between stretches of track
(the old height steps are gone).

## Race test bed: the sculta car, first version (2026-12-18)
`race/assets/car.sculta` (sculta 4.3 × 1.8 × 1.32 m coupé, built with `sculta eval --strict
--scene --out car.glb car.sculta`) replaces the grey box. Loader `race/sim/CarModel` (glTF
binary, y-up to z-up, PBR factors); renderer poses body parts in the model frame and each
corner's tyre, rim, disc (spinning), caliper and upright (steering), wishbones (from fixed
inner pivots to the moving ball joints) and spring/damper (aimed and stretched) from the
wheel state. Car materials shaded with GGX sun, sky reflection and sky ambient. Cockpit
eye moved over the driver's seat; interior with firewall, door cards, headliner, gauges.

## Race test bed: controls and surfaces (2026-12-18)
Owner: a skid on every shift, no clutch or reverse, hard to get off the grass, a
handbrake tap spins the car, sliding at 50 mph in 5th, controls too aggressive. Shifts
are now an automated manual (clutch opens, revs matched by blip or cut, closes over
0.2 s): rear slip on upshifts 2.5 → 0.08. Reverse gear (3.4). Steering input now sets the
front slip angle from the front axle's travel, capped at 90% of the tyre's peak force
(4.2°, derived from the curve): held key at 50 and 78 mph corners at 0.92–0.97 g with the
rears short of their peak; a 0.25 s handbrake tap ends at 13° of body slip (180° with the
wheels held straight). Keyboard throttle 0.8 s to full, handbrake 0.25 s. Surface shader:
asphalt patches and worn line, grass mown bands that change with view, dry patches,
raked gravel, painted kerbs with ridges and rubber, soil tracks under torn grass. mph.

## Race test bed: owner's first drive (2026-12-18)
Owner: traction felt low, a small steer slid the car, V8 launch unclear, wanted a shadow,
skid sounds, skid marks and road/grass texture. Measured: grip 1.0 g and stable (flat-4);
the slide came from keyboard steering slewing to 32° of lock when ~5° reaches the limit
at 30 m/s, so lock now narrows with speed (input aid). The V8 launch was a 2 Hz judder:
the anti-stall clutch judged engagement by wheel speed, so wheelspin closed it and the
flywheel dumped into the tyres; now by signed road speed, closing over 0.3 s, opening at
once. Traction control (torque cut and clutch back-off) holds V8 launch slip to 0.13
(2.4 off). Added: tyre layer (squeal, scrub, grass/gravel), skid marks, generated
textures (asphalt, mown grass, gravel, kerb paint, white edge lines), the car's sun
shadow (2048 map), HUD slip bars. Fixed: engine dragged to 0 rpm rolling backwards in gear.

## Race test bed, milestone 1 (2026-12-18)
`es-race`: a grey-box time trial on an original 4.5 km circuit (spline centre line,
tarmac, kerbs, grass, gravel, ±8 m elevation). Car physics at 1 kHz: rigid box, spring,
damper and bump stop per corner, anti-roll bars, Pacejka combined-slip tyres with
relaxation, open differentials (rear, front or all-wheel drive), friction clutch with an
anti-stall bite, gearbox that refuses an over-revving downshift, drag and downforce.
`EngineCore` was factored out of `Vehicle` so the car and the sound share one engine;
the Synth follows the car's crank speed. Chase and cockpit cameras, lap timer, layer
mixer. Tests: track (5), tyre (5), car (9), follow mode (3).

## Turbo whine check and surge flutter (2026-12-18)
Two CC0 turbo references (`supra_turbo_dyno`, `wrx_turbo_revs`). On the Supra the
blade-pass whine plateaus at 10.5 kHz (wastegate), close to ours (11.5 kHz at 80 kPa), with
36 Hz jitter and the tone 12.3 dB over the broadband around it; ours was 25 dB over with
no compressor broadband noise. Added whoosh (the tones' power over 1–12 kHz) and 0.34 %
shaft jitter: now 14.5 dB. The WRX free revs show whoosh but no whine (no boost on a
free rev), as the model predicts. Surge: dynamic compressor flow and charge pressure
(Greitzer); without a blow-off valve a lift flutters at 20–26 Hz for ~2 s. Found on the
way: efficiency read per update rang at fs/64 (740 Hz) through the flow; choke at
φ 0.12 sat on the operating point and made spool overshoot 33 %.

## Turbo layer (2026-12-18)
Mean-value shaft model in the vehicle (boost feeds load and torque), wastegate with
closed-loop trim, blow-off valve; whine and whoosh through the intake network, a
share and the turbine's restriction in the exhaust (DESIGN §6.3). Flat-4 preset:
half boost in 0.3 s at 4500 rpm (forced), 1.0–1.07 bar held on a 1.0 bar setting,
whine at 11 kHz at 115k rpm, exhaust 8 dB quieter through the turbine. Found on the
way: clutch sized for NA torque slipped 41 % under boost; a pure-spring wastegate
drooped or oscillated; the bay listener pans hard (tests now sum both channels).

## Intake layer (2026-12-18)
Own network (runners, plenum, throttle, duct, airbox, snorkel) driven by the inlet valves
and throttle hiss (DESIGN §6.2). Against the Rover engine bay: 125 Hz from 23 dB short
to −1 dB, 4–16 kHz from 13–33 dB short to 6–13 dB short; 60–100 Hz now 7–11 dB over.
Fixed on the way: junction scratch arrays held 8 ports (a V12 plenum has 13).
Cost 208–358 µs per block. Round: `i4-free-rev-v4-bay`.

## Combustion noise through the structure (2026-12-18)
Block layer (DESIGN §6.4): cylinder gas force into 16 size-scaled structural modes,
radiated from the engine bay with a small-body radiation high-pass; engine-bay
enclosure and body shadow in the listener (DESIGN §7). Against the Rover engine-bay
recording, 500 Hz–1.3 kHz went from 17–31 dB short to within −4…+7 dB. Fixed on the
way: the cylinder pressure jumped at firing TDC (compression stroke not modelled).
Cost: 22–38 µs per 256-sample block. Round: `i4-free-rev-v3-bay`.

## A game people want to play (2026-12-28)

What the owner asked for before the game goes public (their answers to nine ideas; what is left is in the ROADMAP).
- The menu in four sections, by keys, mouse, gamepad or finger (`race/sim/MenuWalk.h`).
- Pause: resume, restart, quit; the sound fades and its model stands still (`AudioShared::held`). Also when the window loses the keyboard.
- Quick play (`race/sim/QuickPlay.h`): four easier tracks with cars that belong there; the player's own choices are set aside and put back.
- Views to drive from: behind, the seat, over the bonnet; a held look back. Where each car's two cameras stand is in `CarStyle` (measured from the
  models, their height over the metal by eye), and a test sends rays from them.
- Left alone, the menu shows races. This found that the trackside cameras looked at the backs of billboards in 12 to 19 places on each of four circuits:
  `buildingBetween` passes over anything thin. The first check written for it passed for a wrong reason (a billboard has no footprint in the table), found
  by running the test with the change switched off.
- A splash screen, in the game and on the page; the page's waits for a click, without which a browser lets no sound start.
- Times to beat (`race/sim/Medals.h`): gold is a professional computer driver's time in that car there, in the setup that suits the place; silver and bronze are
  the amateur's and the novice's by the levels' measured paces. 104 times, made by `es-race-laps --beat` in 86 s; a test times three of them again.
- Replays (`race/sim/Replay.h`): the car's own physics on the recorded inputs, held to the recorded path by a spring, so the sound, tyres, springs and dust need
  no recording. 40 s of four cars' laps came back within 5 to 19 cm, engine speed within 1.2 %. Laps saved before inputs were kept have pedals and gears worked
  out from their movement: within 0.6 m of the recording, engine speed within 8 % on average. The inputs are a part of their own at the end of the record's file,
  so an older version of the game still reads it.
- Found on the way: a lap's poses were taken at the first frame after each thirtieth of a second, up to half a metre out at 50 m/s, and the ghost shook by
  that. They are now taken between the two frames, at their own times.
- Help for beginners (`race/sim/Guide.h`), three switches in the menu under Race, noted with the best lap they were used for: the line on the road (green to go, amber
  to lift, red to brake: the driver's own plan at 0.80 of the grip in corners and 0.65 on the brakes, priors, against the speed now), a hand on the
  steering, and gears that change by themselves. With the steering helped and nobody's hands on it, following the colours, five cars on four tracks kept to the road for
  two minutes each; unhelped the hatch was off for 20 s of 30. Somebody new to the game starts with the line and the gears on. None on a 4x4 course.
- Gears that change by themselves, by the owner's rule (`race/sim/AutoGears.h`): up in the middle of the tachometer's yellow; down when the gear below would land a tenth
  of the redline under that, a second or more after the last change up. Quick play always uses them. Measured on twelve cars, 20 s flat out, changing at five places in the yellow:
  the middle was the furthest or within 0.7 % of it on eleven; at nine tenths they stuck on the limiter, because slipping tyres leave the road's speed short of the
  engine's. The single-seater did so in the middle too (549 m against 888), so nobody changes up later than 0.96 of the redline. Nor down while a rear wheel drags.
- White edges low round the car in the motion blur, worst in the wet (found by the owner). The ground is smeared with the cars' shade taken out, by dividing, then each pixel's own put
  back. Four things came out white: a pixel half car and half dark ground; the car's own pixels, taken for ground; a tyre's foot, below the box that tells car from
  road; and rain and snow drawn over a shadow, which left the shade under them. And a crumb of snow in front of a tyre was smeared round it. The splash picture was taken again.
- Mouse steering (`race/sim/MouseSteer.h`), a third choice of controls: the steering stays where the mouse is moved to, as a hand holds a wheel; a mark at the foot of the picture shows
  it. Buttons are the pedals, the scroll wheel the gears. In a browser Escape goes to the browser, which frees the pointer: the game pauses when that happens.
- A button to look back on a telephone (LOOK, held).
- Photo mode (`race/sim/PhotoCamera.h`), from the pause menu or F: the camera goes round the car, with a lens from 18 to 300 mm, and the picture is saved without anything drawn over it
  (in a browser, downloaded). The world stands still, so the motion blur is worked out from the speeds the cars had, the camera swung along with the player's.
- A clutch key (left Shift): held, the engine runs free; let go, its speed goes into the tyres. The gearbox still works the clutch for itself.
- Hear the engine: R, or a gamepad's trigger, revs the car in the menu, and a line says what makes its sound (`race/sim/EngineFacts.h`), read off the crank: a cross-plane V8 fires every 90
  degrees, but 90 to 270 apart on each side.
- The highlights film's sound fell by 8 to 15 dB at all 19 of its cuts (found by the owner): the cutting tool faded it out and in. Now pieces overlap by half a second, and two cameras' views
  of one moment are left in one piece (`tools/cut-highlights`).
