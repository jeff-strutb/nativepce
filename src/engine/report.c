/* report.c: errors in a game's use of the API (docs/api.md section 0).
 *
 * A report is a line, "nativepce: CALL: what was wrong", on the standard error. It is made by the engine's own
 * formatting below (the conversions the engine's reports use: %d, %u, %x, %s, with l, ll and z), the same on every
 * thread, so its text does not depend on where it was made. A debug build ends the run with exit 70 after the first; a
 * release build reports each call once and the call is ignored.
 *
 * The audio thread never writes, locks, allocates or ends the run (api.md 6.5). A report made there (any report while
 * the thread's role is ENG_AUDIO, and every report of the audio thread's own calls, wherever they are called from:
 * eng_report_audio, eng_on_audio) only formats its line into a slot of a small queue that takes no lock (a bounded
 * queue of slots with sequence numbers, which a writer claims with one compare and exchange, as Vyukov's) and returns.
 * Another thread prints what the queue holds, and in a debug build ends the run there: the report thread, every 10 ms,
 * while the sound runs in a window; headless, where the sound is made on the game thread, the game thread after each
 * update's sound; and at the sound's end, whatever is left. A report that finds the queue full is counted, and the count
 * printed. */
#include <stdarg.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "host.h"

_Thread_local int eng_role;

/* the calls already reported, by the address of their name */
#define SEEN 128
static _Atomic(const char *) seen[SEEN];

static int first_time(const char *call)
{
    int i;
    for (i = 0; i < SEEN; i++) {
        const char *none = NULL;
        if (atomic_compare_exchange_strong(&seen[i], &none, call))
            return 1;
        if (none == call)
            return 0;
    }
    return 0;
}

/* ---- a report's line, made with nothing of the C library ---- */
#define TEXT 256                /* a line's bytes at most, its newline and 0 included; a longer one is cut */
typedef struct { char *p, *end; } Out;

static void put(Out *o, char c)
{
    if (o->p < o->end)
        *o->p++ = c;
}

static void put_s(Out *o, const char *s)
{
    while (*s)
        put(o, *s++);
}

static void put_u(Out *o, unsigned long long v, unsigned base)
{
    char d[24];
    int n = 0;
    do {
        d[n++] = "0123456789abcdef"[v % base];
        v /= base;
    } while (v);
    while (n)
        put(o, d[--n]);
}

/* "nativepce: CALL: " and fmt with its values, and a newline, into text */
static void line(char *text, const char *call, const char *fmt, va_list ap)
{
    Out o;
    o.p = text;
    o.end = text + TEXT - 2;    /* room for the newline and the 0 */
    put_s(&o, "nativepce: ");
    put_s(&o, call);
    put_s(&o, ": ");
    for (; *fmt; fmt++) {
        int l = 0, z = 0;
        if (*fmt != '%') {
            put(&o, *fmt);
            continue;
        }
        for (fmt++; *fmt == 'l' || *fmt == 'z'; fmt++) {
            l += *fmt == 'l';
            z |= *fmt == 'z';
        }
        switch (*fmt) {
        case 'd':
        case 'i': {
            long long v = l >= 2 ? va_arg(ap, long long) : l ? va_arg(ap, long) : z ? (long long)va_arg(ap, ptrdiff_t)
                                                                                       : va_arg(ap, int);
            if (v < 0) {
                put(&o, '-');
                put_u(&o, 0ull - (unsigned long long)v, 10);
            } else
                put_u(&o, (unsigned long long)v, 10);
            break;
        }
        case 'u':
        case 'x': {
            unsigned long long v = l >= 2 ? va_arg(ap, unsigned long long) : l ? va_arg(ap, unsigned long)
                                 : z ? va_arg(ap, size_t) : va_arg(ap, unsigned);
            put_u(&o, v, *fmt == 'x' ? 16 : 10);
            break;
        }
        case 's': {
            const char *s = va_arg(ap, const char *);
            put_s(&o, s ? s : "(null)");
            break;
        }
        case '%':
            put(&o, '%');
            break;
        default:                /* a conversion no report uses: kept as written */
            put(&o, '%');
            if (!*fmt)
                fmt--;
            else
                put(&o, *fmt);
            break;
        }
    }
    *o.p++ = '\n';
    *o.p = 0;
}

/* ---- the queue from the audio thread ---- */
#define SLOTS 32                /* a power of 2 */
/* a slot's sequence: the place it takes next when it is free, that place + 1 when it holds a report there. Kept less
   the slot's index, so the queue zeroed (as it starts) is every slot free for its first place */
typedef struct { _Atomic size_t seq; char text[TEXT]; } Slot;
static Slot slot[SLOTS];
static _Atomic size_t put_at;   /* the next place a report takes */
static size_t take_at;          /* the next the printing thread reads: that thread's own */
static _Atomic unsigned lost;   /* reports that found the queue full */
#define SEQ(s, at) (atomic_load_explicit(&(s)->seq, memory_order_acquire) + ((at) & (SLOTS - 1)))
#define SEQ_SET(s, at, v) atomic_store_explicit(&(s)->seq, (v) - ((at) & (SLOTS - 1)), memory_order_release)

static void push(const char *text)
{
    size_t pos = atomic_load_explicit(&put_at, memory_order_relaxed);
    for (;;) {
        Slot *s = &slot[pos & (SLOTS - 1)];
        ptrdiff_t d = (ptrdiff_t)(SEQ(s, pos) - pos);
        if (d == 0) {
            if (atomic_compare_exchange_weak_explicit(&put_at, &pos, pos + 1, memory_order_relaxed, memory_order_relaxed)) {
                memcpy(s->text, text, TEXT);
                SEQ_SET(s, pos, pos + 1);
                return;
            }
        } else if (d < 0) {     /* full: every slot holds a report not yet printed */
            atomic_fetch_add_explicit(&lost, 1, memory_order_relaxed);
            return;
        } else
            pos = atomic_load_explicit(&put_at, memory_order_relaxed);
    }
}

/* a report's line on the standard error; a debug build ends the run with it. Never on the audio thread */
static void say(const char *text)
{
    fputs(text, stderr);
#ifndef NDEBUG
    fflush(stderr);
    exit(70);
#endif
}

void eng_reports_print(void)
{
    unsigned n;
    char text[TEXT];
    for (;;) {
        Slot *s = &slot[take_at & (SLOTS - 1)];
        if (SEQ(s, take_at) != take_at + 1)
            break;              /* nothing there, or a report still being written */
        memcpy(text, s->text, TEXT);
        SEQ_SET(s, take_at, take_at + SLOTS);
        take_at++;
        say(text);
    }
    if ((n = atomic_exchange_explicit(&lost, 0, memory_order_relaxed)))
        fprintf(stderr, "nativepce: %u reports from the audio thread lost: the queue was full\n", n);
}

/* ---- the report thread, while the sound runs in a window ---- */
static host_thread *printer;
static atomic_int printer_stop;

static void printer_thread(void *arg)
{
    (void)arg;
    while (!atomic_load(&printer_stop)) {
        eng_reports_print();
        host_sleep_ms(10);
    }
}

void eng_reports_start(void)
{
    if (!printer) {
        atomic_store(&printer_stop, 0);
        printer = host_thread_start(printer_thread, NULL, "npce report");
    }
}

void eng_reports_stop(void)
{
    if (printer) {
        atomic_store(&printer_stop, 1);
        host_thread_join(printer);
        printer = NULL;
    }
    eng_reports_print();
}

/* ---- reports ---- */

/* the audio thread's: the line into the queue, nothing else */
static void queued(const char *call, const char *fmt, va_list ap)
{
    char text[TEXT];
    line(text, call, fmt, ap);
    push(text);
}

void eng_report(const char *call, const char *fmt, ...)
{
    va_list ap;
    char text[TEXT];
#ifdef NDEBUG
    if (!first_time(call))
        return;
#else
    (void)first_time;
#endif
    va_start(ap, fmt);
    if (eng_role & ENG_AUDIO) {
        queued(call, fmt, ap);
        va_end(ap);
        return;
    }
    line(text, call, fmt, ap);
    va_end(ap);
    say(text);
}

void eng_report_audio(const char *call, const char *fmt, ...)
{
    va_list ap;
#ifdef NDEBUG
    if (!first_time(call))
        return;
#endif
    va_start(ap, fmt);
    queued(call, fmt, ap);
    va_end(ap);
}

int eng_on(const char *call, int roles)
{
    if (eng_role & roles)
        return 1;
    eng_report(call, "called on a thread that may not call it (thread role %d)", eng_role);
    return 0;
}

int eng_on_audio(const char *call)
{
    if (eng_role & ENG_AUDIO)
        return 1;
    eng_report_audio(call, "called on a thread that may not call it (thread role %d)", eng_role);
    return 0;
}
