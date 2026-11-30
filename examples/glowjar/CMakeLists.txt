# Glowjar: tools/npce-build PLATFORM examples/glowjar builds it alone (NPCE_ROOT set by the tool); the engine's own
# build adds it with the other examples when NPCE_EXAMPLES is on (examples/CMakeLists.txt).
cmake_minimum_required(VERSION 3.16)
if(NOT TARGET npce)
  project(glowjar C)
  add_subdirectory(${NPCE_ROOT} npce)
endif()
include(${NPCE_ROOT}/cmake/NpceGame.cmake)
npce_game(glowjar SOURCES glowjar.c SHADERS shaders TITLE "Glowjar")
if(NOT MSVC)
  target_compile_options(glowjar PRIVATE -Wall -Wextra)
endif()
