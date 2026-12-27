# demo: fake providers (Wi-Fi radio, system time, memory KV store) for the simulator and host tests.
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES shared calendar local_time network journal exercises routines session history media sync home_assistant)
