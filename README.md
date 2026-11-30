# Binary Watch

An open-source binary wristwatch: 11 LEDs, two pushers, a CR2032 cell and a
32.768 kHz crystal. Press a button and the time lights up in binary for three
seconds; the rest of the time the watch is dark and draws next to nothing.

Hardware is a Ø 40 mm KiCad board built for JLCPCB assembly. Firmware runs on
[Zephyr RTOS](https://zephyrproject.org) on an STM32G030.

```
                    ( MODE )
              .-----------------.
           .'                     '.
         /    ●    ●    ●    ●    ●    \      hours     16  8  4  2  1
        |                               |
        |             [ MCU ]           |
        |                               |
         \  ●    ●    ●    ●    ●    ●  /     minutes   32 16  8  4  2  1
           '.                     .'
              '-----------------'
                     ( SET )
```

## Reading the time

Add up the lit LEDs in each row. Hours are 24 h (0–23), minutes 0–59.

```
hours     16  8  4  2  1          ○  ●  ●  ○  ●       8 + 4 + 1   = 13
minutes   32 16  8  4  2  1       ●  ○  ○  ●  ○  ●    32 + 4 + 1  = 37    -> 13:37
```

## Using it

| From | Do | Result |
|---|---|---|
| asleep | press **MODE** | shows the time for 3 s |
| asleep, or time shown | press **SET** | seconds on the minute row for 5 s |
| time shown | hold **MODE** 1.5 s | set the hour: hour row shows it, minute row blinks |
| setting the hour | **SET** (hold to repeat) | hour + 1 |
| setting the hour | **MODE** | set the minute: minute row shows it, hour row blinks |
| setting the minute | **SET** (hold to repeat) | minute + 1 |
| setting the minute | **MODE** | saves the time, seconds start from 0 |
| setting | no press for 30 s | gives up without saving |

The blinking row tells you which value you are setting. Press the last MODE
right on the minute and the watch is set to the second.

With a fresh cell the watch lights each LED in turn (a quick assembly check)
and goes straight to setting the hour.

## Specifications

| | |
|---|---|
| Display | 11 red 0603 LEDs, two rows: 5 for hours, 6 for minutes |
| MCU | STM32G030F6P6 (Cortex-M0+, 32 KB flash, 8 KB RAM, TSSOP-20) |
| Timekeeping | MCU RTC on an Epson FC-135 32.768 kHz crystal, ±20 ppm; trimmable in firmware |
| Power | CR2032 straight to the MCU: no regulator, no radio, no charging |
| Battery life | about a year at 20 reads a day by the design budget (not yet measured) |
| Controls | Two top-push tactile switches (KMR2 footprint) at 12 and 6 o'clock |
| Programming | SWD on five pogo pads |
| Board | Ø 40 mm, 2 layers, 1.0 mm, 42 parts, holder on the back |

The LEDs are the battery's main load, at about 1 mA each while lit. Between
presses the MCU sleeps in STOP1 with only the RTC running. The design budget
and its trade-offs are in [Hardware/README.md](Hardware/README.md).

## Repository

```
Hardware/              KiCad 7 project
  Watch.kicad_*        schematic, PCB, project
  Watch_BOM.csv        BOM with LCSC part numbers
  Watch_schematic.pdf  schematic as PDF
  jlc/                 gerbers, BOM and placement (CPL) for JLCPCB
  tools/               Python scripts that generated, routed and checked the board
Firmware/              Zephyr firmware: board, drivers, UI, host tests
```

The scripts in `Hardware/tools/` use KiCad's pcbnew Python API and
Freerouting. They contain hard-coded paths from the original build, so expect
to edit them before reuse.

## Building a watch

### 1. Order the board

`Hardware/jlc/` has everything JLCPCB needs. Order Ø 40 mm, 2 layers, 1.0 mm
thick, with an ENIG finish. Black solder mask suits a dark watch crystal.

- **Fill in two part numbers first.** The BOM leaves the LCSC codes for the
  CR2032 SMD holder and the two KMR2-class switches as TBD.
- **Assembly is two-sided.** The cell holder sits on the back: use Standard
  assembly, or Economic and fit the holder by hand.
- **Check rotations.** In the placement preview, check U1, SW1 and SW2.

### 2. Build the firmware

You need [west](https://docs.zephyrproject.org/latest/develop/west/index.html)
and a Zephyr toolchain.

```bash
git clone https://github.com/ArturR0k3r/Binary-Watch.git
cd Binary-Watch
west init -l Firmware        # the clone becomes the west workspace
west update                  # AkiraOS, Zephyr v4.3.0, STM32 HAL, CMSIS, SEGGER RTT
west zephyr-export
pip install -r zephyr/scripts/requirements.txt
west sdk install             # Zephyr SDK, if you don't have one

west build -b binary_watch Firmware
```

This produces a 16 KB image. `debug.conf` adds a log over SEGGER RTT; see
[Firmware/README.md](Firmware/README.md).

### 3. Flash it

Connect an SWD probe to the pogo pads on the left edge of the board:

| Pad | TP1 | TP2 | TP3 | TP4 | TP5 |
|---|---|---|---|---|---|
| Signal | VCC | SWDIO | SWCLK | GND | NRST (optional) |

```bash
west flash                                 # ST-Link through OpenOCD
WATCH_PROBE=jlink west flash               # J-Link through OpenOCD
west flash -r stm32cubeprogrammer          # ST-Link through STM32CubeProgrammer
```

- **Wake it first.** A watch running the normal firmware sleeps with its
  debug port off: press MODE just before flashing. If your probe drives NRST
  on TP5, `WATCH_NRST=1 west flash` works without the button.
- **One power source at a time.** Don't power the board from the probe while
  a cell is fitted: the cell sits directly on VCC, and the probe would push
  current into a non-rechargeable lithium cell.

### 4. Case

There is no case design in this repository yet. A case needs:
- a window over the two LED rows;
- two plungers, at 12 and 6 o'clock, that reach the switches through
  1.5 mm of travel;
- room for the CR2032 on the back of the board.

## Firmware

The firmware is plain Zephyr. Everything runs in one event loop that sleeps
until the next deadline. With nothing pending (display off, no key held), the
MCU drops into STOP1 and wakes only on a button interrupt. Wall time lives in
the RTC, which keeps running through resets and only loses the time when the
cell is removed.

The debouncer and the UI state machine have no hardware dependencies. They
are tested on the host:

```bash
west build -b native_sim/native/64 -d build-tests Firmware/tests/watch_logic -t run
```

Timeouts, 12 h display, hold times and RTC calibration are options under
`west build -t menuconfig` → *Binary Watch*. Architecture, power notes and
flashing details are in [Firmware/README.md](Firmware/README.md).

The repository follows the product layout of
[AkiraOS](https://github.com/ArturR0k3r/AkiraOS), the Zephyr-based OS for
sandboxed WebAssembly apps, and gets its Zephyr from it. The AkiraOS runtime
itself is not built in: it needs far more than the 32 KB of flash on this MCU.

## Status

Rev A1 hardware with firmware 0.1.0:

- [x] Board fabricated and assembled
- [x] Firmware boots on the board: crystal starts, RTC runs, lamp test, set-time prompt
- [x] Field firmware enters STOP1 with the debug port off
- [x] Debouncer and UI pass their host tests
- [ ] Full button flow checked on the board
- [ ] Sleep current measured
- [ ] Timekeeping accuracy measured and RTC calibration value picked

## Roadmap

- LCSC codes for the cell holder and switches
- A case
- Low-battery warning (VDD measured against the MCU's internal reference)
- Rev A2: a smaller board (needs a different cell holder); a 6–7 pF crystal
  so the oscillator can run at its lowest drive level

## Contributing

Issues and pull requests are welcome: bug reports, photos of builds, case
designs, firmware features. Run the host tests before sending firmware
changes.

## License

[Apache License 2.0](LICENSE), for the whole repository: the firmware and the
hardware design files (schematic, PCB, BOM, fabrication outputs).
