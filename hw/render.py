# The board as built, for the README's picture: a copy of host.kicad_pcb (host/render.kicad_pcb) with the 4" screen
# board on its standoffs. Run with KiCad's Python: render.py host/host.kicad_pcb host/render.kicad_pcb
import sys

import pcbnew

SX, SY = 1 + 112.21 / 2, 1 + 61.04 / 2  # the 4"'s center: gen.py's

board = pcbnew.LoadBoard(sys.argv[1])
fp = pcbnew.FOOTPRINT(board)
fp.SetReference('SCREEN')
fp.Reference().SetVisible(False)
fp.Value().SetVisible(False)
fp.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(SX), pcbnew.FromMM(SY)))
m = pcbnew.FP_3DMODEL()
m.m_Filename = '${KIPRJMOD}/../lib/synth.3dshapes/ScreenBoard_4in.wrl'
fp.Models().push_back(m)
board.Add(fp)
board.Save(sys.argv[2])
