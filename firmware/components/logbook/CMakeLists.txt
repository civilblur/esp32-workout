# logbook: the device's logs (GLOSSARY "Log ring", "Event log", "Crash tail"), an ESP-IDF component for the device build.
# The host tests (tests/host) and the simulator (sim/) never read this file: they glob src/model and src/service.
# The panic hook wraps esp_panic_handler (linker --wrap, as ESP-IDF's own bt component does): src/adapter/esp_log_hook.cpp.
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  PRIV_INCLUDE_DIRS "src/adapter"
  REQUIRES shared
  PRIV_REQUIRES esp_app_format esp_driver_uart esp_hw_support esp_partition esp_system esp_timer espcoredump freertos heap
                log)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
