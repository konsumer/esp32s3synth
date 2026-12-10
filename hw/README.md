# esp32s3synth host board

A cheap host PCB for a Freenove ESP32-S3 display board (2.8" FNK0104B, 3.5" FNK0104N or 4" FNK0104S), for FM-1 style
synth firmware. The screen board sits on standoffs in the middle (holes for all three sizes, marked on the silkscreen),
and connects by three 4-pin JST PH 2.0 cables.

- 8 encoders with push (EC11), 12 function buttons, OCT-/OCT+, and a 27-key keyboard (16 white, 11 black)
- keys are bare ENIG contact pads (`lib/synth.pretty/KeyPad_6mm`): a 6mm metal snap dome, or a silicone keypad with
  carbon pills of 5mm or more
- a CH32V203C8T6 reads it all as an 8x9 diode matrix ([host/matrix.md](host/matrix.md)) and answers on I2C
- PCM5102A stereo line out (3.5mm), I2S from the ESP32
- MIDI in and out on 3.5mm TRS (type A), straight to the ESP32's UART
- every SMD part is on the back: one-sided assembly, and nothing under the keypad

The board is made by code: `gen.py` places it, `sch.py` draws its schematic from the same parts and nets, Freerouting
routes it, `route.py` pours ground. Edit `gen.py`, not the `.kicad_*` files, which are regenerated each time. The build
fails on an ERC error, and its DRC checks the board against the schematic (`host-schematic.pdf` is the one to read).

```sh
hw/build.sh place   # place and render only
hw/build.sh         # and route, check, gerbers and pick-and-place (needs Freerouting: see the top of build.sh)
```

## Cables to the screen board

| host | screen board port | pins (host's 1-4) |
|---|---|---|
| J1 | I2C | 3.3V (powers this board), GND, SCL (IO15), SDA (IO16): the touch panel's bus too |
| J2 | I/O | IO2, IO3, IO14, IO21: I2S BCK, I2S LRCK, MIDI out, INT (firmware can put any of them on any pin) |
| J3 | UART | RXD (MIDI in), TXD (I2S data), GND, 5V (not used) |

TXD carries the ESP32's boot messages, so it goes to the DAC (muted until the MCU unmutes it), not to MIDI out.

## Check before ordering

- the screen board's connector pitch (PH 2.0?) and pin order, and that the cables aren't crossed (3.3V and GND)
- the CH32V203C8T6's pinout: checked against LCSC's pin table (the STM32F103C8's layout); WCH's own datasheet is the
  last word
- that the screen board's 3.3V regulator has room for this board's 40-50mA (it powers it, from the I2C port)
- standoffs: the jacks and J1-J3 are under the screen board, so they need about 14mm

## Ordering (PCBWay)

`hw/build.sh` writes everything to `hw/host/out/`:

| file | for |
|---|---|
| `host-gerbers.zip` | the PCB (copper, mask, silkscreen, paste, outline, drills) |
| `host-bom.csv` | assembly: PCBWay's BOM columns, one line per part number (19 lines, 109 parts) |
| `host-pos.csv` | assembly: centroid/placement, both sides (95 SMD on the bottom, 14 through-hole on the top) |
| `host-schematic.pdf` | the schematic: power, MCU, keys and encoders, audio, MIDI, the screen board's cables |
| `drc.rpt` | KiCad's check (left: the jacks' noses past the edge, on purpose, and J3's GND has one thermal spoke) |

PCB options (anything not listed: the default):

- 2 layers, 244 x 118 mm, FR-4, 1.6 mm, 1 oz
- **surface finish: ENIG** (the key contacts are bare pads: HASL is too lumpy and tarnishes)
- min track/spacing 5/5 mil (0.127 mm: a few tracks between the MCU's pins), min hole 0.3 mm
- any solder mask color

Assembly: turnkey, SMD on the **bottom** side only, plus 14 through-hole parts on the top (8 encoders, 3 jacks, 3 PH
connectors). To save money, leave the through-hole parts off the order and solder them yourself (they're big and easy).
The CH32V203 comes blank: program it over the SWD pads (J7, not fitted) with a WCH-LinkE.

Not on the board, to buy: 6mm metal snap domes (41) or a keypad, three JST PH 2.0 4-pin cables, M3 standoffs.
