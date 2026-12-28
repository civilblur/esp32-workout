# home_assistant: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/{model,service,ui} themselves (the host tests only src/ui/*_copy.cpp), never
# src/adapter/ (device only: HTTP and mDNS).
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES shared json journal copy media ui_kit lvgl
  PRIV_REQUIRES esp_http_client esp_netif esp_timer freertos log mbedtls mdns)
