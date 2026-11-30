"""Connect GND pads the pour could not reach: via into the main back pour, or a short front track to main-GND copper."""
import sys, math, pcbnew
from shapely.geometry import Point, LineString, box, Polygon
from shapely.ops import nearest_points, unary_union
from shapely.strtree import STRtree
import conn_check
MM = 1e-6
path = sys.argv[1]
b = pcbnew.LoadBoard(path)
gnd = [b.GetNetInfo().GetNetItem(i) for i in range(b.GetNetCount()) if b.GetNetInfo().GetNetItem(i).GetNetname() == 'GND'][0]
import os
VIA_D, VIA_DR, CLR, TW = 0.6, 0.3, float(os.environ.get("CLR","0.2")), float(os.environ.get("TW","0.3"))
F, B = pcbnew.F_Cu, pcbnew.B_Cu

def geoms_of(b):
    obs = {F: [], B: []}          # non-GND copper (+ rule areas, + holes)
    gndF = []                     # GND copper on F (pads, tracks)
    for f in b.GetFootprints():
        for p in f.Pads():
            bb = p.GetBoundingBox(); r = box(bb.GetLeft()*MM, bb.GetTop()*MM, bb.GetRight()*MM, bb.GetBottom()*MM)
            tht = p.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH)
            if p.GetNetCode() == gnd.GetNetCode():
                if p.IsOnLayer(F): gndF.append(((f.GetReference(), p.GetNumber()), r))
                continue
            for L in obs:
                if p.IsOnLayer(L) or tht: obs[L].append(r)
    for t in b.GetTracks():
        isvia = t.GetClass() == 'PCB_VIA'
        g = Point(t.GetPosition().x*MM, t.GetPosition().y*MM).buffer(t.GetWidth()*MM/2) if isvia else \
            LineString([(t.GetStart().x*MM, t.GetStart().y*MM), (t.GetEnd().x*MM, t.GetEnd().y*MM)]).buffer(t.GetWidth()*MM/2)
        if t.GetNetCode() == gnd.GetNetCode():
            if isvia or t.GetLayer() == F: gndF.append((None, g))
            continue
        for L in (obs if isvia else [t.GetLayer()]): obs[L].append(g)
    for z in b.Zones():
        if z.GetIsRuleArea():
            o = z.Outline(); pts = [(o.CVertex(k).x*MM, o.CVertex(k).y*MM) for k in range(o.VertexCount())]
            for L in obs: obs[L].append(Polygon(pts))
    edge = b.GetBoardEdgesBoundingBox()
    inner = box(edge.GetLeft()*MM+0.8, edge.GetTop()*MM+0.8, edge.GetRight()*MM-0.8, edge.GetBottom()*MM-0.8)
    return obs, gndF, inner

def main_polys(b):
    out = {}
    for z in b.Zones():
        if z.GetIsRuleArea() or z.GetNetCode() != gnd.GetNetCode(): continue
        for L in (F, B):
            if z.IsOnLayer(L):
                ps = conn_check.poly_from_set(z.GetFilledPolysList(L))
                if ps: out[L] = max(ps, key=lambda p: p.area)
    return out

def add_track(a, bpt, layer=F, w=TW):
    t = pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(int(a[0]/MM), int(a[1]/MM))); t.SetEnd(pcbnew.VECTOR2I(int(bpt[0]/MM), int(bpt[1]/MM)))
    t.SetWidth(int(w/MM)); t.SetLayer(layer); t.SetNet(gnd); b.Add(t)
def add_via(pt):
    v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(int(pt[0]/MM), int(pt[1]/MM)))
    v.SetWidth(int(VIA_D/MM)); v.SetDrill(int(VIA_DR/MM)); v.SetViaType(pcbnew.VIATYPE_THROUGH)
    v.SetLayerPair(F, B); v.SetNet(gnd); b.Add(v)

added = 0; unfixed = []
for it in range(5):
    res = conn_check.check(b, verbose=False)
    if 'GND' not in res: break
    groups = sorted(res['GND'], key=len, reverse=True)
    main_keys = set(groups[0])
    pads = {(f.GetReference(), p.GetNumber()): p for f in b.GetFootprints() for p in f.Pads()}
    obs, gndF, inner = geoms_of(b)
    trees = {L: STRtree(obs[L]) for L in obs}
    mp = main_polys(b)
    mainB = mp.get(B).buffer(-VIA_D/2 - 0.1) if B in mp else None
    # main-group F copper: zone main polygon + GND pads/tracks of the main group
    mainF_geoms = [g for k, g in gndF if k is None or k in main_keys]
    if F in mp: mainF_geoms.append(mp[F])
    mainF_tree = STRtree(mainF_geoms) if mainF_geoms else None
    def free(L, geom): return not len(trees[L].query(geom, predicate='intersects'))
    progress = False
    for g in groups[1:]:
        done = False
        for key in g:
            p = pads[key]
            if not p.IsOnLayer(F): continue
            px, py = p.GetPosition().x*MM, p.GetPosition().y*MM
            P0 = Point(px, py)
            # option A: short F track to main GND copper
            if mainF_tree is not None:
                cands = []
                for j in mainF_tree.query(P0.buffer(6.0), predicate='intersects'):
                    q = nearest_points(P0, mainF_geoms[j])[1]
                    cands.append((P0.distance(q), q))
                for dist, q in sorted(cands, key=lambda c: c[0]):
                    qx, qy = q.x, q.y
                    seg = LineString([(px, py), (qx, qy)]); tg = seg.buffer(TW/2 + CLR)
                    if free(F, tg):
                        # extend slightly into the target copper
                        ex = (qx - px, qy - py); n = math.hypot(*ex) or 1
                        end = (qx + ex[0]/n*0.2, qy + ex[1]/n*0.2)
                        add_track((px, py), end); added += 1; done = True; break
            if done: break
            # option B: via into main back pour
            if mainB is not None:
                for d in (1.0, 1.3, 1.6, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 7.0, 8.0):
                    for k in range(32):
                        a = 2*math.pi*k/32; vx, vy = px + d*math.cos(a), py + d*math.sin(a)
                        if not inner.contains(Point(vx, vy)) or not mainB.contains(Point(vx, vy)): continue
                        vg = Point(vx, vy).buffer(VIA_D/2 + CLR)
                        if not (free(F, vg) and free(B, vg)): continue
                        paths = [[(px, py), (vx, vy)], [(px, py), (vx, py), (vx, vy)], [(px, py), (px, vy), (vx, vy)],
                                 [(px, py), (px, py + (vy-py)*0.5), (vx, py + (vy-py)*0.5), (vx, vy)],
                                 [(px, py), (px + (vx-px)*0.5, py), (px + (vx-px)*0.5, vy), (vx, vy)]]
                        for pth in paths:
                            tg = LineString(pth).buffer(TW/2 + CLR)
                            if free(F, tg):
                                add_via((vx, vy))
                                for a1, a2 in zip(pth, pth[1:]): add_track(a1, a2)
                                added += 1; done = True; break
                        if done: break
                    if done: break
            if done: break
            # option C: via close to the pad, then a back-side track to the main back pour
            if mainB is not None:
                qB = nearest_points(P0, mainB)[1]
                for d in (0.9, 1.1, 1.3, 1.6, 2.0, 2.5):
                    for k in range(32):
                        a = 2*math.pi*k/32; vx, vy = px + d*math.cos(a), py + d*math.sin(a)
                        if not inner.contains(Point(vx, vy)): continue
                        vg = Point(vx, vy).buffer(VIA_D/2 + CLR); tg = LineString([(px, py), (vx, vy)]).buffer(TW/2 + CLR)
                        if not (free(F, vg) and free(B, vg) and free(F, tg)): continue
                        V = Point(vx, vy); q = nearest_points(V, mainB)[1]
                        for pth in ([(vx, vy), (q.x, q.y)], [(vx, vy), (q.x, vy), (q.x, q.y)], [(vx, vy), (vx, q.y), (q.x, q.y)]):
                            bg = LineString(pth).buffer(TW/2 + CLR)
                            if free(B, bg):
                                add_via((vx, vy)); add_track((px, py), (vx, vy))
                                ex = (q.x - pth[-2][0], q.y - pth[-2][1]); nn = math.hypot(*ex) or 1
                                pth[-1] = (q.x + ex[0]/nn*0.3, q.y + ex[1]/nn*0.3)
                                for a1, a2 in zip(pth, pth[1:]): add_track(a1, a2, layer=B)
                                added += 1; done = True; break
                        if done: break
                    if done: break
            if done: break
        if done: progress = True
        else: unfixed.append(g)
    pcbnew.ZONE_FILLER(b).Fill(b.Zones(), False, None)
    if not progress: break
b.Save(path)
print('stitches added:', added)
res = conn_check.check(b)
