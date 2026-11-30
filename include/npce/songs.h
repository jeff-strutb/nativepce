/*
 * songs.h: the PSG song player, an optional module (docs/native-engine-plan.md, section 8 and stage 10).
 *
 * It plays songs in Hudson's PSG song format on the engine's PSG voices: two tracks (the main track, and the sub track,
 * which plays over the main track on a voice both use), six voices each; notes and their lengths and 48 commands
 * (octave, tie, tempo, volume, balance and their slides, gate, loops, repeats, calls, waves, volume envelopes, pitch
 * envelopes, frequency modulation lists, detune, sweep, transpose, percussion, fade, end); noise on voices 4 and 5;
 * a fade of a whole track. It is the System Card's PSG player (its "psg_" routines, the PSG BIOS), converted from the
 * card's record: step for step what that player did, with two differences said below (pitch, tempo).
 *
 * What the game supplies: its songs (as they were: the header list, the tracks, the frequency modulation, pitch envelope
 * and percussion lists, as bytes with their 16-bit pointers), and its instruments: every wave and volume envelope its
 * songs use, by number, the card's own numbers included (waves 0-44 and envelopes 0-15 were the card's, built in; the
 * module holds none of them). What the module computes: each note's period and each tempo's step, by the formulas below.
 *
 * Every call is the music code's (docs/api.md 6.2, 6.5): from the game's npce_music tick, on the audio thread. Nothing
 * waits, locks, allocates or reads a file. A game links npce_songs only if it used this player.
 *
 * Pitch. A note's period, for note n (0 the lowest, C, of the card's octave 1; octave o's notes are n = 12 (o - 1) +
 * the note, transposes added), is round(3,580,000 / (32 x 440 x 2^((n - 45) / 12))): the PSG's clock in Hudson's figure
 * (7.16 MHz / 2), equal temperament, A4 = 440 Hz at n = 45. The card's table (85 notes, n 0 to 84) differs from it in 9
 * notes, by one count each (docs/system-card.md section 8.1). Past n 84 the card read the bytes after its table, and outside
 * octaves 1 to 8 the bytes beside its octave table; here the formula goes on.
 *
 * Tempo. A tempo t (0x23 to 0xFF; below 0x23 is 0x23) steps the player every (count + 1) x 1,024 / 7,159,090.9 s, the
 * console's timer (hardware-rules T-1), with count = round(7,159,090.9 x 60 / (1,024 x 96 x t)): t beats of 96 steps to
 * the minute, a timer period taken as count, not count + 1. The card's table differs from it in 5 tempos, by one count
 * each (docs/system-card.md section 8.1).
 */
#ifndef NPCE_SONGS_H
#define NPCE_SONGS_H

#include "npce/npce.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The game's song data, as its pointers see it: a region says what a pointer is at its first byte (`origin`) and gives
 * its bytes. Kept by pointer: the game's to keep. A pointer no region holds reads 0 and is counted (npce_songs_read).
 *   psg_bank (the card's entry 3): the caller gave the two banks its data lay in (_AL, _AH), mapped while the player
 *   stepped. Now: the bytes themselves.
 */
typedef struct npce_songs_region {
    uint16_t origin;
    uint32_t size;              /* at most 65,536 */
    const uint8_t *bytes;
} npce_songs_region;
void npce_songs_data(const npce_songs_region *regions, uint32_t count);

/*
 * Where the song tables are, as pointers into the regions.
 *   psg_track, psg_fm, psg_pe, psg_pc (entries 4, 7, 8, 9): the caller gave each table's address in _AX. The same now.
 *   psg_wave, psg_env (entries 5, 6) gave the game's own waves (numbered from 45) and envelopes (from 16) as tables:
 *   they are instruments now (npce_songs_wave, npce_songs_envelope), and have no place here.
 */
typedef struct npce_songs_tables {
    uint16_t songs;             /* a word a song: its header (a byte of flags and voices, then a word a voice) */
    uint16_t modulations;       /* a word a frequency modulation list */
    uint16_t pitch_envelopes;   /* a word a pitch envelope list */
    uint16_t percussion;        /* a word a percussion sound */
} npce_songs_tables;
void npce_songs_set_tables(const npce_songs_tables *tables);

/*
 * The instruments, by number, each as the card's player read it; the game gives every one its songs select.
 * A wave: 32 steps, 0-31 (wave numbers 0-127, the low 7 bits of what a song gives), copied. A volume envelope: its bytes
 * as the card's lists had them (numbers 0-255): an optional release first (0xFB, then its rate's two bytes), then
 * segments (a length, 0 for 255, and a rate's two bytes), 0xFC with a level's two bytes, 0xFB skipping three bytes, any
 * byte from 0xFD on holding; kept by pointer. A song that selects one not given: a wave not given leaves its voice silent
 * until a wave given is selected; an envelope not given holds the voice at level 0, silent; each time counted
 * (npce_songs_read().missing), and nothing else is read in its place. An envelope read past its end holds, as an 0xFF
 * would. Nothing in the card's interface: its waves 0-44 and envelopes 0-15 were in its own ROM.
 */
void npce_songs_wave(uint8_t number, const uint8_t steps[32]);
void npce_songs_envelope(uint8_t number, const uint8_t *bytes, uint32_t size);

/*
 * psg_init (entry 2): the caller gave a mode in A: 0 the main track alone, 1 the sub track alone, 2 both, 3 to 5 both
 * with the main track divided and a tempo of the card's own; 6 and up as 2. Every voice turned off and given wave 0,
 * the PSG's balance full and its modulation off, the tables forgotten, the tracks cleared and idle, the player stopped.
 * Now: `tracks` 0, 1 or 2 (3 and up as 2), and the divider and tempo to start with, which the card took from its mode;
 * a game converted from mode 3, 4 or 5 gives the values its mode had. Wave 0 is the game's (npce_songs_wave); not given,
 * the voices are turned off and given none.
 */
void npce_songs_reset(uint8_t tracks, uint8_t divider, uint8_t tempo);

/*
 * psg_on (entry 0): _AL bit 0: 1 stepped by the vertical blank, 0 by the timer, which it started. psg_off (entry 1):
 * every voice stopped, the timer stopped. Now: by_picture 0, the player times its steps itself (npce_songs_tick);
 * 1, the game calls npce_songs_step once a picture. Either way it stays stopped until npce_songs_play.
 */
void npce_songs_on(int by_picture);
void npce_songs_off(void);

/* psg_play (entry 11): A the song, _AH the wave for a header that asks for one. The same now. */
void npce_songs_play(uint8_t song, uint8_t wave);

/*
 * psg_mstat, psg_sstat (entries 12, 13): read back in A, the mask of the main or sub track's voices playing (bit n voice
 * n), 0x80 for a track the mode has not. The same now, to the music code (track 0 main, 1 sub).
 */
uint8_t npce_songs_playing(uint8_t track);

/* psg_mstop, psg_sstop (entries 14, 15): A a mask of voices, bit 7 every voice and the whole track. The same now. */
void npce_songs_stop(uint8_t track, uint8_t voices);
/* psg_astop (entry 16): every voice of both tracks, and the player stopped. */
void npce_songs_stop_all(void);
/* psg_mvoff (entry 17): A a mask of the main track's voices, paused. */
void npce_songs_pause(uint8_t voices);
/* psg_cont (entry 18): A 0 the main track, 1 the sub, 2 and up both, played on. */
void npce_songs_resume(uint8_t which);
/* psg_fdout (entry 19): A the main track's fade step (its size, the low 7 bits; 0 and 0x80 leave the fade). */
void npce_songs_fade(uint8_t step);
/* psg_dcnt (entry 20): A the main track's divider: it steps once in this many steps plus one (0-7). */
void npce_songs_divider(uint8_t steps);
/* psg_tempo (entry 10): A the tempo number. The step's count is computed (above), where the card read a table. */
void npce_songs_tempo(uint8_t tempo);

/*
 * The card's player was stepped by its timer interrupt or the vertical blank (run_bank2_tasks); no caller called it.
 * npce_songs_step: one step now, if the player runs. npce_songs_tick: 1 / hz s has passed (hz the music code's own rate,
 * the same each call), and the player steps as the timer would have: at each timer period's end it took the count it
 * held, and the step after set the next count, so a tempo set is heard from the period after next.
 */
void npce_songs_step(void);
void npce_songs_tick(uint32_t hz);

/* What a game's music code may read. */
typedef struct npce_songs_state {
    uint8_t running;            /* stepping, not stopped */
    uint8_t main_playing, sub_playing;   /* as npce_songs_playing */
    uint8_t count;              /* the timer count timing the step now */
    uint8_t count_set;          /* the count the player set last, timing the period after next */
    uint32_t steps;             /* steps taken since npce_songs_reset */
    uint32_t faults;            /* pointers no region held; reads stopped for running on 65,536 commands with no note */
    uint32_t missing;           /* waves and envelopes selected and not given */
} npce_songs_state;
npce_songs_state npce_songs_read(void);

#ifdef __cplusplus
}
#endif

#endif
