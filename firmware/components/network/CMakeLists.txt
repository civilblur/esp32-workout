# network: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/model and src/service themselves, never src/adapter (the ESP-IDF Wi-Fi
# adapter, EspWifiRadio, device only).
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/*.c")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES shared
  PRIV_REQUIRES esp_wifi esp_netif esp_event esp_hw_support log)
