# esp32s3synth host board

A cheap host PCB for a Freenove ESP32-S3 display board, the 2.8" FNK0104B or the 4" FNK0104S (the touch ones), for
FM-1 style synth firmware. The screen board sits on standoffs in the top-left corner (holes for both sizes, marked on
the silkscreen), and connects by three 1.25mm 4-pin cables.

Not the 3.5" FNK0104N: it's a different board inside (a QSPI panel, other pins), and its I/O port has only two GPIOs,
both strapping pins, which the codec's clocks would hold at reset.

![the host board, with a 4" screen board on it (KiCad's render, from build.sh)](render.png)

- the screen board in the top-left corner: its USB-C at the left edge, its SD card at the top
- 8 encoders with push (EC11, KNOB1-8), 14 buttons (A-N), and a 27-key keyboard (16 white, 11 black). Plain names, so
  a firmware can lay them out as an FM-1 (MASTER, SELECT, PRESETS, ALGORITHM, KNOB1-4; the 12 function buttons and
  OCT-/OCT+) or as anything else
- keys are bare ENIG contact pads (`lib/synth.pretty/KeyPad_6mm`): a 6mm metal snap dome, or a silicone keypad with
  carbon pills of 5mm or more. Each key's LED shines up beside its contact, under its cap: a clear silicone keypad
  (caps of 13mm or more) lights up
- a CH32V203C8T6 reads it all as an 8x9 diode matrix ([host/matrix.md](host/matrix.md)), and runs MIDI, USB host,
  the LEDs and sync out: it talks to the ESP32 over one wire (LINK), and the ESP32 programs it over that wire too (no
  programmer needed, blank chips included)
- ES8388 codec (I2S from and to the ESP32, set up over I2C): stereo headphone/line out and stereo line in, on 3.5mm
  jacks (the screen board's own mic and speaker stay as they are)
- MIDI in and out on 3.5mm TRS (type A)
- USB host: a type A port for USB-MIDI keyboards (and, later, disks), 5V out through a 0.5A PTC
- 49 RGB LEDs (SK6812MINI-E, WS2812-style, one chain): one by each knob, and one under each button's and key's cap
- sync out on a 3.5mm jack: clock pulses for Korg volcas, Pocket Operators and the like
- the LINK header (J11): the CH32V203's 8 spare pins, with 3.3V and GND, on 2.54mm holes below the screen board,
  for a header or wires: I2C, SPI, a UART, up to 6 analog inputs, PWM (CV outs) and GPIO, all driven from the ESP32
- every SMD part is on the back (the LEDs are reverse mount, shining up through holes): one-sided assembly, and nothing
  under the keypad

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
1.25mm 4-pin cables, pin 1 to pin 1. The ports' pins are from the boards' schematics (LCDwiki's ES3C28P and ES3C40P:
Freenove's FNK0104B and FNK0104S), the same on both:

| host | screen board port | pin 1 | pin 2 | pin 3 | pin 4 |
|---|---|---|---|---|---|
| J1 | I2C | 3.3V: powers this board | GND | IO15: SCL | IO16: SDA |
| J2 | I/O | IO2: LINK (the CH32V203's serial wire, and its BOOT0) | IO3: the CH32V203's NRST | IO14: I2S BCK | IO21: I2S LRCK |
| J3 | UART | 5V: the USB host port and the LEDs | GND | TXD0 (IO43): I2S data to the DAC | RXD0 (IO44): I2S data from the ADC |

TXD carries the ESP32's boot messages, so it's the codec's data in (not set up yet then, so silent).

Everything firmware needs (pins, addresses, the codec, the CH32V203 and its link, the key matrix, MIDI, USB, LEDs,
sync) is in [Firmware reference](#firmware-reference) below.

## Check before ordering

- your boards' ports and cables against the table above: the cables straight (pin 1 to pin 1), not crossed
- the CH32V203C8T6's pinout: checked against WCH's datasheet (CH32V203, V2.7: pin 42 PB6/USB2DM, 43 PB7/USB2DP, 44
  BOOT0, 20 PB2/BOOT1; its ROM bootloader on USART1 and USB)
- that the screen board's 3.3V regulator (an ME6217C33, shared with the ESP32) has room for this board: about 40mA, up
  to 90mA driving headphones loud
- the 5V: it's the screen board's USB-C 5V (through its UART port), so the USB host port and the LEDs work only on
  USB power (not on battery), and share that supply with the ESP32: use a charger of 1A or more for a USB keyboard
- the LEDs' holes: 49 small milled cut-outs (3.4 x 3.0mm), their pads 0.25mm from the edge (the footprint's)
- standoffs: the jacks and J1-J3 are under the screen board, so they need about 14mm
- on paper: print `host-1to1.pdf` at 100% (check: the board's 244mm wide), and lay the real parts on it: the screen
  board on its holes, an encoder, a jack, the USB port, the 1.25mm sockets, and the domes or keypad you'll use on the
  key pads
- the screen board's 5V: a meter on its UART port's pin 1 (to pin 2), on USB: about 5V
- order 2 or more assembled (PCBWay makes 5 bare boards anyway): one to experiment on, one to keep working
- ask PCBWay for the engineering review (DFM) before paying, and answer their questions about part substitutes

## Ordering (PCBWay)

`hw/build.sh` writes everything to `hw/host/out/`, and copies what's needed to order to [site/order/](../site/order) (no need
to build it: they're there, and on the [web page](https://konsumer.js.org/esp32s3synth/#buy)):

| file | for |
|---|---|
| `host-gerbers.zip` | the PCB (copper, mask, silkscreen, paste, outline, drills) |
| `host-bom.csv` | assembly: PCBWay's BOM columns, one line per part number |
| `host-pos.csv` | assembly: centroid/placement, both sides (SMD on the bottom, through-hole on the top) |
| `host-schematic.pdf` | the schematic: power, MCU, keys and encoders, audio, MIDI, the screen board's cables |
| `host-1to1.pdf` | the top at 1:1 (A4 landscape: print at 100%, the board is 244mm wide), to try the parts on |
| `drc.rpt` | KiCad's check (left: the jacks' noses past the edge, on purpose, and a couple of one-spoke ground pins) |

PCB options (anything not listed: the default):

- 2 layers, 244 x 118 mm, FR-4, 1.6 mm, 1 oz
- **surface finish: ENIG** (the key contacts are bare pads: HASL is too lumpy and tarnishes)
- min track/spacing 5/5 mil (0.127 mm: a few tracks between the MCU's pins), min hole 0.3 mm
- any solder mask color

Assembly: turnkey, SMD on the **bottom** side only, plus 17 through-hole parts on the top (8 encoders, 5 jacks, 3
cable connectors, the USB port). To save money, leave the through-hole parts off the order and solder them yourself
(they're big and easy). The CH32V203 comes blank: the ESP32's firmware programs it over the cable (see
[Programming the CH32V203](#programming-the-ch32v203)); the SWD pads (J7, not fitted) are a fallback for a WCH-LinkE.
The LINK header (J11: 2.54mm holes, not fitted, below the screen board) has the CH32V203's 8 spare pins for a
header or wires: 1 3.3V, 2 PB8 (SCL), 3 PB9 (SDA), 4 PA2 (TX), 5 PA3 (RX), 6 PA4 (NSS), 7 PA5 (SCK), 8 PA6 (MISO), 9
PA7 (MOSI), 10 GND. The ESP32 sets them up and uses them over LINK (see [The LINK header](#the-link-header-j11)).

Not on the board, to buy: 6mm metal snap domes (41) or a keypad, three 1.25mm 4-pin cables (straight), M3 standoffs. A case to print, and its caps for the domes: [case/](../case/README.md).

## Firmware reference

Everything needed to write firmware for this board: the ESP32-S3 side (on the screen board) and the CH32V203 side (on
this board). Sources: this board's generator (`gen.py`, the schematic in `host/out/host-schematic.pdf`), the screen
boards' schematics (LCDwiki's ES3C28P and ES3C40P pages: the same boards as Freenove's FNK0104B and FNK0104S), and the
ES8388 datasheet (Everest, rev 5.0). Facts checked on hardware are marked (checked).
The reference firmware that uses all this is in [fw/](../fw/README.md).

### The parts

```
 screen board (ESP32-S3 N16R8: 16MB flash, 8MB octal PSRAM)          this host board
 ┌───────────────────────────────┐   I2C port: 3.3V GND SCL SDA     ┌──────────────────────────────────────────┐
 │ display, touch, SD, RGB LED,  ├──────────────────────────────────┤ ES8388 codec (I2C 0x10, I2S master):     │
 │ ES8311 codec + speaker amp +  │                                  │   line in, headphone/line out, on its    │
 │ mic, battery charger, USB-C   │   I/O port: LINK NRST BCK LRCK   │   own 12.288MHz oscillator               │
 │                               ├──────────────────────────────────┤ CH32V203 (on LINK): 8x9 key matrix (8    │
 │                               │   UART port: 5V GND TXD0 RXD0    │   encoders, 14 buttons, 27 keys), MIDI   │
 │                               ├──────────────────────────────────┤   in/out, USB host, 49 LEDs, sync out,   │
 └───────────────────────────────┘                                  │   8 spare pins on the LINK header        │
                                                                    └──────────────────────────────────────────┘
```

The ESP32 runs the synth. On this board it talks to the ES8388 (on the screen board's I2C bus: set up once, then audio
over I2S) and to the CH32V203 (over LINK, a one-wire serial link: everything else). The ESP32 also starts the CH32V203
(its reset is the ESP32's IO3) and programs it. The board takes 3.3V from the screen board (I2C port pin 1: on USB or
battery) and 5V (UART port pin 1: on USB only) for the USB host port and the LEDs.

### ESP32-S3 pins

The 2.8" (FNK0104B) and the 4" (FNK0104S) are the same board apart from the display: the same pins for everything.

The host board's signals:

| signal | ESP32-S3 | direction (ESP32) |
|---|---|---|
| I2C SDA | IO16 | open drain (the screen board has the pull-ups) |
| I2C SCL | IO15 | open drain |
| LINK: the CH32V203's serial wire (and its BOOT0) | IO2 (UART TX and RX on the one pin: open drain, input on; 10k pull-up on this board) | both |
| the CH32V203's NRST (low: reset) | IO3 (open drain: drive low to reset, let go to run) | output |
| I2S BCK (from the codec) | IO14 | input |
| I2S LRCK / WS (from the codec) | IO21 | input |
| I2S data out (to the codec's DAC) | IO43 (TXD0) | output |
| I2S data in (from the codec's ADC) | IO44 (RXD0) | input |

The screen board's own (don't reuse them for anything else):

| what | pins |
|---|---|
| display | SPI: CS IO10, DC IO46, SCK IO12, MOSI IO11, MISO IO13, backlight IO45 (high: on). 2.8": ILI9341, 320x240; 4": ST7796, 480x320 |
| touch | FT6336, I2C 0x38 (the shared bus), reset IO18, interrupt IO17 |
| SD card (4-bit SD_MMC) | CLK IO38, CMD IO40, D0 IO39, D1 IO41, D2 IO48, D3 IO47 |
| ES8311 codec (mono: its speaker and mic), I2C 0x18 | MCLK IO4, BCK IO5, LRCK IO7, data to its DAC IO8, data from its ADC (mic) IO6 |
| speaker amp enable | IO1 (low: on; pulled up, so off by default) |
| RGB LED (WS2812) | IO42 |
| battery voltage | IO9 (ADC, through a 1:2 divider) |
| BOOT button | IO0 |
| USB-C | native USB (IO19, IO20): flashing, USB serial, USB MIDI device or host |

I2C bus scan of a 4" board with nothing attached (checked, `fw/probe`): 0x18 (ES8311) and 0x38 (FT6336; it doesn't
always answer when it's idle, so retry). With this board attached, add 0x10 (ES8388): the CH32V203 isn't on I2C.

### Rules and traps on the ESP32 side

- **UART0 (IO43/IO44) is the codec's data, not a serial port.** Keep the console on USB (Arduino:
  `ARDUINO_USB_CDC_ON_BOOT=1`; ESP-IDF: the console on USB-Serial-JTAG) and never start UART0. The ROM's boot messages
  still go out on IO43 at reset: they reach the codec's data input before it's set up, so they're silent.
- **Two I2S ports:** I2S0 for the screen board's ES8311 (if used), I2S1 for this board's ES8388. The ES8388 is the
  **master**: set the ESP32's port up as an I2S **slave**, Philips I2S format, 16 or 32-bit slots, 48kHz, stereo. Its
  clock is the oscillator's, not the ESP32's: the two codecs aren't in step (don't mix one's input into the other's
  output without resampling, or use only one).
- **The CH32V203 doesn't run until the ESP32 starts it.** At power-up LINK is pulled high, so the CH32V203 sits in
  its ROM bootloader; the ESP32's firmware has to reset it into its app (below) every time it boots.
- **LINK is one wire, both ways:** the ESP32's UART TX and RX on IO2, TX open drain. It hears its own bytes: drop them.
- The host board's signals avoid the strapping pins that matter (IO0, IO45, IO46), so it can't upset the ESP32's
  boot, even with the codec running through a reset. IO3 (NRST) is a strapping pin only once the JTAG-select eFuse is
  burned (it isn't, by default).
- The ES8311 and the touch panel share the I2C bus: 400kHz is fine for all of them.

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

RISC-V (QingKe V4B), up to 144MHz, 64KB flash, 20KB RAM, LQFP-48 (the STM32F103C8's pinout). Pins from WCH's datasheet
(CH32V203, V2.7). An 8MHz crystal (Y1): run it at 144MHz from the PLL (USB needs the PLL at 144, 96 or 48MHz, and its
internal oscillator isn't accurate enough for USB).

| pin | port | use |
|---|---|---|
| 25-28, 18, 19, 39, 40 | PB12-PB15, PB0, PB1, PB3, PB4 | matrix rows R0-R7 (in that order): inputs with internal pull-ups |
| 10, 11, 29, 32, 33, 38, 2, 3, 4 | PA0, PA1, PA8, PA11, PA12, PA15, PC13, PC14, PC15 | matrix columns C0-C8 (in that order): open drain, one low at a time (PC13-15 are weak, 3mA: plenty, the columns only sink the rows' pull-ups) |
| 30 | PA9 | USART1 TX, through 1k to LINK |
| 31 | PA10 | USART1 RX: LINK |
| 44 | BOOT0 | LINK (10k up): high when NRST lets go, the ROM bootloader; low, the app |
| 20 | PB2 | sync out, through 1k to the SYNC OUT jack's tip; BOOT1 too: its 10k to GND holds it low at reset (as the ROM bootloader needs), then the app drives it |
| 7 | NRST | from the ESP32's IO3; 100nF to GND |
| 21, 22 | PB10, PB11 | USART3 TX, RX: MIDI out, MIDI in. 31250 baud, 8N1, not inverted |
| 42, 43 | PB6, PB7 | USBFS ("USB2" in WCH's docs) DM, DP: the USB host port (J9) |
| 41 | PB5 | the LED chain's data (through a 74AHCT1G125 to 5V levels): SPI1's MOSI (remapped) or a timer with DMA |
| 5, 6 | PD0, PD1 | the 8MHz crystal (OSC_IN, OSC_OUT) |
| 34, 37 | PA13, PA14 | SWDIO, SWCLK: J7 (pads, not fitted): 1 3.3V, 2 SWDIO, 3 SWCLK, 4 GND. A fallback |
| 45, 46 | PB8, PB9 | spare: LINK header pins 2, 3. I2C1 (remapped: SCL, SDA), TIM4_CH3/CH4, 5V tolerant |
| 12, 13 | PA2, PA3 | spare: LINK header pins 4, 5. USART2 TX, RX; TIM2_CH3/CH4; ADC 2, 3 |
| 14-17 | PA4-PA7 | spare: LINK header pins 6-9. SPI1 NSS, SCK, MISO, MOSI; ADC 4-7 |

Building: PlatformIO, `platform = https://github.com/Community-PIO-CH32V/platform-ch32v.git`, `board =
genericCH32V203C8T6`, `framework = noneos-sdk` (WCH's SDK). Its examples (github.com/openwch/ch32v20x, `EVT/EXAM`) cover
the parts used here: USART, SPI or TIM with DMA (the LEDs), TIM (sync), USBFS host (`USB/USBFS/HOST_*`).

#### LINK: the ESP32 and the CH32V203

One wire: UART 8N1, idle high. 1,000,000 baud for the app (115200 for the ROM bootloader). Each end hears what it sends
(the ESP32's TX is open drain, the CH32V203's goes through 1k): it drops its own bytes. The ESP32 asks, the CH32V203
answers within 1ms, and never talks first.

A frame, either way: a start byte (0xA5 asked, 0x5A answered), the command, the data's length (0-250), the data, then
a CRC-8 (polynomial 0x07, start 0) of the command, length and data. An answer has the command it answers. No answer
in 2ms, or a bad CRC: ask again.

| command | asked with | answered with |
|---|---|---|
| 0x01 HELLO | nothing | 0x53, the protocol's version (1), the firmware's version (2 bytes, little-endian) |
| 0x02 POLL | a sequence number | the 8 knobs' turns since the last POLL (int8 each, detents, + clockwise), then up to 32 events (2 bytes each: a kind, its data). A new sequence number means the last answer arrived (its events are dropped); the same one again gets the same answer |
| 0x03 MIDI OUT | bytes for MIDI OUT | room left in its buffer (bytes, up to 255) |
| 0x04 USB MIDI OUT | MIDI bytes for the USB device | room left |
| 0x05 LEDS | the first LED's number, then R G B for it and the next ones | nothing: shown at once |
| 0x06 SYNC | 0: stop; 1, width (ms): one pulse now; 2, BPM x 10 (2 bytes), pulses per quarter note, width (ms): a clock, until stopped | nothing |
| 0x07 SET | a setting, its value: 1 encoder steps per detent (1, 2: the default, or 4); 2 the LEDs' brightness limit (0-255); 3 MIDI thru (1: MIDI IN echoed to MIDI OUT) | nothing |
| 0x08 STATE | nothing | 7 bytes: the switches down now (switch id's bit id % 8 of byte id / 8) |
| 0x09 PINS | nothing | for each spare pin (0-7: the LINK header's pins 2-9): its port ('A'-'D'), its number, what it can do (bits: 1 input, 2 output, 4 PWM, 8 ADC, 16 I2C, 32 SPI, 64 UART, 128 5V tolerant) |
| 0x0A PIN MODE | a spare pin, a mode: 0 input, 1 input pulled up, 2 input pulled down, 3 output, 4 open drain output, 5 PWM, 6 analog | nothing (no answer: the pin can't) |
| 0x0B PIN WRITE | a spare pin, its level (0/1), or its duty (0-255) as PWM | nothing |
| 0x0C PIN READ | nothing | the spare pins' levels (pin's bit pin) |
| 0x0D ANALOG READ | nothing | each spare pin's ADC reading, 0-4095 for 0-3.3V (2 bytes, little-endian; 0 unless it's analog) |
| 0x0E I2C CONFIG | speed (x 100kHz, 1-4), or 0 for off | nothing. PB8 SCL, PB9 SDA (add 4.7k pull-ups to 3.3V) |
| 0x0F I2C | a 7-bit address, bytes to read (0-32), then bytes to write (0-32): written, then read after a repeated start | a status (0 done, 1 no device, 2 a byte NACKed, 3 timed out), then the bytes read |
| 0x10 SPI CONFIG | mode (0-3), clock (72MHz >> (1 + this): 0-7), PA4 as CS (0/1); or 0xFF for off | nothing. PA5 SCK, PA6 MISO, PA7 MOSI |
| 0x11 SPI | bytes to send (up to 128) | as many read back |
| 0x12 UART CONFIG | baud (3 bytes, little-endian), or 0 for off | nothing. PA2 TX, PA3 RX, 8N1 |
| 0x13 UART OUT | bytes to send | room left (bytes, up to 255) |

Events: 1 a switch down (its id), 2 a switch up (its id), 3 a byte from MIDI IN, 4 a byte from the USB device (its MIDI
stream, the USB-MIDI packets unpacked), 5 USB (1: a MIDI device attached, 2: something else attached, 0: detached), 6 a
spare pin set as an input changed (its number, + 0x80 if it's high now: read every 1ms, not debounced), 7 a byte from
the spare UART. Switch ids: 0-7 the knobs' pushes (KNOB1-8), 8-21 buttons A-N, 22-48 the keys (22 + the semitones from
the lowest key, F). The LEDs are numbered the same way: 0-7 by KNOB1-8, 8-21 by A-N, 22-48 by the keys.

The spare pins' commands work like Firmata: the ESP32 decides what each pin is, so the CH32V203's firmware doesn't
change when a board adds a switch, an LED or a CV out. What needs the CH32V203's own timing (the matrix, MIDI, USB,
the LEDs, sync) is built in. Commands from 0x40 up are free for a firmware's own.

(`fw/common/hostproto.h` has these numbers for both firmwares.)

#### Programming the CH32V203

The ESP32 does it through LINK and NRST, with the CH32V203's ROM bootloader (its USART1, 115200 8N1: the WCH ISP
protocol), so no programmer is needed, even for a blank chip from assembly. The ESP32's firmware carries the
CH32V203's: at every boot it starts it, asks HELLO, and programs it if there's no answer or the version differs.

- **Start the app:** hold LINK low, NRST low for 1ms, let NRST go, keep LINK low 20ms (BOOT0 is read as it leaves
  reset), let LINK go. HELLO after about 50ms (the crystal and the PLL).
- **Start the bootloader:** leave LINK high (its pull-up), NRST low for 1ms, let it go, wait 20ms.
- **The WCH ISP protocol** (serial): a frame to the chip is 0x57 0xAB, a command, a 2-byte little-endian length, the
  data, a checksum (the 8-bit sum of the bytes after 0x57 0xAB); its answers start 0x55 0xAA. Commands: 0xA1 identify,
  0xA7 read its configuration (its unique ID), 0xA3 set the key, 0xA4 erase, 0xA5 program, 0xA6 verify, 0xA2 end (and
  reset). The data written is XORed with an 8-byte key made from the chip's ID and its unique ID. This is from the
  open tools that speak it, not WCH (who don't document it): check the details against `wchisp`
  (github.com/ch32-rs/wchisp) or `wch-isp` (github.com/COKPOWEHEU/wch-isp), both GPL-2.0, before relying on them.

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
  cycle or half a cycle per detent): make it a setting. The BOM's Alps EC11E18244A5 is half a cycle (18 pulses, 36
  detents).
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
  output pulled up by 1k to PB11 (USART3 RX). Not inverted: idle high, start bit low. 31250 baud, 8N1.
- Out (J5): ring = pin 4 through 33R to 3.3V, tip = pin 5 through 10R from PB10 (USART3 TX, push-pull). Not inverted.
- Through (MIDI THRU) isn't in hardware: the CH32V203 can echo (LINK's SET 3).

### USB host (J9, type A)

The CH32V203's USBFS (PB6 DM, PB7 DP) as a host: its host mode has the pull-downs inside, so the lines go straight to
the port. VBUS is the screen board's 5V through a 0.5A PTC (F1) and 47uF. A USB-MIDI device (USB Audio class,
MIDI Streaming subclass: bulk endpoints of 4-byte packets, the first byte's low nibble the code index) is what the
first firmware handles; a hub, or a disk (WCH has a FAT library for its USB host, closed source), later. 5V is there
only while the screen board is on USB power.

### LEDs

49 SK6812MINI-Es (WS2812 timing: 800kHz, GRB, 24 bits each, a reset of 80us or more) in one chain on 5V, from PB5
through a 74AHCT1G125 (5V levels) and 33R. Their order is the switch ids': 0-7 by KNOB1-8 (each one in the gap right
of its knob), 8-21 under buttons A-N, 22-48 under the keys. They're reverse mount: under the board, shining up through
a hole (3.4 x 3.0mm) beside each key's contact, 4.9mm from its middle (as close as the contact's ring allows): above
the top row of buttons' contacts and the black keys', below the bottom row's and the white keys'. Under a clear or
translucent silicone keypad that's under each key's cap (caps of 13mm or more cover the hole); with metal domes it
shows beside the dome. At full white they'd take 2.9A: keep them dim (an average of
about 5mA each, 250mA for all of them); LINK's SET 2 caps the brightness. Like the USB port, they need the screen
board's USB power.

### Sync out (J10, 3.5mm)

A 3.3V pulse on the tip (sleeve ground), from PB2 through 1k (PB2 is BOOT1 too: its 10k down holds it low at reset).
Korg's volcas and Teenage Engineering's Pocket Operators take 2 pulses per quarter note (a pulse of about 15ms is safe):
make the rate a setting.

### The LINK header (J11)

The CH32V203's spare pins on 2.54mm holes (not fitted), below the screen board: solder a header or wires. Pin 1 is
the square pad, at the left; each pin's job is printed above it. The key matrix is on the pins with nothing else
useful on them, so these keep the chip's I2C, SPI, a UART and its ADC. It's named for what drives it: the firmware's
`link_*` functions, over LINK (the one wire to the ESP32).

| pin | | can be |
|---|---|---|
| 1 | 3.3V | the screen board's regulator: keep what's added small (tens of mA) |
| 2, 3 | PB8, PB9 | I2C SCL, SDA (add 4.7k pull-ups to 3.3V); PWM, 8-bit at 562kHz (through an RC filter: a CV out); GPIO. 5V tolerant |
| 4, 5 | PA2, PA3 | a UART's TX, RX; PWM at 1kHz (LEDs); ADC inputs; GPIO |
| 6-9 | PA4-PA7 | SPI's NSS (CS), SCK, MISO, MOSI; ADC inputs; GPIO |
| 10 | GND | |

The ESP32 drives them over LINK, Firmata-style (see LINK's table above: PINS, PIN MODE, PIN WRITE, PIN READ, ANALOG
READ, I2C, SPI and UART, and events when an input changes or a UART byte comes in), so the CH32V203's firmware needn't
change for them: a sensor, a small display, a second MIDI port, CV outs or analog pedals are all the ESP32's code.
Every pin can be a GPIO (in: floating, pulled up or down; out: push-pull or open drain). Analog inputs are 0-3.3V
only (not 5V tolerant: PA2-PA7). I2C and SPI transfers are done while the ESP32 waits for the answer: keep them short
(32 bytes of I2C, 128 of SPI at a time). The reference firmware's demo makes PB8 a CV out following the cutoff knob,
and the rest inputs.

### Power

- 3.3V: the screen board's regulator (an ME6217C33, shared with the ESP32), through the I2C cable: the CH32V203, the
  codec, the MIDI in. About 40mA, up to 90mA driving headphones loud. There on USB or battery.
- 5V: the screen board's USB-C 5V, through its UART port's switch (pin 1): the USB host port (up to 0.5A) and the
  LEDs. Not on battery. It all comes through the screen board's USB-C: with a USB keyboard and the LEDs, use a supply
  of 1A or more.
- Nothing on the host board makes power.
