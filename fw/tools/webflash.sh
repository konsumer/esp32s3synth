#!/bin/sh
# The installer page's firmware (site/fw/), from the one image to flash (CI's esp32s3synth-esp32s3.bin):
#
#   fw/tools/webflash.sh esp32s3synth-esp32s3.bin v0.1 site/fw [url]
#
# The image is cut in two, around the firmware's own settings (nvs and phy_init, 0x9000 to 0x10000), so installing
# again keeps them; the board's settings (0xFF0000: fw/BOARD-DATA.md) are past the image's end. The url is what the
# page links the version to.
set -e
IMAGE=$1
VERSION=$2
OUT=$3
URL=$4

mkdir -p "$OUT"
cp "$IMAGE" "$OUT/esp32s3synth-esp32s3.bin"
head -c $((0x9000)) "$IMAGE" > "$OUT/boot.bin"
tail -c +$((0x10000 + 1)) "$IMAGE" > "$OUT/app.bin"

# new_install_prompt_erase: without it, the installer erases the whole flash, the board's settings too
jq -n --arg v "$VERSION" '{name: "esp32s3synth", version: $v, new_install_prompt_erase: true,
  new_install_improv_wait_time: 0, builds: [{chipFamily: "ESP32-S3", parts: [
  {path: "boot.bin", offset: 0}, {path: "app.bin", offset: 65536}]}]}' > "$OUT/manifest.json"
jq -n --arg v "$VERSION" --arg u "$URL" '{version: $v, url: $u}' > "$OUT/version.json"
