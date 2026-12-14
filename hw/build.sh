#!/bin/sh
# The host board, from scratch: place (gen.py), its schematic (sch.py), route (Freerouting), pour ground, check, and
# the files to order it.
#
#   hw/build.sh          all of it
#   hw/build.sh place    only gen.py and the renders (no Freerouting needed)
#
# Freerouting (https://github.com/freerouting/freerouting/releases): the macOS app (freerouting-*-macos-arm64.dmg, into
# /Applications), or the executable jar at hw/tools/freerouting.jar (Java 21+): freerouting-VERSION-executable.jar from
# https://repo1.maven.org/maven2/app/freerouting/freerouting/ (the GitHub release's jar lacks its libraries). FREEROUTING=... for another.
set -e
cd "$(dirname "$0")"

KICAD=/Applications/KiCad/KiCad.app/Contents
PY=$KICAD/Frameworks/Python.framework/Versions/Current/bin/python3
CLI=$KICAD/MacOS/kicad-cli
PCB=host/host.kicad_pcb
OUT=host/out

mkdir -p $OUT
"$PY" models.py
"$PY" gen.py
# the schematic, from the same parts and nets; an ERC error stops the build
"$PY" sch.py
"$CLI" sch erc --exit-code-violations -o $OUT/erc.rpt host/host.kicad_sch || { echo "ERC: see $OUT/erc.rpt"; exit 1; }
"$CLI" sch export pdf -o $OUT/host-schematic.pdf host/host.kicad_sch

if [ "$1" != "place" ]; then
  if [ -z "$FREEROUTING" ]; then
    APP=$(ls -d /Applications/[Ff]reerouting*.app 2>/dev/null | head -1)
    if [ -n "$APP" ]; then
      FREEROUTING="$APP/Contents/MacOS/$(ls "$APP/Contents/MacOS" | head -1)"
    elif [ -f tools/freerouting.jar ] && unzip -p tools/freerouting.jar META-INF/MANIFEST.MF | grep -q Main-Class; then
      FREEROUTING="java -jar tools/freerouting.jar"
    else
      echo "no Freerouting: install its macOS app, or a jar with its libraries (see the top of this file)"
      exit 1
    fi
  fi
  "$PY" route.py export $PCB $OUT/host.dsn
  $FREEROUTING -de $OUT/host.dsn -do $OUT/host.ses -mp 100 --gui.enabled=false
  "$PY" route.py import $PCB $OUT/host.ses
  # with the board checked against the schematic
  "$CLI" pcb drc --schematic-parity --exit-code-violations -o $OUT/drc.rpt $PCB || echo "DRC: see $OUT/drc.rpt"

  # PCBWay: gerbers and drills (zipped), the placement file (both sides: SMD on the back, THT on the top), and the
  # BOM (gen.py writes it)
  rm -rf $OUT/gerbers && mkdir -p $OUT/gerbers
  "$CLI" pcb export gerbers -o $OUT/gerbers/ --layers F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,F.Paste,B.Paste,Edge.Cuts $PCB
  "$CLI" pcb export drill -o $OUT/gerbers/ $PCB
  rm -f $OUT/host-gerbers.zip && (cd $OUT/gerbers && zip -q ../host-gerbers.zip *)
  rm -f $OUT/host-pos-back.csv
  "$CLI" pcb export pos --side both --format csv --units mm -o $OUT/host-pos.csv $PCB
  # a 1:1 print of the top (pads, outlines, labels): to check the parts, keypad and screen board against, on paper
  "$CLI" pcb export pdf --mode-single --black-and-white --scale 1 --layers Edge.Cuts,F.Mask,F.Silkscreen,F.Fab,F.Courtyard \
    -o $OUT/host-1to1.pdf $PCB

  # the web page's copies, to order from (site/)
  mkdir -p ../site/order
  cp $OUT/host-gerbers.zip $OUT/host-bom.csv $OUT/host-pos.csv $OUT/host-1to1.pdf ../site/order/
fi

# the README's picture: a copy of the board with the 4" screen board on it (render.py)
"$PY" render.py $PCB host/render.kicad_pcb
"$CLI" pcb render --side top -w 2400 -h 1350 --quality high --floor --rotate '-32,0,0' --zoom 1.15 \
  --background opaque -o render.png host/render.kicad_pcb
"$CLI" pcb render --side top -w 2400 -h 1200 -o $OUT/top.png $PCB
"$CLI" pcb render --side bottom -w 2400 -h 1200 -o $OUT/bottom.png $PCB
echo "done: $OUT"
