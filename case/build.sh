#!/bin/sh
# The case: board.scad from the host board (export.py, KiCad's Python), then each part's STL for each screen board,
# and the pictures, into case/out.
#
#   case/build.sh          all of it
#   case/build.sh 4        only the 4" screen's (or 2.8)
set -e
cd "$(dirname "$0")"

PY=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3
SCAD=${OPENSCAD:-openscad}
OUT=out
mkdir -p $OUT

if [ -x "$PY" ]; then $PY export.py 2>&1 | grep -v wxApp || true; else echo "no KiCad: board.scad as it is"; fi

for s in ${1:-2.8 4}; do
  for p in base plate bezel caps; do
    echo "$s\" $p"
    $SCAD --backend=manifold -D "screen=\"$s\"" -D "part=\"$p\"" -o $OUT/$p-$s.stl esp32s3synth-case.scad 2>&1 | grep -iE "warning|error" || true
  done
  $SCAD --backend=manifold --render -D "screen=\"$s\"" -o $OUT/preview-$s.png --imgsize=1600,1000 \
    --camera=122,40,10,55,0,25,520 --colorscheme=Tomorrow esp32s3synth-case.scad 2>/dev/null
  $SCAD --backend=manifold --render -D "screen=\"$s\"" -D 'part="assembled"' -o $OUT/assembled-$s.png --imgsize=1600,1000 \
    --camera=122,40,10,55,0,25,450 --colorscheme=Tomorrow esp32s3synth-case.scad 2>/dev/null
done
