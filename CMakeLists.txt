# Mitaka_new - Phase 1 skeleton (build not yet verified)
cmake_minimum_required(VERSION 3.25)
project(Mitaka_new LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(_USE_MATH_DEFINES _HAS_STD_BYTE=0)

file(GLOB_RECURSE MITAKA_SOURCES CONFIGURE_DEPENDS
  Mitaka/*.cpp
  common/*.cpp
)

add_executable(Mitaka WIN32 ${MITAKA_SOURCES} Mitaka/Mitaka.rc)

target_include_directories(Mitaka PRIVATE Mitaka common)

# Dependencies are provided through vcpkg (see vcpkg.json).
# Phase 1 keeps the original Windows libraries; SDL3 migration is Phase 2.
find_package(OpenGL REQUIRED)
find_package(JPEG REQUIRED)
find_package(PNG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(GLEW REQUIRED)
find_package(Freetype REQUIRED)

target_link_libraries(Mitaka PRIVATE
  OpenGL::GL
  OpenGL::GLU
  JPEG::JPEG
  PNG::PNG
  ZLIB::ZLIB
  GLEW::GLEW
  Freetype::Freetype
)

if(WIN32)
  target_link_libraries(Mitaka PRIVATE
    vfw32 ws2_32 winmm dxguid dinput8 strmiids mfuuid
  )
  # Original build used the multithreaded static runtime (/MT).
  set_property(TARGET Mitaka PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
