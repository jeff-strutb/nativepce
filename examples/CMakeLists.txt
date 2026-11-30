# The examples (docs/native-engine-plan.md, stage 15), built with the engine when NPCE_EXAMPLES is on:
#   cmake -B build/examples -DNPCE_EXAMPLES=ON -DNPCE_HOST=macos && cmake --build build/examples
# Each also builds alone: tools/npce-build PLATFORM examples/NAME.
set(NPCE_ROOT ${CMAKE_SOURCE_DIR})
add_subdirectory(glowjar)
add_subdirectory(driftwood)
