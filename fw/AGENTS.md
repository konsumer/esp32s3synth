# Working on the firmware (for LLM agents)

Build: `pio run -d ch32` first (the ESP32 firmware carries its binary), then `pio run -d esp32`. Flash the screen
board: `pio run -d esp32 -t upload`. C is formatted with `clang-format -i` (the repo's `.clang-format`).

To see and work a board on USB, use `tools/devtool.py` (pyserial), not a serial monitor:

- `tools/devtool.py log 8 --reset`: the boot log (restarts it)
- `tools/devtool.py cmd status`: the screen that's up, what's attached, the knobs, the last MIDI
- `tools/devtool.py shot /path/screen.png`: a screenshot, then read the PNG to look at it
- `tools/devtool.py cmd press|turn|tap|midi ...`: work it as a person would (`cmd help` lists everything)
- `tools/devtool.py run file`: a test script, one command a line (`sleep <ms>`, `shot <file>`)

`cmd` exits 1 if the command failed (its error on the last line). Log lines meanwhile go to stderr. Opening the
port leaves the board running; `--reset` or `cmd reboot` restarts it.

Leave the board as you found it: setup (the test screen) comes up until DONE is tapped; `cmd forget` brings it back.
A new feature can add its own commands with `devtools_cmd` (components/devtools/devtools.h), as main.c does.

The board's shared settings (touch calibration, Wi-Fi, name) are in the `board` partition at 0xFF0000
(BOARD-DATA.md): never erase the whole flash (`erase_flash`), and keep a firmware's own data out of it.
