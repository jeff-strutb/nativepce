/* stub.c: stage 0's stand-in for the sound, which the loop calls and which
 * the engine does not have yet (docs/native-engine-plan.md section 9): there
 * is no sound. Nothing here is the PC Engine's: stage 6 replaces it, and this
 * file goes. The picture is picture.c and compose.c (stage 3). */
#include "engine.h"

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
