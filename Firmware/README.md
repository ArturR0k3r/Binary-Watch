# Binary Watch — firmware (rev A1)

Firmware for the 11-LED binary wristwatch in [../Hardware](../Hardware):
STM32G030F6P6, 32.768 kHz crystal, CR2032, two pushers. Hours on 5 LEDs
(16 8 4 2 1), minutes on 6 (32 16 8 4 2 1). The MCU sleeps in STOP1 with the
RTC running and wakes only when a pusher is pressed.

It is a PenEngineering product repo built on AkiraOS (same layout as the
LaDepozit relay): `west.yml` takes Zephyr v4.3.0 from AkiraOS, and the board,
bindings and subsystem live here. **No AkiraOS runtime is compiled in**
(`CONFIG_AKIRA_OS=n`). The G030F6 has 32 KB of flash and 8 KB of RAM, and the
smallest AkiraOS image (WAMR, app manager, settings) needs about 512 KB of flash.
Even with WASM off, `CONFIG_AKIRA_OS=y` builds the app manager, loader and
shell. Running AkiraOS apps on the watch would need a different MCU (rev A2).

```
west.yml                     AkiraOS v1.6.7 -> Zephyr v4.3.0 (+ cmsis_6, hal_stm32, segger)
CMakeLists.txt, Kconfig      the app
prj.conf                     field image: RTC, GPIO, PM (STOP1), no console
debug.conf                   bench image: log over RTT, debugger survives STOP
boards/binary_watch/         the board: DTS (pin map), runners, OpenOCD config
dts/bindings/                penengineering,binary-watch-display
subsys/watch/                the firmware (below)
app/src/main.c               bring-up and the event loop
tests/watch_logic/           ztest on native_sim: debouncer + UI
```

| Module | Does |
|---|---|
| `watch_keys.c` | Debounce (settle 20 ms after the last edge), long press, SET auto-repeat, stuck-key cut-off. No hardware access |
| `watch_ui.c` | Modes, setting the time, timeouts, redraw scheduling. No hardware access |
| `watch_display.c` | The 11 LED GPIOs, lamp test |
| `watch_buttons.c` | MODE/SET pins, both-edge EXTI interrupts (these wake the MCU from STOP) |
| `watch_clock.c` | RTC get/set, optional calibration |
| `main.c` | One loop on the main thread: sleeps until the next deadline, holds the STOP lock while a deadline is pending |

## Using it

| From | Do | Result |
|---|---|---|
| asleep | press MODE | time for 3 s (MODE again restarts the 3 s) |
| asleep / time shown | press SET | seconds on the minute row for 5 s (SET again goes back to the time) |
| time shown | hold MODE 1.5 s | **set hour**: hour row shows the hour, minute row blinks all-on |
| set hour | SET (hold to repeat) | hour + 1, wraps 23 → 0 |
| set hour | MODE | **set minute**: minute row shows the minute, hour row blinks all-on |
| set minute | SET (hold to repeat) | minute + 1, wraps 59 → 0 |
| set minute | MODE | saved with seconds = 0, time shown for 3 s |
| set modes | 30 s with no press | back to sleep, **nothing saved** |

The row that blinks all-on marks which value you are setting. All-on is never
a valid value for that row, and the value stays readable even when it is 0.
Press the final MODE exactly on the minute to set the watch to the second.

With a fresh cell the RTC is cleared. The watch runs a lamp test (each LED in
turn) and goes straight to *set hour* at 00:00. Until a time has been saved,
any press opens *set hour*. Durations, 12 h display, hold times and the lamp
test are all in `menuconfig` under *Binary Watch*.

## Build

From an AkiraOS workspace (`~/Akira` works; it has Zephyr v4.3.0):

```bash
# Field image
west build -b binary_watch -d build-watch ~/Binary_Watch/Firmware

# Bench image: log over RTT, debugger stays attached in STOP
west build -b binary_watch -d build-watch-debug ~/Binary_Watch/Firmware \
  -- -DEXTRA_CONF_FILE=debug.conf
west rtt -d build-watch-debug

# Host tests
west build -b native_sim/native/64 -d build-watch-tests \
  ~/Binary_Watch/Firmware/tests/watch_logic -t run
```

Or give it a workspace of its own: `west init -l Firmware && west update`.

| Image | Flash | RAM |
|---|---|---|
| field (`prj.conf`) | 15.9 KB / 32 KB | 2.7 KB / 8 KB |
| bench (`debug.conf`) | 19.3 KB / 32 KB | 3.4 KB / 8 KB |

## Flash

SWD on the TP1–TP5 pogo pads (VCC SWDIO SWCLK GND NRST).

```bash
west flash -d build-watch                        # OpenOCD + ST-Link (default)
WATCH_PROBE=jlink west flash -d build-watch      # OpenOCD + J-Link
west flash -d build-watch -r stm32cubeprogrammer # ST-Link, CubeProgrammer
west rtt -d build-watch-debug                    # log from a debug.conf image
```

Both runners are verified on rev A1 with an ST-Link V2 USB dongle.

- **No NRST needed.** OpenOCD resets the chip in software, and CubeProgrammer
  jumps straight into the image. The ST-Link V2 dongles often don't drive
  NRST, and the bench setup's doesn't. The probe does need to reach the
  core: a `debug.conf` image is always reachable. A field image sleeps in
  STOP1 with its debug port off, so **press MODE just before flashing**; the
  3 s display window is enough to connect, and the core stays halted from
  then on. If NRST really is wired to TP5, `WATCH_NRST=1 west flash`
  connects under reset and needs no button.
- **Blank chips.** A G0 that was blank at its last power-on boots its ROM
  bootloader on every reset until it is power-cycled (`FLASH_ACR.EMPTY`).
  The OpenOCD config clears that flag before programming, so the first image
  on a new board starts right away. With CubeProgrammer the image starts
  too, but the next reset falls back to the bootloader until the watch is
  power-cycled once.
- **WSL2.** Pass the probe through from Windows first: run
  `usbipd bind --busid <id>` once from an admin prompt, then
  `usbipd attach --wsl --busid <id>`. The bus ID changes when the probe
  moves to another USB port (`usbipd list`), and a replugged probe has to be
  attached again.

## Power notes

- **STOP and the kernel tick.** The G030 has no LPTIM, so the Zephyr tick
  is SysTick, and SysTick stops in STOP. `main.c` blocks STOP (taking a PM
  policy lock, so the idle thread uses plain WFI sleep) whenever any timeout
  is pending: display, blink, debounce, a held key. It enters STOP1 only for
  the indefinite wait. Kernel uptime pauses in STOP; wall time is the RTC's.
- **Clocks.** The core runs at 2 MHz (HSI16 / 8). The LSE uses medium-high
  drive because Y1 (FC-135) is a 12.5 pF crystal: AN2867 says low drive
  isn't guaranteed to start it. A 6–7 pF crystal would run on low drive
  for a few hundred nA less.
- **Measuring sleep current.** Use the field image. `debug.conf` keeps the
  debug domain powered in STOP. The field image clears that at boot, so
  reset the watch once after a debug session before measuring.
- **Stuck pushers.** A pusher held for 15 s (strap, sleeve) stops
  auto-repeating and stops keeping the MCU awake. Its pull-up still draws
  about 75 µA through the closed switch until it is released.
- **Unused bonded pads.** The G030F6 bonds several GPIOs to one pad (pin 1
  PB7/PB8, pin 15 PB0/1/2/PA8, pin 20 PB3–PB6, pin 2 PC14/PB9). Only one
  GPIO per pad is configured; the others stay in their reset state (analog).

## Calibration

The FC-135 is ±20 ppm, about ±1 min/month. Measure the drift over a week
or more, then:

```
CONFIG_BINARY_WATCH_RTC_CALIBRATION=y
CONFIG_BINARY_WATCH_RTC_CALIBRATION_PPB=23000   # watch loses 2 s/day -> +23 ppm
```

Positive values make the clock run faster. The RTC trims in ~0.95 ppm steps,
and the setting survives resets (it lives in the backup domain).

## Not done yet

- **Partly checked on hardware.** The debug image boots on rev A1: the LSE
  starts, the RTC comes up, the lamp test runs and the watch prompts for the
  time. Still to check on the board: the button flow, STOP1 sleep current
  with the field image, and RTC drift.
- No low-battery warning. The G030's ADC can measure VDD against VREFINT;
  it would fit in the remaining flash.
- No watchdog. The IWDG keeps running in STOP, so it would need periodic
  RTC wake-ups to be fed.
