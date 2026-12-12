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

One flat top, flush with the screen, so it looks finished, and the room under it holds a LiPo for the screen board's
own charger. All print without supports.

| part | what | print |
| --- | --- | --- |
| `base` | a tray under the host board, with posts under the keys (where it's pressed) and the jacks' names | open side up |
| `top` | all of the top: the screen's window, guides for the caps, the knobs' holes, light pipes' holes, the battery's holder, the jacks and ports in its walls | top down |
| `caps` | the 41 caps (for 6mm metal snap domes) and the 8 knobs' LEDs' light pipes | top down |
| `knobs` | 8 knobs: they reach down through the top to the encoders' 20mm shafts | top down |

It's about 249 x 123 x 30mm: the base and top need a bed of 250mm or more.

Print the caps and pipes in a clear or translucent filament (natural PETG): the caps are hollow, and their walls carry
the LED under each key and button up to its top; the pipes do the same for the knobs' LEDs. With a silicone keypad
instead of domes, leave the caps out (the keypad's caps need to reach the top).

**The battery**: `battery = [length, width, thickness]` (`[]` for none), and `battery_at` where it goes. Its room is
between the screen board and the black keys: about 80 x 21mm, up to about 17mm thick. The default is a 102050 (50 x 20
x 10mm, about 1000mAh); a 102060 or an 802060 fit too. Plug it into the screen board's battery socket (check its
connector and polarity: LiPo leads vary). The screen board charges it from its USB-C; the USB host port and the LEDs
don't run on it (hw/README.md).

**The knobs**: the board's EC11s have 20mm shafts, which stop under the top, so the knobs have a stem down to them.
With 25mm or 30mm shafts instead, set `shaft` and they're ordinary knobs.

## Putting it together

You'll need 3 M3 x 12 pan-head screws (the top, from underneath) and 4 M3 x 12 countersunk screws (into the screen
board's standoffs); OpenSCAD prints the lengths it worked out when you render.

1. The screen board on its standoffs on the host board, its cables plugged in (hw/README.md)
2. The domes on the key pads; the battery on the board in its place (foam tape under it), plugged into the screen board
3. The caps into the top from underneath (their flanges stop them coming out the top), the light pipes into their
   holes, and the top onto the board (its battery holder over the battery)
4. The base under it: the screws up through the base, the board's corner holes (not the top-left: that's the screen
   board's standoff) and into the top's posts
5. The 4 countersunk screws through the top into the standoffs, then the knobs on

Files: `esp32s3synth-case.scad` (the case), `board.scad` (generated: don't edit it), `export.py` (run with KiCad's
Python), `build.sh`.
