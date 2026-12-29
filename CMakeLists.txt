# NativePCE: a native engine for decompiled PC Engine games.
#
#   cmake -B build -DNPCE_HOST=macos
#   cmake --build build
#
# Builds the static library npce that a game links with its C. Options:
#   NPCE_HOST      null (headless; the default) | macos | ios | android | windows | linux | none
#                   (none: the app supplies host.h's functions itself)
#   NPCE_RENDER    none (no picture; the default with the null host) | metal | vulkan | d3d12 | d3d11
#                   (d3d12: Direct3D 12, and Direct3D 11 where 12 cannot open, both in one program;
#                   d3d11: Direct3D 11 alone)
#   NPCE_TESTS     build the checks (tests/)
#   NPCE_EXAMPLES  build the examples (examples/)
cmake_minimum_required(VERSION 3.16)
project(nativepce VERSION 1.3.0 LANGUAGES C)

if(APPLE)
  enable_language(OBJC)
endif()

set(NPCE_HOST "null" CACHE STRING "the host: null, macos, ios, windows, linux, none")
if(APPLE AND NOT NPCE_HOST STREQUAL "null")
  set(_render_default metal)
elseif(WIN32)
  set(_render_default d3d12)
else()
  set(_render_default none)
endif()
if(NPCE_HOST STREQUAL "linux" OR NPCE_HOST STREQUAL "android")
  set(_render_default vulkan)
endif()
set(NPCE_RENDER "${_render_default}" CACHE STRING "the renderer: none, metal, vulkan, d3d12, d3d11")
option(NPCE_TESTS "build the checks (tests/)" OFF)
option(NPCE_EXAMPLES "build the examples (examples/)" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)

add_library(npce STATIC
  src/engine/loop.c
  src/engine/ahead.c
  src/engine/jobs.c
  src/engine/report.c
  src/engine/picture.c
  src/engine/compose.c
  src/engine/draw.c
  src/engine/undo.c
  src/engine/picture_shader.c
  src/engine/cathode.c
  src/engine/sound.c
  src/engine/music.c
  src/engine/decoders.c
  src/engine/input.c
  src/engine/files.c
  src/engine/inspect.c
  src/engine/net.c
  src/dsp/resample.c)

target_include_directories(npce
  PUBLIC include
  PRIVATE src/engine src/host src/render src/dsp third_party)
if(NOT MSVC)
  target_compile_options(npce PRIVATE -Wall -fno-strict-aliasing -ffp-contract=off)
endif()

# time, files and threads
if(WIN32)
  target_sources(npce PRIVATE src/host/win32/host_win32.c src/host/win32/net_win32.c)
  target_link_libraries(npce PUBLIC winmm ws2_32 iphlpapi)
  # every exe carries the compiler's runtime, headless too: nothing beside it to install (MinGW's threads library
  # is otherwise a DLL the machine running it does not have)
  if(MINGW)
    target_link_options(npce PUBLIC -static)
  endif()
elseif(NOT NPCE_HOST STREQUAL "none")
  target_sources(npce PRIVATE src/host/posix/host_posix.c src/host/posix/net_posix.c)
  find_package(Threads REQUIRED)
  target_link_libraries(npce PUBLIC Threads::Threads)
endif()

# the host
if(NPCE_HOST STREQUAL "null")
  target_sources(npce PRIVATE src/host/null/host_null.c)
elseif(NPCE_HOST STREQUAL "macos")
  target_sources(npce PRIVATE src/host/macos/host_macos.m)
  set_source_files_properties(src/host/macos/host_macos.m PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(npce PUBLIC "-framework Cocoa" "-framework QuartzCore" "-framework AudioToolbox"
    "-framework CoreAudio" "-framework GameController" "-framework IOKit")
elseif(NPCE_HOST STREQUAL "ios")
  target_sources(npce PRIVATE src/host/ios/host_ios.m)
  set_source_files_properties(src/host/ios/host_ios.m PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  # the host keeps the process's main (UIKit's); the game's main runs on a thread of its own
  target_compile_definitions(npce INTERFACE main=npce_game_main)
  target_link_libraries(npce PUBLIC "-framework UIKit" "-framework CoreGraphics" "-framework QuartzCore"
    "-framework AudioToolbox" "-framework AVFoundation" "-framework GameController")
elseif(NPCE_HOST STREQUAL "android")
  add_library(npce_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
  target_include_directories(npce_glue PUBLIC ${ANDROID_NDK}/sources/android/native_app_glue)
  target_sources(npce PRIVATE src/host/android/host_android.c src/host/common/pad_map.c)
  target_include_directories(npce PRIVATE src/host/common)
  # the activity keeps its own thread; the game's main runs on a thread of its own
  target_compile_definitions(npce INTERFACE main=npce_game_main)
  target_link_libraries(npce PUBLIC npce_glue android log aaudio dl "-u ANativeActivity_onCreate")
elseif(NPCE_HOST STREQUAL "linux")
  target_sources(npce PRIVATE src/host/linux/host_linux.c src/host/linux/pad_evdev.c src/host/common/pad_map.c)
  target_include_directories(npce PRIVATE src/host/common)
  target_link_libraries(npce PUBLIC dl)
elseif(NPCE_HOST STREQUAL "windows")
  target_sources(npce PRIVATE src/host/windows/host_windows.c src/host/windows/pad_wgi.c src/host/windows/pad_hid.c
    src/host/common/pad_map.c src/host/common/pad_sony.c)
  target_include_directories(npce PRIVATE src/host/common)
  target_link_libraries(npce PUBLIC ole32 uuid xinput9_1_0 hid shell32 gdi32 user32)
elseif(NOT NPCE_HOST STREQUAL "none")
  message(FATAL_ERROR "nativepce: no host ${NPCE_HOST}")
endif()

# the renderer
if(NPCE_RENDER STREQUAL "none")
  target_sources(npce PRIVATE src/render/none/rr_none.c)
elseif(NPCE_RENDER STREQUAL "vulkan")
  target_sources(npce PRIVATE src/render/vulkan/rr_vulkan.c)
  set(NPCE_VULKAN_INCLUDE "" CACHE PATH "the folder holding vulkan/vulkan.h")
  if(NPCE_VULKAN_INCLUDE)
    target_compile_options(npce PRIVATE -idirafter "${NPCE_VULKAN_INCLUDE}")
  endif()
  target_include_directories(npce PRIVATE src/render/vulkan)
elseif(NPCE_RENDER STREQUAL "d3d12")
  # Direct3D 12, and Direct3D 11 where it cannot open (rr_pick.c): d3d12.dll is loaded as the renderer opens, so the
  # program starts on a system without it
  target_sources(npce PRIVATE src/render/d3d12/rr_d3d12.c src/render/d3d11/rr_d3d11.c src/render/rr_pick.c)
  set_source_files_properties(src/render/d3d12/rr_d3d12.c src/render/d3d11/rr_d3d11.c PROPERTIES COMPILE_DEFINITIONS RR_PICK)
  target_include_directories(npce PRIVATE src/render/d3d12 src/render/d3d11)
  target_link_libraries(npce PUBLIC d3d11 dxgi dxguid)
elseif(NPCE_RENDER STREQUAL "d3d11")
  target_sources(npce PRIVATE src/render/d3d11/rr_d3d11.c)
  target_include_directories(npce PRIVATE src/render/d3d11)
  target_link_libraries(npce PUBLIC d3d11 dxgi dxguid)
elseif(NPCE_RENDER STREQUAL "metal")
  target_sources(npce PRIVATE src/render/metal/rr_metal.m)
  set_source_files_properties(src/render/metal/rr_metal.m PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(npce PUBLIC "-framework Metal" "-framework QuartzCore" "-framework Foundation")
else()
  message(FATAL_ERROR "nativepce: no renderer ${NPCE_RENDER}")
endif()

if(NOT WIN32)
  target_link_libraries(npce PUBLIC m)
endif()
if(APPLE)
  # a game that links a module (below) has libnpce.a named again after the module that needs it: right for a linker that
  # reads a library once (GNU ld), and harmless to Apple's, which reads each whole but warns at the repeat
  target_link_options(npce INTERFACE "LINKER:-no_warn_duplicate_libraries")
endif()

# The optional modules (docs/native-engine-plan.md, section 8): each a library of its own, which a game links only if it
# used that code. Each uses only include/npce/npce.h, as a game does, and takes its data from the game: none needs a
# card image.
function(_npce_module name)
  add_library(${name} STATIC ${ARGN})
  target_link_libraries(${name} PUBLIC npce)
  if(NOT MSVC)
    target_compile_options(${name} PRIVATE -Wall -Wextra)
  endif()
endfunction()
_npce_module(npce_canvas src/modules/canvas.c)
_npce_module(npce_font src/modules/font.c)
_npce_module(npce_songs src/modules/songs.c)

if(NPCE_TESTS)
  add_subdirectory(tests)
endif()

if(NPCE_EXAMPLES)
  add_subdirectory(examples)
endif()
