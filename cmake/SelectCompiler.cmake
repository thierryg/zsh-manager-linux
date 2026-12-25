# Selects a compiler that ships <expected> when the default one is too old.
#
# Must be included before project(). An explicit choice (CMAKE_CXX_COMPILER or
# the CXX environment variable) always wins. This matters on Ubuntu 22.04, where
# g++ is GCC 11 while GCC 12 is available as g++-12.
if(NOT CMAKE_CXX_COMPILER AND NOT DEFINED ENV{CXX})
  set(_zshmgr_version 0)
  find_program(_zshmgr_default_cxx NAMES c++ g++)
  if(_zshmgr_default_cxx)
    execute_process(COMMAND ${_zshmgr_default_cxx} -dumpversion
      OUTPUT_VARIABLE _zshmgr_version OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  endif()
  if(_zshmgr_version VERSION_LESS 12)
    find_program(_zshmgr_newer_cxx NAMES g++-15 g++-14 g++-13 g++-12)
    if(_zshmgr_newer_cxx)
      set(CMAKE_CXX_COMPILER "${_zshmgr_newer_cxx}" CACHE FILEPATH "C++ compiler")
    endif()
  endif()
endif()

# Homebrew on Linux can place its own "as" and "ld" first in PATH. Its linker
# does not search the system library directories, and objects made by its
# assembler are miscompiled by an older system linker (wrong relaxation of
# R_X86_64_GOTPCRELX). A system compiler must use both system tools.
find_program(_zshmgr_path_ld NAMES ld)
find_program(_zshmgr_path_as NAMES as)
if("${_zshmgr_path_ld};${_zshmgr_path_as}" MATCHES "linuxbrew"
   AND EXISTS "/usr/bin/ld" AND EXISTS "/usr/bin/as"
   AND NOT "$ENV{CXX}${CMAKE_CXX_COMPILER}" MATCHES "linuxbrew")
  message(STATUS "Using the system assembler and linker instead of those of Homebrew")
  add_compile_options(-B/usr/bin/)
  add_link_options(-B/usr/bin/)
endif()
