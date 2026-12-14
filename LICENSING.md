# Licensing

Copyright (C) 2026 David Konsumer

| what | license |
|---|---|
| the hardware: [hw/](hw) and [case/](case), and the files to order it in [site/order/](site/order) | [CERN-OHL-S-2.0](hw/LICENSE) |
| everything else: the firmware ([fw/](fw)), the web page ([site/](site)) | [GPL-3.0-only](LICENSE) |

In short (the licenses are what counts): use it, change it, build it and sell it. If you pass on a changed version, or
things made from one, share your changes under the same license, and say where the source is:
https://github.com/konsumer/esp32s3synth

## Chip makers' code

The firmware is linked with the chip makers' own SDKs, and parts of those have terms that the GPL alone doesn't allow
for (WCH's is only for WCH's chips, and some of Espressif's radio code comes as binaries). So, as an additional
permission under section 7 of the GPL version 3: you may link or combine this firmware with WCH's CH32V SDK and with
Espressif's ESP-IDF (its binary libraries too), and convey the result. The GPL's terms go on applying to all of the
firmware except those SDKs.

## Other people's work

| part | from | license |
|---|---|---|
| the displays' start-up sequences in `fw/esp32/components/lcd/lcd.c` | [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) | FreeBSD (below) |
| `Jack_3.5mm_CUI_SJ1-3523N_Horizontal_Edge` and `MountingHole_3.2mm_M3_NoCourtyard` in `hw/lib/synth.pretty/` | [KiCad's libraries](https://gitlab.com/kicad/libraries/kicad-footprints), changed | [CC-BY-SA 4.0, with KiCad's exception](https://www.kicad.org/libraries/license/) |

Downloaded when the firmware is built, and in the built firmware:
[ESP-IDF](https://github.com/espressif/esp-idf) (Apache-2.0, with parts under other licenses), with Apache NimBLE
(Apache-2.0), and WCH's none-OS SDK (copyright Nanjing Qinheng Microelectronics, for use on its chips). The web page
loads [ESP Web Tools](https://github.com/esphome/esp-web-tools) (Apache-2.0).

### TFT_eSPI

```
Software License Agreement (FreeBSD License)

Copyright (c) 2026 Bodmer (https://github.com/Bodmer)

All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

The views and conclusions contained in the software and documentation are those
of the authors and should not be interpreted as representing official policies,
either expressed or implied, of the FreeBSD Project.
```
