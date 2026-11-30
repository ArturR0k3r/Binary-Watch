"""Minimal geometric DRC: copper-to-copper clearance between different nets per layer, copper-to-edge, hole-to-copper."""
import sys, pcbnew
from shapely.geometry import Polygon, LineString, Point, box
from shapely.strtree import STRtree
import conn_check
MM=1e-6
CLR=float(sys.argv[2]) if len(sys.argv)>2 else 0.15
b=pcbnew.LoadBoard(sys.argv[1])
items=[]  # (layer, net, geom, desc)
def padpoly(p):
    ps=p.GetEffectivePolygon()
    polys=conn_check.poly_from_set(ps)
    if not polys:
        bb=p.GetBoundingBox(); return box(bb.GetLeft()*MM,bb.GetTop()*MM,bb.GetRight()*MM,bb.GetBottom()*MM)
    g=polys[0]
    for q in polys[1:]: g=g.union(q)
    return g
holes=[]
for f in b.GetFootprints():
    for p in f.Pads():
        g=padpoly(p); net=p.GetNetCode() if p.GetNetCode()>0 else -id(p)
        desc=f"{f.GetReference()}.{p.GetNumber()}"
        tht=p.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH)
        for L in (pcbnew.F_Cu,pcbnew.B_Cu):
            if p.IsOnLayer(L) or tht: items.append((L,net,g,desc))
        if tht:
            holes.append((Point(p.GetPosition().x*MM,p.GetPosition().y*MM).buffer(p.GetDrillSize().x*MM/2), net, desc))
for t in b.GetTracks():
    net=t.GetNetCode()
    if t.GetClass()=='PCB_VIA':
        g=Point(t.GetPosition().x*MM,t.GetPosition().y*MM).buffer(t.GetWidth()*MM/2)
        for L in (pcbnew.F_Cu,pcbnew.B_Cu): items.append((L,net,g,f"via {t.GetNetname()}"))
        holes.append((Point(t.GetPosition().x*MM,t.GetPosition().y*MM).buffer(t.GetDrill()*MM/2), net, 'via'))
    else:
        g=LineString([(t.GetStart().x*MM,t.GetStart().y*MM),(t.GetEnd().x*MM,t.GetEnd().y*MM)]).buffer(t.GetWidth()*MM/2)
        items.append((t.GetLayer(),net,g,f"track {t.GetNetname()}"))
for z in b.Zones():
    if z.GetIsRuleArea(): continue
    for L in (pcbnew.F_Cu,pcbnew.B_Cu):
        if z.IsOnLayer(L):
            for pg in conn_check.poly_from_set(z.GetFilledPolysList(L)): items.append((L,z.GetNetCode(),pg,f"zone {z.GetNetname()}"))
viol=[]
for L in (pcbnew.F_Cu,pcbnew.B_Cu):
    idx=[i for i in range(len(items)) if items[i][0]==L]
    tree=STRtree([items[i][2] for i in idx])
    seen=set()
    for i in idx:
        g=items[i][2].buffer(CLR-0.001)
        for j in tree.query(g, predicate='intersects'):
            k=idx[j]
            if items[k][1]!=items[i][1] and (k,i) not in seen:
                seen.add((i,k)); d=items[i][2].distance(items[k][2])
                viol.append((('F' if L==pcbnew.F_Cu else 'B'), items[i][3], items[k][3], round(d,3)))
# hole to other-net copper
tree={L:STRtree([it[2] for it in items if it[0]==L]) for L in (pcbnew.F_Cu,pcbnew.B_Cu)}
sub={L:[it for it in items if it[0]==L] for L in tree}
for hg,net,desc in holes:
    for L in tree:
        for j in tree[L].query(hg.buffer(0.2), predicate='intersects'):
            it=sub[L][j]
            if it[1]!=net: viol.append(('hole', desc, it[3], round(hg.distance(it[2]),3)))
# copper to board edge
edge=b.GetBoardEdgesBoundingBox()
outer=box(edge.GetLeft()*MM,edge.GetTop()*MM,edge.GetRight()*MM,edge.GetBottom()*MM)
inner=box(edge.GetLeft()*MM+0.25,edge.GetTop()*MM+0.25,edge.GetRight()*MM-0.25,edge.GetBottom()*MM-0.25)
for it in items:
    if it[3].startswith('zone'): continue
    if not inner.contains(it[2]): viol.append(('edge', it[3], '', round(outer.exterior.distance(it[2]),3)))
print(f'violations (clearance < {CLR} mm):', len(viol))
for v in viol[:40]: print('  ', v)
