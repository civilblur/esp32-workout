# The firmware's main component: app_main (board, logs, NVS, Wi-Fi, then the app on the main loop). Kconfig.projbuild
# has the build's options.
idf_component_register(
  SRCS "app_main.cpp"
  INCLUDE_DIRS "."
  REQUIRES shared copy calendar local_time logbook network demo ui_kit board app app_shell setup json lvgl)
