# Driftwood: tools/npce-build PLATFORM examples/driftwood builds it alone (NPCE_ROOT set by the tool); the engine's own
# build adds it with the other examples when NPCE_EXAMPLES is on (examples/CMakeLists.txt). Its data/ is made by
# make_data.py and packaged as the game's assets.
cmake_minimum_required(VERSION 3.16)
if(NOT TARGET npce)
  project(driftwood C)
  add_subdirectory(${NPCE_ROOT} npce)
endif()
include(${NPCE_ROOT}/cmake/NpceGame.cmake)
npce_game(driftwood SOURCES driftwood.c ASSETS data SHADERS shaders TITLE "Driftwood")
target_link_libraries(driftwood PRIVATE npce_songs npce_font npce_canvas)
if(NOT MSVC)
  target_compile_options(driftwood PRIVATE -Wall -Wextra)
endif()
