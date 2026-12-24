# HOMEFIELD on the PC: frames as PNG files (../preview.sh) and the playable
# X11 window (tgt homefield-play; needs libx11-dev).
cmake_minimum_required(VERSION 3.16)
project(homefield CXX)
set(SCREEN_W 480)
set(SCREEN_H 320)
set(SHAPOGFX3D_SHADER 1 CACHE STRING "" FORCE)
if(DEFINED ENV{SGFX_EXAMPLES_DIR})
  include($ENV{SGFX_EXAMPLES_DIR}/demo/host.cmake)
else()
  # default layout: the two shapoco clones as siblings of the directory holding this repo
  include(../../../sgfx-examples/demo/host.cmake)
endif()

find_package(X11 QUIET)
if(X11_FOUND)
  add_executable(homefield-play play.cpp ${APP_SOURCES})
  target_include_directories(homefield-play PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../app)
  target_compile_definitions(homefield-play PRIVATE SCREEN_W=${SCREEN_W} SCREEN_H=${SCREEN_H})
  target_compile_options(homefield-play PRIVATE -O2 -Wall -Wextra)
  target_link_libraries(homefield-play PRIVATE shapoco::gfx X11::X11)
else()
  message(STATUS "libx11-dev not found: skipping the homefield-play target")
endif()
