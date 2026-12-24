# journal: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/{model,service} themselves and never compile src/adapter.
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES shared json esp_partition esp_hw_support freertos joltwallet__littlefs)
