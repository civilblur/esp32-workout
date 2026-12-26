# board: the Guition ESP32-4848S040's display, touch and backlight (docs/HARDWARE.md), where LVGL allocates
# (lvgl_memory.cpp), the crash count in RTC memory (crash_count.cpp; its rule is app/model/start_plan.h) and the serial
# console's reader (serial_reader.cpp; the commands are app/model/serial_command.h), and where C++ allocates
# (cxx_memory.cpp). Device only: the host tests and the simulator glob only src/model/ and src/ui/, never src/adapter/.
# WHOLE_ARCHIVE: lvgl_memory.cpp defines LVGL's memory functions (CONFIG_LV_USE_CUSTOM_MALLOC); LVGL's library comes
# after this one on the link line, so without it the linker would skip them and LVGL's references stay undefined. And
# cxx_memory.cpp's operator new and delete must be linked to replace libstdc++'s.
if(NOT ESP_PLATFORM)
  return()
endif()
idf_component_register(
  SRCS "src/adapter/board.cpp" "src/adapter/crash_count.cpp" "src/adapter/cxx_memory.cpp" "src/adapter/lvgl_memory.cpp"
       "src/adapter/serial_reader.cpp" "src/model/backlight_curve.cpp"
  INCLUDE_DIRS "include"
  PRIV_INCLUDE_DIRS "src/adapter"
  REQUIRES app esp_lvgl_port lvgl
  PRIV_REQUIRES esp_lcd esp_hw_support esp_rom esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_driver_uart esp_system esp_timer freertos
                heap log logbook ui_kit
  WHOLE_ARCHIVE)
