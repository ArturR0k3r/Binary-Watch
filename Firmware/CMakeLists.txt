# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20.0)

# The binary_watch board (rev A1) and its bindings live here.
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_LIST_DIR})
list(APPEND DTS_ROOT ${CMAKE_CURRENT_LIST_DIR})

# Native firmware: plain Zephyr, no AkiraOS runtime. The STM32G030F6 has
# 32 KB flash / 8 KB RAM; the smallest AkiraOS image needs 512 KB. The
# workspace still pins Zephyr through AkiraOS (west.yml), so the watch builds
# against the same Zephyr as every other AkiraOS product, but nothing of
# AkiraOS is compiled in (CONFIG_AKIRA_OS is off).
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(binary_watch)

add_subdirectory(subsys/watch)

target_sources(app PRIVATE app/src/main.c)
