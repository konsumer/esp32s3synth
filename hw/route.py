# The board <-> Freerouting (hw/build.sh runs it):
#   route.py export BOARD DSN   the board for Freerouting
#   route.py import BOARD SES   its tracks back in, then ground pours on both sides, filled
import sys
import pcbnew
from pcbnew import VECTOR2I

cmd, path, other = sys.argv[1:4]
board = pcbnew.LoadBoard(path)

if cmd == 'export':
  if not pcbnew.ExportSpecctraDSN(board, other):
    raise SystemExit('DSN export failed')
  print('wrote', other)
  sys.exit(0)

if not pcbnew.ImportSpecctraSES(board, other):
  raise SystemExit('SES import failed')

# ground on both sides, over the whole board (0.3 from the edge), a via grid stitched by the fill's own connections
gnd = board.FindNet('GND')
box = board.GetBoardEdgesBoundingBox()
inset = pcbnew.FromMM(0.3)
for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
  z = pcbnew.ZONE(board)
  z.SetLayer(layer)
  z.SetNet(gnd)
  z.SetLocalClearance(pcbnew.FromMM(0.3))
  z.SetMinThickness(pcbnew.FromMM(0.25))
  z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)  # SMD pads solid, through-hole ones with spokes
  o = z.Outline()
  o.NewOutline()
  for x, y in [(box.GetLeft(), box.GetTop()), (box.GetRight(), box.GetTop()), (box.GetRight(), box.GetBottom()),
               (box.GetLeft(), box.GetBottom())]:
    o.Append(VECTOR2I(x + (inset if x == box.GetLeft() else -inset), y + (inset if y == box.GetTop() else -inset)))
  board.Add(z)
pcbnew.ZONE_FILLER(board).Fill(board.Zones())
pcbnew.SaveBoard(path, board)
print('routed', path)
