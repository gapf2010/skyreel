cmake_minimum_required(VERSION 3.19)
project(skyreel VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Lets the environment point the app at a fake Microsoft server. Never ship with this on.
option(SKYREEL_TESTING "Allow overriding the Microsoft endpoints (tests only)" OFF)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network OpenGL OpenGLWidgets)
if(WIN32)
  # MSYS2's mpv.pc has paths like /ucrt64/include, which CMake for Windows can't use.
  find_path(MPV_INCLUDE_DIR mpv/client.h REQUIRED)
  find_library(MPV_LIBRARY NAMES mpv REQUIRED)
  add_library(PkgConfig::MPV UNKNOWN IMPORTED)
  set_target_properties(PkgConfig::MPV PROPERTIES
    IMPORTED_LOCATION "${MPV_LIBRARY}" INTERFACE_INCLUDE_DIRECTORIES "${MPV_INCLUDE_DIR}")
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
endif()

add_executable(skyreel WIN32
  src/main.cpp src/platform.cpp src/source.h src/history.cpp src/icons.cpp
  src/graphsource.cpp src/rclonesource.cpp
  src/mpvwidget.cpp src/playerpage.cpp src/connectdialog.cpp src/mainwindow.cpp)
qt_add_resources(skyreel icon PREFIX "/" BASE data FILES data/skyreel.png)
target_compile_definitions(skyreel PRIVATE SKYREEL_VERSION="${PROJECT_VERSION}")
target_link_libraries(skyreel PRIVATE
  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::OpenGL Qt6::OpenGLWidgets PkgConfig::MPV)
if(NOT MSVC)
  target_compile_options(skyreel PRIVATE -Wall -Wextra)
endif()
if(SKYREEL_TESTING)
  target_compile_definitions(skyreel PRIVATE SKYREEL_TESTING)
endif()

if(WIN32)
  enable_language(RC)
  target_sources(skyreel PRIVATE data/skyreel.rc)
  target_link_libraries(skyreel PRIVATE crypt32)
else()
  find_package(Qt6 6.4 REQUIRED COMPONENTS DBus)
  target_link_libraries(skyreel PRIVATE Qt6::DBus)
  include(GNUInstallDirs)
  install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/skyreel)
  install(FILES data/skyreel.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES data/skyreel.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
endif()
install(TARGETS skyreel RUNTIME DESTINATION bin)

# "cpack -G DEB" makes the Ubuntu/Debian package. Library dependencies are worked out from the program.
set(CPACK_PACKAGE_CONTACT "gapf2010 <gapf2010@users.noreply.github.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Stream videos from your OneDrive")
set(CPACK_PACKAGE_DESCRIPTION "Browse, search and play the videos in a personal OneDrive without downloading them first.")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION video)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS qt6-wayland)
set(CPACK_DEBIAN_PACKAGE_SUGGESTS rclone)    # only suggested: Ubuntu's own version is too old
include(CPack)
