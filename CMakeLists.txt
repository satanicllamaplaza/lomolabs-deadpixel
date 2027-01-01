cmake_minimum_required(VERSION 3.16)
project(deadpixel VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc)
set(CURSES_NEED_WIDE TRUE)
find_package(Curses REQUIRED)

# Embed the splash logo PNG into the binary.
set(DEADPIXEL_LOGO_PNG
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/deadpixel_logo.png")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${DEADPIXEL_LOGO_PNG}")
file(READ "${DEADPIXEL_LOGO_PNG}" DEADPIXEL_LOGO_HEX HEX)
string(REGEX REPLACE "([0-9A-Fa-f][0-9A-Fa-f])" "0x\\1,"
       DEADPIXEL_LOGO_BYTES "${DEADPIXEL_LOGO_HEX}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/logo_image.hpp"
     "#pragma once\n"
     "#include <cstddef>\n"
     "namespace logo_image {\n"
     "inline constexpr unsigned char png[] = {${DEADPIXEL_LOGO_BYTES}};\n"
     "inline constexpr std::size_t png_size = sizeof(png);\n"
     "}\n")

add_executable(deadpixel
    src/main.cpp
    src/filter_stack.cpp
    src/theme.cpp
    src/recipe.cpp
    src/editor.cpp
    src/renderer.cpp
    src/ui.cpp
)

target_include_directories(deadpixel PRIVATE
    src
    ${CMAKE_CURRENT_BINARY_DIR}
    ${OpenCV_INCLUDE_DIRS}
    ${CURSES_INCLUDE_DIRS}
)

target_link_libraries(deadpixel PRIVATE
    ${OpenCV_LIBS}
    ${CURSES_LIBRARIES}
)

target_compile_definitions(deadpixel PRIVATE
    DEADPIXEL_VERSION="${PROJECT_VERSION}"
)

target_compile_options(deadpixel PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS deadpixel RUNTIME DESTINATION bin)
install(FILES README.md LICENSE AI_DISCLAIMER.md
        DESTINATION share/doc/deadpixel)

# Debian package generation via CPack (run cpack --config build/CPackConfig.cmake).
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_NAME "deadpixel")
set(CPACK_PACKAGE_VENDOR "LomoLabs")
set(CPACK_PACKAGE_CONTACT "satanicllamaplaza <satanicllamaplaza@users.noreply.github.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "LomoLabs DeadPixel terminal photo editor")
set(CPACK_PACKAGE_DESCRIPTION "Interactive terminal photo editor with an ordered non-destructive filter stack, recipes, themes, crop tools, and Kitty graphics preview.")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/satanicllamaplaza/lomolabs-deadpixel")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION "graphics")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "kitty | ghostty | wezterm")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
include(CPack)
