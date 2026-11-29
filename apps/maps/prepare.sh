#!/usr/bin/env bash
# Maps' data (README.md), into $WORK/maps, from Geofabrik's OpenStreetMap
# extracts of New York, New Jersey and Connecticut, merged into one map so
# routes cross the state lines:
#   ny-nj-ct.zmap    the map, drawn by the app       (tools/zmap_build.cpp)
#   ny-nj-ct.search  "Go to"'s index of places, streets, gas, food and parking
#   ny-nj-ct.addr    the house numbers, for "Go to"
#   ny-nj-ct.navit   the roads, for Navit to plan routes on (Navit's maptool)
# Kept if they are already there. To build from files you already have (one
# extract with the three states, and their outlines):
#   ZS_MAP_PBF=ny-nj-ct.osm.pbf ZS_MAP_POLY="new-york.poly new-jersey.poly connecticut.poly"
# Needs zlib (zlib1g-dev), maptool, and osmium (osmium-tool) to merge the
# extracts. It takes a few minutes and about 7 GB of memory.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$WORK/maps
NAME=ny-nj-ct
STATES="new-york new-jersey connecticut"
done_already=1
for f in zmap search addr navit; do [ -s "$OUT/$NAME.$f" ] || done_already=0; done
[ "$done_already" = 1 ] && exit 0
URL=https://download.geofabrik.de/north-america/us
command -v maptool >/dev/null || { echo "error: Maps needs Navit's maptool to build its routing map: apt install maptool" >&2; exit 1; }

# The builder comes with the build (app.cmake); failing that, compile it here.
BUILDER=${ZEROOS_BUILD:-}/bin/zmap-build
if [ ! -x "$BUILDER" ]; then
    BUILDER=$WORK/zmap-build
    g++ -std=c++17 -O2 -o "$BUILDER" "$HERE/tools/zmap_build.cpp" -lz ||
        { echo "error: can't build zmap-build (it needs zlib: apt install zlib1g-dev)" >&2; exit 1; }
fi

PBF=${ZS_MAP_PBF:-}
POLY=${ZS_MAP_POLY:-}
if [ -z "$PBF" ]; then
    command -v osmium >/dev/null || { echo "error: Maps needs osmium to merge the states' extracts: apt install osmium-tool" >&2; exit 1; }
    parts=()
    POLY=""
    for st in $STATES; do
        curl -fsSL --retry 3 -o "$WORK/$st.osm.pbf" "$URL/$st-latest.osm.pbf"
        curl -fsSL --retry 3 -o "$WORK/$st.poly" "$URL/$st.poly"
        # Geofabrik's checksum: catches a download cut short.
        want=$(curl -fsSL --retry 3 "$URL/$st-latest.osm.pbf.md5" | cut -d' ' -f1)
        have=$(md5sum "$WORK/$st.osm.pbf" | cut -d' ' -f1)
        [ -n "$want" ] && [ "$want" = "$have" ] || { echo "error: $st.osm.pbf doesn't match Geofabrik's checksum" >&2; exit 1; }
        parts+=("$WORK/$st.osm.pbf")
        POLY="$POLY $WORK/$st.poly"
    done
    # One extract: roads across the state lines are then whole, for Navit.
    PBF=$WORK/$NAME.osm.pbf
    osmium merge --overwrite -o "$PBF" "${parts[@]}" >&2
    rm -f "${parts[@]}"
fi
polys=()
for p in $POLY; do polys+=(--poly "$p"); done
mkdir -p "$OUT"
"$BUILDER" --name "New York, New Jersey and Connecticut" "${polys[@]}" --imperial \
    --search "$OUT/$NAME.search.new" --addresses "$OUT/$NAME.addr.new" --roads "$WORK/$NAME.roads.osm" "$PBF" "$OUT/$NAME.zmap.new" >&2
maptool -i "$WORK/$NAME.roads.osm" "$OUT/$NAME.navit.new" >"$WORK/maptool.log" 2>&1 ||
    { tail -20 "$WORK/maptool.log" >&2; echo "error: maptool failed" >&2; exit 1; }
rm -f "$WORK/$NAME.roads.osm"
# Three states are hundreds of megabytes; much less means the data was bad.
for f in zmap:100000000 search:10000000 addr:10000000 navit:30000000; do
    size=$(stat -c %s "$OUT/$NAME.${f%%:*}.new")
    [ "$size" -gt "${f##*:}" ] || { echo "error: $NAME.${f%%:*} came out at only $size bytes" >&2; exit 1; }
done
for f in zmap search addr navit; do mv -f "$OUT/$NAME.$f.new" "$OUT/$NAME.$f"; done
[ -n "${ZS_MAP_PBF:-}" ] || rm -f "$PBF"
