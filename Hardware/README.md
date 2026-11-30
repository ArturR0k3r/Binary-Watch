# Binary Watch — KiCad project (rev A1, Ø 40 mm, JLCPCB build, 2026-11-06)

An 11-LED binary wristwatch module: 5 LEDs for hours (16 8 4 2 1), 6 for minutes (32 16 8 4 2 1). Press MODE to show the time for 3 s; hold MODE to enter set-hour / set-minute, SET increments. No radio, no charging — a CR2032 and a 32.768 kHz crystal, like a real watch movement.

## Files
| File | What |
|---|---|
| `Watch.kicad_pro / .kicad_sch / .kicad_pcb` | project, schematic (42 parts, 31 nets), Ø 40 mm 2-layer PCB, **fully routed: all nets connected, 0 clearance violations at 0.15 mm** |
| `Watch_BOM.csv`, `jlc/` | full BOM; JLC BOM + CPL + gerbers (CR2032 holder included in the CPL as an SMD part — add its LCSC code first) |
| `tools/` | the generator / routing / check scripts |

## Design
- **MCU** STM32G030F6P6 (TSSOP-20, C529336): RTC clocked from the LSE crystal, STOP mode ≈ 1 µA with RTC running. 11 GPIO drive the LEDs directly through 1 kΩ (≈1 mA each at 3 V — red LEDs are bright enough through a dark crystal; raise to 2.2 k if the case glass is clear). 2 GPIO for buttons (internal pull-ups), SWD on five pogo pads along the left edge.
- **Timebase** Epson FC-135 32.768 kHz / 12.5 pF (3215) with 2 × 22 pF: ±20 ppm ≈ ±1 min/month before trimming; the G030's RTC calibration register can trim it to a few ppm once you measure a batch.
- **Power** CR2032 (220 mAh) direct, no regulator (G030 runs 1.7–3.6 V). Budget: 1 µA standby ≈ 9 mAh/yr; 20 reads/day × 3 s × ~10 LEDs × 1 mA ≈ 0.6 mAh/day ≈ 220 mAh/yr → **~1 year per cell with heavy use, 2+ years at 10 reads/day.** Cut display time to 2 s or 0.5 mA/LED if you want the "change it with the strap" story.
- **Board** Ø 40 mm because every SMD CR2032 holder in the library spans 33 mm with its tabs (Keystone 1057/1058/1060 pattern; MY-2032-class holders from LCSC share it). A Ø 34–36 mm board needs a different holder (e.g. a retainer-ring type) — rev A2 if you want a smaller case. LEDs on 4 mm pitch in two rows across the centre; MCU and crystal between the rows; MODE at 12 o'clock, SET at 6 o'clock (move to 2/4 o'clock in the case design by rotating the whole PCB — nothing on it cares).

### LCSC codes — provenance
◻ from memory, confirm in JLC's BOM matcher: STM32G030F6P6 C529336, FC-135 C32346, 22 pF 0603 C1653, 100 nF C14663, 1 µF C15849, 1 k C21190, red LED 0603 C2286. TBD: CR2032 SMD holder (search "CR2032 SMD holder" — pick one with the 14.7 mm pad spacing of the Keystone pattern, or edit the footprint), KMR2-class 4.2 × 2.8 mm tactile switches (any top-push with the KMR2 pad pattern; C&K KMR2 itself is stocked at LCSC). No live checks were run for this board.

## Routing status
Freerouting, three passes (signals + GND planes → GND routed → one local re-route around the decoupling caps), imported as real tracks, zones filled, geometric connectivity and clearance checks clean. Run KiCad DRC after opening. Hand-touch: keep the crystal traces as they are (short, both sides grounded) and don't route anything else under Y1.

## JLC ordering notes
- Ø 40 mm, 2 layers, 1.0 mm thickness (thin — it's a watch), ENIG, black solder mask if the LEDs show through a dark crystal. Two-sided SMT (holder on the back) → Standard assembly, or Economic with the holder hand-fitted.
- Check SW1/SW2 and U1 rotations in the placement preview.
- The case needs two plungers (12 and 6 o'clock) that reach the switches through 1.5 mm of travel, and a window over the two LED rows.
