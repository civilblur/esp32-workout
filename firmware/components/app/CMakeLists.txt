# app: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/model, src/service and src/ui themselves.
# It never requires board (board requires app: crash count and serial reader use app/model); what it needs from the
# board, main passes in as function objects.
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/*.c")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES app_shell calendar copy display history journal local_time logbook network setup shared ui_kit lvgl
           exercises routines session suggestion reminder settings media sync home_assistant trigger)
