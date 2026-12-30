# Desktop simulator: the components' model/ and ui/ code on LVGL + SDL2, plus the scenarios in sim/.
# Build and run through tools/sim.sh.
cmake_minimum_required(VERSION 3.24)
project(sibyl_sim LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

get_filename_component(repo_root "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

find_package(SDL2 REQUIRED)

# Pinned in tools/deps.txt: LVGL v9.2.2, nothings/stb at a fixed commit.
include(${repo_root}/tools/pinned_deps.cmake)
set(LV_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h" CACHE STRING "" FORCE)
set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_THORVG_INTERNAL ON CACHE BOOL "" FORCE)
declare_pinned_dependency(lvgl)
# stb has no CMakeLists.txt of its own.
declare_pinned_dependency(stb SOURCE_SUBDIR no-build)
declare_pinned_dependency(cjson SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(lvgl stb cjson)

target_include_directories(lvgl SYSTEM PUBLIC ${SDL2_INCLUDE_DIRS} "${SDL2_INCLUDE_DIRS}/..")
target_link_libraries(lvgl PUBLIC SDL2::SDL2)

# cJSON is one file (shared/model/json.h).
add_library(cjson STATIC ${cjson_SOURCE_DIR}/cJSON.c)
target_include_directories(cjson SYSTEM PUBLIC ${cjson_SOURCE_DIR})
target_compile_options(cjson PRIVATE -w)
target_compile_definitions(cjson PUBLIC CJSON_NESTING_LIMIT=32)  # as the firmware (shared/model/json.h)

# stb is header-only; stb_library.c holds its one implementation unit (stb_image_write).
add_library(stb STATIC ${CMAKE_CURRENT_SOURCE_DIR}/stb_library.c)
target_include_directories(stb SYSTEM PUBLIC ${stb_SOURCE_DIR})
target_compile_options(stb PRIVATE -w)

# Never src/adapter/ (device code). Recursive: ui/ grows subfolders.
file(GLOB_RECURSE component_sources CONFIGURE_DEPENDS
  ${repo_root}/components/*/src/model/*.cpp
  ${repo_root}/components/*/src/service/*.cpp
  ${repo_root}/components/*/src/ui/*.cpp
  ${repo_root}/components/*/src/ui/fonts/*.c)
file(GLOB_RECURSE sim_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
file(GLOB component_include_dirs LIST_DIRECTORIES true ${repo_root}/components/*/include)

# Generated fonts are large C files: build them with the C compiler and without the strict warnings.
set(font_sources ${component_sources})
list(FILTER font_sources INCLUDE REGEX "/ui/fonts/[^/]*\\.c$")
list(FILTER component_sources EXCLUDE REGEX "/ui/fonts/[^/]*\\.c$")

add_executable(sibyl_sim ${sim_sources} ${component_sources} ${font_sources})
target_include_directories(sibyl_sim PRIVATE ${component_include_dirs} ${CMAKE_CURRENT_SOURCE_DIR})
set(sim_warning_options "-Wall;-Wextra;-Wpedantic;-Werror")
set_source_files_properties(${sim_sources} ${component_sources} PROPERTIES
  COMPILE_OPTIONS "${sim_warning_options}")
# main() is ours; SDL must not rename it to SDL_main.
target_compile_definitions(sibyl_sim PRIVATE SDL_MAIN_HANDLED)
target_link_libraries(sibyl_sim PRIVATE lvgl cjson stb SDL2::SDL2)
# The CJK fallback's glyph table the device flashes to its fonts partition (sim_glyph_store.cpp reads it).
target_compile_definitions(sibyl_sim PRIVATE
  SIM_CJK_TABLE_PATH="${repo_root}/components/ui_kit/src/ui/fonts/font_cjk.bin")

