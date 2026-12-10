# A small reader/writer for KiCad's S-expression files (symbol libraries, schematics)
import re

TOKEN = re.compile(r'\s*(?:(\()|(\))|"((?:[^"\\]|\\.)*)"|([^\s()"]+))', re.S)


class Q(str):
  """A quoted string: written back with quotes."""


def parse(text):
  stack = [[]]
  pos = 0
  n = len(text)
  while pos < n:
    m = TOKEN.match(text, pos)
    if not m:
      if text[pos:].strip() == '':
        break
      raise ValueError('bad s-expression at %d' % pos)
    pos = m.end()
    if m.group(1):
      stack.append([])
    elif m.group(2):
      e = stack.pop()
      stack[-1].append(e)
    elif m.group(3) is not None:
      stack[-1].append(Q(re.sub(r'\\(.)', lambda c: '\n' if c.group(1) == 'n' else c.group(1), m.group(3))))
    else:
      stack[-1].append(m.group(4))
  return stack[0]


def dump(e, indent=0):
  if isinstance(e, list):
    simple = all(not isinstance(x, list) for x in e)
    if simple:
      return '(' + ' '.join(dump(x) for x in e) + ')'
    pad = '\n' + '  ' * (indent + 1)
    out = '('
    for i, x in enumerate(e):
      if isinstance(x, list):
        out += pad + dump(x, indent + 1)
      else:
        out += (' ' if i else '') + dump(x)
    return out + '\n' + '  ' * indent + ')'
  if isinstance(e, Q):
    return '"' + e.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'
  return str(e)


def find(e, key):
  """The children of e that are lists starting with key."""
  return [x for x in e if isinstance(x, list) and x and x[0] == key]


def first(e, key):
  r = find(e, key)
  return r[0] if r else None
