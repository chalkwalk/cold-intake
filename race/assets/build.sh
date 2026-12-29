#!/bin/sh
# Builds the race test bed's models with the Sculta MCP server (sculta_eval.py):
#   car_<body>.glb from common.sculta + <body>.sculta, and scenery.glb.
# The circuits' buildings are make_buildings.py's (buildings.glb), and the light on them `es-race-laps --light`'s (buildings.light).
# Run from anywhere: race/assets/build.sh [body ...]   (four at a time)
cd "$(dirname "$0")" || exit 1
one() {
  if [ "$1" = scenery ]; then src="scenery.sculta"; glb=scenery.glb; else src="common.sculta $1.sculta"; glb="car_$1.glb"; fi
  # built beside the old file, which is replaced only by a good build
  tmp=".build_$1.$$.glb"
  # shellcheck disable=SC2086
  if out=$(cat $src | python3 sculta_eval.py "$tmp" 2>&1) && [ -s "$tmp" ]; then
    cat "$tmp" > "$glb"; rm -f "$tmp"; echo "$out" | grep -E "^WARN" | sed "s/^/$glb: /"; echo "$glb"
  else
    rm -f "$tmp"; echo "$out" | grep -E "^ERR" >&2; echo "$glb: failed" >&2; return 1
  fi
}
if [ "$1" = --one ]; then one "$2"; exit; fi
printf '%s\n' ${*:-coupe hatch muscle supercar saloon roadster formula gt truck trail rally fastback scenery} | xargs -P4 -I{} sh ./build.sh --one {}
