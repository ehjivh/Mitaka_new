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

# SPEC_v2 Section 1: C-ABI core shared library (MitakaCore.dll)
option(MITAKA_BUILD_CORE_DLL "Build MitakaCore shared library (SPEC_v2 C-ABI)" ON)
if(MITAKA_BUILD_CORE_DLL)
  add_subdirectory(native/MitakaCore)
endif()

# SPEC_v2 Section 2.1: Automatically bundle MIT & Astro_Commons licenses into licenses/
if(EXISTS "${CMAKE_SOURCE_DIR}/cmake/copy_licenses.cmake")
  if(NOT TARGET mitaka_copy_licenses)
    add_custom_target(mitaka_copy_licenses ALL
      COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}"
        "-DDEST_DIR=${CMAKE_BINARY_DIR}/licenses"
        -P "${CMAKE_SOURCE_DIR}/cmake/copy_licenses.cmake"
      COMMENT "Collecting Mitaka and Astro_Commons licenses into ${CMAKE_BINARY_DIR}/licenses"
    )
  endif()
  add_dependencies(Mitaka mitaka_copy_licenses)
  add_custom_command(TARGET Mitaka POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
      "-DSOURCE_ROOT=${CMAKE_SOURCE_DIR}"
      "-DDEST_DIR=$<TARGET_FILE_DIR:Mitaka>/licenses"
      -P "${CMAKE_SOURCE_DIR}/cmake/copy_licenses.cmake"
    COMMENT "Copying licenses alongside Mitaka output"
  )
endif()
