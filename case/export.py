# The host board's parts, where the case needs them: read from hw/host/host.kicad_pcb (KiCad's Python), written to
# board.scad for esp32s3synth-case.scad. Run after the board changes (case/build.sh does).
import os
import sys

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
PCB = os.path.join(HERE, '..', 'hw', 'host', 'host.kicad_pcb')
SCREEN_AT = (1, 1)  # gen.py's: the screen boards' shared corner
ENC_SHAFT = (7.5, 2.5)  # an EC11 footprint's shaft, from its origin (pin A)

b = pcbnew.LoadBoard(PCB)
fps = {f.GetReference(): f for f in b.GetFootprints()}


def mm(v):
  return round(pcbnew.ToMM(v), 3)


def pos(f):
  p = f.GetPosition()
  return mm(p.x), mm(p.y)


def court(f):
  r = f.GetCourtyard(pcbnew.F_CrtYd).BBox()
  return mm(r.GetLeft()), mm(r.GetTop()), mm(r.GetRight()), mm(r.GetBottom())


def refs(prefix):
  return sorted((r for r in fps if r.startswith(prefix) and r[len(prefix) :].isdigit()), key=lambda r: int(r[len(prefix) :]))


def val(x):
  if isinstance(x, (list, tuple)):
    return v(x)
  if isinstance(x, bool):
    return 'true' if x else 'false'
  return '"%s"' % x if isinstance(x, str) else repr(x)


def v(xs):
  return '[' + ', '.join(val(x) for x in xs) + ']'


# Where the base can hold the board up from under it (keys and buttons are pressed: a long board bends): points
# clear of every pad, the back's parts (courtyards) and the LEDs' holes, one to a cell of the area with keys
def supports(cell=24, clear=1.2, r=2.5):
  keep = []
  for f in b.GetFootprints():
    for p in f.Pads():
      bb = p.GetBoundingBox()
      keep.append((mm(bb.GetLeft()), mm(bb.GetTop()), mm(bb.GetRight()), mm(bb.GetBottom())))
    c = f.GetCourtyard(pcbnew.B_CrtYd).BBox()
    if c.GetWidth():
      keep.append((mm(c.GetLeft()), mm(c.GetTop()), mm(c.GetRight()), mm(c.GetBottom())))
    if f.IsFlipped() or 'ReverseMount' in str(f.GetFPID().GetLibItemName()):
      c = f.GetBoundingBox(False)
      keep.append((mm(c.GetLeft()), mm(c.GetTop()), mm(c.GetRight()), mm(c.GetBottom())))
  def free(x, y):
    return all(x < a - r - clear or x > c + r + clear or y < b_ - r - clear or y > d + r + clear for a, b_, c, d in keep)
  out = []
  for cx in range(0, int(W), cell):
    for cy in range(45, int(H) - 8, cell // 2):
      best = None
      for dx in range(0, cell, 1):
        for dy in range(0, cell // 2, 1):
          x, y = cx + dx, cy + dy
          if 8 < x < W - 8 and free(x, y):
            d = (dx - cell / 2) ** 2 + (dy - cell / 4) ** 2
            if best is None or d < best[0]:
              best = (d, x, y)
      if best and all((best[1] - x) ** 2 + (best[2] - y) ** 2 >= 10 ** 2 for x, y in out):  # (10mm apart at least)
        out.append([best[1], best[2]])
  return out


bb = b.GetBoardEdgesBoundingBox()
W, H = mm(bb.GetWidth()) - 0.1, mm(bb.GetHeight()) - 0.1
out = ['// made by export.py from hw/host/host.kicad_pcb: don\'t edit. x right, y down the board (as KiCad), mm', '']
out.append('BOARD = %s;' % v([mm(bb.GetWidth()) - 0.1, mm(bb.GetHeight()) - 0.1]))
out.append('SCREEN_AT = %s;' % v(SCREEN_AT))
out.append('HOLES = %s;  // the host board\'s M3 holes' % v([pos(fps[r]) for r in refs('H') if fps[r].GetValue() == 'M3']))
enc = [fps[r] for r in refs('E')]
out.append('KNOBS = %s;  // the encoders\' shafts' % v([[pos(f)[0] + ENC_SHAFT[0], pos(f)[1] + ENC_SHAFT[1]] for f in enc]))
leds = [fps[r] for r in refs('LED')]
out.append('KNOB_LEDS = %s;  // beside each knob (the rest are under the caps)' % v([pos(f) for f in leds[: len(enc)]]))
sw = [fps[r] for r in refs('K')]
out.append('BUTTONS = %s;  // [x, y, name]' % v([[*pos(f), f.GetValue()] for f in sw if len(f.GetValue()) == 1]))
keys = [f for f in sw if len(f.GetValue()) > 1]
out.append('KEYS = %s;  // [x, y, name, black]' % v([[*pos(f), f.GetValue(), 's' in f.GetValue()] for f in keys]))
jacks = [f for f in fps.values() if 'Jack_3.5mm' in str(f.GetFPID().GetLibItemName())]
out.append('JACKS = %s;  // [x, name]: on the top edge' % v(sorted([[pos(f)[0], f.GetValue()] for f in jacks])))
u = court(fps['J9'])
out.append('USB_A = %s;  // [y of its middle, x its back reaches]: on the left edge' % v([(u[1] + u[3]) / 2, u[2]]))
j = court(fps['J11'])
out.append('LINK = %s;  // the LINK header (not fitted): x0, y0, x1, y1' % v(list(j)))
out.append('SUPPORTS = %s;  // under the board: clear of its parts' % v(supports()))
open(os.path.join(HERE, 'board.scad'), 'w').write('\n'.join(out) + '\n')
print('board.scad: %d knobs, %d buttons, %d keys, %d jacks' % (len(enc), len([f for f in sw if len(f.GetValue()) == 1]), len(keys), len(jacks)), file=sys.stderr)
