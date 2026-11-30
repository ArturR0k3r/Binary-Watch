#!/usr/bin/env python3
"""Generate Watch.kicad_sch (KiCad 7 format) from a declarative component/net table."""
import sexpdata, uuid, copy, os, json
S = sexpdata.Symbol
LIBDIR = '/usr/share/kicad/symbols'
OUT = '/home/claude/work/Watch'
os.makedirs(OUT, exist_ok=True)

# ----------------------------------------------------------------- lib loading
_libcache = {}
def load_lib(lib):
    if lib not in _libcache:
        _libcache[lib] = sexpdata.loads(open(f'{LIBDIR}/{lib}.kicad_sym').read())
    return _libcache[lib]

def find_sym(libdata, name):
    for s in libdata[1:]:
        if isinstance(s, list) and s[0] == S('symbol') and s[1] == name:
            return s
    raise KeyError(name)

def get_props(sym):
    return {x[1]: x for x in sym if isinstance(x, list) and x[0] == S('property')}

def flatten(libdata, name):
    """Return a copy of symbol `name` with any `extends` resolved (parent graphics + child properties)."""
    sym = copy.deepcopy(find_sym(libdata, name))
    ext = [x for x in sym if isinstance(x, list) and x[0] == S('extends')]
    if not ext:
        return sym
    parent = flatten(libdata, ext[0][1])
    child_props = get_props(sym)
    out = [S('symbol'), name]
    for x in parent[2:]:
        if isinstance(x, list) and x[0] == S('property'):
            if x[1] in child_props:
                out.append(child_props[x[1]])
            else:
                out.append(x)
        elif isinstance(x, list) and x[0] == S('symbol'):
            # sub-units are named <parent>_<u>_<s>; rename to child
            y = copy.deepcopy(x)
            y[1] = name + y[1][len(parent[1]):]
            out.append(y)
        else:
            out.append(x)
    for k, v in child_props.items():
        if k not in get_props(parent):
            out.append(v)
    return out

def sym_pins(sym):
    out = []
    def walk(n):
        for x in n:
            if isinstance(x, list):
                if x[0] == S('pin'):
                    at = [y for y in x if isinstance(y, list) and y[0] == S('at')][0]
                    nm = [y for y in x if isinstance(y, list) and y[0] == S('name')][0][1]
                    num = [y for y in x if isinstance(y, list) and y[0] == S('number')][0][1]
                    hidden = any(y == S('hide') for y in x)
                    out.append(dict(num=str(num), name=nm, etype=str(x[1]), x=at[1], y=at[2], ang=at[3], hidden=hidden))
                else:
                    walk(x)
    walk(sym)
    return out

# ------------------------------------------------------------ ESP32-C6-MINI-1
def pin(etype, x, y, ang, name, num, hide=False, length=5.08):
    p = [S('pin'), S(etype), S('line'), [S('at'), x, y, ang], [S('length'), length]]
    if hide:
        p.append(S('hide'))
    p += [[S('name'), name, [S('effects'), [S('font'), [S('size'), 1.27, 1.27]]]],
          [S('number'), num, [S('effects'), [S('font'), [S('size'), 1.27, 1.27]]]]]
    return p

def esp32c6_symbol():
    name = 'ESP32-C6-MINI-1'
    left = [('3V3', '3', 'power_in'), ('EN', '8', 'input'), ('IO0', '12', 'bidirectional'), ('IO1', '13', 'bidirectional'),
            ('IO2', '5', 'bidirectional'), ('IO3', '6', 'bidirectional'), ('IO4', '9', 'bidirectional'), ('IO5', '10', 'bidirectional'),
            ('IO6', '15', 'bidirectional'), ('IO7', '16', 'bidirectional'), ('IO8', '22', 'bidirectional'), ('IO9', '23', 'bidirectional')]
    right = [('IO12', '17', 'bidirectional'), ('IO13', '18', 'bidirectional'), ('IO14', '19', 'bidirectional'), ('IO15', '20', 'bidirectional'),
             ('IO18', '24', 'bidirectional'), ('IO19', '25', 'bidirectional'), ('IO20', '26', 'bidirectional'), ('IO21', '27', 'bidirectional'),
             ('IO22', '28', 'bidirectional'), ('IO23', '29', 'bidirectional'), ('RXD0', '30', 'bidirectional'), ('TXD0', '31', 'bidirectional')]
    gnd = ['1', '2', '11', '14'] + [str(i) for i in range(36, 54)]
    nc = ['4', '7', '21', '32', '33', '34', '35']
    W, H = 20.32, 35.56
    pins = []
    for i, (n, num, et) in enumerate(left):
        pins.append(pin(et, -W - 5.08, 27.94 - 2.54 * i - 10.16, 0, n, num))
    for i, (n, num, et) in enumerate(right):
        pins.append(pin(et, W + 5.08, 27.94 - 2.54 * i - 10.16, 180, n, num))
    for i, num in enumerate(gnd):
        pins.append(pin('power_in', 0, -H - 5.08, 90, 'GND', num, hide=(i > 0)))
    for num in nc:
        pins.append(pin('no_connect', 0, H + 5.08, 270, 'NC', num, hide=True))
    def prop(k, v, x, y, hide=False):
        eff = [S('effects'), [S('font'), [S('size'), 1.27, 1.27]]]
        if hide: eff.append(S('hide'))
        return [S('property'), k, v, [S('at'), x, y, 0], eff]
    sym = [S('symbol'), name, [S('in_bom'), S('yes')], [S('on_board'), S('yes')],
           prop('Reference', 'U', -W, H + 2.54), prop('Value', name, W, -H - 2.54),
           prop('Footprint', 'AkiraClimate:ESP32-C6-MINI-1', 0, -H - 7.62, True),
           prop('Datasheet', 'https://www.espressif.com/sites/default/files/documentation/esp32-c6-mini-1_mini-1u_datasheet_en.pdf', 0, 0, True),
           prop('ki_keywords', 'ESP32 C6 WiFi6 BLE Thread Zigbee module', 0, 0, True),
           prop('ki_description', 'ESP32-C6 module, PCB antenna, 4/8MB flash, 13.2x16.6mm', 0, 0, True),
           [S('symbol'), name + '_0_1',
            [S('rectangle'), [S('start'), -W, H], [S('end'), W, -H],
             [S('stroke'), [S('width'), 0.254], [S('type'), S('default')]], [S('fill'), [S('type'), S('background')]]]],
           [S('symbol'), name + '_1_1'] + pins]
    return sym

ESP_SYM = esp32c6_symbol()

# ------------------------------------------------------------ design table
# Each component: ref, lib, symname, value, footprint, (x, y) on sheet, nets {pin_number: net}, extra fields
# Nets starting with '!' are explicit no-connect flags.
C = []
def add(ref, lib, sym, value, fp, pos, nets, **fields):
    C.append(dict(ref=ref, lib=lib, sym=sym, value=value, fp=fp, pos=pos, nets=nets, fields=fields))

C0603 = 'Capacitor_SMD:C_0603_1608Metric'; R0603 = 'Resistor_SMD:R_0603_1608Metric'
C100n = dict(LCSC='C14663', JLC='Basic'); R1k = dict(LCSC='C21190', JLC='Basic')
LEDFP = 'LED_SMD:LED_0603_1608Metric'; LED = dict(MPN='19-217/R6C-AL1M2VY/3T red 0603', LCSC='C2286', JLC='Basic')

add('BT1', 'Device', 'Battery_Cell', 'CR2032', 'Battery:BatteryHolder_Keystone_1060_1x2032', (30, 55), {'1': 'VCC', '2': 'GND'}, MPN='SMD CR2032 holder (Keystone 1060 / 3034 pattern, MY-2032 class)', LCSC='TBD', JLC='Extended, SMD')
add('C1', 'Device', 'C', '100nF', C0603, (48, 55), {'1': 'VCC', '2': 'GND'}, **C100n)
add('C2', 'Device', 'C', '1uF', C0603, (58, 55), {'1': 'VCC', '2': 'GND'}, LCSC='C15849', JLC='Basic')
add('U1', 'MCU_ST_STM32G0', 'STM32G030F6Px', 'STM32G030F6P6', 'Package_SO:TSSOP-20_4.4x6.5mm_P0.65mm', (150, 100),
    {'4': 'VCC', '5': 'GND', '6': 'NRST', '2': 'OSC32_IN', '3': 'OSC32_OUT', '18': 'SWDIO', '19': 'SWCLK',
     '7': 'H0', '8': 'H1', '9': 'H2', '10': 'H3', '11': 'H4', '12': 'M0', '13': 'M1', '14': 'M2', '15': 'M3', '16': 'M4', '17': 'M5',
     '1': 'BTN_A', '20': 'BTN_B'}, MPN='STM32G030F6P6 (TSSOP-20, RTC on LSE, stop-mode ~1 uA)', LCSC='C529336', JLC='Extended - stocked in volume')
add('C3', 'Device', 'C', '100nF', C0603, (120, 130), {'1': 'NRST', '2': 'GND'}, **C100n)
add('Y1', 'Device', 'Crystal', '32.768kHz 12.5pF', 'Crystal:Crystal_SMD_3215-2Pin_3.2x1.5mm', (100, 100), {'1': 'OSC32_IN', '2': 'OSC32_OUT'}, MPN='Epson FC-135 / Q13FC1350000400 (3215, 12.5 pF)', LCSC='C32346', JLC='Extended (confirm code)')
add('C4', 'Device', 'C', '22pF', C0603, (85, 85), {'1': 'OSC32_IN', '2': 'GND'}, LCSC='C1653', JLC='Basic (confirm)')
add('C5', 'Device', 'C', '22pF', C0603, (85, 115), {'1': 'OSC32_OUT', '2': 'GND'}, LCSC='C1653', JLC='Basic (confirm)')
add('SW1', 'Switch', 'SW_Push', 'MODE', 'Button_Switch_SMD:SW_Push_1P1T_NO_CK_KMR2', (110, 160), {'1': 'BTN_A', '2': 'GND'}, MPN='C&K KMR2 class 4.2x2.8 top-push (housing plunger)', LCSC='TBD', JLC='Extended')
add('SW2', 'Switch', 'SW_Push', 'SET', 'Button_Switch_SMD:SW_Push_1P1T_NO_CK_KMR2', (110, 180), {'1': 'BTN_B', '2': 'GND'}, MPN='C&K KMR2 class 4.2x2.8 top-push (housing plunger)', LCSC='TBD', JLC='Extended')
for i, tp in enumerate([('TP1', 'VCC'), ('TP2', 'SWDIO'), ('TP3', 'SWCLK'), ('TP4', 'GND'), ('TP5', 'NRST')]):
    add(tp[0], 'Connector', 'TestPoint', tp[1], 'TestPoint:TestPoint_Pad_1.5x1.5mm', (200, 150 + 10 * i), {'1': tp[1]}, JLC='DNP (SWD pogo pads)')
# LEDs: 5 hour bits (16 8 4 2 1), 6 minute bits (32 16 8 4 2 1); each: GPIO -> 1k -> LED -> GND
for i in range(5):
    add(f'R{i+1}', 'Device', 'R', '1k', R0603, (230 + 18 * i, 60), {'1': f'H{i}', '2': f'HA{i}'}, **R1k)
    add(f'D{i+1}', 'Device', 'LED', f'H bit {16 >> i}', LEDFP, (230 + 18 * i, 80), {'2': f'HA{i}', '1': 'GND'}, **LED)
for i in range(6):
    add(f'R{i+6}', 'Device', 'R', '1k', R0603, (230 + 18 * i, 120), {'1': f'M{i}', '2': f'MA{i}'}, **R1k)
    add(f'D{i+6}', 'Device', 'LED', f'M bit {32 >> i}', LEDFP, (230 + 18 * i, 140), {'2': f'MA{i}', '1': 'GND'}, **LED)
for i in range(3):
    add(f'FID{i+1}', 'Mechanical', 'Fiducial', 'FID', 'Fiducial:Fiducial_1mm_Mask2mm', (70 + 12 * i, 230), {}, JLC='DNP')
add('#FLG01', 'power', 'PWR_FLAG', 'PWR_FLAG', '', (160, 230), {'1': 'VCC'})
add('#FLG02', 'power', 'PWR_FLAG', 'PWR_FLAG', '', (175, 230), {'1': 'GND'})

TEXTS = [
    ((20, 22), 'BINARY WATCH  CR2032 (3 V) direct to STM32G030. RTC on 32.768 kHz LSE. Stop mode ~1 uA; LEDs lit 3 s on button press (~1 mA each).'),
    ((20, 27), 'MODE (SW1) shows time / cycles set-hour, set-minute; SET (SW2) increments. SWD on TP1-TP5 pogo pads.'),
    ((225, 45), 'HOURS  bits 16 8 4 2 1 (D1..D5)  |  MINUTES  bits 32 16 8 4 2 1 (D6..D11). Anodes via 1k, cathodes to GND -> GPIO high = lit.'),
]
# ------------------------------------------------------------ emit schematic
def u(): return str(uuid.uuid4())
GRID = 1.27
def snap(v): return round(round(v / GRID) * GRID, 2)

lib_symbols = [S('lib_symbols')]
seen = {}
for c in C:
    key = f"{c['lib']}:{c['sym']}"
    if key in seen: continue
    if c['lib'] == 'AkiraClimate':
        sym = copy.deepcopy(ESP_SYM)
    else:
        sym = flatten(load_lib(c['lib']), c['sym'])
    sym[1] = key
    seen[key] = sym
    lib_symbols.append(sym)

def prop(k, v, x, y, hide=False, just=None):
    eff = [S('effects'), [S('font'), [S('size'), 1.27, 1.27]]]
    if just: eff.append([S('justify'), S(just)])
    if hide: eff.append(S('hide'))
    return [S('property'), k, v, [S('at'), x, y, 0], eff]

items = []
labels = []
wires = []
noconn = []
comp_uuid = {}
pinmap_for_pcb = {}
SHEET_UUID = u()
for c in C:
    key = f"{c['lib']}:{c['sym']}"
    sym = seen[key]
    pins = sym_pins(sym)
    X, Y = snap(c['pos'][0]), snap(c['pos'][1])
    cu = u(); comp_uuid[c['ref']] = cu
    inst = [S('symbol'), [S('lib_id'), key], [S('at'), X, Y, 0], [S('unit'), 1],
            [S('in_bom'), S('no' if c['ref'].startswith('#') else 'yes')], [S('on_board'), S('yes')], [S('dnp'), S('no')],
            [S('uuid'), cu]]
    # place properties: reference above-left, value below
    inst.append(prop('Reference', c['ref'], X + 2.54, Y - 2.54, hide=c['ref'].startswith('#')))
    inst.append(prop('Value', c['value'], X + 2.54, Y + 2.54))
    inst.append(prop('Footprint', c['fp'], X, Y, hide=True))
    inst.append(prop('Datasheet', '~', X, Y, hide=True))
    for k, v in c['fields'].items():
        inst.append(prop(k, v, X, Y, hide=True))
    used = set()
    for p in pins:
        px, py = snap(X + p['x']), snap(Y - p['y'])
        inst.append([S('pin'), p['num'], [S('uuid'), u()]])
        net = c['nets'].get(p['num'])
        if p['etype'] == 'no_connect' and net is None:
            continue
        if net is None:
            if p['hidden']:
                continue   # stacked hidden GND pins share the visible pin's connection
            net = '!'
        if net == '!':
            noconn.append([S('no_connect'), [S('at'), px, py], [S('uuid'), u()]])
            continue
        if p['hidden']:
            continue
        # outward direction = opposite of pin angle
        ang = p['ang'] % 360
        dx, dy = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}[ang]   # schematic y is down; pin angle 90 = pin points up into body => outward is down
        ex, ey = snap(px + dx * 2.54), snap(py + dy * 2.54)
        wires.append([S('wire'), [S('pts'), [S('xy'), px, py], [S('xy'), ex, ey]],
                      [S('stroke'), [S('width'), 0], [S('type'), S('default')]], [S('uuid'), u()]])
        lang = {(-1, 0): 180, (1, 0): 0, (0, 1): 270, (0, -1): 90}[(dx, dy)]
        just = {180: 'right', 0: 'left', 270: 'right', 90: 'left'}[lang]
        labels.append([S('label'), net, [S('at'), ex, ey, lang], [S('fields_autoplaced')],
                       [S('effects'), [S('font'), [S('size'), 1.27, 1.27]], [S('justify'), S(just), S('bottom')]], [S('uuid'), u()]])
        pinmap_for_pcb.setdefault(c['ref'], {})[p['num']] = net
    # stacked hidden pins (ESP GND, SCD4x duplicate pins) get the same net as the visible pin at that location
    for p in pins:
        net = c['nets'].get(p['num'])
        if net and net != '!':
            pinmap_for_pcb.setdefault(c['ref'], {})[p['num']] = net
    inst.append([S('instances'), [S('project'), 'Watch', [S('path'), '/' + SHEET_UUID, [S('reference'), c['ref']], [S('unit'), 1]]]])
    items.append(inst)

texts = [[S('text'), t, [S('at'), snap(x), snap(y), 0], [S('effects'), [S('font'), [S('size'), 1.5, 1.5], S('bold')], [S('justify'), S('left'), S('bottom')]], [S('uuid'), u()]] for (x, y), t in TEXTS]

sch = [S('kicad_sch'), [S('version'), 20230121], [S('generator'), S('eeschema')], [S('uuid'), SHEET_UUID], [S('paper'), 'A3'],
       [S('title_block'), [S('title'), 'Binary Watch - 11-LED binary time display'], [S('date'), '2026-11-06'], [S('rev'), 'A1'],
        [S('company'), 'PenEngineering S.R.L. / LifeSync'], [S('comment'), 1, 'STM32G030 + 32.768 kHz LSE + CR2032, round 34 mm, JLCPCB build']],
       lib_symbols] + texts + noconn + wires + labels + items + [[S('sheet_instances'), [S('path'), '/', [S('page'), '1']]]]

txt = sexpdata.dumps(sch)
open(f'{OUT}/Watch.kicad_sch', 'w').write(txt)
json.dump({'sheet_uuid': SHEET_UUID, 'comp_uuid': comp_uuid, 'pinmap': pinmap_for_pcb,
           'components': [{k: c[k] for k in ('ref', 'value', 'fp', 'fields')} for c in C]}, open('/home/claude/work/design_watch.json', 'w'), indent=1)

# project-local symbol library with the ESP32 symbol
lib = [S('kicad_symbol_lib'), [S('version'), 20220914], [S('generator'), S('kicad_symbol_editor')], copy.deepcopy(ESP_SYM)]
open(f'{OUT}/Watch.kicad_sym', 'w').write(sexpdata.dumps(lib))
open(f'{OUT}/sym-lib-table', 'w').write('(sym_lib_table\n  (version 7)\n  (lib (name "Watch")(type "KiCad")(uri "${KIPRJMOD}/Watch.kicad_sym")(options "")(descr "Project symbols"))\n)\n')
open(f'{OUT}/fp-lib-table', 'w').write('(fp_lib_table\n  (version 7)\n  (lib (name "Watch")(type "KiCad")(uri "${KIPRJMOD}/Watch.pretty")(options "")(descr "Project footprints"))\n)\n')
print('wrote schematic with', len(C), 'components,', len(labels), 'labels')
