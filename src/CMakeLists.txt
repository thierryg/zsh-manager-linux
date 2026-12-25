file(GLOB ZSHMGR_CORE_SOURCES CONFIGURE_DEPENDS core/*.cpp core/*.h)
add_library(zshmgr_core STATIC ${ZSHMGR_CORE_SOURCES} ${PROJECT_SOURCE_DIR}/data/catalog.qrc)
target_include_directories(zshmgr_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(zshmgr_core PUBLIC Qt6::Core zshmgr_options)
target_precompile_headers(zshmgr_core PRIVATE <QtCore> <expected> <memory> <functional>)

file(GLOB_RECURSE ZSHMGR_GUI_SOURCES CONFIGURE_DEPENDS gui/*.cpp gui/*.h)
add_library(zshmgr_gui STATIC ${ZSHMGR_GUI_SOURCES})
target_link_libraries(zshmgr_gui
  PUBLIC zshmgr_core Qt6::Widgets Qt6::Concurrent Qt6::Network Qt6::Svg)
target_precompile_headers(zshmgr_gui PRIVATE <QtCore> <QtWidgets> <QtConcurrent> <expected>)

add_executable(zsh-manager app/main.cpp ${PROJECT_SOURCE_DIR}/data/resources.qrc)
target_link_libraries(zsh-manager PRIVATE zshmgr_gui)

add_executable(zsh-manager-cli cli/main.cpp)
target_link_libraries(zsh-manager-cli PRIVATE zshmgr_core)

install(TARGETS zsh-manager zsh-manager-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
