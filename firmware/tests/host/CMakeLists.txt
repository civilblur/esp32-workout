# Host tests: the pure model code of every component, built with the Mac's compiler, with AddressSanitizer and
# UndefinedBehaviorSanitizer so an overflow, a use after free or undefined behaviour fails the test that runs into it.
cmake_minimum_required(VERSION 3.24)
project(sibyl_host_tests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
add_link_options(-fsanitize=address,undefined)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../tools/pinned_deps.cmake)
# doctest (pin in tools/deps.txt). SOURCE_SUBDIR names a folder that does not exist, so FetchContent only unpacks;
# doctest is header-only.
declare_pinned_dependency(doctest SOURCE_SUBDIR no-build)
declare_pinned_dependency(cjson SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(doctest cjson)

# cJSON is one file; built here so every slice's JSON code links against it.
add_library(cjson STATIC ${cjson_SOURCE_DIR}/cJSON.c)
target_include_directories(cjson SYSTEM PUBLIC ${cjson_SOURCE_DIR})
target_compile_options(cjson PRIVATE -w)
target_compile_definitions(cjson PUBLIC CJSON_NESTING_LIMIT=32)  # as the firmware (shared/model/json.h)

get_filename_component(repo_root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# Never src/adapter/ (device code) or src/ui/. The globs may match nothing yet.
file(GLOB_RECURSE model_sources CONFIGURE_DEPENDS
  ${repo_root}/components/*/src/model/*.cpp
  ${repo_root}/components/*/src/service/*.cpp)
# The one exception under src/ui/: files named *_copy.cpp map a model value to a copy row (no LVGL, no ESP-IDF).
file(GLOB_RECURSE copy_mapping_sources CONFIGURE_DEPENDS ${repo_root}/components/*/src/ui/*_copy.cpp)
list(APPEND model_sources ${copy_mapping_sources})
file(GLOB_RECURSE test_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
file(GLOB_RECURSE fake_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/fakes/*.cpp)
list(FILTER test_sources EXCLUDE REGEX "/main_test\\.cpp$")
file(GLOB component_include_dirs LIST_DIRECTORIES true ${repo_root}/components/*/include)

add_executable(host_tests main_test.cpp ${test_sources} ${fake_sources} ${model_sources})
target_include_directories(host_tests PRIVATE ${component_include_dirs} ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(host_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
target_link_libraries(host_tests PRIVATE cjson)
target_compile_definitions(host_tests PRIVATE LOGBOOK_DUMP_IMAGE_PATH="${CMAKE_CURRENT_BINARY_DIR}/logbook_dump_image.bin")
# The CJK fallback's committed glyph table (ui_kit/glyph_table_test.cpp).
target_compile_definitions(host_tests PRIVATE
  CJK_TABLE_PATH="${repo_root}/components/ui_kit/src/ui/fonts/font_cjk.bin")
target_compile_definitions(host_tests PRIVATE PROTOCOL_DIR="${repo_root}/../protocol")  # the shared fixtures
target_compile_options(host_tests PRIVATE -Wall -Wextra -Wpedantic -Wformat=2 -Werror)

enable_testing()
add_test(NAME host_tests COMMAND host_tests)
