# SPDX-License-Identifier: Apache-2.0
#
# Compiled into `app`, like the LaDepozit relay subsystem: an
# application-side zephyr_library() is not part of Zephyr's library list.
if(CONFIG_BINARY_WATCH)
  set(D ${CMAKE_CURRENT_LIST_DIR})
  target_include_directories(app PRIVATE ${D}/include)
  target_sources(app PRIVATE
    # Hardware-free logic (also built by tests/watch_logic)
    ${D}/watch_keys.c
    ${D}/watch_ui.c
    # Hardware
    ${D}/watch_display.c
    ${D}/watch_buttons.c
    ${D}/watch_clock.c
  )
endif()
