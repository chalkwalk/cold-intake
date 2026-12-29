#!/bin/sh
# Builds scenery.glb from scenery.sculta, with Sculta (libs/cars/src/sculta_eval.py). The cars are libs/cars' own (src/build.sh there).
# The circuits' buildings are make_buildings.py's (buildings.glb), and the light on them `es-race-laps --light`'s (buildings.light).
cd "$(dirname "$0")" || exit 1
tmp=".build_scenery.$$.glb"  # (beside the old file, which is replaced only by a good build)
if out=$(python3 ../../libs/cars/src/sculta_eval.py "$tmp" < scenery.sculta 2>&1) && [ -s "$tmp" ]; then
  cat "$tmp" > scenery.glb; rm -f "$tmp"; echo "$out" | grep -E "^WARN"; echo scenery.glb
else
  rm -f "$tmp"; echo "$out" | grep -E "^ERR" >&2; echo "scenery.glb: failed" >&2; exit 1
fi
