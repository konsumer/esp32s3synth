# Generate the host board (hw/host/host.kicad_pcb): parts placed and connected by net, not yet routed (route.py).
# Run with KiCad's own Python: hw/build.sh
#
# The host board carries a Freenove ESP32-S3 display board (2.8" FNK0104B or 4" FNK0104S: the touch ones) on standoffs,
# and everything a FM-1 style synth needs around it:
#
#   8 encoders (with push) and 41 keys/buttons, read by a CH32V203 as an 8x9 diode matrix, on I2C (screen's I2C port)
#   ES8388 codec (I2S on the screen's I/O and UART ports, set up over I2C): 3.5mm headphone/line out and line in
#   MIDI in and out on 3.5mm TRS (type A), on the CH32V203's UART (to the ESP32 over I2C)
#
# Origin top-left, y down, mm. Top (F) side: key contacts, encoders, jacks, cable connectors. Every SMD part is on the
# back (B), so a rubber keypad or dome sheet lies flat on the front, and assembly is one-sided.

import csv
import json
import math
import os
import uuid
import pcbnew
import symlib
from pcbnew import VECTOR2I

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'host', 'host.kicad_pcb')
KLIB = '/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints/'
LIB = os.path.join(HERE, 'lib', 'synth.pretty')

W, H = 244, 118  # the board
MODELS = '${KIPRJMOD}/../lib/synth.3dshapes/'  # models.py's
# The screen board sits in the top-left corner, face up, its USB-C end on the left: its USB-C at the board's left
# edge, its SD card at the top. Both sizes share the corner (SCREEN_AT) and its top-left hole. Each: its size, its
# holes (3.2mm, from its corner) and how far it's moved from SCREEN_AT. From fm1buddy's case (LCDwiki's drawings).
# (Not the 3.5" FNK0104N: a different board, with only two GPIOs on its I/O port, both strapping pins.)
SCREEN_AT = (1, 1)
SCREENS = {
  '2.8': ((86, 50), [(4, 4), (82, 4), (4, 46), (82, 46)], (0, 0)),
  '4': ((112.21, 61.04), [(4, 4), (108.21, 4), (4, 57.04), (108.21, 57.04)], (0, 0)),
}
SCREEN_HOLES = [(SCREEN_AT[0] + m[0] + hx, SCREEN_AT[1] + m[1] + hy) for _, hs, m in SCREENS.values() for hx, hy in hs]
SX, SY = SCREEN_AT[0] + 112.21 / 2, SCREEN_AT[1] + 61.04 / 2  # the 4"'s center


def mm(v):
  return pcbnew.FromMM(v)


def pt(x, y):
  return VECTOR2I(mm(x), mm(y))


board = pcbnew.NewBoard(OUT)
nets = {}


def net(name):
  if name not in nets:
    n = pcbnew.NETINFO_ITEM(board, name)
    board.Add(n)
    nets[name] = n
  return nets[name]


# What to order. Each: description, manufacturer, part number. Resistors and capacitors are any maker's equivalent
# (Yageo and Samsung's numbers given). By footprint first (connectors and encoders, whose value is their label), then by
# value.
R_MPN = {'10': '10RL', '33': '33RL', '220': '220RL', '470': '470RL', '1k': '1KL', '10k': '10KL'}
CAPS = {
  '100nF': ('100nF 50V X7R 0603', 'CL10B104KB8NNNC'),
  '1uF': ('1uF 25V X5R 0603', 'CL10A105KA8NNNC'),
  '2.2uF': ('2.2uF 16V X5R 0603', 'CL10A225KO8NNNC'),
  '2.2nF': ('2.2nF 50V C0G 0603', 'CL10C222JB8NNNC'),
  '10uF': ('10uF 25V X5R 0805', 'CL21A106KAYNNNE'),
  '47uF': ('47uF 10V X5R 1206', 'GRM31CR61A476ME15L', 'Murata'),
  '22pF': ('22pF 50V C0G 0603', 'CL10C220JB8NNNC'),
}
BY_FP = {
  'Rotary_Encoder:RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm': (
    'Rotary encoder with push switch, vertical, 20mm D shaft, 20 detents', 'Any (EC11 compatible)', 'EC11 with switch',
    'Any EC11-compatible encoder with push switch (Alps EC11E series or a clone): please quote the cheapest'),
  'synth:Jack_3.5mm_CUI_SJ1-3523N_Horizontal_Edge': ('3.5mm stereo jack, through-hole', 'CUI Devices',
                                                          'SJ1-3523N', ''),
  'Connector_Molex:Molex_PicoBlade_53048-0410_1x04_P1.25mm_Horizontal': (
    'Wire-to-board header 1.25mm 4-pin, right angle, through-hole (PicoBlade)', 'Molex', '530480410',
    'Or a 1.25mm "MX1.25" equivalent: it takes the same cables as the screen board\'s ports'),
  'Connector_USB:USB_A_Molex_67643_Horizontal': ('USB 2.0 type A receptacle, right angle, through-hole', 'Molex',
                                                 '0676433910', 'Or an equivalent with the same footprint'),
}
BY_VALUE = {
  '1N4148W': ('Switching diode 100V 150mA SOD-123', 'Diodes Inc', '1N4148W-7-F', ''),
  'CH32V203C8T6': ('RISC-V MCU 64K flash, LQFP-48', 'WCH', 'CH32V203C8T6',
                   'Blank: the ESP32 programs it over the cable (hw/README.md)'),
  '8MHz': ('Crystal 8MHz, 20pF load, 3.2x2.5mm 4-pin', 'YXC', 'X322508MSB4SI',
           'Any 3225 8MHz crystal of about 20pF load'),
  'SK6812MINI-E': ('RGB LED with WS2812-style driver, reverse mount, 3.2x2.8mm', 'OPSCO', 'SK6812MINI-E',
                   'On the back, shining through its hole in the board (LCSC C5149201)'),
  '74AHCT1G125': ('Single buffer, 3-state, TTL inputs (3.3V to 5V), SOT-23-5', 'Texas Instruments',
                  'SN74AHCT1G125DBVR', 'Any 74AHCT1G125 in SOT-23-5'),
  '500mA': ('PTC resettable fuse, 0.5A hold, 1206', 'Littelfuse', '1206L050YR', 'Any 1206 PTC of 0.5A hold, 6V+'),
  'ES8388': ('Stereo audio codec: ADC, DAC, headphone amp; I2S, I2C; QFN-28 4x4', 'Everest Semiconductor', 'ES8388',
             ''),
  'HCPL-060L': ('Optocoupler 10MBd logic output, 3.3V, SOIC-8', 'Broadcom', 'HCPL-060L-500E', ''),
  'BLM18PG221SN1D': ('Ferrite bead 220R at 100MHz, 1.4A, 0603', 'Murata', 'BLM18PG221SN1D',
                     'Any 0603 bead of about 220R at 100MHz'),
  '12.288MHz': ('Oscillator 12.288MHz, 3.3V CMOS, 3.2x2.5mm', 'Abracon', 'ASE-12.288MHZ-LC-T',
                'Any 3.2x2.5mm 3.3V CMOS oscillator, 12.288MHz (pin 1 enable, 2 GND, 3 out, 4 VDD)'),
}
parts = []  # (ref, value, footprint, side, tht, (description, manufacturer, mpn, notes))


def catalog(fp_id, value):
  if fp_id in BY_FP:
    return BY_FP[fp_id]
  if fp_id.startswith('Resistor_SMD:'):
    return ('Resistor %s 1%% 0603' % value, 'Yageo', 'RC0603FR-07%s' % R_MPN[value], 'Any 0603 1% equivalent')
  if fp_id.startswith('Capacitor_SMD:'):
    c = CAPS[value]
    return ('Capacitor ' + c[0], c[2] if len(c) > 2 else 'Samsung', c[1], 'Any equivalent')
  return BY_VALUE.get(value)


# The schematic (sch.py draws it from host/design.json): each part's symbol, and the sheet it's on. A footprint is tied
# to its symbol by a path of fixed ids (made from the sheet's name and the reference), so KiCad can check one against
# the other.
SHEETS = {
  'Power': 'power.kicad_sch',
  'MCU': 'mcu.kicad_sch',
  'Keys and encoders': 'keys.kicad_sch',
  'Audio': 'audio.kicad_sch',
  'MIDI': 'midi.kicad_sch',
  'Screen board': 'screen.kicad_sch',
  'USB and sync': 'usb.kicad_sch',
  'LEDs': 'leds.kicad_sch',
}
SYM_BY_FP = {
  'Resistor_SMD': 'Device:R',
  'Capacitor_SMD': 'Device:C',
  'Inductor_SMD': 'Device:FerriteBead',
  'Diode_SMD': 'Diode:1N4148W',
  'synth:KeyPad_6mm': 'Switch:SW_Push',
  'synth:Jack_3.5mm_CUI_SJ1-3523N_Horizontal_Edge': 'Connector_Audio:AudioJack3',
  'synth:MountingHole_3.2mm_M3_NoCourtyard': 'Mechanical:MountingHole',
  'Rotary_Encoder': 'Device:RotaryEncoder_Switch',
  'Connector_Audio': 'Connector_Audio:AudioJack3',
  'Connector_Molex': 'Connector_Generic:Conn_01x04',
  'Connector_PinHeader_2.54mm': 'Connector_Generic:Conn_01x04',
  'Connector_PinHeader_2.54mm:PinHeader_1x10_P2.54mm_Vertical': 'Connector_Generic:Conn_01x10',
  'Connector_USB': 'Connector:USB_A',
  'Fuse': 'Device:Polyfuse',
  'MountingHole': 'Mechanical:MountingHole',
}
SYM_BY_VALUE = {
  'CH32V203C8T6': 'MCU_WCH_RiscV:CH32V203CxTx',
  'ES8388': 'Audio:ES8388',
  'HCPL-060L': 'Isolator:HCPL-0601',  # (KiCad has no HCPL-060L: the 3.3V one, the same pins)
  'BLM18PG221SN1D': 'Device:FerriteBead',
  '12.288MHz': 'Oscillator:ASE-xxxMHz',
  '8MHz': 'Device:Crystal_GND24',
  'SK6812MINI-E': 'LED:SK6812MINI-E',
  '74AHCT1G125': '74xGxx:74AHCT1G125',
}
SHEET = ['Keys and encoders']  # where place() puts what it places, set by each section below
design = []


def uid(s):
  return str(uuid.uuid5(uuid.NAMESPACE_URL, 'esp32s3synth:' + s))


def place(fp_id, ref, value, x, y, rot=0, back=False, pads=None, hide_ref=False, sheet=None):
  lib, name = fp_id.split(':')
  path = LIB if lib == 'synth' else KLIB + lib + '.pretty'
  fp = pcbnew.FootprintLoad(path, name)
  if fp is None:
    raise SystemExit('no footprint ' + fp_id)
  if hide_ref:
    fp.Reference().SetVisible(False)
  c = catalog(fp_id, value)
  if c:  # ordered: in the BOM and the placement file (some library footprints, the jack's, opt out)
    fp.SetExcludedFromPosFiles(False)
    fp.SetExcludedFromBOM(False)
    tht = any(p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH for p in fp.Pads())
    parts.append((ref, value, fp_id.split(':')[1], 'Bottom' if back else 'Top', tht, c))
  fp.SetReference(ref)
  fp.SetValue(value)
  sheet = sheet or SHEET[0]
  fp.SetPath(pcbnew.KIID_PATH('/%s/%s' % (uid('sheet:' + sheet), uid('sym:' + ref))))
  fp.SetSheetname(sheet)
  fp.SetSheetfile(SHEETS[sheet])
  # as KiCad's "update from schematic" would leave it: the library, the symbol's datasheet and description
  sym_id = SYM_BY_VALUE.get(value) or SYM_BY_FP.get(fp_id) or SYM_BY_FP[lib]
  sym = symlib.symbol(sym_id)
  fields = symlib.props(sym)
  fp.SetFPID(pcbnew.LIB_ID(lib, name))
  for k in ('Datasheet', 'Description'):
    fp.SetField(k, fields.get(k, ''))
  pins = {p[0]: p for u in symlib.pins_of(sym).values() for p in u}
  pad_nets = {}
  for p in fp.Pads():
    n = p.GetNumber()
    if n:
      pad_nets[n] = (pads or {}).get(n)
      if not pad_nets[n] and n in pins:
        pads = dict(pads or {})
        pads[n] = symlib.unconnected_net(ref, pins[n])  # the schematic's no-connect flag gives it this net
  design.append({'ref': ref, 'value': value, 'footprint': fp_id, 'symbol': sym_id, 'sheet': sheet, 'pins': pad_nets,
                 'dnp': ref in ('J7', 'J11'), 'in_bom': ref not in ('J7', 'J11') and not fp.IsExcludedFromBOM()})
  board.Add(fp)
  fp.SetPosition(pt(x, y))
  fp.SetOrientationDegrees(rot)
  if back:
    fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
  for p in fp.Pads():
    n = (pads or {}).get(p.GetNumber())
    if n:
      p.SetNet(net(n))
  return fp


def text(s, x, y, size=1.2, back=False, angle=0, left=False):
  t = pcbnew.PCB_TEXT(board)
  t.SetText(s)
  t.SetPosition(pt(x, y))
  if angle:
    t.SetTextAngleDegrees(angle)
  if left:
    t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
  t.SetLayer(pcbnew.B_SilkS if back else pcbnew.F_SilkS)
  t.SetTextSize(VECTOR2I(mm(size), mm(size)))
  t.SetTextThickness(mm(size * 0.15))
  if back:
    t.SetMirrored(True)
  board.Add(t)


def edge_line(a, b):
  s = pcbnew.PCB_SHAPE(board)
  s.SetShape(pcbnew.SHAPE_T_SEGMENT)
  s.SetStart(pt(*a))
  s.SetEnd(pt(*b))
  s.SetLayer(pcbnew.Edge_Cuts)
  s.SetWidth(mm(0.1))
  board.Add(s)


def edge_arc(c, start, end):
  s = pcbnew.PCB_SHAPE(board)
  s.SetShape(pcbnew.SHAPE_T_ARC)
  s.SetCenter(pt(*c))
  s.SetStart(pt(*start))
  s.SetEnd(pt(*end))
  s.SetLayer(pcbnew.Edge_Cuts)
  s.SetWidth(mm(0.1))
  board.Add(s)


def outline(r=4):
  edge_line((r, 0), (W - r, 0))
  edge_line((W, r), (W, H - r))
  edge_line((W - r, H), (r, H))
  edge_line((0, H - r), (0, r))
  edge_arc((W - r, r), (W - r, 0), (W, r))
  edge_arc((W - r, H - r), (W, H - r), (W - r, H))
  edge_arc((r, H - r), (r, H), (0, H - r))
  edge_arc((r, r), (0, r), (r, 0))


# ------------------------------------------------------------------------------------------------- rules ---
# JLCPCB's cheapest 2-layer process is fine with these
ds = board.GetDesignSettings()
nc = ds.m_NetSettings.GetDefaultNetclass()
nc.SetTrackWidth(mm(0.25))
nc.SetClearance(mm(0.2))
nc.SetViaDiameter(mm(0.6))
nc.SetViaDrill(mm(0.3))
ds.m_TrackMinWidth = mm(0.127)  # Freerouting necks down between the LQFP's pins; JLCPCB does 0.127
ds.m_CopperEdgeClearance = mm(0.2)  # the reverse-mount LEDs' pads are 0.25 from their holes (their footprint's)

outline()

# ------------------------------------------------------------------------------------------------ matrix ---
# Rows are inputs with pull-ups, one column at a time is driven low. Each switch: row -> diode -> switch ->
# column. An encoder's common pin is a column, its A and B go through diodes to two rows (scanned fast enough for
# quadrature). The keypad's contacts and the encoders are on the front, their diodes behind them on the back.
ROWS = 8
COLS = 9
slots = {}  # (col, row) -> label, for the map


def take(col, row, label):
  assert (col, row) not in slots, (col, row)
  assert col < COLS and row < ROWS
  slots[(col, row)] = label
  return 'R%d' % row, 'C%d' % col


DIODE = 'Diode_SMD:D_SOD-123'  # pad 1 = cathode
nd = [0]


def diode(x, y, anode, cathode, rot=0, hide_ref=False):
  nd[0] += 1
  place(DIODE, 'D%d' % nd[0], '1N4148W', x, y, rot, back=True, pads={'1': cathode, '2': anode}, hide_ref=hide_ref)


nk = [0]


def key(label, x, y, col, row, silk=None, dy=5.2):
  nk[0] += 1
  r, c = take(col, row, label)
  sw = 'SW_%s' % label
  place('synth:KeyPad_6mm', 'K%d' % nk[0], label, x, y, pads={'1': sw, '2': c})
  diode(x, y + dy, r, sw, hide_ref=y in BUTTON_Y)  # (the buttons' rows of diodes are close: no room for it)
  if silk:
    text(silk, x - 5.6, y + (4.6 if y == BUTTON_Y[0] else -4.6), 1.0)  # (a corner: clear of its LED's hole)


ENC = 'Rotary_Encoder:RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm'
ne = [0]


def encoder(label, cx, cy, i):
  # i: 0-7. Common on column i//4, A and B on rows 2*(i%4) and +1; the push switch on column 2, row i
  ne[0] += 1
  ra, c = take(i // 4, 2 * (i % 4), label + ' A')
  rb, _ = take(i // 4, 2 * (i % 4) + 1, label + ' B')
  rs, cs = take(2, i, label + ' push')
  a, b, s = 'ENC%d_A' % ne[0], 'ENC%d_B' % ne[0], 'ENC%d_S' % ne[0]
  # the footprint's origin is pin A; the shaft is at (7.5, 2.5) from it
  fp = place(ENC, 'E%d' % ne[0], 'EC11 ' + label, cx - 7.5, cy - 2.5, pads={'A': a, 'B': b, 'C': c, 'S1': s, 'S2': cs})
  # KiCad has no 3D model for it: models.py's, with a knob
  fp.Models().clear()
  m = pcbnew.FP_3DMODEL()
  m.m_Filename = MODELS + 'EC11_Knob.wrl'
  fp.Models().push_back(m)
  diode(cx - 3.6, cy, ra, a, rot=90)
  diode(cx, cy, rb, b, rot=90)
  diode(cx + 3.6, cy, rs, s, rot=90)
  text(label, cx, cy - 9.2, 1.2)


# Right of the screen: KNOB1-8 in two rows of 4, and buttons A-N in two rows of 7. Plain names: a firmware gives them
# its own (an FM-1's: MASTER SELECT PRESETS ALGORITHM KNOB1-4; FX SCL ENV LFO EDIT GLO, HOME SAVE ARP SEQ PLAY REC,
# OCT- OCT+), and its case's labels.
RX = 181  # the middle of the right side
for i in range(8):
  encoder('KNOB%d' % (i + 1), RX + 26 * (i % 4 - 1.5), 15 + 23 * (i // 4), i)

# the rest go in columns 3-8, in this order (8 to a column). The buttons in two rows: each one's LED (below) on the
# rows' outer sides, its diode on the inner
BUTTON_Y = (55, 68)
switches = []
for i in range(14):
  n = chr(ord('A') + i)
  switches.append((n, RX + 14 * (i % 7 - 3), BUTTON_Y[i // 7], n))

# the keyboard: 16 white keys (F to G) and 11 black ones over them, as on the FM-1
NOTES = ['F', 'G', 'A', 'B', 'C', 'D', 'E']
PITCH = 14.5
X0 = (W - 15 * PITCH) / 2
WHITE_Y, BLACK_Y = 106, 90
keys = []
for i in range(16):
  n = NOTES[i % 7] + str(i // 7)
  keys.append((n, X0 + PITCH * i, WHITE_Y, None))
  if NOTES[i % 7] in 'FGACD' and i < 15:
    keys.append((NOTES[i % 7] + '#' + str(i // 7), X0 + PITCH * (i + 0.5), BLACK_Y, None))
keys.sort(key=lambda k: k[1])  # neighbors share a column
switches += keys
assert len(switches) == 41, len(switches)
for k, (label, x, y, silk) in enumerate(switches):
  # (a white key's diode above it: its LED goes below)
  key(label.replace('#', 's'), x, y, 3 + k // 8, k % 8, silk,
      dy=4.6 if y == BLACK_Y else -5.2 if y in (WHITE_Y, BUTTON_Y[1]) else 5.2)

# ---------------------------------------------------------------------------------------------- the MCU ---
SHEET[0] = 'MCU'
# CH32V203C8T6 (LQFP48, the STM32F103C8 pinout; pins from WCH's datasheet, V2.7). The matrix is on the pins with
# nothing else useful on them, so the spare pins (J11) keep I2C, SPI, a UART and the ADC: rows PB12-PB15 PB0 PB1 PB3
# PB4, columns PA0 PA1 PA8 PA11 PA12 PA15 PC13 PC14 PC15 (PC13-15 are weak: fine, the matrix only sinks its rows'
# pull-ups). The ESP32 link on USART1 (PA9 TX through 1k, PA10 RX: one wire, LINK, half duplex; the ROM bootloader's
# port too), MIDI on USART3 (PB10 TX, PB11 RX), USB host on USBFS (PB6 DM, PB7 DP), the LED chain's data PB5, an 8MHz
# crystal (PD0/PD1: USB needs it), SWD PA13/PA14 (pads only). BOOT0 is on LINK (10k up): the ESP32 holds LINK low
# while it lets NRST go for the app, or leaves it high for the bootloader. Sync out is PB2, which is BOOT1 too: its
# 10k down holds BOOT1 low at reset (as the bootloader needs), and the app drives it.
ROW_PINS = ['25', '26', '27', '28', '18', '19', '39', '40']
COL_PINS = ['10', '11', '29', '32', '33', '38', '2', '3', '4']
mcu = {'1': '+3V3', '5': 'XI', '6': 'XO', '7': 'NRST', '8': 'GND', '9': '+3V3', '20': 'SYNC', '21': 'MIDI_TX',
       '22': 'MIDI_RX', '23': 'GND', '24': '+3V3', '30': 'LINK_TX', '31': 'LINK', '34': 'SWDIO', '35': 'GND',
       '36': '+3V3', '37': 'SWCLK', '41': 'LED_DATA', '42': 'USB_DM', '43': 'USB_DP', '44': 'LINK', '47': 'GND',
       '48': '+3V3'}
for r, p in enumerate(ROW_PINS):
  mcu[p] = 'R%d' % r
for c, p in enumerate(COL_PINS):
  mcu[p] = 'C%d' % c
UX, UY = 54, 46
# its spare pins, to J11 (for a header or wires): PB8/PB9 I2C1 (remapped: SCL, SDA; 5V tolerant), PA2/PA3 USART2
# (TX, RX), PA4-PA7 SPI1 (NSS, SCK, MISO, MOSI); PA2-PA7 are ADC inputs 2-7 too, and every one a GPIO
GPIO_PINS = [('45', 'PB8'), ('46', 'PB9'), ('12', 'PA2'), ('13', 'PA3'), ('14', 'PA4'), ('15', 'PA5'), ('16', 'PA6'),
             ('17', 'PA7')]
mcu.update(GPIO_PINS)
place('Package_QFP:LQFP-48_7x7mm_P0.5mm', 'U1', 'CH32V203C8T6', UX, UY, back=True, pads=mcu)

R0603 = 'Resistor_SMD:R_0603_1608Metric'
C0603 = 'Capacitor_SMD:C_0603_1608Metric'
C0805 = 'Capacitor_SMD:C_0805_2012Metric'
C1206 = 'Capacitor_SMD:C_1206_3216Metric'
CAP_FP = {'10uF': C0805, '47uF': C1206}  # the rest 0603
nr, nc_ = [0], [0]


def res(value, x, y, a, b, rot=0):
  nr[0] += 1
  place(R0603, 'R%d' % nr[0], value, x, y, rot, back=True, pads={'1': a, '2': b}, hide_ref=True)


def cap(value, x, y, a, b='GND', rot=0, big=False):
  nc_[0] += 1
  place(CAP_FP.get(value, C0603), 'C%d' % nc_[0], value, x, y, rot, back=True, pads={'1': a, '2': b}, hide_ref=True)


for i, (x, y) in enumerate([(UX - 6, UY - 3), (UX + 6, UY + 3), (UX - 3, UY + 6), (UX + 3, UY - 6)]):
  cap('100nF', x, y, '+3V3', rot=90 if i < 2 else 0)
cap('10uF', UX - 8, UY + 8, '+3V3', big=True)
cap('100nF', UX - 9, UY - 8, 'NRST')
res('10k', UX + 8, UY - 8, 'SYNC', 'GND')  # (BOOT1 low at reset)
res('1k', UX + 8, UY - 11, 'LINK_TX', 'LINK')
res('10k', UX + 11, UY - 8, 'LINK', '+3V3')
place('Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm', 'Y1', '8MHz', UX + 8.5, UY - 0.5, 90, back=True,
      pads={'1': 'XI', '2': 'GND', '3': 'XO', '4': 'GND'}, hide_ref=True)
cap('22pF', UX + 11.5, UY - 2.5, 'XI', rot=90)
cap('22pF', UX + 11.5, UY + 1.5, 'XO', rot=90)
swd = place('Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical', 'J7', 'SWD', 34, 44,
      pads={'1': '+3V3', '2': 'SWDIO', '3': 'SWCLK', '4': 'GND'})
swd.SetExcludedFromPosFiles(True)  # pads only: not fitted
swd.SetExcludedFromBOM(True)
swd.SetDNP(True)
text('SWD: 3V3 DIO CLK GND', 34, 39.5, 0.8)
# J11, the LINK header: the CH32V203's spare pins (GPIO_PINS), on 2.54mm holes (not fitted) below the screen board,
# driven from the ESP32 over LINK (the firmware's link_* functions)
gp = {'1': '+3V3', '10': 'GND'}
for i, (pin, name) in enumerate(GPIO_PINS):
  gp[str(i + 2)] = name
gpio = place('Connector_PinHeader_2.54mm:PinHeader_1x10_P2.54mm_Vertical', 'J11', 'LINK', 23, 72, 90, pads=gp, hide_ref=True)
gpio.SetExcludedFromPosFiles(True)
gpio.SetExcludedFromBOM(True)
gpio.SetDNP(True)
for i, (fn, name) in enumerate(zip(['3V3', 'SCL', 'SDA', 'TX', 'RX', 'NSS', 'SCK', 'MISO', 'MOSI', 'GND'],
                                   [''] + [n[1:] for _, n in GPIO_PINS] + [''])):
  # (each pin's job above it, read upward, and its pin below)
  text(fn + (' ' + name if name else ''), 23 + 2.54 * i, 70.4, 0.8, angle=90, left=True)
text('LINK', 34.4, 75.0, 1.0)  # (its name: what the firmware calls it, link_*)

# --------------------------------------------------------------------------------------- the screen board ---
SHEET[0] = 'Screen board'
# Cables (1.25mm, 4 pins, straight: pin 1 to pin 1) to the screen board's ports, which are 1.25mm sockets. Their
# pins, from the boards' schematics (LCDwiki's ES3C28P and ES3C40P: Freenove's FNK0104B and S), the same on both:
#   port  pin 1  2    3          4
#   I2C   3.3V   GND  IO15 SCL   IO16 SDA     the touch panel's bus, and its ES8311's (and our codec's); its 3.3V
#                                             powers us
#   UART  5V     GND  TXD0 IO43  RXD0 IO44    TXD is I2S data to the DAC (its boot messages reach only the codec, not
#                                             yet set up then), RXD is I2S data from the ADC; 5V for USB and the LEDs
#   I/O   IO2    IO3  IO14       IO21         IO2 LINK (the MCU's serial link, one wire), IO3 the MCU's NRST, IO14
#                                             BCK, IO21 LRCK
# The codec is the I2S master, on its own clock: its power-on default, and none of these are strapping pins, so it
# can't upset the ESP32's boot. The keys, MIDI, USB and LEDs go through the MCU, to the ESP32 over LINK.
PH = 'Connector_Molex:Molex_PicoBlade_53048-0410_1x04_P1.25mm_Horizontal'
place(PH, 'J1', 'I2C', 50, 26, pads={'1': '+3V3', '2': 'GND', '3': 'SCL', '4': 'SDA'})
place(PH, 'J2', 'IO', 62, 26, pads={'1': 'LINK', '2': 'NRST', '3': 'I2S_BCK', '4': 'I2S_LRCK'})
place(PH, 'J3', 'UART', 46, 58, pads={'1': '+5V', '2': 'GND', '3': 'I2S_DIN', '4': 'I2S_ADC'})
text('I2C', 53, 35, 0.8)
text('IO', 65, 35, 0.8)
text('UART', 49, 67, 0.8)

# screen standoffs: the top-left one shared by both sizes (and the host's own, in that corner), the rest for each
nh = 4
for size, ((bw, bh), holes, (mx, my)) in SCREENS.items():
  x0, y0 = SCREEN_AT[0] + mx, SCREEN_AT[1] + my
  for hx, hy in holes[1:]:
    nh += 1
    # (no courtyard: the sizes' holes are close, but only one size is ever fitted)
    place('synth:MountingHole_3.2mm_M3_NoCourtyard', 'H%d' % nh, 'M3 ' + size + '"', x0 + hx, y0 + hy, hide_ref=True)
  text(size + '"', x0 + holes[3][0] - 5, y0 + holes[3][1] + 0.5, 0.8)
  # its outline, on the fab layer (for the case, and to check)
  for a, b in [((0, 0), (bw, 0)), ((bw, 0), (bw, bh)), ((bw, bh), (0, bh)), ((0, bh), (0, 0))]:
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(pt(x0 + a[0], y0 + a[1]))
    s.SetEnd(pt(x0 + b[0], y0 + b[1]))
    s.SetLayer(pcbnew.F_Fab)
    s.SetWidth(mm(0.1))
    board.Add(s)
# the host board's own (the top-left one: the screen boards' too)
TL = (SCREEN_AT[0] + 4, SCREEN_AT[1] + 4)
for i, (x, y) in enumerate([TL, (W - 4.5, 4.5), (4.5, H - 4.5), (W - 4.5, H - 4.5)]):
  place('MountingHole:MountingHole_3.2mm_M3', 'H%d' % (i + 1), 'M3', x, y, hide_ref=True)

# ------------------------------------------------------------------------------------------------- power ---
SHEET[0] = 'Power'
# 3.3V from the screen board (its I2C port, J1: the board's own regulator, so it's there on battery too). This board
# takes about 30mA, up to 80mA driving headphones loud. A bulk capacitor where it comes in.
cap('10uF', 53, 31, '+3V3', big=True)
# 5V from the screen board too (its UART port, J3: from its USB-C only, not on battery), for the USB host port and the
# LEDs
cap('10uF', 50, 62, '+5V', big=True)

# --------------------------------------------------------------------------------------------- the codec ---
SHEET[0] = 'Audio'
# ES8388, as its datasheet's typical circuit (rev 5.0): the DAC to the headphone/line out (LOUT1/ROUT1, 47uF and 10R
# for headphones), the ADC from the line in (LIN1/RIN1, 1uF), 33R on the I2S lines. The ESP32 sets it up over I2C (CE
# low: address 0x10); the codec is the I2S master, on its own 12.288MHz (48kHz). Digital side on +3V3, the analog
# and headphone side on +3V3A, through a ferrite bead (the ESP32's Wi-Fi bursts kept out of it).
CX, CY = 84, 34
place('Package_DFN_QFN:QFN-28-1EP_4x4mm_P0.45mm_EP2.6x2.6mm', 'U2', 'ES8388', CX, CY, back=True, pads={
  '1': 'MCLK_C', '2': '+3V3', '3': '+3V3', '4': 'GND', '5': 'BCK_C', '6': 'DIN_C', '7': 'LRCK_C', '8': 'ADC_C',
  '10': 'VREF', '11': 'HP_R', '12': 'HP_L', '13': 'GND', '16': '+3V3A', '17': '+3V3A', '18': 'GND', '19': 'ADCVREF',
  '20': 'VMID', '23': 'IN_R', '24': 'IN_L', '26': 'GND', '27': 'SDA', '28': 'SCL', '29': 'GND'})
# Pre-routed, for Freerouting to keep: CE (pin 26, GND) straight into the exposed pad, and SDA (pin 27, between it
# and SCL) out to a via. Left to itself, it takes CE up and walls SDA in.


def track(name, pts, w=0.25):
  for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
    t = pcbnew.PCB_TRACK(board)
    t.SetStart(pcbnew.VECTOR2I(mm(x0), mm(y0)))
    t.SetEnd(pcbnew.VECTOR2I(mm(x1), mm(y1)))
    t.SetWidth(mm(w))
    t.SetLayer(pcbnew.B_Cu)
    t.SetNet(net(name))
    board.Add(t)


def via(name, x, y):
  v = pcbnew.PCB_VIA(board)
  v.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
  v.SetWidth(mm(0.6))
  v.SetDrill(mm(0.3))
  v.SetNet(net(name))
  board.Add(v)


track('GND', [(CX + 0.45, CY - 1.95), (CX + 0.45, CY - 1.0)])
track('SDA', [(CX + 0.9, CY - 1.95), (CX + 0.9, CY - 3.4)])
via('SDA', CX + 0.9, CY - 3.4)
def clear_of_holes(x, y, r=4.5):
  return all(math.hypot(x - hx, y - hy) > r for hx, hy in SCREEN_HOLES)


# its parts in rows below it (turned upright: 4mm apart), and a few above to the sides: the room just above it
# left for I2C and power
spots = iter([(x, y) for y in (21.5, 41.5, 47, 52.5) for x in range(72, 101, 4)
              if (y != 21.5 or not 76 < x < 96) and clear_of_holes(x, y)])


def near(kind, *args):
  x, y = next(spots)
  if kind == 'cap':
    cap(args[0], x, y, *args[1:], rot=90)
  else:
    res(args[0], x, y, *args[1:], rot=90)


x, y = next(spots)
place('Inductor_SMD:L_0603_1608Metric', 'FB1', 'BLM18PG221SN1D', x, y, 90, back=True,
      pads={'1': '+3V3', '2': '+3V3A'}, hide_ref=True)
near('cap', '10uF', '+3V3')  # DVDD, PVDD
near('cap', '100nF', '+3V3')
near('cap', '100nF', '+3V3')
near('cap', '10uF', '+3V3A')  # AVDD, HPVDD
near('cap', '10uF', '+3V3A')
near('cap', '100nF', '+3V3A')
near('cap', '100nF', '+3V3A')
near('cap', '10uF', 'VMID')  # its references
near('cap', '10uF', 'ADCVREF')
near('cap', '100nF', 'ADCVREF')
near('cap', '10uF', 'VREF')
near('cap', '100nF', 'VREF')
# the I2S resistors in a column beside its I2S pins (1, 5-8: its right edge, on the back), pad 2 (the left one, there)
# to the codec
for i, (s, c) in enumerate([('OSC_OUT', 'MCLK_C'), ('I2S_BCK', 'BCK_C'), ('I2S_DIN', 'DIN_C'), ('I2S_LRCK', 'LRCK_C'),
                            ('I2S_ADC', 'ADC_C')]):
  res('33', CX + 5, CY - 3.4 + 1.7 * i, s, c)
# its clock: 12.288MHz (256 x 48kHz), its own, so it's the I2S master (BCK and LRCK out to the ESP32)
place('Oscillator:Oscillator_SMD_Abracon_ASE-4Pin_3.2x2.5mm', 'X1', '12.288MHz', CX + 10, CY - 3, 90, back=True,
      pads={'1': '+3V3', '2': 'GND', '3': 'OSC_OUT', '4': '+3V3'}, hide_ref=True)
cap('100nF', CX + 13.5, CY - 3, '+3V3', rot=90)
for side in 'LR':  # out: 47uF and 10R (headphones; line inputs are fine with it too)
  near('cap', '47uF', 'HP_' + side, 'HPC_' + side)
  near('res', '10', 'HPC_' + side, 'OUT_' + side)
for side in 'LR':  # in: a 6dB pad (10k/10k: hot line levels don't clip), then 1uF
  near('res', '10k', 'LINE_' + side, 'PAD_' + side)
  near('res', '10k', 'PAD_' + side, 'GND')
  near('cap', '1uF', 'PAD_' + side, 'IN_' + side)

# ----------------------------------------------------------------------------------------------- jacks ---
SHEET[0] = 'MIDI'
# 3.5mm TRS on the back edge (CUI SJ1-3523N: the plug goes in at the footprint's +y, so turned 180; its nose sticks
# out 1.8 past the edge)
JACK = 'synth:Jack_3.5mm_CUI_SJ1-3523N_Horizontal_Edge'  # KiCad's, without its edge notch
JY = 4.5
JD = dict(hide_ref=True)
place(JACK, 'J4', 'MIDI IN', 17, JY, 180, pads={'T': 'MIDI_IN_T', 'R': 'MIDI_IN_R'}, **JD)
place(JACK, 'J5', 'MIDI OUT', 31, JY, 180, pads={'T': 'MIDI_OUT_T', 'R': 'MIDI_OUT_R', 'S': 'GND'}, **JD)
place(JACK, 'J8', 'AUDIO IN', 56, JY, 180, pads={'T': 'LINE_L', 'R': 'LINE_R', 'S': 'GND'}, sheet='Audio', **JD)
place(JACK, 'J6', 'AUDIO OUT', 70, JY, 180, pads={'T': 'OUT_L', 'R': 'OUT_R', 'S': 'GND'}, sheet='Audio', **JD)
for s, x in [('MIDI IN', 17), ('MIDI OUT', 31), ('AUDIO IN', 56), ('AUDIO OUT', 70)]:
  text(s, x, 15, 1.0)

# MIDI in (type A: ring = source, tip = sink) through an HCPL-060L (the 3.3V HCPL-0601, a 6N137 in SO-8)
OX, OY = 19, 24
place('Package_SO:SOIC-8_3.9x4.9mm_P1.27mm', 'U4', 'HCPL-060L', OX, OY, back=True, pads={
  '2': 'OPTO_A', '3': 'MIDI_IN_T', '5': 'GND', '6': 'MIDI_RX', '7': '+3V3', '8': '+3V3'})
res('220', OX - 4, OY - 8, 'MIDI_IN_R', 'OPTO_A')
diode(OX + 4, OY - 8, 'MIDI_IN_T', 'OPTO_A')  # across the LED, backwards
res('1k', OX + 8, OY, 'MIDI_RX', '+3V3', rot=90)
cap('100nF', OX + 8, OY + 5, '+3V3', rot=90)
# MIDI out at 3.3V (the MIDI spec's 33 and 10 ohms)
res('33', 31, 16 + 4, '+3V3', 'MIDI_OUT_R')
res('10', 31, 16 + 7, 'MIDI_TX', 'MIDI_OUT_T')

# ------------------------------------------------------------------------------------------ USB and sync ---
SHEET[0] = 'USB and sync'
# USB host: a type A port on the left edge (the MCU's USBFS: PB6 DM, PB7 DP; its host mode has its own pull-downs),
# its 5V from the screen board's through a 0.5A PTC (a keyboard, a disk). The mouth is the footprint's +y: turned to
# face left.
UBY = 76
place('Connector_USB:USB_A_Molex_67643_Horizontal', 'J9', 'USB HOST', 12.4, UBY - 3.5, 270,
      pads={'1': 'VBUS', '2': 'USB_DM', '3': 'USB_DP', '4': 'GND', 'SH': 'GND'}, hide_ref=True)
place('Fuse:Fuse_1206_3216Metric', 'F1', '500mA', 20, UBY - 9, 0, back=True, pads={'1': '+5V', '2': 'VBUS'},
      hide_ref=True)
cap('47uF', 20, UBY + 3, 'VBUS')
text('USB HOST', 8, UBY - 10, 1.0)
# sync out: a 3.3V pulse (PB9, a timer: as Korg's and Teenage Engineering's sync), through 1k, on the tip
place(JACK, 'J10', 'SYNC OUT', 97, JY, 180, pads={'T': 'SYNC_T', 'S': 'GND'}, **JD)
res('1k', 91, 18, 'SYNC', 'SYNC_T')
text('SYNC OUT', 97, 15, 1.0)

# ------------------------------------------------------------------------------------------------- LEDs ---
SHEET[0] = 'LEDs'
# SK6812MINI-Es (WS2812-style) in one chain on 5V, from PB5 through a 74AHCT1G125 (3.3V in, 5V out) and 33R: KNOB1-8,
# then buttons A-N, then the keys, low to high (49 in all). Reverse mount: on the back with the other SMD parts,
# shining up through a hole, so assembly stays one-sided. No 100nF at each: dim, their current spikes are small, so
# 10uF along the chain (and the ground pour) do. At full white they'd take 3A: firmware keeps them dim (about 5mA
# each).
place('Package_TO_SOT_SMD:SOT-23-5', 'U5', '74AHCT1G125', UX, UY - 12, back=True, hide_ref=True,
      pads={'1': 'GND', '2': 'LED_DATA', '3': 'GND', '4': 'LED_BUF', '5': '+5V'})
cap('100nF', UX - 3.5, UY - 12, '+5V', rot=90)
res('33', UX + 3.5, UY - 12, 'LED_BUF', 'LED_D0', rot=90)
# Under a button's or a key's cap, beside its contact (a clear silicone keypad lights up; domes show it beside them):
# 4.9mm from its middle, the closest its hole (3.4 x 3.0mm) can be to the contact's ring (3.2mm) with 0.2mm between.
# Above a black key, below a white key (a black key's above it), on the outer side of a button's row. A knob's in the
# gap to its right.
KEY_LED = 4.9
leds = [(RX + 26 * (i % 4 - 1.5) + 12.75, 15 + 23 * (i // 4) - 4) for i in range(8)]
leds += [(x, y - KEY_LED if y == BUTTON_Y[0] else y + KEY_LED) for _, x, y, _ in switches[:14]]
leds += [(x, y + KEY_LED) if y == WHITE_Y else (x, y - KEY_LED) for _, x, y, _ in keys]
assert len(leds) == 49
for i, (x, y) in enumerate(leds):
  pads = {'1': 'GND', '2': 'LED_D%d' % i, '3': '+5V'}
  if i < len(leds) - 1:
    pads['4'] = 'LED_D%d' % (i + 1)
  place('LED_SMD:LED_SK6812MINI-E_3.2x2.8mm_P1.5mm_ReverseMount', 'LED%d' % (i + 1), 'SK6812MINI-E', x, y,
        back=True, pads=pads, hide_ref=True)
for x, y in [(RX, 26.5), (232, 62), (60, 98), (105, 98), (150, 98), (195, 98)]:  # along the chain
  cap('10uF', x, y, '+5V', big=True)

text('esp32s3synth host v0.2', SX, 78, 1.2, back=True)

pcbnew.SaveBoard(OUT, board)

# for sch.py
with open(os.path.join(HERE, 'host', 'design.json'), 'w') as f:
  json.dump({'sheets': SHEETS, 'parts': design, 'uid': {s: uid('sheet:' + s) for s in SHEETS}}, f, indent=1)

# PCBWay's BOM: one line per part number
groups = {}
for ref, value, fp, side, tht, c in parts:
  g = groups.setdefault((c[2], fp), {'refs': [], 'value': value, 'fp': fp, 'side': side, 'tht': tht, 'c': c})
  g['refs'].append(ref)
os.makedirs(os.path.join(HERE, 'host', 'out'), exist_ok=True)
with open(os.path.join(HERE, 'host', 'out', 'host-bom.csv'), 'w', newline='') as f:
  w = csv.writer(f)
  w.writerow(['Item #', 'Designator', 'Qty', 'Manufacturer', 'Mfg Part #', 'Description / Value', 'Package/Footprint',
              'Type', 'Your Instructions / Notes'])
  key = lambda g: (g['tht'], g['refs'][0][0], len(g['refs'][0]), g['refs'][0])
  for i, g in enumerate(sorted(groups.values(), key=key)):
    desc, mfr, mpn, notes = g['c']
    refs = sorted(g['refs'], key=lambda r: (len(r), r))
    w.writerow([i + 1, ','.join(refs), len(refs), mfr, mpn, desc, g['fp'], 'THT' if g['tht'] else 'SMD', notes])

# the matrix, for the MCU's firmware and the docs
with open(os.path.join(HERE, 'host', 'matrix.md'), 'w') as f:
  f.write('# Key matrix\n\nRows R0-R7 = PB12 PB13 PB14 PB15 PB0 PB1 PB3 PB4 (inputs, pull-up). '
          'Columns C0-C8 = PA0 PA1 PA8 PA11 PA12 PA15 PC13 PC14 '
          'PC15 (one driven low at a time).\n\n| | ' + ' | '.join('C%d' % c for c in range(COLS)) + ' |\n')
  f.write('|---' * (COLS + 1) + '|\n')
  for r in range(ROWS):
    f.write('| R%d | ' % r + ' | '.join(slots.get((c, r), '') for c in range(COLS)) + ' |\n')
print('wrote', OUT, len(list(board.GetFootprints())), 'footprints', len(nets), 'nets')
