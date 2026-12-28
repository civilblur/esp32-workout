# The firmware's main component: app_main (board, logs, NVS, journal, Wi-Fi, then the app on the main loop). Kconfig.projbuild
# has the build's options.
idf_component_register(
  SRCS "app_main.cpp"
  INCLUDE_DIRS "."
  REQUIRES shared copy calendar display local_time logbook network ui_kit board app app_shell setup json lvgl
           journal history settings media sync home_assistant
           trigger reminder bootloader_support)
