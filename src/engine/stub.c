/* stub.c: stage 0's stand-ins for the picture and the sound, which the loop
 * calls and which stage 0 does not have (docs/native-engine-plan.md section 9).
 * The picture is a frame with no passes, so nothing is drawn; there is no
 * sound. Nothing here is the PC Engine's: stage 3 replaces the picture's half
 * and stage 6 the sound's, and this file goes. */
#include <stdio.h>

#include "engine.h"
#include "inspect.h"
#include "rr.h"

/* two frames in turn: a backend keeps the last frame it ran until a later one
   has run (rr.h, Reading), so the one filled is the one before that */
static rr_frame frames[2];
static int cur;

void eng_picture_init(void) {}

void eng_picture_begin(void) {}

rr_frame *eng_picture_end(void)
{
    rr_frame *done = &frames[cur];
    eng_inspect_take();                 /* a request answered with nothing: there is no picture */
    cur ^= 1;
    return done;
}

/* no screen has been drawn: 0 x 0, shown filling the window */
void eng_picture_size(int *w, int *h)
{
    *w = 0;
    *h = 0;
}

float eng_picture_aspect(void) { return 0.0f; }

void eng_sound_start(int headless, const char *sound_path)
{
    (void)headless;
    (void)sound_path;
}

void eng_sound_stop(void) {}

void eng_sound_advance(uint64_t updates, uint32_t update_hz)
{
    (void)updates;
    (void)update_hz;
}

double eng_sound_cost_ms(void) { return 0.0; }
