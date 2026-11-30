/* inspect.h: the engine's inspection of a running game (docs/api.md section 10, inspect.c). */
#ifndef ENGINE_INSPECT_H
#define ENGINE_INSPECT_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* --inspect FILE and --inspect-at LIST, before the game's init */
void eng_inspect_start(const char *path, const char *at);
/* 1 when the run inspects (--inspect FILE): objects keep a copy of what the game wrote to them, so it can be written */
int eng_inspecting(void);
/* the inspection key, F12: while the run inspects it is the inspection's and never the game's, in a window (loop.c) and
   in a replay (input.c); without --inspect it is the game's like any other key (the maintainer, 2026-11-30) */
#define ENG_INSPECT_KEY 0x7B
/* the inspection key (any thread): one inspection, at the end of the next picture */
void eng_inspect_ask(void);
/* the game thread, at the end of the picture drawn after update `update`: the file when an inspection is due (asked
   for, or its update number reached), with the inspection's first lines written; else NULL */
FILE *eng_inspect_take(uint64_t update);
/* the game thread, at the end of each picture: an inspection's sound written, once the audio thread has taken it */
void eng_inspect_poll(void);
void eng_inspect_stop(void);

/* writing: `key` then n bytes as hex, two digits each, or n texels as one hex digit each (values 0-15) */
void eng_inspect_hex(FILE *f, const char *key, const uint8_t *b, size_t n);
void eng_inspect_nibbles(FILE *f, const char *key, const uint8_t *b, size_t n);
#endif
