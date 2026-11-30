/* audio_watch.c: a library loaded into a check's run (macOS, DYLD_INSERT_LIBRARIES; tests/music/music.py) that watches
 * the audio thread: every call of the C library's output, allocation, locking and waiting, and every ending of the run,
 * made on the thread the engine names "npce audio" (the thread that runs the music code when there is no audio device,
 * sound.c's silent_thread) is counted. At the end of the run it writes to the file AUDIO_WATCH names a line for each
 * kind counted ("audio CALL N"), how often the thread slept between its pieces of sound ("audio nanosleep N": it ran),
 * and which thread ended the run ("exit THREAD STATUS", "returned" for a return from main). With AUDIO_WATCH_TRACE set,
 * the first call of each kind on the audio thread writes its backtrace to the standard error. It changes nothing a
 * call does. api.md 6.5: the audio thread never writes, locks, allocates or ends the run. */
#include <execinfo.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define INTERPOSE(mine, theirs) \
    __attribute__((used)) static const struct { const void *a, *b; } interpose_##theirs \
        __attribute__((section("__DATA,__interpose"))) = { (const void *)&mine, (const void *)&theirs }

enum { K_MALLOC, K_CALLOC, K_REALLOC, K_FREE, K_WRITE, K_FWRITE, K_FPUTS, K_FPRINTF, K_VFPRINTF, K_PRINTF, K_PUTS,
       K_FPUTC, K_FFLUSH, K_LOCK, K_TRYLOCK, K_WAIT, K_TIMEDWAIT, K_SIGNAL, K_BROADCAST, K_EXIT, K_UEXIT, K_ABORT,
       K_SLEEP, K_KINDS };
static const char *const kind_name[K_KINDS] = {
    "malloc", "calloc", "realloc", "free", "write", "fwrite", "fputs", "fprintf", "vfprintf", "printf", "puts", "fputc",
    "fflush", "pthread_mutex_lock", "pthread_mutex_trylock", "pthread_cond_wait", "pthread_cond_timedwait",
    "pthread_cond_signal", "pthread_cond_broadcast", "exit", "_exit", "abort", "nanosleep" };
static _Atomic unsigned long counts[K_KINDS];
static char ender[64] = "returned";
static int ended_with = -1;

static int on_audio(void)
{
    char n[64];
    if (pthread_getname_np(pthread_self(), n, sizeof n))
        return 0;
    return !strcmp(n, "npce audio");
}

static atomic_int tracing;      /* a backtrace being written: its own calls are not the thread's */

static void seen(int k)
{
    if (atomic_load(&tracing) || !on_audio())
        return;
    if (atomic_fetch_add(&counts[k], 1) == 0 && k != K_SLEEP && getenv("AUDIO_WATCH_TRACE")) {
        void *at[32];
        int n = backtrace(at, 32);
        atomic_store(&tracing, 1);
        backtrace_symbols_fd(at, n, 2);
        atomic_store(&tracing, 0);
    }
}

static void report(void)
{
    const char *path = getenv("AUDIO_WATCH");
    FILE *f;
    int k;
    if (!path || !(f = fopen(path, "w")))
        return;
    for (k = 0; k < K_KINDS; k++)
        if (atomic_load(&counts[k]))
            fprintf(f, "audio %s %lu\n", kind_name[k], atomic_load(&counts[k]));
    fprintf(f, "exit %s %d\n", ender, ended_with);
    fclose(f);
}

static void who_ends(int status)
{
    if (pthread_getname_np(pthread_self(), ender, sizeof ender) || !ender[0])
        snprintf(ender, sizeof ender, "(a thread with no name)");
    ended_with = status;
}

__attribute__((destructor)) static void at_end(void) { report(); }

static void *my_malloc(size_t n) { seen(K_MALLOC); return malloc(n); }
static void *my_calloc(size_t a, size_t b) { seen(K_CALLOC); return calloc(a, b); }
static void *my_realloc(void *p, size_t n) { seen(K_REALLOC); return realloc(p, n); }
static void my_free(void *p) { seen(K_FREE); free(p); }
static ssize_t my_write(int fd, const void *b, size_t n) { seen(K_WRITE); return write(fd, b, n); }
static size_t my_fwrite(const void *b, size_t s, size_t n, FILE *f) { seen(K_FWRITE); return fwrite(b, s, n, f); }
static int my_fputs(const char *s, FILE *f) { seen(K_FPUTS); return fputs(s, f); }
static int my_vfprintf(FILE *f, const char *fmt, va_list ap) { seen(K_VFPRINTF); return vfprintf(f, fmt, ap); }
static int my_fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    int r;
    seen(K_FPRINTF);
    va_start(ap, fmt);
    r = vfprintf(f, fmt, ap);
    va_end(ap);
    return r;
}
static int my_printf(const char *fmt, ...)
{
    va_list ap;
    int r;
    seen(K_PRINTF);
    va_start(ap, fmt);
    r = vprintf(fmt, ap);
    va_end(ap);
    return r;
}
static int my_puts(const char *s) { seen(K_PUTS); return puts(s); }
static int my_fputc(int c, FILE *f) { seen(K_FPUTC); return fputc(c, f); }
static int my_fflush(FILE *f) { seen(K_FFLUSH); return fflush(f); }
static int my_lock(pthread_mutex_t *m) { seen(K_LOCK); return pthread_mutex_lock(m); }
static int my_trylock(pthread_mutex_t *m) { seen(K_TRYLOCK); return pthread_mutex_trylock(m); }
static int my_wait(pthread_cond_t *c, pthread_mutex_t *m) { seen(K_WAIT); return pthread_cond_wait(c, m); }
static int my_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t)
{
    seen(K_TIMEDWAIT);
    return pthread_cond_timedwait(c, m, t);
}
static int my_signal(pthread_cond_t *c) { seen(K_SIGNAL); return pthread_cond_signal(c); }
static int my_broadcast(pthread_cond_t *c) { seen(K_BROADCAST); return pthread_cond_broadcast(c); }
static void my_exit(int s) { seen(K_EXIT); who_ends(s); exit(s); }
static void my_uexit(int s) { seen(K_UEXIT); who_ends(s); report(); _exit(s); }
static void my_abort(void) { seen(K_ABORT); who_ends(-6); report(); abort(); }
static int my_nanosleep(const struct timespec *a, struct timespec *b) { seen(K_SLEEP); return nanosleep(a, b); }

INTERPOSE(my_malloc, malloc);
INTERPOSE(my_calloc, calloc);
INTERPOSE(my_realloc, realloc);
INTERPOSE(my_free, free);
INTERPOSE(my_write, write);
INTERPOSE(my_fwrite, fwrite);
INTERPOSE(my_fputs, fputs);
INTERPOSE(my_fprintf, fprintf);
INTERPOSE(my_vfprintf, vfprintf);
INTERPOSE(my_printf, printf);
INTERPOSE(my_puts, puts);
INTERPOSE(my_fputc, fputc);
INTERPOSE(my_fflush, fflush);
INTERPOSE(my_lock, pthread_mutex_lock);
INTERPOSE(my_trylock, pthread_mutex_trylock);
INTERPOSE(my_wait, pthread_cond_wait);
INTERPOSE(my_timedwait, pthread_cond_timedwait);
INTERPOSE(my_signal, pthread_cond_signal);
INTERPOSE(my_broadcast, pthread_cond_broadcast);
INTERPOSE(my_exit, exit);
INTERPOSE(my_uexit, _exit);
INTERPOSE(my_abort, abort);
INTERPOSE(my_nanosleep, nanosleep);
