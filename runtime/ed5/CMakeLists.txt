cmake_minimum_required(VERSION 3.20)
project(ed5_runtime LANGUAGES CXX)
set(OUTPUT ddraw)
set(DEF ddraw.def)
set(SOURCES src/game.cpp src/layers.cpp src/motion.cpp src/quick.cpp src/text.cpp src/theme.cpp src/title_screen.cpp ../common/ddraw_proxy.cpp)
include(../common/dll.cmake)

# the sums of the smooth motion: a wrong one stops the build
add_executable(motion_test tests/motion_test.cpp)
target_link_options(motion_test PRIVATE -static)
add_custom_command(TARGET motion_test POST_BUILD COMMAND motion_test)
