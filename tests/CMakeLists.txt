# GoogleTest and GoogleMock: installed package, distribution sources, then download.
find_package(GTest QUIET)
if(NOT TARGET GTest::gmock)
  if(EXISTS /usr/src/googletest/CMakeLists.txt)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory(/usr/src/googletest ${CMAKE_BINARY_DIR}/googletest EXCLUDE_FROM_ALL)
  else()
    include(FetchContent)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest
      URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.tar.gz)
    FetchContent_MakeAvailable(googletest)
  endif()
  set(ZSHMGR_GMOCK gmock)
else()
  set(ZSHMGR_GMOCK GTest::gmock)
endif()

find_package(Qt6 REQUIRED COMPONENTS Test)
include(GoogleTest)

function(zshmgr_add_test name)
  cmake_parse_arguments(ARG "" "" "SOURCES;LIBRARIES" ${ARGN})
  add_executable(${name} ${ARG_SOURCES})
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(${name} PRIVATE ${ARG_LIBRARIES} Qt6::Test ${ZSHMGR_GMOCK})
  gtest_discover_tests(${name}
    NO_PRETTY_VALUES
    DISCOVERY_TIMEOUT 60
    PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

foreach(suite lexer document session catalogs shell history health login_shell system)
  zshmgr_add_test(test_${suite} SOURCES unit/test_${suite}.cpp unit/main.cpp
    LIBRARIES zshmgr_core)
endforeach()


zshmgr_add_test(test_gui
  SOURCES gui/test_gui.cpp gui/main.cpp ${PROJECT_SOURCE_DIR}/data/resources.qrc
  LIBRARIES zshmgr_gui)

add_executable(screenshots EXCLUDE_FROM_ALL
  gui/screenshots.cpp ${PROJECT_SOURCE_DIR}/data/resources.qrc)
target_include_directories(screenshots PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(screenshots PRIVATE zshmgr_gui)

add_test(NAME cli
  COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_cli.sh $<TARGET_FILE:zsh-manager-cli>)
add_test(NAME scripts
  COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_scripts.sh ${PROJECT_SOURCE_DIR})
set_tests_properties(cli scripts PROPERTIES TIMEOUT 120)
