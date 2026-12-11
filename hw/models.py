#!/usr/bin/env python3
# Simple 3D models (VRML) for the renders, where KiCad has none: the EC11 encoder with a knob, a 6mm snap dome, and
# the screen board on its standoffs (the 4" one: for the picture only, it's not a part of this board).
# Writes lib/synth.3dshapes/. Sizes in mm; KiCad reads VRML in 0.1" units, so they're scaled on the way out.
import math
import os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lib', 'synth.3dshapes')


def box(x0, x1, y0, y1, z0, z1):
  pts = [(x, y, z) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
  faces = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
  return pts, faces


def lathe(cx, cy, profile, n=40):
  # a solid of revolution about (cx, cy): profile is [(r, z), ...] from the bottom center up to the top center
  pts, faces = [], []
  for r, z in profile:
    for i in range(n):
      a = 2 * math.pi * i / n
      pts.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
  for k in range(len(profile) - 1):
    for i in range(n):
      j = (i + 1) % n
      faces.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
  return pts, faces


def cyl(cx, cy, r, z0, z1, n=40):
  return lathe(cx, cy, [(0, z0), (r, z0), (r, z1), (0, z1)], n)


def shape(mesh, color, shine=0.3):
  pts, faces = mesh
  s = 1 / 2.54
  coords = ', '.join('%.4f %.4f %.4f' % (x * s, y * s, z * s) for x, y, z in pts)
  idx = ', '.join(' '.join(str(i) for i in f) + ' -1' for f in faces)
  r, g, b = color
  return ('Shape {\n  appearance Appearance { material Material {\n'
          '    diffuseColor %.3f %.3f %.3f specularColor %.2f %.2f %.2f shininess %.2f } }\n'
          '  geometry IndexedFaceSet { solid FALSE creaseAngle 0.6\n'
          '    coord Coordinate { point [ %s ] }\n    coordIndex [ %s ] }\n}\n') % (r, g, b, shine, shine, shine, shine,
                                                                                 coords, idx)


def write(name, shapes):
  with open(os.path.join(OUT, name), 'w') as f:
    f.write('#VRML V2.0 utf8\n# esp32s3synth: hw/models.py\n' + ''.join(shapes))


STEEL = (0.62, 0.63, 0.65)
BLACK = (0.06, 0.06, 0.07)
DARK = (0.13, 0.13, 0.14)
WHITE = (0.92, 0.92, 0.9)
BRASS = (0.78, 0.62, 0.3)


def encoder():
  # EC11, 20mm shaft, as the footprint has it: the origin is pin A, the shaft at (7.5, 2.5) (model y is up: -2.5)
  cx, cy = 7.5, -2.5
  knob = lathe(cx, cy, [(0, 7), (7, 7), (7.2, 7.4), (7.2, 19), (6.8, 20.5), (6.2, 21), (0, 21)], 64)
  return [
    shape(box(cx - 6, cx + 6, cy - 6.7, cy + 6.7, 0, 6.5), STEEL, 0.6),  # the metal frame
    shape(box(cx - 5.6, cx + 5.6, cy - 6.3, cy + 6.3, 0, 6.6), DARK),  # its plastic base, seen through
    shape(cyl(cx, cy, 3.5, 6.5, 7.5), STEEL, 0.6),  # the bushing, under the knob
    shape(knob, BLACK, 0.2),
    shape(box(cx - 0.4, cx + 0.4, cy + 1.5, cy + 6.0, 21, 21.08), WHITE),  # its pointer
  ]


def dome():
  # a 6mm 4-leg snap dome is close to round, from above: a shallow cap, 0.5mm high
  prof =[(0, 0.05), (3, 0.05)] + [(3 * math.sin(math.pi / 2 * k / 8), 0.05 + 0.5 * math.cos(math.pi / 2 * k / 8))
                                   for k in range(8, -1, -1)]
  return [shape(lathe(0, 0, prof, 48), (0.45, 0.46, 0.48), 0.5)]


def screen():
  # the 4" board (112.21 x 61.04, holes 4mm in), face up on 14mm standoffs, centered on the origin; x from its USB-C
  # end (on the left). Its glass from x 8.82 (94.57 long, as wide as the board), the picture from 16.07 to 101.89 and
  # 1.93 to 59.11 (fm1buddy's case, from LCDwiki's drawings)
  w, h, z = 112.21, 61.04, 14
  x0, y0 = -w / 2, -h / 2
  out = [shape(box(x0, x0 + w, y0, y0 + h, z, z + 1.6), (0.1, 0.1, 0.12), 0.2)]  # its PCB
  for hx, hy in [(4, 4), (108.21, 4), (4, 57.04), (108.21, 57.04)]:
    out.append(shape(cyl(x0 + hx, y0 + hy, 2.75, 0, z, 6), BRASS, 0.7))  # hex standoffs
  g0, g1 = x0 + 8.82, x0 + 8.82 + 94.57
  out.append(shape(box(g0, g1, y0, y0 + h, z + 1.6, z + 6.2), (0.85, 0.85, 0.86), 0.4))  # the display's frame
  out.append(shape(box(g0, g1, y0, y0 + h, z + 6.2, z + 6.45), (0.01, 0.01, 0.015), 0.15))  # its glass
  # the picture: a dark screen, with a few bars and boxes for a synth's UI
  px0, px1, py0, py1, t = x0 + 16.07, x0 + 101.89, y0 + 1.93, y0 + 59.11, z + 6.47
  out.append(shape(box(px0, px1, py0, py1, t - 0.01, t), (0.02, 0.03, 0.07), 0.1))
  pw, ph = px1 - px0, py1 - py0
  ui = [(0.03, 0.88, 0.97, 0.96, (0.95, 0.54, 0.24))]  # a title bar
  for i in range(6):  # six operators' levels
    lv = [0.7, 0.45, 0.85, 0.3, 0.6, 0.5][i]
    ui.append((0.05 + i * 0.075, 0.2, 0.05 + i * 0.075 + 0.05, 0.2 + 0.55 * lv, (0.21, 0.7, 0.49)))
  for i in range(40):  # a waveform
    u = 0.55 + i * 0.01
    v = 0.48 + 0.2 * math.sin(i / 40 * 4 * math.pi) * (1 - i / 60)
    ui.append((u, v, u + 0.012, v + 0.03, (0.36, 0.67, 0.95)))
  ui.append((0.03, 0.08, 0.97, 0.1, (0.3, 0.32, 0.4)))  # a rule
  for u0, v0, u1, v1, c in ui:
    out.append(shape(box(px0 + u0 * pw, px0 + u1 * pw, py0 + v0 * ph, py0 + v1 * ph, t, t + 0.02), c, 0.1))
  return out


if __name__ == '__main__':
  os.makedirs(OUT, exist_ok=True)
  write('EC11_Knob.wrl', encoder())
  write('SnapDome_6mm.wrl', dome())
  write('ScreenBoard_4in.wrl', screen())
  print('wrote', OUT)
