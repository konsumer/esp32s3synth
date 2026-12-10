# Generate the host board (hw/host/host.kicad_pcb): parts placed and connected by net, not yet routed (route.py).
# Run with KiCad's own Python: hw/build.sh
#
# The host board carries a Freenove ESP32-S3 display board (2.8" FNK0104B, 3.5" FNK0104N or 4" FNK0104S) on standoffs,
# and everything a FM-1 style synth needs around it:
#
#   8 encoders (with push) and 41 keys/buttons, read by a CH32V203 as an 8x9 diode matrix, on I2C (screen's I2C port)
#   PCM5102A stereo DAC (I2S from the screen's I/O and UART ports) to a 3.5mm line/headphone out
#   MIDI in and out on 3.5mm TRS (type A) to the ESP32 directly
#
# Origin top-left, y down, mm. Top (F) side: key contacts, encoders, jacks, cable connectors. Every SMD part is on the
# back (B), so a rubber keypad or dome sheet lies flat on the front, and assembly is one-sided.

import csv
import json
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
SX, SY = 104, 38  # the screen board's center (all three sizes)

# the screen boards' mounting holes (3.2mm), from fm1buddy's case: centered on the board, so all three share (SX, SY)
SCREENS = {
  '2.8': (78, 42),
  '3.5': (94.5, 47.9),
  '4': (104.21, 53.04),
}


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
}
BY_FP = {
  'Rotary_Encoder:RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm': (
    'Rotary encoder with push switch, vertical, 20mm D shaft, 20 detents', 'Any (EC11 compatible)', 'EC11 with switch',
    'Any EC11-compatible encoder with push switch (Alps EC11E series or a clone): please quote the cheapest'),
  'synth:Jack_3.5mm_CUI_SJ1-3523N_Horizontal_Edge': ('3.5mm stereo jack, through-hole', 'CUI Devices',
                                                          'SJ1-3523N', ''),
  'Connector_JST:JST_PH_S4B-PH-K_1x04_P2.00mm_Horizontal': ('JST PH 4-pin side entry, through-hole', 'JST',
                                                            'S4B-PH-K-S(LF)(SN)', ''),
}
BY_VALUE = {
  '1N4148W': ('Switching diode 100V 150mA SOD-123', 'Diodes Inc', '1N4148W-7-F', ''),
  'CH32V203C8T6': ('RISC-V MCU 64K flash, LQFP-48', 'WCH', 'CH32V203C8T6', 'Blank: programmed over SWD later'),
  'PCM5102A': ('Stereo audio DAC, I2S, TSSOP-20', 'Texas Instruments', 'PCM5102APWR', ''),
  'HCPL-060L': ('Optocoupler 10MBd logic output, 3.3V, SOIC-8', 'Broadcom', 'HCPL-060L-500E', ''),
  'BLM18PG221SN1D': ('Ferrite bead 220R at 100MHz, 1.4A, 0603', 'Murata', 'BLM18PG221SN1D',
                     'Any 0603 bead of about 220R at 100MHz'),
}
parts = []  # (ref, value, footprint, side, tht, (description, manufacturer, mpn, notes))


def catalog(fp_id, value):
  if fp_id in BY_FP:
    return BY_FP[fp_id]
  if fp_id.startswith('Resistor_SMD:'):
    return ('Resistor %s 1%% 0603' % value, 'Yageo', 'RC0603FR-07%s' % R_MPN[value], 'Any 0603 1% equivalent')
  if fp_id.startswith('Capacitor_SMD:'):
    d, m = CAPS[value]
    return ('Capacitor ' + d, 'Samsung', m, 'Any equivalent')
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
  'Connector_JST': 'Connector_Generic:Conn_01x04',
  'Connector_PinHeader_2.54mm': 'Connector_Generic:Conn_01x04',
  'MountingHole': 'Mechanical:MountingHole',
}
SYM_BY_VALUE = {
  'CH32V203C8T6': 'MCU_WCH_RiscV:CH32V203CxTx',
  'PCM5102A': 'Audio:PCM5102A',
  'HCPL-060L': 'Isolator:HCPL-0601',  # (KiCad has no HCPL-060L: the 3.3V one, the same pins)
  'BLM18PG221SN1D': 'Device:FerriteBead',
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
                 'dnp': ref == 'J7', 'in_bom': ref != 'J7' and not fp.IsExcludedFromBOM()})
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


def text(s, x, y, size=1.2, back=False):
  t = pcbnew.PCB_TEXT(board)
  t.SetText(s)
  t.SetPosition(pt(x, y))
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

outline()

# ------------------------------------------------------------------------------------------------ matrix ---
# Rows are inputs with pull-ups (PA0-PA7), one column at a time is driven low. Each switch: row -> diode -> switch ->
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


def diode(x, y, anode, cathode, rot=0):
  nd[0] += 1
  place(DIODE, 'D%d' % nd[0], '1N4148W', x, y, rot, back=True, pads={'1': cathode, '2': anode})


nk = [0]


def key(label, x, y, col, row, silk=None, dy=5.2):
  nk[0] += 1
  r, c = take(col, row, label)
  sw = 'SW_%s' % label
  place('synth:KeyPad_6mm', 'K%d' % nk[0], label, x, y, pads={'1': sw, '2': c})
  diode(x, y + dy, r, sw)
  if silk:
    text(silk, x, y - 5.2, 1.0)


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
  place(ENC, 'E%d' % ne[0], 'EC11 ' + label, cx - 7.5, cy - 2.5, pads={'A': a, 'B': b, 'C': c, 'S1': s, 'S2': cs})
  diode(cx - 3.6, cy, ra, a, rot=90)
  diode(cx, cy, rb, b, rot=90)
  diode(cx + 3.6, cy, rs, s, rot=90)
  text(label, cx, cy - 9.2, 1.2)


# left: MASTER SELECT / PRESETS ALGORITHM (a channel between the rows for the screen board's USB-C plug), OCT- OCT+
encoder('MASTER', 14, 16, 0)
encoder('SELECT', 36, 16, 1)
encoder('PRESETS', 14, 60, 2)
encoder('ALGORITHM', 36, 60, 3)
# right: KNOB1-4
for i in range(4):
  encoder('KNOB%d' % (i + 1), 175 + 19 * i, 16, 4 + i)

# the rest go in columns 3-8, in this order (8 to a column)
switches = []
BUTTONS = [['FX', 'SCL', 'ENV', 'LFO', 'EDIT', 'GLO'], ['HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY', 'REC']]
for ri, names in enumerate(BUTTONS):
  for ci, n in enumerate(names):
    switches.append((n, 174.75 + 11.5 * ci, 37 + 13 * ri, n))
switches.append(('OCT-', 14, 79, 'OCT-'))
switches.append(('OCT+', 36, 79, 'OCT+'))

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
  key(label.replace('#', 's'), x, y, 3 + k // 8, k % 8, silk, dy=4.6 if y == BLACK_Y else 5.2)

# ---------------------------------------------------------------------------------------------- the MCU ---
SHEET[0] = 'MCU'
# CH32V203C8T6 (LQFP48, the STM32F103C8 pinout). Rows PA0-PA7, columns PB0 PB1 PB10-PB15 PA8, I2C1 (slave) PB6/PB7,
# INT (to the ESP32, open drain, active low) PB8, the DAC's soft mute PB9, SWD PA13/PA14 (WCH-LinkE)
COL_PINS = ['18', '19', '21', '22', '25', '26', '27', '28', '29']
mcu = {'1': '+3V3', '7': 'NRST', '8': 'GND', '9': '+3V3', '23': 'GND', '24': '+3V3', '35': 'GND', '36': '+3V3',
       '47': 'GND', '48': '+3V3', '44': 'BOOT0', '42': 'SCL', '43': 'SDA', '45': 'INT', '46': 'XSMT', '34': 'SWDIO',
       '37': 'SWCLK'}
for r in range(ROWS):
  mcu[str(10 + r)] = 'R%d' % r
for c, p in enumerate(COL_PINS):
  mcu[p] = 'C%d' % c
UX, UY = 104, 46
place('Package_QFP:LQFP-48_7x7mm_P0.5mm', 'U1', 'CH32V203C8T6', UX, UY, back=True, pads=mcu)

R0603 = 'Resistor_SMD:R_0603_1608Metric'
C0603 = 'Capacitor_SMD:C_0603_1608Metric'
C0805 = 'Capacitor_SMD:C_0805_2012Metric'
nr, nc_ = [0], [0]


def res(value, x, y, a, b, rot=0):
  nr[0] += 1
  place(R0603, 'R%d' % nr[0], value, x, y, rot, back=True, pads={'1': a, '2': b}, hide_ref=True)


def cap(value, x, y, a, b='GND', rot=0, big=False):
  nc_[0] += 1
  place(C0805 if big else C0603, 'C%d' % nc_[0], value, x, y, rot, back=True, pads={'1': a, '2': b}, hide_ref=True)


for i, (x, y) in enumerate([(UX - 6, UY - 3), (UX + 6, UY + 3), (UX - 3, UY + 6), (UX + 3, UY - 6)]):
  cap('100nF', x, y, '+3V3', rot=90 if i < 2 else 0)
cap('10uF', UX - 8, UY + 8, '+3V3', big=True)
cap('100nF', UX - 9, UY - 8, 'NRST')
res('10k', UX + 8, UY - 8, 'BOOT0', 'GND')
swd = place('Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical', 'J7', 'SWD', 132, 52,
      pads={'1': '+3V3', '2': 'SWDIO', '3': 'SWCLK', '4': 'GND'})
swd.SetExcludedFromPosFiles(True)  # pads only: not fitted
swd.SetExcludedFromBOM(True)
swd.SetDNP(True)
text('SWD: 3V3 DIO CLK GND', 132, 47.5, 0.8)

# --------------------------------------------------------------------------------------- the screen board ---
SHEET[0] = 'Screen board'
# Cables (JST PH 2.0, 4 pins) to the screen board's ports. Its pins, from its silkscreen (check the order on yours,
# and that the cable isn't crossed, before powering up):
#   I2C   3.3V GND IO15(SCL) IO16(SDA)   the touch panel's bus too; its 3.3V powers this board (on battery too)
#   I/O   IO2 IO3 IO14 IO21              all four are the ESP32's, so firmware picks what each does: here I2S BCK and
#                                        LRCK, MIDI out, and the MCU's INT
#   UART  RXD TXD GND 5V                 RXD is MIDI in; TXD is I2S data (its boot messages
#                                        reach only the DAC, which is muted then, not MIDI out); 5V not used
PH = 'Connector_JST:JST_PH_S4B-PH-K_1x04_P2.00mm_Horizontal'
place(PH, 'J1', 'I2C', 100, 26, pads={'1': '+3V3', '2': 'GND', '3': 'SCL', '4': 'SDA'})
place(PH, 'J2', 'IO', 112, 26, pads={'1': 'I2S_BCK', '2': 'I2S_LRCK', '3': 'MIDI_TX', '4': 'INT'})
place(PH, 'J3', 'UART', 96, 58, pads={'1': 'MIDI_RX', '2': 'I2S_DIN', '3': 'GND'})
text('I2C', 103, 35, 0.8)
text('IO', 115, 35, 0.8)
text('UART', 99, 67, 0.8)

# screen standoffs, for each size
nh = 4
for size, (dx, dy) in SCREENS.items():
  for sx in (-1, 1):
    for sy in (-1, 1):
      nh += 1
      # (no courtyard: the sizes' holes are close, but only one size is ever fitted)
      place('synth:MountingHole_3.2mm_M3_NoCourtyard', 'H%d' % nh, 'M3 ' + size + '"',
            SX + sx * dx / 2, SY + sy * dy / 2, hide_ref=True)
  text(size + '"', SX - dx / 2 + 4.5, SY - dy / 2, 0.8)
# the host board's own
for i, (x, y) in enumerate([(4.5, 4.5), (W - 4.5, 4.5), (4.5, H - 4.5), (W - 4.5, H - 4.5)]):
  place('MountingHole:MountingHole_3.2mm_M3', 'H%d' % (i + 1), 'M3', x, y, hide_ref=True)

# ------------------------------------------------------------------------------------------------- power ---
SHEET[0] = 'Power'
# 3.3V from the screen board (its I2C port, J1: the board's own regulator, so it's there on battery too). This board
# takes about 40-50mA. A bulk capacitor where it comes in.
cap('10uF', 103, 31, '+3V3', big=True)

# ----------------------------------------------------------------------------------------------- the DAC ---
SHEET[0] = 'Audio'
# PCM5102A: I2S (its own clock from BCK: SCK to ground), 2.1Vrms out, through an RC to the jack
DX, DY = 128, 30
place('Package_SO:TSSOP-20_4.4x6.5mm_P0.65mm', 'U2', 'PCM5102A', DX, DY, back=True, pads={
  '1': '+3V3', '2': 'CAPP', '3': 'GND', '4': 'CAPM', '5': 'VNEG', '6': 'DAC_L', '7': 'DAC_R', '8': '+3V3A', '9': 'GND',
  '10': 'GND', '11': 'GND', '12': 'GND', '13': 'I2S_BCK', '14': 'I2S_DIN', '15': 'I2S_LRCK', '16': 'GND', '17': 'XSMT',
  '18': 'LDOO', '19': 'GND', '20': '+3V3'})
cap('100nF', DX - 5, DY - 4, '+3V3', rot=90)  # CPVDD
cap('2.2uF', DX - 5, DY, 'CAPP', 'CAPM', rot=90)
cap('2.2uF', DX - 5, DY + 4, 'VNEG', rot=90)
cap('100nF', DX + 5, DY - 4, '+3V3', rot=90)  # DVDD
cap('1uF', DX + 5, DY, 'LDOO', rot=90)
# AVDD through a ferrite bead: the ESP32's 3.3V (Wi-Fi bursts) kept out of the analog side
place('Inductor_SMD:L_0603_1608Metric', 'FB1', 'BLM18PG221SN1D', DX + 9, DY + 5, 90, back=True,
      pads={'1': '+3V3', '2': '+3V3A'}, hide_ref=True)
cap('10uF', DX + 5, DY + 5, '+3V3A', rot=90, big=True)  # AVDD
res('10k', DX + 9, DY, 'XSMT', 'GND', rot=90)  # muted until the MCU lets it play
res('470', DX - 3, DY - 9, 'DAC_L', 'OUT_L')
res('470', DX + 3, DY - 9, 'DAC_R', 'OUT_R')
cap('2.2nF', DX - 3, DY - 11, 'OUT_L')
cap('2.2nF', DX + 3, DY - 11, 'OUT_R')

# ----------------------------------------------------------------------------------------------- jacks ---
SHEET[0] = 'MIDI'
# 3.5mm TRS on the back edge (CUI SJ1-3523N: the plug goes in at the footprint's +y, so turned 180; its nose sticks
# out 1.8 past the edge)
JACK = 'synth:Jack_3.5mm_CUI_SJ1-3523N_Horizontal_Edge'  # KiCad's, without its edge notch
JY = 4.5
JD = dict(hide_ref=True)
place(JACK, 'J4', 'MIDI IN', 74, JY, 180, pads={'T': 'MIDI_IN_T', 'R': 'MIDI_IN_R'}, **JD)
place(JACK, 'J5', 'MIDI OUT', 90, JY, 180, pads={'T': 'MIDI_OUT_T', 'R': 'MIDI_OUT_R', 'S': 'GND'}, **JD)
place(JACK, 'J6', 'OUT', 128, JY, 180, pads={'T': 'OUT_L', 'R': 'OUT_R', 'S': 'GND'}, sheet='Audio', **JD)
for s, x in [('MIDI IN', 74), ('MIDI OUT', 90), ('OUT', 128)]:
  text(s, x, 15, 1.0)

# MIDI in (type A: ring = source, tip = sink) through an HCPL-060L (the 3.3V HCPL-0601, a 6N137 in SO-8)
OX, OY = 76, 24
place('Package_SO:SOIC-8_3.9x4.9mm_P1.27mm', 'U4', 'HCPL-060L', OX, OY, back=True, pads={
  '2': 'OPTO_A', '3': 'MIDI_IN_T', '5': 'GND', '6': 'MIDI_RX', '7': '+3V3', '8': '+3V3'})
res('220', OX - 4, OY - 8, 'MIDI_IN_R', 'OPTO_A')
diode(OX + 4, OY - 8, 'MIDI_IN_T', 'OPTO_A')  # across the LED, backwards
res('1k', OX + 8, OY, 'MIDI_RX', '+3V3', rot=90)
cap('100nF', OX + 8, OY + 5, '+3V3', rot=90)
# MIDI out at 3.3V (the MIDI spec's 33 and 10 ohms)
res('33', 90, 16 + 4, '+3V3', 'MIDI_OUT_R')
res('10', 90, 16 + 7, 'MIDI_TX', 'MIDI_OUT_T')

text('esp32s3synth host v0.1', SX, SY + 26, 1.2, back=True)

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
  f.write('# Key matrix\n\nRows R0-R7 = PA0-PA7 (inputs, pull-up). Columns C0-C8 = PB0 PB1 PB10 PB11 PB12 PB13 PB14 PB15 '
          'PA8 (one driven low at a time).\n\n| | ' + ' | '.join('C%d' % c for c in range(COLS)) + ' |\n')
  f.write('|---' * (COLS + 1) + '|\n')
  for r in range(ROWS):
    f.write('| R%d | ' % r + ' | '.join(slots.get((c, r), '') for c in range(COLS)) + ' |\n')
print('wrote', OUT, len(list(board.GetFootprints())), 'footprints', len(nets), 'nets')
