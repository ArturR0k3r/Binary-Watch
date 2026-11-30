# SPDX-License-Identifier: Apache-2.0
#
# Binary Watch rev A1 — SWD on the TP1..TP5 pogo pads (VCC SWDIO SWCLK GND
# NRST). Neither runner needs NRST: OpenOCD resets in software and
# CubeProgrammer starts the image with --start. A field image sleeps in STOP1
# with its debug port off: press MODE just before flashing (see README).

# keep first: OpenOCD is the default runner (ST-Link or J-Link, see
# support/openocd.cfg)
include(${ZEPHYR_BASE}/boards/common/openocd-stm32.board.cmake)

board_runner_args(stm32cubeprogrammer "--port=swd" "--reset-mode=hw" "--conn-modifiers=mode=UR")
include(${ZEPHYR_BASE}/boards/common/stm32cubeprogrammer.board.cmake)

board_runner_args(jlink "--device=STM32G030F6" "--speed=1000")
include(${ZEPHYR_BASE}/boards/common/jlink.board.cmake)
