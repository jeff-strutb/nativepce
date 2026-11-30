/*
 * songs_play: a song of this project's own played through the engine by the PSG song player, for modules.py's sound
 * check (plan stage 10). Test code only. Its music code gives the player the song and the instruments, then ticks it at
 * 48,000 Hz, stepping by tempo:
 *   voice 0, wave 0 (16 steps 31, 16 steps 0), envelope 0 (level 0x7C held), balance full, tempo 120 (a count of 36);
 *   A4 (period 254) for 96 steps at volume 0, then A4 for 96 steps at volume -4 (6 dB less), then the end.
 *   songs_play --headless --updates N --sound FILE
 */
#include <string.h>

#include "npce/npce.h"
#include "npce/songs.h"

static const uint8_t song[] = {
    0x02, 0x80,                     /* song 0's header at 0x8002 */
    0x01, 0x05, 0x80,               /* the main track, voice 0, its track at 0x8005 */
    0xD0, 0x00,                     /* a note's length follows it */
    0xD4, 0xDD, 0xFF,               /* octave 4, balance 15 15 */
    0xDC, 0x1F, 0xE6, 0x00,         /* volume 0, envelope 0 */
    0xA0, 0x60,                     /* A, 96 steps */
    0xDC, 0x1B,                     /* volume -4 */
    0xA0, 0x60,                     /* A, 96 steps */
    0xFF
};
static const uint8_t envelope[] = { 0xFC, 0x00, 0x7C, 0xFF };
static const npce_songs_region region = { 0x8000, sizeof song, song };
static int started;

static void tick(void)
{
    if (!started) {
        npce_songs_tables tables = { 0x8000, 0, 0, 0 };
        uint8_t wave[32];

        for (int i = 0; i < 32; i++)
            wave[i] = i < 16 ? 31 : 0;
        npce_songs_wave(0, wave);
        npce_songs_envelope(0, envelope, sizeof envelope);
        npce_songs_data(&region, 1);
        npce_songs_reset(0, 0, 120);
        npce_songs_set_tables(&tables);
        npce_songs_on(0);
        npce_songs_play(0, 0);
        started = 1;
    }
    npce_songs_tick(48000);
}

static void update(const npce_input *in) { (void)in; }
static void draw(float between) { (void)between; }

int main(int argc, char **argv)
{
    static npce_game game;

    game.title = "Songs";
    game.id = "npce-songs-play";
    game.update_hz = 60;
    game.update = update;
    game.draw = draw;
    game.music.hz = 48000;
    game.music.tick = tick;
    game.music.queue_bytes = 64;
    return npce_run(&game, argc, argv);
}
