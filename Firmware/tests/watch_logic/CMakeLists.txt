# SPDX-License-Identifier: Apache-2.0
#
# Host tests for the hardware-free part of the firmware (debouncer + UI):
#   west build -b native_sim/native/64 -t run <path>/Firmware/tests/watch_logic
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(binary_watch_logic_test)

set(W ${CMAKE_CURRENT_LIST_DIR}/../../subsys/watch)
target_include_directories(app PRIVATE ${W}/include)
target_sources(app PRIVATE
  src/test_keys.c
  src/test_ui.c
  ${W}/watch_keys.c
  ${W}/watch_ui.c
)
