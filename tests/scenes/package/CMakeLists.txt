# The scene player as a packaged game, for tools/npce-build: it plays its asset scene.txt (look.py --sgx's picture:
# changes by line, the SuperGrafx's second layer, a window and a stencil order) with no command line, so it can be
# built and looked at on every platform, phones included.
cmake_minimum_required(VERSION 3.16)
project(scene C)
add_subdirectory(${NPCE_ROOT} npce)
include(${NPCE_ROOT}/cmake/NpceGame.cmake)
npce_game(scene SOURCES ../player.c ASSETS assets TITLE "Scene")
target_compile_definitions(scene PRIVATE PLAYER_PACKAGED)
