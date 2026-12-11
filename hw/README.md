# esp32s3synth host board

A cheap host PCB for a Freenove ESP32-S3 display board (2.8" FNK0104B, 3.5" FNK0104N or 4" FNK0104S), for FM-1 style
synth firmware. The screen board sits on standoffs in the top-left corner (holes for all three sizes, marked on the
silkscreen), and connects by three 4-pin JST PH 2.0 cables.

![the host board, with a 4" screen board on it (KiCad's render, from build.sh)](render.png)

- the screen board in the top-left corner: its USB-C at the left edge, its SD card at the top (on the 3.5" it's at the
  board's bottom edge instead, facing the keys: the case needs an opening there)
- 8 encoders with push (EC11, KNOB1-8), 14 buttons (A-N), and a 27-key keyboard (16 white, 11 black). Plain names, so
  a firmware can lay them out as an FM-1 (MASTER, SELECT, PRESETS, ALGORITHM, KNOB1-4; the 12 function buttons and
  OCT-/OCT+) or as anything else
- keys are bare ENIG contact pads (`lib/synth.pretty/KeyPad_6mm`): a 6mm metal snap dome, or a silicone keypad with
  carbon pills of 5mm or more
- a CH32V203C8T6 reads it all as an 8x9 diode matrix ([host/matrix.md](host/matrix.md)) and answers on I2C
- ES8388 codec (I2S from and to the ESP32, set up over I2C): stereo headphone/line out and stereo line in, on 3.5mm
  jacks (the screen board's own mic and speaker stay as they are)
- MIDI in and out on 3.5mm TRS (type A), through the CH32V203's UART, to the ESP32 over I2C
- every SMD part is on the back: one-sided assembly, and nothing under the keypad

The board is made by code: `gen.py` places it, `sch.py` draws its schematic from the same parts and nets, Freerouting
routes it, `route.py` pours ground, and `models.py` and `render.py` make the picture (3D models KiCad lacks: the
encoders' knobs, the domes, a stand-in for the screen board). Edit `gen.py`, not the `.kicad_*` files, which are
regenerated each time. The build fails on an ERC error, and its DRC checks the board against the schematic
(`host-schematic.pdf` is the one to read).

```sh
hw/build.sh place   # place and render only
hw/build.sh         # and route, check, gerbers and pick-and-place (needs Freerouting: see the top of build.sh)
```

## Cables to the screen board

| host | screen board port | pins (host's 1-4) |
|---|---|---|
| J1 | I2C | 3.3V (powers this board), GND, SCL (IO15), SDA (IO16): the touch panel's bus too |
| J2 | I/O | IO2, IO3, IO14, IO21: I2S BCK, I2S LRCK, I2S MCLK, INT (firmware can put any of them on any pin) |
| J3 | UART | RXD (I2S data in, from the ADC), TXD (I2S data out), GND, 5V (not used) |

TXD carries the ESP32's boot messages, so it's the codec's data in (not set up yet then, so silent).

The firmware's side: I2S at 256fs MCLK with the codec as slave, the ES8388 at I2C address 0x10 (on the touch panel's
bus), and the CH32V203 on the same bus for keys, encoders and MIDI (INT low when it has something).

## Check before ordering

- the screen board's connector pitch (PH 2.0?) and pin order, and that the cables aren't crossed (3.3V and GND)
- the CH32V203C8T6's pinout: checked against LCSC's pin table (the STM32F103C8's layout); WCH's own datasheet is the
  last word
- that the screen board's 3.3V regulator has room for this board: about 30mA, up to 80mA driving headphones loud
- standoffs: the jacks and J1-J3 are under the screen board, so they need about 14mm

## Ordering (PCBWay)

`hw/build.sh` writes everything to `hw/host/out/`:

| file | for |
|---|---|
| `host-gerbers.zip` | the PCB (copper, mask, silkscreen, paste, outline, drills) |
| `host-bom.csv` | assembly: PCBWay's BOM columns, one line per part number |
| `host-pos.csv` | assembly: centroid/placement, both sides (SMD on the bottom, through-hole on the top) |
| `host-schematic.pdf` | the schematic: power, MCU, keys and encoders, audio, MIDI, the screen board's cables |
| `drc.rpt` | KiCad's check (left: the jacks' noses past the edge, on purpose, and a couple of one-spoke ground pins) |

PCB options (anything not listed: the default):

- 2 layers, 244 x 118 mm, FR-4, 1.6 mm, 1 oz
- **surface finish: ENIG** (the key contacts are bare pads: HASL is too lumpy and tarnishes)
- min track/spacing 5/5 mil (0.127 mm: a few tracks between the MCU's pins), min hole 0.3 mm
- any solder mask color

Assembly: turnkey, SMD on the **bottom** side only, plus 15 through-hole parts on the top (8 encoders, 4 jacks, 3 PH
connectors). To save money, leave the through-hole parts off the order and solder them yourself (they're big and easy).
The CH32V203 comes blank: program it over the SWD pads (J7, not fitted) with a WCH-LinkE.

Not on the board, to buy: 6mm metal snap domes (41) or a keypad, three JST PH 2.0 4-pin cables, M3 standoffs.
