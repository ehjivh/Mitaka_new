# MitakaCore — SPEC_v2 Section 4 C-ABI shared library (MitakaCore.dll / libMitakaCore.so)
#
# Can be added from the root CMakeLists.txt via add_subdirectory(native/MitakaCore),
# or configured standalone (e.g. Linux smoke build with -DMITAKA_CORE_LINK_LEGACY=OFF).
cmake_minimum_required(VERSION 3.25)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  project(MitakaCore LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

get_filename_component(MITAKA_LEGACY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

option(MITAKA_CORE_LINK_LEGACY "Link legacy Mitaka/common sources into MitakaCore" ON)
option(MITAKA_CORE_BUILD_TESTS "Build MitakaCore C-ABI smoke tests" OFF)

if(MITAKA_CORE_LINK_LEGACY)
  if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    find_package(OpenGL REQUIRED)
    find_package(JPEG REQUIRED)
    find_package(PNG REQUIRED)
    find_package(ZLIB REQUIRED)
    find_package(GLEW REQUIRED)
    find_package(Freetype REQUIRED)
  endif()

  if(DEFINED MITAKA_SOURCES AND NOT "${MITAKA_SOURCES}" STREQUAL "")
    set(MITAKA_CORE_LEGACY_SOURCES ${MITAKA_SOURCES})
  else()
    file(GLOB_RECURSE MITAKA_CORE_LEGACY_SOURCES CONFIGURE_DEPENDS
      "${MITAKA_LEGACY_ROOT}/Mitaka/*.cpp"
      "${MITAKA_LEGACY_ROOT}/common/*.cpp"
    )
  endif()
else()
  set(MITAKA_CORE_LEGACY_SOURCES "")
endif()

add_library(MitakaCore SHARED
  "${CMAKE_CURRENT_SOURCE_DIR}/src/mitaka_c_api.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/mini_json.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/astro_commons_loader.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/slerp_constellation.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/software_renderer.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/mitaka_c_api.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/mini_json.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/astro_commons_loader.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/slerp_constellation.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/software_renderer.h"
  ${MITAKA_CORE_LEGACY_SOURCES}
)

target_compile_features(MitakaCore PRIVATE cxx_std_20)

target_compile_definitions(MitakaCore PRIVATE
  MITAKACORE_EXPORTS
  _USE_MATH_DEFINES
  _HAS_STD_BYTE=0
)

target_include_directories(MitakaCore
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

if(MITAKA_CORE_LINK_LEGACY)
  target_compile_definitions(MitakaCore PRIVATE MITAKA_CORE_LINK_LEGACY)
  target_include_directories(MitakaCore PRIVATE
    "${MITAKA_LEGACY_ROOT}/Mitaka"
    "${MITAKA_LEGACY_ROOT}/common"
  )
  target_link_libraries(MitakaCore PRIVATE
    OpenGL::GL
    OpenGL::GLU
    JPEG::JPEG
    PNG::PNG
    ZLIB::ZLIB
    GLEW::GLEW
    Freetype::Freetype
  )
  if(WIN32)
    target_link_libraries(MitakaCore PRIVATE
      vfw32 ws2_32 winmm dxguid dinput8 strmiids mfuuid
    )
    # Match x64-windows-static triplet and existing Mitaka.exe CRT setting (/MT).
    # Note: DLL boundary CRT policy (/MT vs /MD) is tracked in docs/spec-v2-open-issues.md.
    set_property(TARGET MitakaCore PROPERTY
      MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  endif()
endif()

# Emit MitakaCore.dll alongside Mitaka.exe (e.g. build/Release/MitakaCore.dll).
set_target_properties(MitakaCore PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

# SPEC_v2 Section 2.1: Automatically bundle MIT & Astro_Commons licenses into licenses/
set(MITAKA_COPY_LICENSES_SCRIPT "${MITAKA_LEGACY_ROOT}/cmake/copy_licenses.cmake")
if(EXISTS "${MITAKA_COPY_LICENSES_SCRIPT}")
  if(NOT TARGET mitaka_copy_licenses)
    add_custom_target(mitaka_copy_licenses ALL
      COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_ROOT=${MITAKA_LEGACY_ROOT}"
        "-DDEST_DIR=${CMAKE_BINARY_DIR}/licenses"
        -P "${MITAKA_COPY_LICENSES_SCRIPT}"
      COMMENT "Collecting Mitaka and Astro_Commons licenses into ${CMAKE_BINARY_DIR}/licenses"
    )
  endif()
  add_dependencies(MitakaCore mitaka_copy_licenses)

  add_custom_command(TARGET MitakaCore POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
      "-DSOURCE_ROOT=${MITAKA_LEGACY_ROOT}"
      "-DDEST_DIR=$<TARGET_FILE_DIR:MitakaCore>/licenses"
      -P "${MITAKA_COPY_LICENSES_SCRIPT}"
    COMMENT "Copying licenses alongside MitakaCore output"
  )
endif()

# Optional C-ABI smoke tests & Phase 2 unit tests
if(MITAKA_CORE_BUILD_TESTS)
  enable_testing()
  set(MITAKA_ASTRO_COMMONS_TEST_DIR "${MITAKA_LEGACY_ROOT}/external/Astro_Commons")

  add_executable(test_mitaka_c_api
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mitaka_c_api.cpp"
  )
  target_compile_features(test_mitaka_c_api PRIVATE cxx_std_20)
  target_compile_definitions(test_mitaka_c_api PRIVATE
    MITAKA_ASTRO_COMMONS_DIR="${MITAKA_ASTRO_COMMONS_TEST_DIR}"
  )
  target_link_libraries(test_mitaka_c_api PRIVATE MitakaCore)
  add_test(NAME mitaka_c_api_smoke COMMAND test_mitaka_c_api)

  add_executable(test_astro_commons_and_render
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_astro_commons_and_render.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/mini_json.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/astro_commons_loader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/slerp_constellation.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/software_renderer.cpp"
  )
  target_compile_features(test_astro_commons_and_render PRIVATE cxx_std_20)
  target_compile_definitions(test_astro_commons_and_render PRIVATE
    _USE_MATH_DEFINES
    _HAS_STD_BYTE=0
    MITAKA_ASTRO_COMMONS_DIR="${MITAKA_ASTRO_COMMONS_TEST_DIR}"
  )
  target_include_directories(test_astro_commons_and_render PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  )
  target_link_libraries(test_astro_commons_and_render PRIVATE MitakaCore)
  add_test(NAME astro_commons_and_render COMMAND test_astro_commons_and_render)

  add_executable(test_json_command
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_json_command.cpp"
  )
  target_compile_features(test_json_command PRIVATE cxx_std_20)
  target_compile_definitions(test_json_command PRIVATE
    MITAKA_ASTRO_COMMONS_DIR="${MITAKA_ASTRO_COMMONS_TEST_DIR}"
  )
  target_link_libraries(test_json_command PRIVATE MitakaCore)
  add_test(NAME mitaka_json_command COMMAND test_json_command)
endif()
