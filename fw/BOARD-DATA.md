# The board's shared settings

Some settings belong to the board, not to a firmware: the touch panel's calibration, the Wi-Fi network, the board's
name. They're kept in one known place in flash, so each firmware finds them there instead of asking again. Make a
setting once (in any firmware that follows this), and the next firmware has it.

**Your firmware's own data goes elsewhere:** its own `nvs` partition, the SD card, or a partition of its own. Only
what's listed here goes in `board`, so firmwares never trip over each other's data.

## Where

An NVS partition (ESP-IDF's key-value store), labelled `board`, at 0xFF0000, 64KB: the end of the 16MB flash.
Put this line in your partition table, at this offset:

```
board,    data, nvs,     0xFF0000, 0x10000
```

Flashing a firmware writes only the start of the flash (bootloader, partition table, app), so the settings stay. They
go if the whole flash is erased: `esptool.py erase_flash`, Arduino's "Erase All Flash Before Sketch Upload", or a
partition table that puts something else at 0xFF0000 (some of Arduino's 16MB tables put a core dump there: take that
line out, or move it). To keep a copy first:

```sh
esptool.py --chip esp32s3 read_flash 0xFF0000 0x10000 board.bin     # and back: write_flash 0xFF0000 board.bin
```

## What's in it

| namespace | key | type | what |
|---|---|---|---|
| `touch` | `cal` | blob, 6 float32 (24 bytes) | a, b, c, d, e, f: screen x = a·rx + b·ry + c, y = d·rx + e·ry + f, from the FT6336's own reading (rx, ry: its registers 0x03-0x06, 12 bits each) |
| `touch` | `w`, `h` | u16 | the screen the calibration's for: 480 x 320 (4") or 320 x 240 (2.8"), landscape, the screen board's USB-C at the left |
| `wifi` | `ssid`, `pass` | string (32, 64 bytes at most) | the Wi-Fi network to join |
| `board` | `name` | string (32 bytes at most) | this board's name: a hostname, a Bluetooth or USB name |
| `bt` | | | kept for Bluetooth (see below) |

Turned another way? The calibration is for the landscape above. A firmware with the screen turned 180 degrees uses
x' = w-1-x, y' = h-1-y (a, b, d, e negated; c' = w-1-c, f' = h-1-f), as `touch.c` does; for portrait, swap x and y
the same way. Write it back the same, not turned.

Bluetooth: ESP-IDF's Bluetooth stacks keep their pairings in the firmware's own `nvs` partition, so for now each
firmware pairs on its own. `bt` is kept for when that's shared (a store backed by this partition).

Something more for the board, not your firmware (a setting every firmware would want)? Add it here, in a pull request,
so the next firmware knows of it.

## Using it

ESP-IDF (this repo's `boardcfg` component does all this):

```c
nvs_flash_init_partition("board");
nvs_handle_t h;
nvs_open_from_partition("board", "wifi", NVS_READONLY, &h);
char ssid[33];
size_t n = sizeof ssid;
nvs_get_str(h, "ssid", ssid, &n);
nvs_close(h);
```

Arduino (`Preferences`, with the partition's label):

```cpp
Preferences p;
p.begin("wifi", true, "board");
String ssid = p.getString("ssid"), pass = p.getString("pass");
p.end();
```

(Arduino builds need the `board` line in their partition table too: a custom `partitions.csv` beside the sketch.)

From a computer, on this firmware's console (`tools/devtool.py cmd ...`): `board` (everything in it), `wifi ssid pass`,
`name pico`, `touchcal run`.
