# KiCad's symbol libraries: a symbol as a schematic embeds it, its pins and fields. Shared by gen.py (the board's
# fields, and the nets KiCad gives unused pins) and sch.py (the schematic).
from sexpr import Q, find, first, parse

SYMLIB = '/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols/'
libs = {}


def lib_symbol(lib, name):
  if lib not in libs:
    libs[lib] = parse(open(SYMLIB + lib + '.kicad_sym').read())[0]
  for s in find(libs[lib], 'symbol'):
    if s[1] == name:
      return s
  raise SystemExit('no symbol %s:%s' % (lib, name))


def flatten(lib, name):
  """The symbol as a schematic embeds it: a derived one ('extends') merged with its parent's drawing and pins."""
  s = lib_symbol(lib, name)
  ext = first(s, 'extends')
  if not ext:
    out = [x for x in s]
  else:
    parent = flatten(lib, ext[1])
    pname = parent[1]
    own = [x for x in s[2:] if not (isinstance(x, list) and x[0] in ('extends',))]
    own_keys = {x[0] for x in own if isinstance(x, list) and x[0] != 'property'}
    own_props = {x[1] for x in own if isinstance(x, list) and x[0] == 'property'}
    out = ['symbol', Q(name)]
    # as KiCad merges them: the parent's flags, the child's fields then the parent's it doesn't have, the parent's
    # drawing and pins
    skip = ('property', 'symbol')
    out += [x for x in parent[2:] if isinstance(x, list) and x[0] not in skip and x[0] not in own_keys]
    out += [x for x in own if isinstance(x, list) and x[0] == 'property']
    out += [x for x in parent[2:] if isinstance(x, list) and x[0] == 'property' and x[1] not in own_props]
    out += [x for x in own if not (isinstance(x, list) and x[0] == 'property')]
    for x in parent[2:]:
      if not isinstance(x, list) or x[0] != 'symbol':
        continue
      if x[0] == 'symbol':
        x = ['symbol', Q(name + x[1][len(pname):])] + x[2:]
      out.append(x)
  out[1] = Q(name)
  return out


def pins_of(sym):
  """{unit: [pin]}: a pin is (number, name, type, x, y, angle, hidden). Unit 0's pins are every unit's."""
  units = {}
  name = sym[1]
  for sub in find(sym, 'symbol'):
    u, style = sub[1][len(name) + 1:].split('_')
    if style not in ('0', '1'):
      continue
    for p in find(sub, 'pin'):
      at = first(p, 'at')
      hidden = 'hide' in p or (first(p, 'hide') or [None, 'no'])[1] == 'yes'
      units.setdefault(int(u), []).append(
        (first(p, 'number')[1], first(p, 'name')[1], p[1], float(at[1]), float(at[2]), int(float(at[3])) % 360, hidden))
  common = units.pop(0, [])
  if not units:
    units[1] = []
  for u in units:
    units[u] = units[u] + common
  return units


def props(sym):
  return {p[1]: p[2] for p in find(sym, 'property')}


def symbol(lib_id):
  lib, name = lib_id.split(':')
  return flatten(lib, name)


def unconnected_net(ref, pin):
  """The net KiCad gives a pin with nothing on it (and not a no-connect pin)."""
  name = pin[1] if pin[1] not in ('', '~') else ''
  return 'unconnected-(%s-%sPad%s)' % (ref, name + '-' if name else '', pin[0])
