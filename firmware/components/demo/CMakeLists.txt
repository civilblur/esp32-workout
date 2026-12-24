# demo: made-up departures behind transit::TransitSource, for the simulator, host tests and the demo build.
if(NOT ESP_PLATFORM)
  return()
endif()
file(GLOB_RECURSE sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS "include"
  REQUIRES shared calendar local_time network)
