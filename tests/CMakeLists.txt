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
# pixel, to_image, rewrite), this engine's picture with a list or image in a layer's place (place), lists alone (lists), and the smooth shades
foreach(check features mesh depth pixel place to_image rewrite shades_smooth lists)
  add_executable(${check} draw/${check}.c)
  target_link_libraries(${check} PRIVATE npce)
  if(NOT MSVC)
    target_compile_options(${check} PRIVATE -Wall -Wextra)
  endif()
  set_target_properties(${check} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
endforeach()

# Cathode, in numbers (tests/cathode/cathode.py)
foreach(check energy look dots over scan scroll shade surge twice still seldom paused)
  add_executable(cathode_${check} cathode/${check}.c)
  target_link_libraries(cathode_${check} PRIVATE npce)
  if(NOT MSVC)
    target_compile_options(cathode_${check} PRIVATE -Wall -Wextra)
  endif()
  set_target_properties(cathode_${check} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
endforeach()

# run-ahead (tests/ahead/ahead.py), and the parts that need no picture (tests/parts/parts.py): the network, a game's own sound,
# the pacing of pictures, and the reports of Sony's controllers
add_executable(ahead ahead/ahead.c)
target_link_libraries(ahead PRIVATE npce)
add_executable(net parts/net.c)
target_link_libraries(net PRIVATE npce)
add_executable(mix parts/mix.c)
target_link_libraries(mix PRIVATE npce)
add_executable(pace parts/pace.c)
add_executable(pad_sony parts/pad_sony.c ../src/host/common/pad_sony.c)
target_include_directories(pad_sony PRIVATE ../src/host ../src/host/common)
if(NOT WIN32)
  target_link_libraries(pace PRIVATE m)
endif()
foreach(check ahead net mix pace pad_sony)
  if(NOT MSVC)
    target_compile_options(${check} PRIVATE -Wall -Wextra)
  endif()
  set_target_properties(${check} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
endforeach()

# stage 16's inspection check (tests/inspect/inspect.py): a game of known content, inspected by update number
add_executable(inspect_scene inspect/scene.c)
target_link_libraries(inspect_scene PRIVATE npce)
if(NOT MSVC)
  target_compile_options(inspect_scene PRIVATE -Wall -Wextra)
endif()
set_target_properties(inspect_scene PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# stage 16's speed measure (tests/speed/speed.py): bench.c stands in for npce_run and reads the engine's profiler each
# picture; the speed scenes, and with NPCE_EXAMPLES each example compiled unchanged against it
include(${CMAKE_SOURCE_DIR}/cmake/NpceGame.cmake)
npce_game(speed_scenes SOURCES speed/scenes.c speed/bench.c)
target_compile_definitions(speed_scenes PRIVATE npce_run=speed_run)
if(NPCE_EXAMPLES)
  npce_game(glowjar_speed SOURCES ../examples/glowjar/glowjar.c speed/bench.c SHADERS ../examples/glowjar/shaders)
  npce_game(driftwood_speed SOURCES ../examples/driftwood/driftwood.c speed/bench.c ASSETS ../examples/driftwood/data
            SHADERS ../examples/driftwood/shaders)
  target_link_libraries(driftwood_speed PRIVATE npce_songs npce_font npce_canvas)
  target_compile_definitions(glowjar_speed PRIVATE npce_run=speed_run)
  target_compile_definitions(driftwood_speed PRIVATE npce_run=speed_run)
endif()
add_executable(speed_decode speed/decode.c ${CMAKE_SOURCE_DIR}/src/engine/decoders.c)
target_include_directories(speed_decode PRIVATE ${CMAKE_SOURCE_DIR}/src/engine ${CMAKE_SOURCE_DIR}/third_party)
set_target_properties(speed_decode PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
