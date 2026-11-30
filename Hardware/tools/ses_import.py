#!/usr/bin/env python3
"""Usage: ses_import.py board.kicad_pcb session.ses  — adds routed wires/vias from SES, fills zones, reports."""
import sys, re, pcbnew, sexpdata
S = sexpdata.Symbol
board_path, ses_path = sys.argv[1], sys.argv[2]
APPEND = len(sys.argv) > 3 and sys.argv[3] == '--append'
b = pcbnew.LoadBoard(board_path)
ses = sexpdata.loads(open(ses_path).read())

def find(node, tag):
    return [x for x in node if isinstance(x, list) and x and x[0] == S(tag)]
routes = find(ses, 'routes')[0]
res = find(routes, 'resolution')[0]          # (resolution um 10) -> 10 units per um
unit_per_um = float(res[2])
def coord(v):  # SES units -> nm, y flipped back
    return int(round(float(v) / unit_per_um * 1000))
nets = {n.GetNetname(): n for n in b.GetNetInfo().NetsByName().values()} if hasattr(b.GetNetInfo(), 'NetsByName') else {}
if not nets:
    for i in range(b.GetNetCount()):
        n = b.GetNetInfo().GetNetItem(i); nets[n.GetNetname()] = n
layer_id = {'F.Cu': pcbnew.F_Cu, 'B.Cu': pcbnew.B_Cu}
if not APPEND:
    for t in list(b.GetTracks()):
        b.Remove(t)
ntr = nvia = 0
for net in find(find(routes, 'network_out')[0], 'net'):
    name = str(net[1]).strip('"')
    netinfo = nets.get(name)
    if netinfo is None:
        print('WARN unknown net', name); continue
    for w in find(net, 'wire'):
        path = find(w, 'path')[0]
        layer = str(path[1]); width = coord(path[2])
        pts = [(coord(path[i]), -coord(path[i + 1])) for i in range(3, len(path) - 1, 2)]
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            if (x0, y0) == (x1, y1): continue
            t = pcbnew.PCB_TRACK(b)
            t.SetStart(pcbnew.VECTOR2I(x0, y0)); t.SetEnd(pcbnew.VECTOR2I(x1, y1))
            t.SetWidth(width); t.SetLayer(layer_id[layer]); t.SetNet(netinfo)
            b.Add(t); ntr += 1
    for v in find(net, 'via'):
        pname = str(v[1]).strip('"')
        m = re.search(r'_(\d+):(\d+)_um', pname)
        dia, drill = int(m.group(1)) * 1000, int(m.group(2)) * 1000
        x, y = coord(v[2]), -coord(v[3])
        via = pcbnew.PCB_VIA(b)
        via.SetPosition(pcbnew.VECTOR2I(x, y)); via.SetWidth(dia); via.SetDrill(drill)
        via.SetViaType(pcbnew.VIATYPE_THROUGH); via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); via.SetNet(netinfo)
        b.Add(via); nvia += 1
print(f'imported {ntr} track segments, {nvia} vias')
if APPEND:
    f = pcbnew.ZONE_FILLER(b); f.Fill(b.Zones(), False, None)
b.Save(board_path)
c = b.GetConnectivity(); c.RecalculateRatsnest()
print('unconnected items after fill:', c.GetUnconnectedCount(True))
