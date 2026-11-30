#!/usr/bin/env python3
"""Build Watch.kicad_pcb with pcbnew: footprints + nets from the exported netlist, outline, keepouts, GND pours."""
import pcbnew, json, sexpdata, itertools
S = sexpdata.Symbol
FPLIB = '/usr/share/kicad/footprints'
PRJ = '/home/claude/work/Watch'
design = json.load(open('/home/claude/work/design_watch.json'))
mm = pcbnew.FromMM
V = pcbnew.VECTOR2I_MM

# --------------------------------------------------- netlist -> {(ref,pad): net}
nl = sexpdata.loads(open(f'{PRJ}/Watch.net').read())
nets_blk = [x for x in nl if isinstance(x, list) and x[0] == S('nets')][0]
padnet = {}
netnames = set()
for n in nets_blk[1:]:
    name = [y for y in n if isinstance(y, list) and y[0] == S('name')][0][1]
    if name.startswith('unconnected-'):
        continue
    name = name.lstrip('/')
    netnames.add(name)
    for z in [y for y in n if isinstance(y, list) and y[0] == S('node')]:
        padnet[(z[1][1], str(z[2][1]))] = name

board = pcbnew.BOARD()
board.SetFileName(f'{PRJ}/Watch.kicad_pcb')
netobj = {}
for name in sorted(netnames):
    ni = pcbnew.NETINFO_ITEM(board, name)
    board.Add(ni)
    netobj[name] = ni

# --------------------------------------------------- placement table (board-local mm; origin top-left of board)
OX, OY = 100.0, 100.0
BW, BH = 40.0, 40.0
CX, CY, RAD = 20.0, 20.0, 20.0
# ref: (x, y, rot, side)
P = {
    'U1': (20, 20, 0, 'F'), 'Y1': (12.5, 20, 90, 'F'), 'C4': (12.5, 16.3, 0, 'F'), 'C5': (13, 23.8, 0, 'F'),
    'C1': (25.3, 20, 90, 'F'), 'C2': (27.8, 20, 90, 'F'), 'C3': (30.3, 20, 90, 'F'),
    'SW1': (20, 7, 0, 'F'), 'SW2': (20, 33, 0, 'F'),
    'D1': (12, 14.5, 0, 'F'), 'R1': (12, 11, 0, 'F'), 'D2': (16, 14.5, 0, 'F'), 'R2': (16, 11, 0, 'F'), 'D3': (20, 14.5, 0, 'F'), 'R3': (20, 11, 0, 'F'), 'D4': (24, 14.5, 0, 'F'), 'R4': (24, 11, 0, 'F'), 'D5': (28, 14.5, 0, 'F'), 'R5': (28, 11, 0, 'F'),
    'D6': (10, 25.5, 0, 'F'), 'R6': (10, 29, 0, 'F'), 'D7': (14, 25.5, 0, 'F'), 'R7': (14, 29, 0, 'F'), 'D8': (18, 25.5, 0, 'F'), 'R8': (18, 29, 0, 'F'), 'D9': (22, 25.5, 0, 'F'), 'R9': (22, 29, 0, 'F'), 'D10': (26, 25.5, 0, 'F'), 'R10': (26, 29, 0, 'F'), 'D11': (30, 25.5, 0, 'F'), 'R11': (30, 29, 0, 'F'),
    'TP1': (8, 12.5, 0, 'F'), 'TP2': (6.8, 17, 0, 'F'), 'TP3': (6.8, 20, 0, 'F'), 'TP4': (6.8, 23, 0, 'F'), 'TP5': (6.5, 26, 0, 'F'),
    'BT1': (20, 20, 0, 'B'),
    'FID1': (13, 7.5, 0, 'F'), 'FID2': (27, 32.5, 0, 'F'), 'FID3': (33.5, 20, 0, 'F'),
}

def fp_path(fpid):
    lib, name = fpid.split(':')
    d = f'{PRJ}/Watch.pretty' if lib == 'Watch' else f'{FPLIB}/{lib}.pretty'
    return d, name

placed = {}
for c in design['components']:
    ref = c['ref']
    if ref.startswith('#') or not c['fp']:
        continue
    d, name = fp_path(c['fp'])
    fp = pcbnew.FootprintLoad(d, name)
    assert fp, c['fp']
    fp.SetReference(ref)
    fp.SetValue(c['value'])
    fp.SetFPIDAsString(c['fp'])
    fp.SetPath(pcbnew.KIID_PATH('/' + design['sheet_uuid'] + '/' + design['comp_uuid'][ref]))
    for k, v in c['fields'].items():
        fp.SetProperty(k, v)
    x, y, rot, side = P[ref]
    board.Add(fp)
    fp.SetPosition(V(OX + x, OY + y))
    if side == 'B':
        fp.Flip(fp.GetPosition(), False)
    fp.SetOrientationDegrees(rot if side == 'F' else -rot)
    for pad in fp.Pads():
        net = padnet.get((ref, pad.GetNumber()))
        if net:
            pad.SetNet(netobj[net])
    # tidy reference text
    fp.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.7), mm(0.7)))
    fp.Reference().SetTextThickness(mm(0.12))
    fp.Value().SetVisible(False)
    placed[ref] = fp

# --------------------------------------------------- outline: circle
circ = pcbnew.PCB_SHAPE(board); circ.SetShape(pcbnew.SHAPE_T_CIRCLE)
circ.SetCenter(V(OX + CX, OY + CY)); circ.SetEnd(V(OX + CX + RAD, OY + CY)); circ.SetLayer(pcbnew.Edge_Cuts); circ.SetWidth(mm(0.1)); board.Add(circ)
def seg(a, b, layer=pcbnew.Edge_Cuts, w=0.1):
    s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(V(*a)); s.SetEnd(V(*b)); s.SetLayer(layer); s.SetWidth(mm(w)); board.Add(s)

# --------------------------------------------------- zones: GND pours + antenna keep-out + display outline guide
def rect_zone(x0, y0, x1, y1, layer, net=None, keepout=False, name=''):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    if net: z.SetNet(net)
    z.SetZoneName(name)
    ol = z.Outline(); ol.NewOutline()
    for (px, py) in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]:
        ol.Append(mm(OX + px), mm(OY + py))
    if keepout:
        z.SetIsRuleArea(True); z.SetDoNotAllowCopperPour(True); z.SetDoNotAllowTracks(True); z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
    else:
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetLocalClearance(mm(0.25)); z.SetMinThickness(mm(0.25))
    board.Add(z)
    return z
zf = rect_zone(0, 0, BW, BH, pcbnew.F_Cu, netobj['GND'], name='GND_F')
zb = rect_zone(0, 0, BW, BH, pcbnew.B_Cu, netobj['GND'], name='GND_B')
# no RF on this board
# --------------------------------------------------- mechanical guides + silkscreen
def text(s, x, y, layer, size=1.0, rot=0, mirror=False):
    t = pcbnew.PCB_TEXT(board); t.SetText(s); t.SetPosition(V(OX + x, OY + y)); t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); t.SetTextThickness(mm(size * 0.15)); t.SetTextAngleDegrees(rot)
    if mirror: t.SetMirrored(True)
    board.Add(t); return t
text('H 16 8 4 2 1', 20.0, 17.0, pcbnew.F_SilkS, 0.6)
text('M 32 16 8 4 2 1', 20.0, 23.2, pcbnew.F_SilkS, 0.6)
text('MODE', 20.0, 9.6, pcbnew.F_SilkS, 0.5); text('SET', 20.0, 30.6, pcbnew.F_SilkS, 0.5)
text('BinaryWatch A1', 20.0, 36.5, pcbnew.B_SilkS, 0.7, mirror=True)
# --------------------------------------------------- design rules
ds = board.GetDesignSettings()
ds.m_TrackMinWidth = mm(0.15); ds.m_ViasMinSize = mm(0.5); ds.m_MinThroughDrill = mm(0.3); ds.m_MinClearance = mm(0.15)
ds.SetCopperLayerCount(2)
board.Save(f'{PRJ}/Watch.kicad_pcb')
print('saved board with', len(placed), 'footprints;', len(netnames), 'nets')

# --------------------------------------------------- courtyard overlap check (same side only)
def crt_bbox(fp):
    return fp.GetBoundingBox(False, False)
board2 = pcbnew.LoadBoard(f'{PRJ}/Watch.kicad_pcb')
boxes = {f.GetReference(): (f.GetLayer(), crt_bbox(f)) for f in board2.GetFootprints()}
bad = []
for (ra, (la, ba)), (rb, (lb, bb)) in itertools.combinations(boxes.items(), 2):
    if la == lb and ba.Intersects(bb):
        bad.append((ra, rb))
print('courtyard overlaps:', bad)
out = []
import math
for r, (l, b) in boxes.items():
    for cx, cy in [(b.GetLeft(), b.GetTop()), (b.GetRight(), b.GetTop()), (b.GetLeft(), b.GetBottom()), (b.GetRight(), b.GetBottom())]:
        if math.hypot(cx/1e6 - OX - CX, cy/1e6 - OY - CY) > RAD - 0.6:
            out.append(r); break
print('outside board:', out)

# through-hole pads of one side vs footprints on the other side
th = []
for f in board2.GetFootprints():
    for p in f.Pads():
        if p.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH):
            th.append((f.GetReference(), p.GetBoundingBox()))
xs = []
for ref, bb in th:
    for r2, (l2, b2) in boxes.items():
        if r2 != ref and bb.Intersects(b2) and not r2.startswith('H'):
            xs.append((ref, r2))
print('through-hole conflicts (any side):', sorted(set(xs)))
