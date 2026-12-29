# Cold Intake -- Principles

> Accepted by the owner, 2026-12-19. Cited as PRINCIPLES §N.

## North star

A race where what you hear and what the car does both come from the car's specification
and its physics, not from tuning to taste.

## The gate

Ask these in order of any proposed change; each states what passes.

1. **Does it come from the car, the world or a source?** Passes: the behaviour follows
   from the specification and the physics, with any number cited to a published source,
   a measurement here, or marked as a prior or a feel value with the reason (§2). Fails:
   a constant that only makes one car or one recording come out right (A2).
2. **Does it hold the budgets?** Passes: no audio dropouts (A3), and `es-race` at 60 fps
   or better at 1600x900 on the Vega 8 iGPU with the field it is meant for, measured and
   written in `docs/perf.md`. Fails: either budget missed with no plan, or not measured.
3. **Can it be checked?** Passes: a test, a measurement against a reference, or a blind
   round says whether it worked. Fails: only "it sounds/feels better".
4. **Is the AI held to the same car and the same view?** (for anything the AI drivers
   touch) Passes: the AI uses the player's physics and only what it could see (A4).
   Fails: extra grip, catch-up, or knowledge from outside its view.

## Principles

1. **Specification first.** Sound and behaviour follow from what the car is (G1, G3).
2. **Sources first; feel allowed, and recorded.** Published figures and measurements
   before anything else. For the sound, no tuning by ear (A2). For the driving physics,
   where no source exists a value may be set by feel; it says so in the code and in
   `DESIGN.md`, so it can be replaced when a source turns up (G10).
3. **The full model is the yardstick.** Cheaper versions are fitted to it and judged
   blind against it; it is never trimmed to match a cheap one (G6).
4. **Measure, then judge blind.** Numbers against references first; blind rounds decide
   between versions that both measure well (G7).
5. **Real time is sacred.** Nothing on the audio thread allocates, locks or waits; frame
   time is measured, not guessed (A3, G9).
6. **The AI drives the same car.** Same physics, same tyres, same view limits; skill is
   how well it drives, not what it is given (G11, A4).
7. **Realism that costs is optional.** Damage, dirt, water and similar features can be
   turned off, and cost nothing when they are (G14).
