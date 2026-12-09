cmake_minimum_required(VERSION 3.20)

# macOS: ein Build laeuft auf Intel UND Apple Silicon ("Universal Binary").
set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(Modalis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# --- CLAP-Schnittstelle (nur Header) ------------------------------------------
include(FetchContent)
FetchContent_Declare(clap
  GIT_REPOSITORY https://github.com/free-audio/clap.git
  GIT_TAG 1.2.11)
FetchContent_MakeAvailable(clap)

# --- Klangkern: ohne CLAP, damit er auch in den Tests laeuft -------------------
add_library(modalis_core STATIC
  src/dsp/modal_tone.cc
  src/dsp/engine.cc
  src/dsp/rings_luts.cc
  src/music/theory.cc
  third_party/mutable/stmlib/dsp/units.cc)
target_include_directories(modalis_core PUBLIC src third_party/mutable)
# TEST: stmlib nutzt dann portables C++ statt ARM-Assembler (wie bei VCV Rack).
target_compile_definitions(modalis_core PUBLIC TEST)
if(MSVC)
  target_compile_definitions(modalis_core PUBLIC _USE_MATH_DEFINES NOMINMAX)
  target_compile_options(modalis_core PRIVATE /fp:fast)
else()
  target_compile_options(modalis_core PRIVATE -ffast-math -Wall)
endif()

# --- Das Plugin ---------------------------------------------------------------
add_library(modalis MODULE src/plugin/plugin.cc)
target_link_libraries(modalis PRIVATE modalis_core clap)
target_compile_definitions(modalis PRIVATE MODALIS_VERSION="${PROJECT_VERSION}")

if(APPLE)
  set_target_properties(modalis PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION clap
    OUTPUT_NAME Modalis
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.bn6zzbf528-arch.modalis
    MACOSX_BUNDLE_BUNDLE_NAME Modalis
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in)
else()
  set_target_properties(modalis PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME Modalis)
  if(UNIX)
    target_link_options(modalis PRIVATE -Wl,--no-undefined)
  endif()
endif()

# --- Tests --------------------------------------------------------------------
option(MODALIS_TESTS "Tests bauen" ON)
if(MODALIS_TESTS)
  enable_testing()
  add_executable(modalis_tests tests/test_main.cc)
  target_link_libraries(modalis_tests PRIVATE modalis_core)
  add_test(NAME klangkern COMMAND modalis_tests)

  if(NOT WIN32)
    # Mini-"DAW": laedt das fertige Plugin und spielt Noten hinein.
    add_executable(modalis_host_test tests/host_test.cc)
    target_link_libraries(modalis_host_test PRIVATE clap ${CMAKE_DL_LIBS})
    add_dependencies(modalis_host_test modalis)
    if(APPLE)
      set(_plugin_path "$<TARGET_BUNDLE_DIR:modalis>/Contents/MacOS/Modalis")
    else()
      set(_plugin_path "$<TARGET_FILE:modalis>")
    endif()
    add_test(NAME plugin COMMAND modalis_host_test ${_plugin_path})
    if(APPLE)
      add_executable(modalis_bundle_test tests/bundle_test.cc)
      target_link_libraries(modalis_bundle_test PRIVATE "-framework CoreFoundation")
      add_dependencies(modalis_bundle_test modalis)
      add_test(NAME bundle COMMAND modalis_bundle_test "$<TARGET_BUNDLE_DIR:modalis>")
    endif()
  endif()
endif()
