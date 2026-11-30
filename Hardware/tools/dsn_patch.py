import re, sys
def patch(path, classes, out):
    """classes: list of (name, nets, width_um, clearance_um, via_name) ; first is default (gets all leftover nets)."""
    s = open(path).read()
    m = re.search(r'    \(class kicad_default.*?\n    \)\n', s, re.S)
    assert m
    blk = m.group(0)
    allnets = re.findall(r'[^\s()"]+|"[^"]*"', blk.split('(circuit')[0].replace('(class kicad_default', ''))
    allnets = [n for n in allnets]
    assigned = set(n for _, nets, *_ in classes[1:] for n in nets)
    new = ''
    for i, (name, nets, w, c, via) in enumerate(classes):
        if i == 0:
            nets = [n for n in allnets if n not in assigned]
        new += f'    (class {name} {" ".join(nets)}\n      (circuit\n        (use_via {via})\n      )\n      (rule\n        (width {w})\n        (clearance {c})\n      )\n    )\n'
    s = s.replace(blk, new)
    # big via padstack + declare both vias
    big = '''    (padstack "Via[0-1]_1200:600_um"
      (shape (circle F.Cu 1200))
      (shape (circle B.Cu 1200))
      (attach off)
    )
'''
    s = s.replace('    (padstack "Via[0-1]_600:300_um"', big + '    (padstack "Via[0-1]_600:300_um"', 1)
    s = s.replace('    (via "Via[0-1]_600:300_um")', '    (via "Via[0-1]_600:300_um" "Via[0-1]_1200:600_um")', 1)
    open(out, 'w').write(s)
