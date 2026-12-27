# Copied from esp32-music-display components/trigger/CMakeLists.txt at 63816ace; changed: no trigger_icon; the record codec added; REQUIRES json, journal, history; the pages (src/ui) with copy, media, ui_kit, lvgl; built for the device only
# trigger: an ESP-IDF component for the device build. The host tests (tests/host) and the simulator (sim/) never read
# this file: they glob components/*/src/{model,service,ui} themselves.
if(NOT ESP_PLATFORM)
  return()
endif()
idf_component_register(
  SRCS "src/model/trigger_call.cpp"
       "src/model/trigger_record.cpp"
       "src/service/trigger_service.cpp"
       "src/ui/trigger_pages.cpp"
       "src/ui/trigger_view_copy.cpp"
  INCLUDE_DIRS "include"
  REQUIRES shared json home_assistant journal history copy media ui_kit lvgl)
