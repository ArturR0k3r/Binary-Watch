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
