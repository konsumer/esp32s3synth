# Firmware

A reference firmware for the board: small, plain C, no libraries beyond ESP-IDF and WCH's SDK. Each feature is a
component of its own. A synth firmware can take the ones it needs and drop the rest. Most of the room is left for
the instrument itself: the demo takes about 735KB of the ESP32-S3's 16MB flash and 28KB of its static RAM (about
250KB and 8KB of those, and 70KB more of internal RAM once it's running, are Bluetooth's), and the CH32V203's
firmware 14KB of its 64KB.

| folder | what |
|---|---|
| [esp32/](esp32) | the ESP32-S3 (screen board): ESP-IDF, through PlatformIO. Components in `esp32/components/`, the demo in `esp32/main/` |
| [ch32/](ch32) | the host board's CH32V203: the key matrix, LINK, MIDI, USB host, the LEDs, sync out. WCH's none-OS SDK, through PlatformIO |
| [tools/](tools) | `devtool.py`: the firmware's console from a computer: its log, commands, screenshots (for people, scripts and LLM agents) |
| [common/](common) | `hostproto.h`: LINK, the protocol between the two (both firmwares include it) |
| [probe/](probe) | an I2C scan for the screen board (Arduino): a first check of the boards and cables |

The hardware side of all this (pins, addresses, the codec's registers, the matrix, LINK's frames) is in
[hw/README.md's firmware reference](../hw/README.md#firmware-reference).

## Installing

No tools needed: CI builds both firmwares on every change (GitHub Actions, `.github/workflows/firmware.yml`). Take
`esp32s3synth-esp32s3.bin` from a [release](https://github.com/konsumer/esp32s3synth/releases) (or a run's `firmware` artifact, in the Actions tab):
one image, with the CH32V203's firmware inside it. Then flash it to the screen board over its USB-C, at 0x0:

- the easy way, in Chrome or Edge: the [web page](https://konsumer.js.org/esp32s3synth/#flash)'s Install button (the latest release,
  or `main`'s newest build until there is one)
- another file, in a browser: [esptool-js](https://espressif.github.io/esptool-js/), Connect, flash address 0x0,
  the file, Program
- or: `esptool.py --chip esp32s3 write_flash 0x0 esp32s3synth-esp32s3.bin`

Don't erase the whole flash first: the board's shared settings (its touch calibration, Wi-Fi, name:
[BOARD-DATA.md](BOARD-DATA.md)) are at its end, and stay through any firmware that keeps them. (If it won't connect: hold BOOT while plugging it in.) On its first start it sets the host board up: it programs the
CH32V203 (a progress bar, a few seconds), then shows the test screen (below). `esp32s3synth-ch32v203.bin` is the
CH32V203's firmware alone, for a WCH-LinkE on J7 if programming over the cable ever fails.

A tag (`git tag v0.1 && git push --tags`) makes a release with both files.

## Building

[PlatformIO](https://platformio.org/) (its CLI, or its VS Code extension). The CH32V203's firmware is built first:
the ESP32's carries it, and flashes it into the CH32V203 over LINK when it starts and finds it blank or older (no
programmer needed).

```sh
pio pkg install -g -p https://github.com/Community-PIO-CH32V/platform-ch32v.git   # once: the CH32V platform

cd fw/ch32 && pio run                   # the CH32V203's firmware (.pio/build/ch32v203/firmware.bin)
cd ../esp32 && pio run -t upload -t monitor   # the ESP32's, with it inside, over the screen board's USB-C
```

If the ESP32 was built before the CH32V203's firmware existed, it warns ("no ... firmware.bin") and can't flash the
CH32V203: build `fw/ch32`, then `pio run -t clean` and build `fw/esp32` again. Change `LINK_FW_VERSION` in
`common/hostproto.h` when the CH32V203's firmware changes, so boards that have the old one get the new one.

`esp32/sdkconfig.synth` is made from `sdkconfig.defaults` the first time it's built, and then kept: delete it after
`sdkconfig.defaults` changes (a pull that adds Bluetooth, say), or the build goes on with the old settings.

On macOS, if the CH32V's compiler stops with "internal compiler error: Abort trap: 6" and a `libzstd.1.dylib` "not
valid for use in process" message, macOS is refusing its toolchain's own library. Re-sign the toolchain locally
(ad hoc), once:

```sh
for f in $(find ~/.platformio/packages/toolchain-riscv -type f -perm -u+x); do
  codesign -dv "$f" 2>&1 | grep -q 'flags=0x10000(runtime)' && codesign --force -s - "$f"
done
```

## The ESP32 side's components

Each one is a folder in `esp32/components/`, with a header that says how to use it. Leave one out by deleting it
from `main/CMakeLists.txt`'s `REQUIRES` (and the code that uses it).

| component | what | needs |
|---|---|---|
| `board` | every pin and I2C address (`board.h`) | |
| `lcd` | the display: ILI9341 (2.8") or ST7796 (4"), found by its ID, landscape, SPI at 40MHz with DMA | board |
| `gfx` | drawing into a surface in memory: pixels, lines, rectangles, circles, rounded boxes, sprites, a 5x7 font (any scale), printf; sends only what changed | (nothing) |
| `touch` | the FT6336 touch panel: 2 fingers at once (each with its id while it stays down), calibrated by 5 targets (near each corner and the middle, a least-squares fit: any turn or mirror, a stray tap averaged out), kept in the board's shared settings | board |
| `es8311` | the screen board's codec: its speaker (and amp) and mic | board |
| `es8388` | the host board's codec: line in and headphone/line out | board |
| `audio` | I2S in and out of both codecs, 48kHz stereo 16-bit, in 64-frame blocks to a callback (one task each: they're on separate clocks) | board |
| `link` | the CH32V203 over LINK: switches, knobs, MIDI IN/OUT, USB-MIDI, LEDs, sync, settings, the spare pins (Firmata-style); and flashing it (`ch32_flash`, its ROM bootloader) | board, common |
| `midi` | MIDI bytes to messages (running status, real time, SysEx skipped) and back: no transport | (nothing) |
| `blemidi` | MIDI over Bluetooth LE, in and out: the board's a BLE-MIDI device (NimBLE, on core 0: the `CONFIG_BT_` lines in `sdkconfig.defaults`). Not used, it and NimBLE aren't linked in; delete its folder too if you take those lines out | (nothing) |
| `synth` | an 8-voice synth: sine/triangle/saw/square (band-limited), ADSR, a resonant low-pass | (nothing) |
| `rgb` | the screen board's RGB LED (RMT) | board |
| `battery` | the battery's voltage and a rough charge | board |
| `sdcard` | the SD card (4-bit), mounted as FAT at `/sd` | board |
| `boardcfg` | the board's shared settings (touch calibration, Wi-Fi, its name), in flash every firmware can find: [BOARD-DATA.md](BOARD-DATA.md) | (nothing) |
| `devtools` | a console on the USB-C (where the log goes): commands in, answers out; screenshots, log levels; the app adds its own | (nothing) |

`gfx`, `midi` and `synth` are plain C with no ESP-IDF in them: they can be tested, or used, on a computer.

## Looking inside: the console and devtool.py

The screen board's USB-C carries the log and a console (`devtools`). `tools/devtool.py` drives it from a computer, so
a person, a script or an LLM agent can see what it's doing and work it without hands (`pip install pyserial`):

```sh
tools/devtool.py log 10 --reset      # the log from the start (--reset restarts it), for 10s
tools/devtool.py cmd help            # every command
tools/devtool.py cmd status          # which screen is up, the board's parts, the knobs, the last MIDI
tools/devtool.py shot screen.png     # a screenshot
tools/devtool.py cmd press key5      # press the 6th key (k1-k8: a knob's push, A-N: a button), 150ms
tools/devtool.py cmd turn 1 -5       # turn knob 1 five detents left
tools/devtool.py cmd tap 457 9       # touch the screen there
tools/devtool.py cmd touch2 60 290 300 290 1000  # two fingers at once, for 1s
tools/devtool.py cmd board            # the board's shared settings (BOARD-DATA.md); wifi ssid pass, name pico to set them
tools/devtool.py cmd touchcal run      # calibrate the touch panel again (5 targets, on screen)
tools/devtool.py cmd fingers         # the fingers on it now (a real hand's too), and what each is on
tools/devtool.py cmd midi 90 3c 64   # as if a note came in at MIDI IN
tools/devtool.py cmd link 01         # any LINK command to the CH32V203 (hex): its answer
tools/devtool.py run test.txt        # commands from a file (sleep <ms>, shot <file>); stops at the first failure
```

Presses, turns, taps and MIDI go in where the real ones do (`link_inject`, `touch_inject`), so they work on the
screen board alone, without a host board. Opening the port doesn't reset the board. More: `log * debug`, `heap`,
`version`, `reboot`, `gpio <pin> [0|1]`, `i2c <addr> <reg> [value]`, `audio` (each codec's blocks and peaks, the
ES8311's registers), `setup` (the setup & test screen), `forget` (setup again at the next start).

The protocol, for other tools: a command is a line; its answer is lines starting `=`, ending `=OK` or `=ERR why`;
log lines never start with `=`. `devtools_cmd` adds a command (see main.c's).
[AGENTS.md](AGENTS.md) is the short version for LLM agents.

## Setup and test (`esp32/main/setup.c`)

What a new board needs once, and a check of every part of it:

- at start, if the CH32V203 is blank or has an older firmware (`LINK_FW_VERSION`), it's programmed over the cable,
  with a progress bar; if that fails, why, and TRY AGAIN or SKIP
- the first time (and from SETUP, top right of the demo), the test screen:
  - status: the screen, touch (CAL: calibrate again), the host board's codec, the CH32V203's firmware (FLASH: again),
    the SD card, the battery, what's on the USB host port
  - every control: a knob passes when it's turned both ways and pushed, a button or key when it's pressed. On screen
    and on its LED: red to do, yellow half done (a knob), green done, white while held (so the LEDs' order is checked
    too). LEDS cycles them all white, red, green, blue
  - audio: a 440Hz tone on the speaker, the left output, the right output; the line in's and the mic's levels
  - MIDI: LOOP sends a note out of MIDI OUT and waits for it at MIDI IN (with a cable from one to the other)
  - the LINK header: each pin's level (pulled up)
  - DONE: on to the demo (and it won't come up by itself again)

## The demo (`esp32/main`)

It uses every part of the board. The screen shows the board's 8 knobs, 14 buttons and 27 keys as they're laid
out. Each one lights up on screen, and its LED on the board, while it's used:

- the keys (on the board, on the screen, from MIDI IN, a USB-MIDI keyboard or Bluetooth) play the synth. Its sound comes out of
  the host board's audio out, or the screen board's speaker without a host board. The board's keys go to MIDI OUT
  and the USB device too, and over Bluetooth. On the screen, two fingers play two keys at once, and a finger slides from key to key
- Bluetooth LE MIDI: once the demo's up, the board is `esp32s3synth` (or its name: `devtool.py cmd name`) to phones,
  tablets and computers, one at a time, with no pairing: anyone in range can connect. On a Mac: Audio MIDI Setup, the
  MIDI Studio, Bluetooth; on an iPhone or iPad, a music app's Bluetooth MIDI page. The board doesn't connect to
  Bluetooth keyboards itself (they're devices too). Notes it holds stop if the connection's lost
- the screen's drawn on a task of its own, and only what changed is sent, so touches and the board are read every
  few ms; buttons take a touch a little outside them (fingers are bigger than buttons), and to the screen's edge
- knobs: 1 cutoff, 2 resonance, 3 attack, 4 decay, 5 sustain, 6 release, 7 volume, 8 tempo (sync out). Push one to
  reset it. Each knob's LED shows its value as a color
- buttons: A/B octave down/up, C the next wave, D monitor the line in (to the output), E sync out on/off (2 pulses
  a quarter note), F all notes off
- the screen: the line in's and the mic's levels, the last MIDI messages, the waves and toggles to tap, and the
  status line (screen, host board, the CH32V203's firmware, SD card, battery)
- the LINK header: PB8 is a CV out (PWM) following the cutoff knob; the other spare pins are inputs (pulled up), their
  changes shown with the MIDI messages
- the touch panel is calibrated the first time (5 crosses), or when BOOT is held at start

## The CH32V203 side (`ch32/src`)

| file | what |
|---|---|
| `main.c` | clocks (the 8MHz crystal, 144MHz), then each part's start, then the main loop (LEDs, USB) |
| `matrix.c` | the 8x9 matrix, scanned every 1ms (TIM2): switches debounced (5ms), encoders decoded (2 steps a detent, or LINK_SET_STEPS) |
| `link.c` | LINK: USART1 at 1Mbaud, frames taken in by interrupt and answered by DMA |
| `events.c` | the queue of switch, MIDI and USB events waiting for the ESP32's next poll |
| `midi.c` | MIDI IN and OUT on USART3 (31250), with thru |
| `usbh.c` | the USB host port: one USB-MIDI device (no hubs), its bulk endpoints polled |
| `leds.c` | the 49 LEDs: TIM3 PWM with DMA on PB5, brightness limited to a quarter unless set (LINK_SET_BRIGHTNESS) |
| `sync.c` | sync out pulses on PB2 |
| `pins.c` | the spare pins (the LINK header), Firmata-style: GPIO, PWM, the ADC, I2C, SPI and a UART, all set up and used from the ESP32 |

### One CH32V203 firmware for every use

Like [Firmata](https://github.com/firmata/protocol), the CH32V203 does what the ESP32 asks, so a synth firmware
shouldn't need a CH32V203 firmware of its own. What needs the CH32V203's own timing is built in: the matrix and
encoders, MIDI, the USB host, the LEDs, sync. Everything else is a command: the LINK header's spare pins are set up and
used from the ESP32 (`link_pin_mode`, `link_pin_write`, `link_pin_read`, `link_pins`, and `LINK_PIN` events when an
input changes), and their peripherals too: I2C on PB8/PB9 (`link_i2c`), SPI on PA4-PA7 (`link_spi`), a UART on PA2/PA3
(`link_uart_out`, and `LINK_UART_IN` events), analog inputs on PA2-PA7 (`link_analog_read`), PWM on PB8/PB9 (8-bit at
562kHz: a CV out through an RC filter) and PA2/PA3 (1kHz), and GPIO on all of them.

When something does need the CH32V203 (a new built-in job), add it there with a LINK command from 0x40 up, and raise
`LINK_FW_VERSION`: the ESP32 then updates the CH32V203 itself on its next start.

## Not checked on hardware yet

Written before the host board exists, from datasheets and reference manuals; the screen board's parts are the
likeliest to work first. To check:

- the CH32V203's ROM bootloader over LINK (`link/ch32isp.c`): the protocol is WCH's serial ISP, as the open tools
  (wchisp, wch-isp) speak it; its key and the CH32V203's chip ID most of all. If it fails, a WCH-LinkE on J7
  flashes `fw/ch32` (`pio run -t upload`)
- the USB host (`ch32/src/usbh.c`): enumeration and the bulk transfers, with real USB-MIDI keyboards
- the ES8388's register settings, and I2S as its slave (BCK 64fs)
- the LED timing (SK6812: 0.33us and 0.67us high in 1.25us)
- the ES8311's settings are Espressif's, for MCLK 256fs
