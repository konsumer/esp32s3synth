# esp32s3synth host board

A cheap host PCB for a Freenove ESP32-S3 display board (2.8" FNK0104B, 3.5" FNK0104N or 4" FNK0104S), for FM-1 style
synth firmware. The screen board sits on standoffs in the top-left corner (holes for all three sizes, marked on the
silkscreen), and connects by three 1.25mm 4-pin cables.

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

The screen board's ports are 1.25mm 4-pin sockets, and so are J1-J3 (Molex PicoBlade, "MX1.25"): three straight
1.25mm 4-pin cables, pin 1 to pin 1. The ports' pins are from the boards' schematics (LCDwiki's ES3C28P, ES3C35P and
ES3C40P: Freenove's FNK0104B, N and S):

| host | screen board port | pin 1 | pin 2 | pin 3 | pin 4 |
|---|---|---|---|---|---|
| J1 | I2C (all three) | 3.3V: powers this board | GND | SCL | SDA |
| J2 | I/O, 2.8" and 4" | IO2: not used | IO3: INT | IO14: I2S BCK | IO21: I2S LRCK |
| J2 | I/O, 3.5" | 3.3V: not used | GND (INT: not on this one) | IO46: I2S BCK | IO45: I2S LRCK |
| J3 | UART (all three) | 5V: not used | GND | TXD0: I2S data to the DAC | RXD0: I2S data from the ADC |

TXD carries the ESP32's boot messages, so it's the codec's data in (not set up yet then, so silent).

The firmware's side:

- the codec is the I2S master, on its own 12.288MHz oscillator: the ESP32 is an I2S slave at 48kHz (BCK and LRCK in,
  data out on TXD0, data in on RXD0), on its second I2S port (the first is the screen board's own ES8311)
- the I2C bus is the screen board's: its touch panel (0x38 on the 2.8" and 4", 0x55 on the 3.5"), its ES8311 (0x18),
  this board's ES8388 (0x10) and the CH32V203 (keys, encoders, MIDI: give it an address clear of those). Its pins:
  IO15/IO16 on the 2.8" and 4", IO39/IO38 on the 3.5"
- INT (low when the CH32V203 has something) is IO3 with its pull-up on the 2.8" and 4"; on the 3.5", poll it

## Check before ordering

- your boards' ports and cables against the table above: the cables straight (pin 1 to pin 1), not crossed
- the CH32V203C8T6's pinout: checked against LCSC's pin table (the STM32F103C8's layout); WCH's own datasheet is the
  last word
- that the screen board's 3.3V regulator (an ME6217C33, shared with the ESP32) has room for this board: about 30mA, up
  to 80mA driving headphones loud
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

Assembly: turnkey, SMD on the **bottom** side only, plus 15 through-hole parts on the top (8 encoders, 4 jacks, 3 cable
connectors). To save money, leave the through-hole parts off the order and solder them yourself (they're big and easy).
The CH32V203 comes blank: program it over the SWD pads (J7, not fitted) with a WCH-LinkE.

Not on the board, to buy: 6mm metal snap domes (41) or a keypad, three 1.25mm 4-pin cables (straight), M3 standoffs.
