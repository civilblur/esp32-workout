# Copied from esp32-music-display components/trigger/CMakeLists.txt at 63816ace; changed: the record codec is the only source, built for the device only
# trigger: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/{model,service} themselves.
if(NOT ESP_PLATFORM)
  return()
endif()
idf_component_register(
  SRCS "src/model/trigger_record.cpp"
  INCLUDE_DIRS "include"
  REQUIRES shared json journal history)
