# declare_pinned_dependency(<name> [extra FetchContent_Declare args...])
# Declares a FetchContent dependency pinned in tools/deps.txt. When tools/fetch_deps.sh has downloaded it
# (<PINNED_DEPS_DIR>/<name>.tar.gz, as tools/test-host.sh and tools/sim.sh do) that copy is used; otherwise the URL.
include(FetchContent)

set(pinned_deps_root "${CMAKE_CURRENT_LIST_DIR}/..")
set(PINNED_DEPS_DIR "${pinned_deps_root}/build/deps" CACHE PATH "Folder with archives from tools/fetch_deps.sh")

function(declare_pinned_dependency name)
  file(STRINGS "${pinned_deps_root}/tools/deps.txt" lines REGEX "^${name} ")
  list(LENGTH lines line_count)
  if(NOT line_count EQUAL 1)
    message(FATAL_ERROR "tools/deps.txt has no single line for '${name}'")
  endif()
  separate_arguments(parts UNIX_COMMAND "${lines}")
  list(GET parts 1 url)
  list(GET parts 2 sha256)
  get_filename_component(local_archive "${PINNED_DEPS_DIR}/${name}.tar.gz" ABSOLUTE)
  if(EXISTS "${local_archive}")
    set(url "${local_archive}")
  endif()
  FetchContent_Declare(${name}
    URL "${url}"
    URL_HASH SHA256=${sha256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/${name}-build"
    ${ARGN})
endfunction()
