# settings: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/{model,service,ui} themselves.
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES shared journal history session exercises copy ui_kit lvgl)
