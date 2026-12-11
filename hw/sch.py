# Draw the schematic (hw/host/host.kicad_sch and a sheet per function) from host/design.json, which gen.py writes from
# the same parts and nets it puts on the board. Every pin gets a short wire and a global label with its net's name (no
# wires between parts: the labels connect them), or a no-connect flag. hw/build.sh runs it, then checks it (ERC, and the
# board against it).
import json
import os
import sys
import uuid
from sexpr import Q, dump
from symlib import flatten, pins_of, props

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'host')
VERSION, GENERATOR = '20250114', '9.0'
GRID = 2.54
STUB = 2.54
TITLE = 'esp32s3synth host'
REV = '0.1'
PAPERS = [('A4', 297, 210), ('A3', 420, 297), ('A2', 594, 420), ('A1', 841, 594)]

# what each sheet says about itself
NOTES = {
  'Power': '3.3V comes from the screen board (its I2C port, J1), from its own regulator: there on battery too.\n'
           'About 40mA, up to 90mA driving headphones loud. The codec\'s analog side gets it through a ferrite bead\n'
           '(+3V3A). 5V comes from the screen board\'s UART port (J3), from its USB-C only (not on battery): for the\n'
           'USB host port and the LEDs.',
  'MCU': 'CH32V203: reads the key matrix (rows PB12-15 PB0 PB1 PB3 PB4 with pull-ups, columns PA0 PA1 PA8 PA11 PA12 PA15 PC13-15 driven low), MIDI\n'
         '(USART3: PB10 TX, PB11 RX), USB host (PB6/PB7), the LEDs (PB5) and sync out (PB2, BOOT1 too), and talks to the ESP32\n'
         'over LINK: one wire, half duplex (USART1: PA10 RX, PA9 TX through 1k). LINK is BOOT0 too: the ESP32\n'
         'drives NRST (its IO3) and holds LINK low to start the app, or leaves it high (10k) for the ROM bootloader,\n'
         'which it programs it through. 8MHz crystal (Y1) for USB. J7: SWD pads (not fitted), a fallback. J11, the LINK header: its spare pins on 2.54mm holes: I2C (PB8/PB9), UART (PA2/PA3), SPI (PA4-PA7), ADC (PA2-PA7).',
  'Keys and encoders': 'Each switch: row -> diode -> switch -> column. An encoder\'s common pin is a column, A and B '
                       'go\n'
                       'through diodes to two rows. The keys are bare contact pads (domes or a carbon-pill keypad).\n'
                       'The map of rows and columns: hw/host/matrix.md',
  'Audio': 'ES8388 codec, as its datasheet\'s typical circuit: DAC to the headphone/line out (47uF, 10R), ADC from '
           'the\nline in (6dB pad, 1uF). The ESP32 sets it up over I2C (address 0x10). The codec is the I2S master, '
           'on its own\n12.288MHz oscillator (X1: 48kHz), so the ESP32 needs only BCK, LRCK and the two data '
           'lines.\n'
           'Analog and headphone supply (+3V3A) through a ferrite bead.',
  'MIDI': '3.5mm TRS, type A (tip = sink / pin 5, ring = source / pin 4).\n'
          'In: through the HCPL-060L (3.3V, 6N137 in SO-8; the symbol is the HCPL-0601\'s, the same pins) to the MCU.\n'
          'Out: 3.3V, the MIDI spec\'s 33 and 10 ohms.',
  'Screen board': 'Cables (1.25mm, 4 pins, pin 1 to pin 1) to the Freenove ESP32-S3 display board\'s ports:\n'
                  '  J1 I2C: 3.3V (powers this board), GND, SCL, SDA\n'
                  '  J2 I/O: IO2 (LINK), IO3 (the MCU\'s NRST), IO14 (BCK), IO21 (LRCK)\n'
                  '  J3 UART: 5V (USB host, LEDs), GND, TXD (I2S data to the DAC), RXD (I2S data from the ADC)\n'
                  'H1-H4: this board\'s holes (H1, top left: the screen boards\' too). H5-H10: the other standoffs\n'
                  'for the 2.8" and 4" boards.',
  'USB and sync': 'USB host (J9, type A): the MCU\'s USBFS (PB6 DM, PB7 DP), 5V through a 0.5A PTC.\n'
                  'Sync out (J10, 3.5mm): a 3.3V pulse on the tip, from PB2 through 1k.',
  'LEDs': 'SK6812MINI-Es (WS2812-style, reverse mount: on the back, through a hole) in one chain on 5V: KNOB1-8, buttons A-N, then the keys low to high (49). The data from\n'
          'PB5 through a 74AHCT1G125 (3.3V to 5V levels) and 33R. Each LED has a 100nF; firmware keeps them dim.',
}


def uid(s):
  return str(uuid.uuid5(uuid.NAMESPACE_URL, 'esp32s3synth:' + s))


def snap(v):
  return round(round(v / GRID) * GRID, 2)


def num(v):
  v = round(v, 4)
  return str(int(v)) if v == int(v) else str(v)


# outward from a pin's end (away from the body), in the schematic's axes (y down), for the pin's angle in the library's
OUTWARD = {0: (-1, 0), 90: (0, 1), 180: (1, 0), 270: (0, -1)}
LABEL_ANGLE = {(-1, 0): 180, (1, 0): 0, (0, 1): 270, (0, -1): 90}


def label_len(net):
  return len(net) * 1.0 + 4


# ------------------------------------------------------------------------------------------- writing ---
def font(size=1.27):
  return ['font', ['size', num(size), num(size)]]


def prop(name, value, x, y, angle=0, hide=False, justify=None):
  eff = ['effects', font()]
  if justify:
    eff.append(['justify'] + justify)
  if hide:
    eff.append(['hide', 'yes'])
  return ['property', Q(name), Q(value), ['at', num(x), num(y), str(angle)], eff]


def wire(a, b):
  return ['wire', ['pts', ['xy', num(a[0]), num(a[1])], ['xy', num(b[0]), num(b[1])]],
          ['stroke', ['width', '0'], ['type', 'default']], ['uuid', Q(uid('w:%s:%s' % (a, b)))]]


def glabel(net, x, y, angle, key):
  just = ['left'] if angle in (0, 90) else ['right']
  return ['global_label', Q(net), ['shape', 'passive'], ['at', num(x), num(y), str(angle)],
          ['fields_autoplaced', 'yes'], ['effects', font(), ['justify'] + just], ['uuid', Q(uid('gl:' + key))],
          prop('Intersheetrefs', '${INTERSHEET_REFS}', x, y, 0, hide=True)]


def no_connect(x, y, key):
  return ['no_connect', ['at', num(x), num(y)], ['uuid', Q(uid('nc:' + key))]]


def text(s, x, y, size=1.27, key=''):
  return ['text', Q(s), ['exclude_from_sim', 'no'], ['at', num(x), num(y), '0'],
          ['effects', font(size), ['justify', 'left', 'top']], ['uuid', Q(uid('t:' + key))]]


def header(file_uuid, paper, title):
  return ['kicad_sch', ['version', VERSION], ['generator', Q('esp32s3synth')], ['generator_version', Q(GENERATOR)],
          ['uuid', Q(file_uuid)], ['paper', Q(paper)],
          ['title_block', ['title', Q(title)], ['rev', Q(REV)], ['company', Q('esp32s3synth')],
           ['comment', '1', Q('Generated by hw/sch.py from hw/gen.py: edit those, not this')]]]


def save(tree, name):
  with open(os.path.join(OUT, name), 'w') as f:
    f.write(dump(tree) + '\n')


# --------------------------------------------------------------------------------------------- sheets ---
design = json.load(open(os.path.join(OUT, 'design.json')))
ROOT = uid('root')


class Item:
  """One unit of one part, its pins, and the room it takes (with its labels)."""

  def __init__(self, part, sym, unit, pins):
    self.part, self.sym, self.unit, self.pins = part, sym, unit, pins
    xs = [p[3] for p in pins] or [0]
    ys = [-p[4] for p in pins] or [0]
    # the body, roughly: the pins' ends, and a minimum for symbols with few pins
    self.x0, self.x1 = min(xs + [-2.54]), max(xs + [2.54])
    self.y0, self.y1 = min(ys + [-2.54]), max(ys + [2.54])
    room = {d: 0 for d in OUTWARD.values()}
    for p in pins:
      net = part['pins'].get(p[0])
      d = OUTWARD[p[5]]
      room[d] = max(room[d], STUB + (label_len(net) if net else 1))
    self.left = self.x0 - room[(-1, 0)] - 2
    self.right = self.x1 + room[(1, 0)] + 2
    self.top = self.y0 - room[(0, -1)] - 5  # and the reference above
    self.bottom = self.y1 + room[(0, 1)] + 5  # and the value below
    self.w, self.h = self.right - self.left, self.bottom - self.top


def layout(items, width):
  """Rows, left to right: [(item, x, y)] with the symbols' origins, and the height used."""
  out, x, y, row_h = [], 0, 0, 0
  for it in items:
    if x and x + it.w > width:
      x, y, row_h = 0, y + row_h, 0
    out.append((it, snap(x - it.left), snap(y - it.top)))
    x += it.w
    row_h = max(row_h, it.h)
  return out, y + row_h


def draw_sheet(sheet, parts, page, extra=()):
  embedded = {}
  items = []
  for part in parts:
    lib_id = part['symbol']
    lib, name = lib_id.split(':')
    if lib_id not in embedded:
      embedded[lib_id] = flatten(lib, name)
    sym = embedded[lib_id]
    for u, pins in sorted(pins_of(sym).items()):
      items.append(Item(part, sym, u, pins))
  items += list(extra)
  note = NOTES.get(sheet, '')
  note_h = 6 + 2.2 * note.count('\n')
  for paper, pw, ph in PAPERS:
    placed, used = layout(items, pw - 40)
    if used + note_h <= ph - 60:
      break
  ox, oy = snap(20), snap(20 + note_h)  # on the grid, so every pin is
  tree = header(uid('file:' + sheet), paper, TITLE + ': ' + sheet)
  libsyms = ['lib_symbols']
  for lib_id, sym in embedded.items():
    s = [x for x in sym]
    s[1] = Q(lib_id)
    libsyms.append(s)
  tree.append(libsyms)
  tree.append(text(note, 20, 15, 1.5, sheet))
  sheet_path = '/%s/%s' % (ROOT, design['uid'][sheet]) if sheet != 'root' else '/' + ROOT
  for it, x, y in placed:
    x, y = x + ox, y + oy
    part = it.part
    ref = part['ref']
    p = props(it.sym)
    multi = len(pins_of(it.sym)) > 1
    s = ['symbol', ['lib_id', Q(part['symbol'])], ['at', num(x), num(y), '0'], ['unit', str(it.unit)],
         ['exclude_from_sim', 'no'], ['in_bom', 'yes' if part.get('in_bom') else 'no'],
         ['on_board', 'no' if ref.startswith('#') else 'yes'], ['dnp', 'yes' if part.get('dnp') else 'no'],
         ['uuid', Q(uid('sym:' + ref + ('' if it.unit == 1 else ':%d' % it.unit)))],
         prop('Reference', ref, x, y + it.y0 - 1.5, justify=None),
         prop('Value', part['value'], x, y + it.y1 + 1.5),
         prop('Footprint', part.get('footprint', ''), x, y, hide=True),
         prop('Datasheet', p.get('Datasheet', '~'), x, y, hide=True),
         prop('Description', p.get('Description', ''), x, y, hide=True)]
    for k in ('MPN', 'Manufacturer'):
      if part.get(k):
        s.append(prop(k, part[k], x, y, hide=True))
    for pin in it.pins:
      s.append(['pin', Q(pin[0]), ['uuid', Q(uid('pin:%s:%s' % (ref, pin[0])))]])
    inst = ['path', Q(sheet_path), ['reference', Q(ref)], ['unit', str(it.unit)]]
    s.append(['instances', ['project', Q('host'), inst]])
    tree.append(s)
    for pin in it.pins:
      number, _, kind, px, py, angle, hidden = pin
      end = (x + px, y - py)
      net = part['pins'].get(number)
      key = '%s:%s:%s' % (sheet, ref, number)
      if net:
        d = OUTWARD[angle]
        tip = (end[0] + d[0] * STUB, end[1] + d[1] * STUB)
        tree.append(wire(end, tip))
        tree.append(glabel(net, tip[0], tip[1], LABEL_ANGLE[d], key))
      elif kind != 'no_connect':
        tree.append(no_connect(end[0], end[1], key))
    if multi:
      pass
  tree.append(['embedded_fonts', 'no'])
  return tree


def power_flags():
  """PWR_FLAGs for the nets nothing drives: 3.3V and GND (from a connector), the DAC's 3.3V (through the bead)."""
  out = []
  for i, net in enumerate(['+3V3', 'GND', '+3V3A', '+5V', 'VBUS']):
    out.append({'ref': '#FLG0%d' % (i + 1), 'value': 'PWR_FLAG', 'symbol': 'power:PWR_FLAG', 'footprint': '',
                'pins': {'1': net}})
  return out


by_sheet = {s: [] for s in design['sheets']}
for p in design['parts']:
  by_sheet[p['sheet']].append(p)
by_sheet['Power'] += power_flags()

for page, (sheet, fname) in enumerate(design['sheets'].items()):
  save(draw_sheet(sheet, by_sheet[sheet], page + 2), fname)

# the root: a sheet symbol for each
root = header(ROOT, 'A4', TITLE)
root.append(['lib_symbols'])
root.append(text('A host board for a Freenove ESP32-S3 display board (2.8" FNK0104B or 4" FNK0104S):\n'
                 'keys, encoders and LEDs, MIDI in and out, USB host and sync out (through a CH32V203), stereo\n'
                 'line in and headphone/line out (ES8388).\n'
                 'Generated: see hw/README.md',
                 20, 20, 1.5, 'root'))
for i, (sheet, fname) in enumerate(design['sheets'].items()):
  x, y = 20 + (i % 3) * 90, 45 + (i // 3) * 50
  root.append(['sheet', ['at', num(x), num(y)], ['size', '70', '30'], ['exclude_from_sim', 'no'], ['in_bom', 'yes'],
               ['on_board', 'yes'], ['dnp', 'no'], ['fields_autoplaced', 'yes'],
               ['stroke', ['width', '0.1524'], ['type', 'solid']], ['fill', ['color', '0', '0', '0', '0.0000']],
               ['uuid', Q(design['uid'][sheet])],
               prop('Sheetname', sheet, x, y - 0.7, justify=['left', 'bottom']),
               prop('Sheetfile', fname, x, y + 30.6, justify=['left', 'top']),
               ['instances', ['project', Q('host'), ['path', Q('/' + ROOT), ['page', Q(str(i + 2))]]]]])
root.append(['sheet_instances', ['path', Q('/'), ['page', Q('1')]]])
root.append(['embedded_fonts', 'no'])
save(root, 'host.kicad_sch')
print('wrote', os.path.join(OUT, 'host.kicad_sch'), 'and', len(design['sheets']), 'sheets')
sys.exit(0)
