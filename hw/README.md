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

Everything firmware needs (pins, addresses, the codec, the key matrix, MIDI) is in
[Firmware reference](#firmware-reference) below.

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

## Firmware reference

Everything needed to write firmware for this board: the ESP32-S3 side (on the screen board) and the CH32V203 side (on
this board). Sources: this board's generator (`gen.py`, the schematic in `host/out/host-schematic.pdf`), the screen
boards' schematics (LCDwiki's ES3C28P, ES3C35P and ES3C40P pages: the same boards as Freenove's FNK0104B, FNK0104N and
FNK0104S), and the ES8388 datasheet (Everest, rev 5.0). Facts checked on hardware are marked (checked).

### The parts

```
 screen board (ESP32-S3 N16R8: 16MB flash, 8MB octal PSRAM)          this host board
 ┌───────────────────────────────┐   I2C port: 3.3V GND SCL SDA     ┌──────────────────────────────────────────┐
 │ display, touch, SD, RGB LED,  ├──────────────────────────────────┤ CH32V203 (I2C slave): 8x9 key matrix,    │
 │ ES8311 codec + speaker amp +  │                                  │   8 encoders, 41 keys, MIDI in/out       │
 │ mic, battery charger, USB-C   │   I/O port: BCK LRCK (and INT)   │ ES8388 codec (I2C 0x10, I2S master):     │
 │                               ├──────────────────────────────────┤   line in, headphone/line out            │
 │                               │   UART port: TXD0 RXD0 (I2S data)│ 12.288MHz oscillator (the codec's MCLK)  │
 │                               ├──────────────────────────────────┤ 4 x 3.5mm TRS: MIDI IN/OUT, AUDIO IN/OUT │
 └───────────────────────────────┘                                  └──────────────────────────────────────────┘
```

The ESP32 runs the synth. It talks to two things on this board, both on the screen board's own I2C bus: the CH32V203
(keys, encoders, MIDI) and the ES8388 (set up once, then audio over I2S). The host board is powered by the screen
board's 3.3V (I2C port pin 1): it's on whenever the ESP32 is, on USB or battery.

### ESP32-S3 pins, by screen board

The host board's signals:

| signal | 2.8" (FNK0104B) and 4" (FNK0104S) | 3.5" (FNK0104N) | direction (ESP32) |
|---|---|---|---|
| I2C SDA | IO16 | IO38 | open drain (the screen board has the pull-ups) |
| I2C SCL | IO15 | IO39 | open drain |
| INT from the CH32V203 (low: something to read) | IO3 (enable its pull-up) | none: poll | input |
| I2S BCK (from the codec) | IO14 | IO46 | input |
| I2S LRCK / WS (from the codec) | IO21 | IO45 | input |
| I2S data out (to the codec's DAC) | IO43 (TXD0) | IO43 (TXD0) | output |
| I2S data in (from the codec's ADC) | IO44 (RXD0) | IO44 (RXD0) | input |

The screen board's own (don't reuse them for anything else):

| what | 2.8" and 4" | 3.5" |
|---|---|---|
| display | SPI: CS IO10, DC IO46, SCK IO12, MOSI IO11, MISO IO13, backlight IO45 (high: on). 2.8": ILI9341 320x240; 4": ST7796 480x320 | QSPI ST77922 480x320: CS IO10, SCK IO12, D0 IO11, D1 IO13, D2 IO14, D3 IO9, backlight IO41 (high: on) |
| touch | FT6336, I2C 0x38 (the shared bus), reset IO18, interrupt IO17 | in the panel, I2C 0x55 (16-bit registers), reset IO48, interrupt IO47 |
| SD card (4-bit SD_MMC) | CLK IO38, CMD IO40, D0 IO39, D1 IO41, D2 IO48, D3 IO47 | CLK IO5, CMD IO4, D0 IO6, D1 IO7, D2 IO2, D3 IO3 |
| ES8311 codec (mono: speaker and mic), I2C 0x18 | MCLK IO4, BCK IO5, LRCK IO7, data to its DAC IO8, data from its ADC (mic) IO6 | MCLK IO17, BCK IO18, LRCK IO21, data to its DAC IO15, data from its ADC IO16 |
| speaker amp enable | IO1 (low: on; pulled up: off by default) | IO1 (the same) |
| RGB LED (WS2812) | IO42 | IO40 |
| battery voltage | IO9 (ADC, a 1:2 divider) | IO8 (ADC, a 1:2 divider) |
| BOOT button | IO0 | IO0 |
| USB-C | native USB (IO19, IO20): flashing, USB serial, USB MIDI/host | the same |

On the 2.8" and 4", IO2 is on the I/O port but not connected on this board: it's free for anything else.

I2C bus scan of a 4" board with nothing attached (checked, `fw/probe`): 0x18 (ES8311) and 0x38 (FT6336; it doesn't
always answer when it's idle, so retry). With this board attached, add 0x10 (ES8388) and the CH32V203's address.

### Rules and traps on the ESP32 side

- **UART0 (IO43/IO44) is the codec's data, not a serial port.** Keep the console on USB (Arduino:
  `ARDUINO_USB_CDC_ON_BOOT=1`; ESP-IDF: the console on USB-Serial-JTAG) and never start UART0. The ROM's boot messages
  still go out on IO43 at reset: they reach the codec's data input before it's set up, so they're silent.
- **Two I2S ports:** I2S0 for the screen board's ES8311 (if used), I2S1 for this board's ES8388. The ES8388 is the
  **master**: set the ESP32's port up as an I2S **slave**, Philips I2S format, 16 or 32-bit slots, 48kHz, stereo. Its
  clock is the oscillator's, not the ESP32's: the two codecs aren't in step (don't mix one's input into the other's
  output without resampling, or use only one).
- **3.5" only: IO45 and IO46 are strapping pins**, and the codec's clocks are on them. IO45 sets the flash voltage at
  reset: a high there gives 1.8V, and the board doesn't boot. The ES8388 is a master from power-up (its default), so
  it may drive these lines while the ESP32 resets (power-up, or the RESET button while the codec runs). Burn the
  flash-voltage eFuse once on each 3.5" board, so IO45 is ignored: `espefuse.py --port PORT set_flash_voltage 3.3V`
  (it's permanent; the board's flash is 3.3V). IO46 matters only when entering download mode with the BOOT button: if
  that fails with the cables on, unplug the I/O cable (flashing over USB normally needs no button).
- **INT is open drain**, active low, with no pull-up on this board: enable the ESP32's (IO3) internal pull-up. On the
  3.5" that cable pin is GND, so INT reads low all the time: ignore it there and poll the CH32V203.
- The ES8311 and touch panel share the I2C bus: 400kHz is fine for all of them.

### ES8388 (U2)

- I2C address **0x10** (7-bit: 001000x, x = AD0 = its CE pin, tied low). 2-wire mode (CE never toggles, so never SPI).
  Registers are 8-bit address, 8-bit data; reading is a write of the register address, a repeated start, a read.
- MCLK: **12.288MHz** from X1 (always on). Master mode (register 8 bit 7, MSC = 1, the default): it makes BCK and LRCK
  from MCLK. For 48kHz: ADC and DAC FsRatio = 00010 (MCLK/256: registers 13 and 24, bits 4:0), BCK = MCLK/4 = 64fs
  (register 8 BCLKDIV = 00100, or 00000: automatic). Only 12.288MHz rates are possible: 48kHz, 96kHz (MCLK/128), and
  lower ones from the datasheet's table 2 (no 44.1kHz).
- Wired: output **LOUT1/ROUT1** (AUDIO OUT jack J6: tip left, ring right) through 47uF and 10R: headphones or a line
  input. **LOUT2/ROUT2 and LIN2/RIN2 are not connected.** Input **LIN1/RIN1** (AUDIO IN jack J8: tip left, ring
  right) through a 10k/10k divider (-6dB: a hot line level doesn't clip) and 1uF. No mic on this board (use the screen
  board's).
- Setup, roughly (check each value against the datasheet; Espressif's ESP-ADF `es8388` driver is a working example,
  but it runs the codec as a slave: here it stays a master):
  1. power: register 2 (chip power) from its reset default (0xC3: all in reset) to normal once the clocks run;
     registers 3 (ADC) and 4 (DAC: enable LOUT1/ROUT1 and the DACs) to power up what's used
  2. format: registers 12 (ADC: I2S, word length) and 23 (DAC: I2S, word length), the FsRatios above
  3. routing: register 10 = 0x00 (LIN1/RIN1, the default); the output mixers, registers 39 and 42 (LD2LO, RD2RO: the
     DAC to the outputs)
  4. levels: the ADC's PGA (register 9) and volume (16, 17), the DAC's volume (26, 27), the output level (46, 47:
     LOUT1VOL, ROUT1VOL); unmute (register 25)
- Supplies: digital (DVDD, PVDD) on +3V3, analog and headphones (AVDD, HPVDD) on +3V3A through a ferrite bead.

### CH32V203C8T6 (U1)

RISC-V (QingKe V4B), up to 144MHz, 64KB flash, 20KB RAM, LQFP-48 with the STM32F103C8's pinout. **No crystal:**
run it from its internal 8MHz HSI (with the PLL). USB isn't wired.

| pin | port | use |
|---|---|---|
| 10-17 | PA0-PA7 | matrix rows R0-R7: inputs with internal pull-ups |
| 18, 19, 21, 22, 25-28 | PB0, PB1, PB10-PB15 | matrix columns C0-C7 |
| 29 | PA8 | matrix column C8 |
| 42, 43 | PB6, PB7 | I2C1 SCL, SDA (default mapping): a slave on the ESP32's bus. No pull-ups here (the screen board's) |
| 45 | PB8 | INT to the ESP32: **open drain only**, low = something to read (never drive it high: on the 3.5" it's GND) |
| 30, 31 | PA9, PA10 | USART1 TX, RX (default mapping): MIDI out, MIDI in. 31250 baud, 8N1, not inverted |
| 34, 37 | PA13, PA14 | SWDIO, SWCLK: J7 (pads, not fitted): 1 3.3V, 2 SWDIO, 3 SWCLK, 4 GND |
| 44 | BOOT0 | 10k to GND: boots from flash |
| 7 | NRST | 100nF to GND (no button) |
| 2-4, 20, 32, 33, 38-41, 46 | PC13-PC15, PB2, PA11, PA12, PA15, PB3-PB5, PB9 | free, not connected (PD0/PD1, pins 5 and 6, too) |

Programming: a WCH-LinkE on J7 (2-wire SWD). Tools: MounRiver Studio, or `wlink`/`minichlink` with the RISC-V GCC;
PlatformIO has a CH32V platform (Community-PIO-CH32V). It comes blank from assembly.

**The I2C protocol between the ESP32 and the CH32V203 isn't defined yet.** Its address must avoid 0x10, 0x18, 0x38
and 0x55 (0x42, say). What it has to carry: key and button presses and releases, encoder steps (signed counts since
the last read) and pushes, MIDI bytes in (a FIFO), MIDI bytes out, and a version. INT goes low while there's anything
unread.

### The key matrix

8 rows x 9 columns; every switch (and each encoder contact) has its own diode, so any number of keys can be down at
once without ghosting. A switch connects row -> diode (anode at the row) -> switch -> column. To scan: drive one
column low (the rest high or floating), read the 8 rows (low = closed), next column. A closed switch reads about 0.7V
(the diode's drop): a clean low.

| | C0 | C1 | C2 | C3 | C4 | C5 | C6 | C7 | C8 |
|---|---|---|---|---|---|---|---|---|---|
| R0 | KNOB1 A | KNOB5 A | KNOB1 push | A | I | G0 | Ds0 | B1 | G2 |
| R1 | KNOB1 B | KNOB5 B | KNOB2 push | B | J | Gs0 | E0 | C1 | |
| R2 | KNOB2 A | KNOB6 A | KNOB3 push | C | K | A0 | F1 | Cs1 | |
| R3 | KNOB2 B | KNOB6 B | KNOB4 push | D | L | As0 | Fs1 | D1 | |
| R4 | KNOB3 A | KNOB7 A | KNOB5 push | E | M | B0 | G1 | Ds1 | |
| R5 | KNOB3 B | KNOB7 B | KNOB6 push | F | N | C0 | Gs1 | E1 | |
| R6 | KNOB4 A | KNOB8 A | KNOB7 push | G | F0 | Cs0 | A1 | F2 | |
| R7 | KNOB4 B | KNOB8 B | KNOB8 push | H | Fs0 | D0 | As1 | Fs2 | |

(The same map: `host/matrix.md`, written by `gen.py`.)

- **Encoders** (EC11, with push): KNOB1-4 are the top row, left to right; KNOB5-8 the row under it. Each one's common
  pin is a column (C0 for KNOB1-4, C1 for KNOB5-8), so its A and B are read on two rows while that column is low.
  Decode A/B as quadrature (a state table, not edges), and scan fast: the whole matrix at 1kHz or more (column C0
  and C1 more often if needed) so fast turns aren't missed. Pulses per detent vary between EC11 clones (a full
  cycle or half a cycle per detent): make it a setting.
- **Buttons A-N**: A-G the top row, H-N the row under it, left to right; plain names for the firmware to give its
  own (as an FM-1: A-F FX SCL ENV LFO EDIT GLO, H-M HOME SAVE ARP SEQ PLAY REC, G and N OCT-/OCT+, say). Debounce
  them and the keys (about 5ms).
- **Keyboard**: 27 keys, F to G over two octaves. The names count groups of seven white keys from F, not octaves
  from C (C0 is the C above F0). Semitones from the lowest key: F0 0, Fs0 1, G0 2, Gs0 3, A0 4, As0 5, B0 6, C0 7,
  Cs0 8, D0 9, Ds0 10, E0 11, F1 12, Fs1 13, G1 14, Gs1 15, A1 16, As1 17, B1 18, C1 19, Cs1 20, D1 21, Ds1 22,
  E1 23, F2 24, Fs2 25, G2 26. The MIDI note is a base plus that (F3, 53, as the base gives F3-G5). The keys are on/off
  (no velocity): domes or carbon pills.

### MIDI (3.5mm TRS, type A)

- In (J4): tip = MIDI pin 5 (sink), ring = pin 4 (source), through 220R into an HCPL-060L optocoupler (3.3V), its
  output pulled up by 1k to PA10 (USART1 RX). Not inverted: idle high, start bit low. 31250 baud, 8N1.
- Out (J5): ring = pin 4 through 33R to 3.3V, tip = pin 5 through 10R from PA9 (USART1 TX, push-pull). Not inverted.
- Through (MIDI THRU) isn't in hardware: firmware can echo.

### Power

The screen board's 3.3V (its ME6217C33 regulator, shared with the ESP32) powers the host board through the I2C cable:
about 30mA, up to 80mA driving headphones loud. Nothing on the host board makes or switches power.
