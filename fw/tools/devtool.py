#!/usr/bin/env python3
"""Talks to the firmware's console (the devtools component) on the screen board's USB-C: for people, scripts and LLM
agents. Needs pyserial (pip install pyserial).

  devtool.py log [seconds] [--reset]   the log (--reset: start it again first, to see it from the beginning)
  devtool.py cmd <command...>          a command (devtool.py cmd help: all of them); its answer; exit 1 if it failed
  devtool.py shot [file.png]           a screenshot (screenshot.png)
  devtool.py run <file>                commands from a file, a line each ("sleep <ms>" waits; # comments)

-p PORT picks the port (else the first Espressif USB one). Opening it doesn't reset the board.
"""

import argparse
import base64
import struct
import sys
import time
import zlib

import serial
import serial.tools.list_ports


def find_port():
  for p in serial.tools.list_ports.comports():
    if p.vid == 0x303A:
      return p.device
  sys.exit('no board found (plugged in? -p PORT)')


def open_port(port, reset=False):
  s = serial.Serial()
  s.port = port
  s.baudrate = 115200
  s.timeout = 0.1
  s.dtr = True  # (RTS high with DTR low resets it: the port opens with RTS high, so DTR first)
  s.rts = False
  s.open()
  if reset:
    s.dtr = False
    s.rts = True
    time.sleep(0.1)
    s.rts = False
  return s


def lines(s, until):
  buf = b''
  while time.time() < until:
    buf += s.read(4096)
    while b'\n' in buf:
      line, buf = buf.split(b'\n', 1)
      yield line.decode('utf-8', 'replace').rstrip('\r')


def command(s, text, timeout=10, quiet=False):
  """Sends a command; returns (ok, its answer's lines). Log lines meanwhile go to stderr."""
  s.reset_input_buffer()
  s.write(text.encode() + b'\n')
  out = []
  for line in lines(s, time.time() + timeout):
    if not line.startswith('='):
      if not quiet and line.strip():
        print(line, file=sys.stderr)
      continue
    line = line[1:]
    if line == 'OK':
      return True, out
    if line.startswith('ERR'):
      return False, out + [line]
    out.append(line)
  return False, out + ['ERR no answer (is it running this firmware?)']


def png(path, w, h, rgb):
  def chunk(kind, data):
    c = kind + data
    return struct.pack('>I', len(data)) + c + struct.pack('>I', zlib.crc32(c))

  rows = b''.join(b'\0' + rgb[y * w * 3 : (y + 1) * w * 3] for y in range(h))
  with open(path, 'wb') as f:
    f.write(b'\x89PNG\r\n\x1a\n')
    f.write(chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)))
    f.write(chunk(b'IDAT', zlib.compress(rows, 6)))
    f.write(chunk(b'IEND', b''))


def screenshot(s, path):
  ok, out = command(s, 'screenshot', timeout=30, quiet=True)
  if not ok or not out or not out[0].startswith('SHOT'):
    sys.exit('\n'.join(out) or 'no screenshot')
  w, h = map(int, out[0].split()[1:3])
  runs = base64.b64decode(''.join(out[1:]))
  rgb = bytearray()
  for i in range(0, len(runs), 3):
    n, c = runs[i] + 1, runs[i + 1] | runs[i + 2] << 8
    r, g, b = (c >> 11) << 3, (c >> 5 & 63) << 2, (c & 31) << 3
    rgb += bytes((r | r >> 5, g | g >> 6, b | b >> 5)) * n
  if len(rgb) != w * h * 3:
    sys.exit(f'screenshot: {len(rgb) // 3} pixels, not {w * h}')
  png(path, w, h, bytes(rgb))
  print(f'{path}: {w}x{h}')


def main():
  ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
  ap.add_argument('-p', '--port')
  sub = ap.add_subparsers(dest='what', required=True)
  a = sub.add_parser('log')
  a.add_argument('seconds', nargs='?', type=float, default=0, help='0: until ^C')
  a.add_argument('--reset', action='store_true')
  a = sub.add_parser('cmd')
  a.add_argument('words', nargs='+')
  a = sub.add_parser('shot')
  a.add_argument('file', nargs='?', default='screenshot.png')
  a = sub.add_parser('run')
  a.add_argument('file')
  args = ap.parse_args()

  s = open_port(args.port or find_port(), getattr(args, 'reset', False))
  if args.what == 'log':
    try:
      for line in lines(s, time.time() + (args.seconds or 1e9)):
        print(line, flush=True)
    except KeyboardInterrupt:
      pass
  elif args.what == 'cmd':
    ok, out = command(s, ' '.join(args.words))
    print('\n'.join(out))
    sys.exit(0 if ok else 1)
  elif args.what == 'shot':
    screenshot(s, args.file)
  elif args.what == 'run':
    for line in open(args.file):
      line = line.split('#')[0].strip()
      if not line:
        continue
      print('>', line)
      if line.startswith('sleep '):
        time.sleep(int(line.split()[1]) / 1000)
        continue
      if line.startswith('shot'):
        screenshot(s, (line.split()[1:] or ['screenshot.png'])[0])
        continue
      ok, out = command(s, line)
      if out:
        print('\n'.join(out))
      if not ok:
        sys.exit(1)


if __name__ == '__main__':
  main()
