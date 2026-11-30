"""JLCPCB export: BOM (Comment,Designator,Footprint,LCSC Part #), CPL (Designator,Mid X,Mid Y,Layer,Rotation), gerbers+drill zip."""
import sys, json, csv, os, subprocess, pcbnew
from collections import OrderedDict
prj, design_json, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
name = os.path.basename(prj)
os.makedirs(outdir, exist_ok=True)
d = json.load(open(design_json))
comps = {c['ref']: c for c in d['components']}
# ---- BOM
g = OrderedDict()
for c in d['components']:
    ref = c['ref']; f = c['fields']
    if ref.startswith('#') or ref.startswith('H') or ref.startswith('FID') or f.get('JLC', '').startswith('DNP') or 'DNP by default' in f.get('JLC', ''):
        continue
    k = (c['value'], c['fp'].split(':')[-1], f.get('LCSC', ''))
    g.setdefault(k, []).append(ref)
with open(f'{outdir}/{name}_BOM_JLC.csv', 'w', newline='') as fh:
    w = csv.writer(fh); w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
    for (val, fp, lcsc), refs in g.items():
        w.writerow([val, ','.join(refs), fp, lcsc])
# ---- CPL from the board (JLC wants top-left origin? no: any origin, mm, 'Top'/'Bottom')
b = pcbnew.LoadBoard(prj + '.kicad_pcb')
rows = []
for fp in b.GetFootprints():
    ref = fp.GetReference(); c = comps.get(ref, {}); f = c.get('fields', {})
    if ref.startswith('H') or ref.startswith('FID') or ref.startswith('TP') or ref == 'J2' or f.get('JLC', '').startswith('DNP') or 'DNP by default' in f.get('JLC', ''):
        continue
    p = fp.GetPosition()
    rows.append([ref, f'{p.x/1e6:.3f}mm', f'{-p.y/1e6:.3f}mm', 'Top' if fp.GetLayer() == pcbnew.F_Cu else 'Bottom', f'{fp.GetOrientationDegrees():.0f}'])
with open(f'{outdir}/{name}_CPL_JLC.csv', 'w', newline='') as fh:
    w = csv.writer(fh); w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation']); w.writerows(rows)
# ---- gerbers + drill
gd = f'{outdir}/gerbers'; os.makedirs(gd, exist_ok=True)
subprocess.run(['kicad-cli', 'pcb', 'export', 'gerbers', '--layers', 'F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts',
                '--subtract-soldermask', '--no-x2', '--use-drill-file-origin', '--output', gd, prj + '.kicad_pcb'], check=True, capture_output=True)
subprocess.run(['kicad-cli', 'pcb', 'export', 'drill', '--format', 'excellon', '--excellon-units', 'mm', '--excellon-zeros-format', 'decimal',
                '--generate-map', '--map-format', 'gerberx2', '--output', gd + '/', prj + '.kicad_pcb'], check=True, capture_output=True)
subprocess.run(['bash', '-c', f'cd {outdir} && rm -f {name}_gerbers.zip && zip -qj {name}_gerbers.zip gerbers/*'], check=True)
print('BOM lines', len(g), 'CPL rows', len(rows))
