/* mix.c: the game's own sound (npce_music.mix, docs/api.md 6.2), into the mix: a saw of 256 steps, a step a frame, in the left
 * and its negative at half in the right. tests/parts/parts.py reads the file --sound writes and holds every sample to it.
 *
 *   mix --headless --updates 120 --sound FILE
 *
 * The music code, 60 times a second, mutes the sound at its tick 60 and turns it on again at 90: the saw goes on underneath. A step ahead is not run: mix is the
 * audio thread's. Exits 1 if mix is given another rate than the sound's 48,000, or nothing to fill. */
#include <stdio.h>
#include <stdlib.h>

#include "npce/npce.h"

static uint32_t at;

static void mix(float *lr, uint32_t frames, uint32_t rate)
{
    uint32_t k;
    if (rate != 48000 || !frames) {
        fprintf(stderr, "mix: %u frames at %u\n", frames, rate);
        exit(1);
    }
    for (k = 0; k < frames; k++, at++) {
        float v = (float)(at % 256) / 256.0f - 0.5f;
        if (lr[2 * k] != 0.0f || lr[2 * k + 1] != 0.0f) {
            fprintf(stderr, "mix: given a buffer that is not silent\n");
            exit(1);
        }
        lr[2 * k] = v;
        lr[2 * k + 1] = -v / 2;
    }
}

static void tick(void)
{
    static int n;
    if (++n == 60 || n == 90)
        npce_sound_mute(n == 60);
}

static void update(const npce_input *in) { (void)in; }

static void draw(float between) { (void)between; }

int main(int argc, char **argv)
{
    static const npce_game g = { .id = "mix", .update_hz = 60, .update = update, .draw = draw, .music = { .hz = 60, .tick = tick, .mix = mix } };
    return npce_run(&g, argc, argv);
}
