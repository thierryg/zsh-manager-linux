cmake_minimum_required(VERSION 3.22)

include(cmake/SelectCompiler.cmake)

project(zsh-manager-linux
  VERSION 1.0.0
  DESCRIPTION "Graphical manager for the zsh and Oh My Zsh configuration"
  LANGUAGES CXX)

option(ZSHMGR_BUILD_TESTS "Build the unit, GUI and script tests" ON)
option(ZSHMGR_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(ZSHMGR_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(ZSHMGR_COVERAGE "Instrument the code for gcov/lcov" OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)
include(CheckCXXSourceCompiles)

set(CMAKE_REQUIRED_FLAGS "${CMAKE_CXX23_STANDARD_COMPILE_OPTION}")
check_cxx_source_compiles("
  #include <expected>
  int main() { std::expected<int, int> v = 0; return *v; }" ZSHMGR_HAS_EXPECTED)
unset(CMAKE_REQUIRED_FLAGS)
if(NOT ZSHMGR_HAS_EXPECTED)
  message(FATAL_ERROR
    "The C++ compiler does not provide std::expected. Use GCC 12 or later "
    "(for example: cmake -DCMAKE_CXX_COMPILER=g++-12).")
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent Svg)

add_library(zshmgr_options INTERFACE)
target_compile_options(zshmgr_options INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wnon-virtual-dtor -Woverloaded-virtual
  $<$<BOOL:${ZSHMGR_WARNINGS_AS_ERRORS}>:-Werror>
  $<$<BOOL:${ZSHMGR_SANITIZERS}>:-fsanitize=address,undefined -fno-omit-frame-pointer>
  $<$<BOOL:${ZSHMGR_COVERAGE}>:--coverage -O0>
  -fstack-protector-strong)
target_compile_definitions(zshmgr_options INTERFACE
  ZSHMGR_VERSION="${PROJECT_VERSION}" QT_NO_CAST_TO_ASCII
  $<$<AND:$<CONFIG:Release>,$<NOT:$<BOOL:${ZSHMGR_SANITIZERS}>>>:_FORTIFY_SOURCE=2>)
target_link_options(zshmgr_options INTERFACE
  -Wl,-z,relro,-z,now
  $<$<BOOL:${ZSHMGR_SANITIZERS}>:-fsanitize=address,undefined>
  $<$<BOOL:${ZSHMGR_COVERAGE}>:--coverage>)

add_subdirectory(src)

if(ZSHMGR_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

install(FILES data/zsh-manager.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/icons/zsh-manager.svg
  DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/io.github.thierryg.zsh-manager.metainfo.xml
  DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES LICENSE THIRD_PARTY_NOTICES.md README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/zsh-manager-linux)
