# The feature check as a packaged game, for tools/npce-build (macOS: an .app with assets/ in its Resources).
cmake_minimum_required(VERSION 3.16)
project(feature C)
add_subdirectory(${NPCE_ROOT} npce)
include(${NPCE_ROOT}/cmake/NpceGame.cmake)
npce_game(feature SOURCES feature.c ASSETS assets TITLE "feature")
