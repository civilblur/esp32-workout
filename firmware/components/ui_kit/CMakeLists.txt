# ui_kit: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/model and src/ui themselves.
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/*.c")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES copy lvgl esp_partition
  PRIV_REQUIRES log)
