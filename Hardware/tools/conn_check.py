import pcbnew, sys
from shapely.geometry import Polygon, LineString, Point, box
from shapely.strtree import STRtree

LAYERS = [pcbnew.F_Cu, pcbnew.B_Cu]
MM = 1e-6

def poly_from_set(ps):
    out = []
    for i in range(ps.OutlineCount()):
        o = ps.Outline(i)
        pts = [(o.CPoint(k).x * MM, o.CPoint(k).y * MM) for k in range(o.PointCount())]
        holes = []
        for h in range(ps.HoleCount(i)):
            ho = ps.Hole(i, h)
            holes.append([(ho.CPoint(k).x * MM, ho.CPoint(k).y * MM) for k in range(ho.PointCount())])
        if len(pts) >= 3:
            out.append(Polygon(pts, holes).buffer(0))
    return out

def check(b, verbose=True):
    """Return {netname: [group_of_pad_keys, ...]} for nets whose pads are not all electrically connected."""
    result = {}
    for ni in range(1, b.GetNetCount()):
        net = b.GetNetInfo().GetNetItem(ni); code = net.GetNetCode()
        pads = [p for f in b.GetFootprints() for p in f.Pads() if p.GetNetCode() == code]
        if len(pads) < 2:
            continue
        items = []   # (layer, kind, key, geom)
        for p in pads:
            bb = p.GetBoundingBox()
            r = box(bb.GetLeft() * MM, bb.GetTop() * MM, bb.GetRight() * MM, bb.GetBottom() * MM)
            for L in LAYERS:
                if p.IsOnLayer(L):
                    items.append((L, 'pad', (p.GetParent().GetReference(), p.GetNumber()), r))
        for t in b.GetTracks():
            if t.GetNetCode() != code:
                continue
            if t.GetClass() == 'PCB_VIA':
                g = Point(t.GetPosition().x * MM, t.GetPosition().y * MM).buffer(t.GetWidth() * MM / 2)
                vid = (t.GetPosition().x, t.GetPosition().y)
                for L in LAYERS:
                    items.append((L, 'via', vid, g))
            else:
                ls = LineString([(t.GetStart().x * MM, t.GetStart().y * MM), (t.GetEnd().x * MM, t.GetEnd().y * MM)]).buffer(t.GetWidth() * MM / 2)
                items.append((t.GetLayer(), 'trk', None, ls))
        for z in b.Zones():
            if z.GetNetCode() != code or z.GetIsRuleArea():
                continue
            for L in LAYERS:
                if z.IsOnLayer(L):
                    for pg in poly_from_set(z.GetFilledPolysList(L)):
                        items.append((L, 'zone', None, pg))
        n = len(items); parent = list(range(n))
        def find(i):
            while parent[i] != i:
                parent[i] = parent[parent[i]]; i = parent[i]
            return i
        def union(i, j): parent[find(i)] = find(j)
        for L in LAYERS:
            idx = [i for i in range(n) if items[i][0] == L]
            if not idx:
                continue
            tree = STRtree([items[i][3] for i in idx])
            for i in idx:
                for j in tree.query(items[i][3], predicate='intersects'):
                    union(i, idx[j])
        first = {}
        for i in range(n):
            if items[i][1] in ('pad', 'via'):
                k = (items[i][1], items[i][2])
                if k in first: union(i, first[k])
                else: first[k] = i
        groups = {}
        for i in range(n):
            if items[i][1] == 'pad':
                groups.setdefault(find(i), set()).add(items[i][2])
        if len(groups) > 1:
            result[net.GetNetname()] = [sorted(g) for g in groups.values()]
            if verbose:
                print(net.GetNetname(), [sorted(g)[:6] for g in groups.values()])
    if verbose:
        print('nets with open connections:', len(result))
    return result

if __name__ == '__main__':
    check(pcbnew.LoadBoard(sys.argv[1]))
