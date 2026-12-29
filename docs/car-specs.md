# What each car is

One paragraph per body, so that modelling has something definite to aim at. Archetypes, not
real models (GOALS N4). Sizes are as built (painted body, metres; bumpers and wings on the
truck and muscle add a little), 2026-12-21. Wheelbase, track and driver position belong to
the physics (`race/sim/CarStyle.h`) and are not free to change here.

| Body | It is | Length | Width | Height | Wheelbase |
|---|---|---|---|---|---|
| hatch | early-90s three-door hot hatch | 4.03 | 1.80 | 1.50 | 2.50 |
| coupe | mid-90s Japanese-style 2+2 with a fastback | 4.32 | 1.85 | 1.34 | 2.60 |
| muscle | about 1970 American two-door hardtop | 4.92 | 1.99 | 1.34 | 2.86 |
| saloon | modern executive fastback saloon | 4.84 | 1.96 | 1.50 | 3.02 |
| gt | front-engined V12 grand tourer, about 2000 | 4.68 | 1.92 | 1.32 | 2.78 |
| supercar | about 1990 mid-engined wedge | 4.45 | 2.02 | 1.17 | 2.65 |
| rally | late-90s four-door homologation special | 4.42 | 1.86 | 1.47 | 2.56 |
| truck | lifted crew-cab pickup, body on frame | 5.23 | 2.06 | 1.72 | 3.20 |
| roadster | 1950s two-seater, open | 3.85 | 1.64 | 0.86 (body) | 2.30 |
| fastback | modern electric fastback, track focused | 4.95 | 2.00 | 1.48 | 2.96 |
| formula | mid-90s V10 single-seater | 4.68 | | 0.97 | 3.05 |

**hatch**: tall cabin, short tail cut off just behind the wheel. Long quarter window, one
gloss-black pillar at the door edge, black rubbing strip, sills and mudflaps.
**coupe**: long tapering window that ends in a point over the rear wheel; soft shoulder,
hollow door, sill kicked out.
**muscle**: long bonnet, short cabin set back, chrome window surround with a hardtop's thin
divider; flank rolls under to a narrow sill. Quad lamps in a full-width grille, tube bumpers.
**saloon**: three side windows in one bright frame under an even roof arc, bright strip low
on the doors, wide slatted grille between slim lamps.
**gt**: cabin over the rear wheels, bright window surround, hollow door behind a wing vent,
strong haunch.
**supercar**: cab forward, low belt line, small window with a slanted pillar that carries on into
the side intake; closed pop-up lamps, short overhang behind, full-width lamp band.
**rally**: upright cabin, a crisp shoulder line, boxed flares, roof vent, tall wing.
**truck**: solid axles with differentials, leaf springs, dampers, ladder frame, gearbox,
propshafts, tank and twin exhausts. No independent-suspension parts.
**roadster**: cut-down doors, small clear screen, wire wheels, barred grille, chrome bumpers, wood fascia.
**fastback**: one arc of roof to a ducktail, closed nose with air curtains, black roof panel, flares and door blade,
wing on swan necks, red calipers, sky blue. No exhausts and no clutch pedal.
**formula**: high blunt nose, sidepods, low engine cover without a fin, grooved tyres, exposed suspension.

## Rules the side windows follow

- One band per side, drawn in side view; its top edge runs parallel to the roof.
- Panes are separate smooth surfaces, set 4 mm into a slim frame, never cut out of the body
  skin: glass that copies the skin's bends shows as white smudges.
- Pillars between panes are gloss black, and the door's shut line meets the pillar.
- The pillar between the doors has its front edge just behind the driver's eye (3 cm; in a measured car, a 2007 Honda
  Odyssey, 13 to 25 cm: arXiv 2302.07088. Further back the front doors would be as long as a coupe's), so it is out of
  sight when the driver looks into a left-hand bend (`the_pillar_between_the_doors_is_behind_the_driver`).
- `libs/cars/src/glaze.py` writes the source for a band and reports how far the panes miss the
  skin. Accepted at 11-26 mm at the worst single corner; the typical misfit is 2-5 mm.
- A-pillars, windscreen glass to side glass, are 10-14 cm (`a_pillars_are_even` allows 5-16).
