cmake_minimum_required(VERSION 3.16)
project(dead_pixel LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc)
set(CURSES_NEED_WIDE TRUE)
find_package(Curses REQUIRED)

add_executable(dead_pixel
    src/main.cpp
    src/filter_stack.cpp
    src/editor.cpp
    src/renderer.cpp
    src/ui.cpp
)

target_include_directories(dead_pixel PRIVATE
    src
    ${OpenCV_INCLUDE_DIRS}
    ${CURSES_INCLUDE_DIRS}
)

target_link_libraries(dead_pixel PRIVATE
    ${OpenCV_LIBS}
    ${CURSES_LIBRARIES}
)

target_compile_options(dead_pixel PRIVATE -Wall -Wextra -Wpedantic)
