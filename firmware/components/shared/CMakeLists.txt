# shared: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/{model,service} themselves, never src/adapter/ (device only: the main loop,
# NVS, the system clock, the HTTPS and WebSocket clients, PSRAM and heap helpers).
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/*.c")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES json
  PRIV_REQUIRES esp_http_client esp_lvgl_port esp_timer esp_websocket_client freertos log mbedtls nvs_flash)
