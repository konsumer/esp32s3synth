# The case

A 3D printed case for the host board and its screen board (2.8" or 4"), in OpenSCAD. It's made from the board:
`export.py` reads `hw/host/host.kicad_pcb` and writes `board.scad` (the knobs, buttons, keys, LEDs, jacks, ports and
holes), so if the board moves, so does the case.

![the case, with a 4" screen board](render.png)

```sh
case/build.sh       # board.scad, then every part's STL for both screens, and pictures, into case/out
case/build.sh 4     # only the 4" screen's
openscad -D 'screen="2.8"' -D 'part="plate"' -o plate.stl case/esp32s3synth-case.scad
```

Open `esp32s3synth-case.scad` in OpenSCAD to change it: the Customizer has the screen, the part, the fit, the
heights and the caps' sizes. `part="preview"` shows it apart, `"assembled"` together, and `section=true` cuts through
the keys.

## The parts

All print without supports.

| part | what | print |
| --- | --- | --- |
| `base` | a tray under the host board, with posts under the keys (where it's pressed) and the jacks' names | open side up |
| `plate` | the top over the controls: holes for the knobs' bushings and the caps, thin over the knobs' LEDs | top down |
| `bezel` | the top over the screen board: its window, its USB-C, its SD card, the jacks | top down |
| `caps` | the 41 caps for the keys and buttons, on 6mm metal snap domes | top down |

It's about 249 x 123mm: the base and plate need a bed of 250mm or more.

Print the caps in a clear or translucent filament (natural PETG) for the LEDs under the keys and buttons to show
through them; the plate is thin (0.6mm, `led_skin`) over the knobs' LEDs for a light filament to let them through. With
a silicone keypad instead of domes, leave the caps out and set `white`, `black` and `button` to its caps' sizes (the
plate's holes follow them).

## Putting it together

You'll need 3 M3 x 12 pan-head screws (the plate) and 4 M3 x 12 countersunk screws (the bezel); OpenSCAD prints the
lengths it worked out when you render.

1. The screen board on its standoffs on the host board, its cables plugged in (hw/README.md)
2. The domes on the key pads
3. The caps into the plate from underneath (their flanges stop them coming out the top), and the plate onto the board
   (the knobs' bushings through it)
4. The base under it: the screws up through the base, the board's corner holes (not the top-left: that's the screen
   board's standoff) and into the plate's posts
5. The bezel over the screen board, its 4 screws through it into the standoffs, then the knobs on

Files: `esp32s3synth-case.scad` (the case), `board.scad` (generated: don't edit it), `export.py` (run with KiCad's
Python), `build.sh`.
