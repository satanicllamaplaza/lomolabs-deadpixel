cmake_minimum_required(VERSION 3.16)
project(dead_pixel VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc)
set(CURSES_NEED_WIDE TRUE)
find_package(Curses REQUIRED)

# Embed the splash logo PNG into the binary.
set(DEAD_PIXEL_LOGO_PNG
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/dead_pixel_logo.png")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${DEAD_PIXEL_LOGO_PNG}")
file(READ "${DEAD_PIXEL_LOGO_PNG}" DEAD_PIXEL_LOGO_HEX HEX)
string(REGEX REPLACE "([0-9A-Fa-f][0-9A-Fa-f])" "0x\\1,"
       DEAD_PIXEL_LOGO_BYTES "${DEAD_PIXEL_LOGO_HEX}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/logo_image.hpp"
     "#pragma once\n"
     "#include <cstddef>\n"
     "namespace logo_image {\n"
     "inline constexpr unsigned char png[] = {${DEAD_PIXEL_LOGO_BYTES}};\n"
     "inline constexpr std::size_t png_size = sizeof(png);\n"
     "}\n")

add_executable(dead_pixel
    src/main.cpp
    src/filter_stack.cpp
    src/theme.cpp
    src/recipe.cpp
    src/editor.cpp
    src/renderer.cpp
    src/ui.cpp
)

target_include_directories(dead_pixel PRIVATE
    src
    ${CMAKE_CURRENT_BINARY_DIR}
    ${OpenCV_INCLUDE_DIRS}
    ${CURSES_INCLUDE_DIRS}
)

target_link_libraries(dead_pixel PRIVATE
    ${OpenCV_LIBS}
    ${CURSES_LIBRARIES}
)

target_compile_definitions(dead_pixel PRIVATE
    DEAD_PIXEL_VERSION="${PROJECT_VERSION}"
)

target_compile_options(dead_pixel PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS dead_pixel RUNTIME DESTINATION bin)
install(FILES README.md LICENSE AI_DISCLAIMER.md
        DESTINATION share/doc/dead_pixel)
