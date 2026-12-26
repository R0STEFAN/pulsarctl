cmake_minimum_required(VERSION 3.21)
project(pulsarctl LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB pulsarctl_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM pulsarctl_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(pulsarctl_core STATIC ${pulsarctl_sources})
target_include_directories(pulsarctl_core PUBLIC src)
target_link_libraries(pulsarctl_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(pulsarctl_core PUBLIC -Wall -Wextra)

add_executable(pulsarctl src/main.cpp src/resources.qrc)
target_link_libraries(pulsarctl PRIVATE pulsarctl_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(pulsarctl_tests tests/pulsarctl_tests.cpp src/resources.qrc)
target_link_libraries(pulsarctl_tests PRIVATE pulsarctl_core Qt6::Test)
add_test(NAME pulsarctl_tests COMMAND pulsarctl_tests)
set_tests_properties(pulsarctl_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS pulsarctl RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/pulsarctl.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/pulsarctl.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/pulsarctl)
