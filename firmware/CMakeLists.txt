# ESP-IDF project: the device firmware (SIBYL SYSTEM OS). Build and flash through firmware/tools/queue-device.sh
# (docs/DEVELOPMENT.md).
# Components: components/<slice>/ and main/. sim/ and tests/host/ are separate CMake projects for the Mac; they never
# read this file or the components' CMakeLists.txt.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# The firmware version (esp_app_get_description()->version, the event log's boot record `fw=`): the commit, plus
# "-dirty" when tracked files of firmware/ differ from it. ESP-IDF's own `git describe` finds nothing because tools/device.sh sets
# GIT_DIR=/nonexistent (so nothing writes into the read-only ESP-IDF checkout): git runs here without GIT_DIR and
# without optional locks. A new commit or a change to the index reconfigures, so the version never goes stale.
set(git_command ${CMAKE_COMMAND} -E env --unset=GIT_DIR GIT_OPTIONAL_LOCKS=0 git -C ${CMAKE_CURRENT_LIST_DIR})
execute_process(COMMAND ${git_command} rev-parse --short HEAD OUTPUT_VARIABLE PROJECT_VER
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE git_result)
if(git_result EQUAL 0 AND PROJECT_VER)
  execute_process(COMMAND ${git_command} status --porcelain --untracked-files=no -- . OUTPUT_VARIABLE git_changes
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(git_changes)
    string(APPEND PROJECT_VER "-dirty")
  endif()
  foreach(git_file HEAD index)
    execute_process(COMMAND ${git_command} rev-parse --git-path ${git_file} OUTPUT_VARIABLE git_path
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    list(APPEND git_watched ${git_path})
  endforeach()
  execute_process(COMMAND ${git_command} symbolic-ref -q HEAD OUTPUT_VARIABLE git_branch_ref
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(git_branch_ref)
    execute_process(COMMAND ${git_command} rev-parse --git-path ${git_branch_ref} OUTPUT_VARIABLE git_path
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    list(APPEND git_watched ${git_path})
  endif()
  foreach(git_path IN LISTS git_watched)
    if(NOT IS_ABSOLUTE "${git_path}")
      set(git_path "${CMAKE_CURRENT_LIST_DIR}/${git_path}")
    endif()
    if(EXISTS "${git_path}")
      set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${git_path}")
    endif()
  endforeach()
else()
  set(PROJECT_VER "unknown")
endif()
message(STATUS "firmware version ${PROJECT_VER}")

project(sibyl_os)

# The CJK fallback's glyph table (tools/make_cjk_font.py, committed) goes to the `fonts` partition with every normal
# flash (`idf.py flash`), never into the app image, which runs from PSRAM (docs/foundations/flash-and-crashes.md). The
# build fails when it no longer fits the partition. As esp32-music-display's font_unifont.bin.
set(cjk_table "${CMAKE_SOURCE_DIR}/components/ui_kit/src/ui/fonts/font_cjk.bin")
# A regenerated table reconfigures the next build, so the size check below runs then, not only on a fresh configure.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${cjk_table}")
partition_table_get_partition_info(fonts_partition_size "--partition-name fonts" "size")  # hex, e.g. 0xc0000
math(EXPR fonts_partition_size "${fonts_partition_size}")
file(SIZE "${cjk_table}" cjk_table_size)
if(cjk_table_size GREATER fonts_partition_size)
  message(FATAL_ERROR "font_cjk.bin (${cjk_table_size} bytes) does not fit the fonts partition")
endif()
esptool_py_flash_to_partition(flash "fonts" "${cjk_table}")

# esp_lvgl_port 2.8+ names LVGL 9.3's LV_COLOR_FORMAT_RGB565_SWAPPED, which LVGL 9.2 (the version the simulator pins)
# lacks. We never use that format; give the name LVGL 9.3's value, unused in 9.2, inside esp_lvgl_port only. Remove
# when LVGL moves to 9.3. esp_lvgl_port's component is an INTERFACE target; its sources build in lvgl_port_lib.
target_compile_definitions(lvgl_port_lib PRIVATE LV_COLOR_FORMAT_RGB565_SWAPPED=0x1B)

# LVGL's assert handler is `while(1);` (not in its Kconfig): a failed allocation would freeze the screen for good.
# abort() gives a core dump and a reboot (sdkconfig.defaults).
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_compile_definitions(${lvgl_lib} PRIVATE "LV_ASSERT_HANDLER=abort()\;")

# esp_websocket_client has no option for its task's memory or against following a redirect: two headers put before its
# sources change both (the managed component itself stays as downloaded).
idf_component_get_property(websocket_lib espressif__esp_websocket_client COMPONENT_LIB)
target_compile_options(${websocket_lib} PRIVATE
  "SHELL:-include ${CMAKE_SOURCE_DIR}/components/shared/src/adapter/websocket_task_memory.h"
  "SHELL:-include ${CMAKE_SOURCE_DIR}/components/shared/src/adapter/websocket_no_redirect.h")

# cJSON's nesting limit (shared/model/json.h, kJsonNestingLimit): 32 levels instead of 1000, so a deeply nested reply
# or phone POST fails to parse instead of overflowing a task's stack. PUBLIC: every component that includes cJSON.h
# sees the same value (shared's json.cpp checks it).
idf_component_get_property(json_lib json COMPONENT_LIB)
target_compile_definitions(${json_lib} PUBLIC CJSON_NESTING_LIMIT=32)
