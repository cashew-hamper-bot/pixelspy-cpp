cmake_minimum_required(VERSION 3.16)
project(PixelSpyCpp LANGUAGES CXX)

# C++ PixelSpy, built one piece at a time with (python)PixelSpy as
# the north star.  First piece: load a JPEG into memory as fast as
# possible and measure launch -> loaded.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# libjpeg paths exposed as non-advanced variables: visible and
# editable in cmake-gui without toggling "Advanced".
find_package(JPEG REQUIRED)
foreach(_jpeg_var JPEG_INCLUDE_DIR JPEG_LIBRARY)
  if(DEFINED CACHE{${_jpeg_var}})
    set_property(CACHE ${_jpeg_var} PROPERTY ADVANCED OFF)
  endif()
endforeach()

add_library(jpeg_load STATIC src/jpeg_load.cpp)
target_link_libraries(jpeg_load PUBLIC JPEG::JPEG)

add_executable(pixelspy_load_jpeg src/main.cpp)
target_link_libraries(pixelspy_load_jpeg PRIVATE jpeg_load)

# Piece 2: QApplication + loader QThread.  Optional so piece 1
# builds without Qt installed.
find_package(Qt6 COMPONENTS Widgets OpenGLWidgets)
if(Qt6_FOUND)
  set(CMAKE_AUTOMOC ON)
  add_executable(pixelspy_qt_load src/qt_main.cpp)
  target_link_libraries(pixelspy_qt_load PRIVATE jpeg_load Qt6::Widgets)
  add_executable(pixelspy_gl_load src/gl_main.cpp)
  target_link_libraries(pixelspy_gl_load PRIVATE jpeg_load
                        Qt6::Widgets Qt6::OpenGLWidgets)
  find_package(OpenGL)
  if(OpenGL_FOUND)
    add_executable(pixelspy_native_gl_load
                   src/native_gl_main.cpp src/native_gl.cpp)
    target_link_libraries(pixelspy_native_gl_load PRIVATE jpeg_load
                          Qt6::Widgets Qt6::OpenGLWidgets
                          OpenGL::GL)
    if(UNIX AND NOT APPLE)
      target_link_libraries(pixelspy_native_gl_load PRIVATE X11)
    endif()
  endif()
else()
  message(STATUS "Qt6 not found; pixelspy_qt_load not built")
endif()
if(MSVC)
  target_compile_options(pixelspy_load_jpeg PRIVATE /W4)
else()
  target_compile_options(pixelspy_load_jpeg PRIVATE -O3 -Wall -Wextra)
endif()

enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME load_hopper
    COMMAND Python3::Interpreter
            ${CMAKE_CURRENT_SOURCE_DIR}/test/test_load_hopper.py
            $<TARGET_FILE:pixelspy_load_jpeg>
            ${CMAKE_CURRENT_SOURCE_DIR}/test/hopper.jpg)
endif()
