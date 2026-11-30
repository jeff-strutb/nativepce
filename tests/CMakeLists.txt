# The checks (NPCE_TESTS): outside the engine, never linked into it.
#   link          the engine links and its loop runs (stage 0)
#   oracle        a HuCard test ROM run on a libretro PC Engine core the user supplies (stage 2; tests/oracle)
#   scene_player  a scene file (tests/scenes/scenes.py) played through the engine's API (stage 2; links from stage 3)
add_executable(link link.c)
target_link_libraries(link PRIVATE npce)

# the oracle loads the core at run time; it links nothing of the engine's and nothing of the core's
add_executable(oracle oracle/oracle.c)
target_link_libraries(oracle PRIVATE ${CMAKE_DL_LIBS})
if(NOT MSVC)
  target_compile_options(oracle PRIVATE -Wall -Wextra)
endif()
set_target_properties(oracle PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# the scene player: a scene file played through the engine, its picture in draw and its PSG calls by its music code
add_executable(scene_player scenes/player.c)
target_link_libraries(scene_player PRIVATE npce)
if(NOT MSVC)
  target_compile_options(scene_player PRIVATE -Wall -Wextra)
endif()
set_target_properties(scene_player PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# the music player's and sample voices' checks (stage 7): a script of their calls played through the engine
add_executable(music_check music/music_check.c)
target_link_libraries(music_check PRIVATE npce)
if(NOT MSVC)
  target_compile_options(music_check PRIVATE -Wall -Wextra)
endif()
set_target_properties(music_check PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# stage 8's feature check: input replay, saves and the game's packaged files (tests/feature/feature.py)
add_executable(feature feature/feature.c)
target_link_libraries(feature PRIVATE npce)
if(NOT MSVC)
  target_compile_options(feature PRIVATE -Wall -Wextra)
endif()
set_target_properties(feature PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# stage 10's PSG song player heard through the engine (tests/modules/modules.py)
add_executable(songs_play modules/songs_play.c)
target_link_libraries(songs_play PRIVATE npce_songs)
if(NOT MSVC)
  target_compile_options(songs_play PRIVATE -Wall -Wextra)
endif()
set_target_properties(songs_play PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# stage 17's checks of the drawing pipeline (tests/draw/draw.py): nativeshvc's own brought across (features, mesh, depth,
# pixel), and this engine's picture with a list or image in a layer's place (place)
foreach(check features mesh depth pixel place)
  add_executable(${check} draw/${check}.c)
  target_link_libraries(${check} PRIVATE npce)
  if(NOT MSVC)
    target_compile_options(${check} PRIVATE -Wall -Wextra)
  endif()
  set_target_properties(${check} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
endforeach()
