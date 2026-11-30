# The checks (NPCE_TESTS): outside the engine, never linked into it.
#   link          the engine links and its loop runs (stage 0)
#   oracle        a HuCard test ROM run on a libretro PC Engine core the user supplies (stage 2; tests/oracle)
#   scene_player  a scene file (tests/scenes/scenes.py) played through the engine's API (stage 2)
add_executable(link link.c)
target_link_libraries(link PRIVATE npce)

# the oracle loads the core at run time; it links nothing of the engine's and nothing of the core's
add_executable(oracle oracle/oracle.c)
target_link_libraries(oracle PRIVATE ${CMAKE_DL_LIBS})
if(NOT MSVC)
  target_compile_options(oracle PRIVATE -Wall -Wextra)
endif()
set_target_properties(oracle PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# not in the default build until stage 3 defines the picture calls it uses (stage 6 the PSG's): until then it
# compiles and does not link. cmake --build ... --target scene_player builds it on its own
add_executable(scene_player EXCLUDE_FROM_ALL scenes/player.c)
target_link_libraries(scene_player PRIVATE npce)
if(NOT MSVC)
  target_compile_options(scene_player PRIVATE -Wall -Wextra)
endif()
set_target_properties(scene_player PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
