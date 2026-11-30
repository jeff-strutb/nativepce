/* inspect.c: an inspection of a running game, written on every platform through the engine, not a debugger
 * (docs/api.md section 10): what the game has set, as the engine holds it, in a text a person and a script can both
 * read. Asked for by the inspection key (F12) or by update number (--inspect-at), written to --inspect's file.
 *
 * An inspection reads and never writes: it changes no game state, no picture drawn, no sound and nothing a run's
 * determinism rests on. The picture's part (picture.c, draw.c) is written on the game thread at the end of the picture
 * drawn after the update named. The sound's part (sound.c, music.c) belongs to the audio thread: headless the sound runs
 * in order on the game thread and is written with the picture, at the same update; in a window the audio thread copies
 * its state at its next piece, taking no lock and never waiting, and the game thread writes that copy at the end of a
 * later picture, saying the output sample it was taken at.
 *
 * The form: one line a value, a key and then its values, separated by spaces; a key's parts separated by dots. A table
 * has a line `KEY.columns NAMES...` before its rows. Each inspection begins `inspection N` and ends `end N`. */
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "inspect.h"

static FILE *out;
static atomic_int asked;
static uint64_t taken;          /* inspections begun */
static int sound_due;           /* an inspection whose sound is not yet written */

/* --inspect-at: update numbers, as ranges first-last */
static struct { uint64_t first, last; } *at;
static size_t nat;

/* "N", "N-M" and lists of them, by commas */
static int at_parse(const char *s)
{
    size_t cap = 0;
    while (*s) {
        char *e;
        uint64_t a = strtoull(s, &e, 10), b = a;
        if (e == s)
            return 0;
        s = e;
        if (*s == '-') {
            b = strtoull(++s, &e, 10);
            if (e == s || b < a)
                return 0;
            s = e;
        }
        if (*s == ',')
            s++;
        else if (*s)
            return 0;
        if (nat == cap) {
            void *g;
            cap = cap ? cap * 2 : 16;
            if (!(g = realloc(at, cap * sizeof *at)))
                exit(70);
            at = g;
        }
        at[nat].first = a;
        at[nat].last = b;
        nat++;
    }
    return 1;
}

void eng_inspect_start(const char *path, const char *at_list)
{
    if (at_list && !at_parse(at_list)) {
        fprintf(stderr, "nativepce: --inspect-at %s: update numbers, as N, N-M, and lists of them by commas\n", at_list);
        nat = 0;
    }
    if (path && !(out = fopen(path, "w")))
        fprintf(stderr, "nativepce: cannot write %s\n", path);
    if (at_list && !path)
        fprintf(stderr, "nativepce: --inspect-at needs --inspect FILE\n");
}

int eng_inspecting(void) { return out != NULL; }

void eng_inspect_ask(void) { atomic_store(&asked, 1); }

/* the game thread */
FILE *eng_inspect_take(uint64_t update)
{
    int due = 0;
    size_t i;
    if (!out || sound_due)              /* one inspection at a time: the next waits for the last's sound */
        return NULL;
    /* each range not yet taken whose first update has come: one inspection now (an update with no picture of its own,
       in a window catching up, is taken at the next picture), and the rest of the range from the next update on;
       a range is done once its first is past its last */
    for (i = 0; i < nat; i++)
        if (at[i].first <= at[i].last && at[i].first <= update) {
            due = 1;
            at[i].first = update + 1;
        }
    if (atomic_exchange(&asked, 0))
        due = 1;
    if (!due)
        return NULL;
    taken++;
    sound_due = 1;
    fprintf(out, "inspection %llu\nupdate %llu\n", (unsigned long long)taken, (unsigned long long)update);
    eng_sound_inspect_ask();
    return out;
}

void eng_inspect_poll(void)
{
    if (!out || !sound_due || !eng_sound_inspect_ready())
        return;
    eng_sound_inspect_write(out);
    eng_music_inspect_write(out);
    fprintf(out, "end %llu\n", (unsigned long long)taken);
    fflush(out);
    sound_due = 0;
}

void eng_inspect_stop(void)
{
    if (out) {
        if (sound_due)                  /* the run ended before the audio thread took it */
            fprintf(out, "sound.not_taken 1\nend %llu\n", (unsigned long long)taken);
        fclose(out);
    }
    free(at);
}

void eng_inspect_hex(FILE *f, const char *key, const uint8_t *b, size_t n)
{
    static const char hx[] = "0123456789abcdef";
    size_t i;
    fputs(key, f);
    fputc(' ', f);
    for (i = 0; i < n; i++) {
        fputc(hx[b[i] >> 4], f);
        fputc(hx[b[i] & 15], f);
    }
    fputc('\n', f);
}

void eng_inspect_nibbles(FILE *f, const char *key, const uint8_t *b, size_t n)
{
    static const char hx[] = "0123456789abcdef";
    size_t i;
    fputs(key, f);
    fputc(' ', f);
    for (i = 0; i < n; i++)
        fputc(hx[b[i] & 15], f);
    fputc('\n', f);
}
