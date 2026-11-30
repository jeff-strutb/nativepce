# The checks (NPCE_TESTS). Stage 0 has one: the engine links and its loop runs.
add_executable(link link.c)
target_link_libraries(link PRIVATE npce)
