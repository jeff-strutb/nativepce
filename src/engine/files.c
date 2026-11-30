/* files.c: saves and game data. Saves are the game's own files in its save folder (the
 * system's, or the game's own where it asked and the host can), written off the game's thread, in the order written;
 * a read waits for earlier writes of the same run. Game data is read from the game's package. */
#if defined(__ANDROID__) && !defined(_BSD_SOURCE)
#define _BSD_SOURCE     /* bionic declares funopen (an asset as a FILE, for the music player) only with it */
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"
#include "host.h"

typedef struct Job {
    struct Job *next;
    char name[128];
    uint32_t size;
    int del;
    uint8_t data[];
} Job;

static host_thread *writer;
static host_mutex *lock;
static host_cond *wake, *idle;
static Job *first, *last;
static int stopping, busy;

/* ---- the size limit (api.md 8): the game thread's own ----
   The saves are the save folder's files but those the carry-over leaves too (a name beginning with a dot, log.txt,
   a half-written .new), read once at start; each write and delete then changes the table as the writer will change
   the folder, so a write is judged by the folder as it will be once every earlier write is done. */
typedef struct { char name[128]; uint64_t size; } Saved;
static Saved *saved;
static uint32_t nsaved, room;
static uint64_t other_bytes;   /* files whose names no save can have (128 bytes or more) */
static uint32_t limit;         /* 0: none */

static int not_a_save(const char *name)
{
    size_t n = strlen(name);
    return name[0] == '.' || !strcmp(name, "log.txt") || (n >= 4 && !strcmp(name + n - 4, ".new"));
}

static Saved *saved_find(const char *name)
{
    uint32_t i;
    for (i = 0; i < nsaved; i++)
        if (!strcmp(saved[i].name, name))
            return &saved[i];
    return NULL;
}

static void saved_set(const char *name, uint64_t size)
{
    Saved *s = saved_find(name);
    if (!s) {
        uint32_t at = 0;
        if (nsaved == room) {
            Saved *more = (Saved *)realloc(saved, (room ? room * 2 : 16) * sizeof *saved);
            if (!more)
                return;
            saved = more;
            room = room ? room * 2 : 16;
        }
        /* kept in the order of the names' bytes (strcmp's, as unsigned char), for npce_save_list */
        while (at < nsaved && strcmp(saved[at].name, name) < 0)
            at++;
        memmove(&saved[at + 1], &saved[at], (nsaved - at) * sizeof *saved);
        nsaved++;
        s = &saved[at];
        snprintf(s->name, sizeof s->name, "%s", name);
    }
    s->size = size;
}

static void saved_remove(const char *name)
{
    Saved *s = saved_find(name);
    if (s) {
        nsaved--;
        memmove(s, s + 1, (size_t)(&saved[nsaved] - s) * sizeof *saved);
    }
}

static uint64_t saved_total(void)
{
    uint64_t t = other_bytes;
    uint32_t i;
    for (i = 0; i < nsaved; i++)
        t += saved[i].size;
    return t;
}

static void saved_scan(const char *name, uint64_t size, void *ctx)
{
    (void)ctx;
    if (not_a_save(name))
        return;
    if (strlen(name) >= sizeof saved->name)
        other_bytes += size;
    else
        saved_set(name, size);
}

static void path_of(char *out, size_t n, const char *name) { snprintf(out, n, "%s/%s", host_save_dir(), name); }

/* on the writer thread. A write is whole or not made: the data goes to NAME.new, and only when all of it is written
   and the file closed does it replace NAME; a failure keeps the save there was and says so in the log */
static void write_job(const Job *j)
{
    char path[1400], tmp[1500];
    FILE *f;
    int ok;
    path_of(path, sizeof path, j->name);
    if (j->del) {
        if (remove(path) != 0 && errno != ENOENT)
            fprintf(stderr, "nativepce: save %s could not be deleted: %s\n", j->name, strerror(errno));
        return;
    }
    snprintf(tmp, sizeof tmp, "%s.new", path);
    if (!(f = fopen(tmp, "wb"))) {
        fprintf(stderr, "nativepce: save %s could not be written (%s: %s); the save before it is kept\n", j->name, tmp,
                strerror(errno));
        return;
    }
    ok = fwrite(j->data, 1, j->size, f) == j->size;
    ok = (fclose(f) == 0) && ok;
    /* POSIX replaces the old file in one step; where rename will not replace (Windows' C library) the old one goes
       first */
    if (ok && rename(tmp, path) != 0) {
        remove(path);
        ok = rename(tmp, path) == 0;
    }
    if (!ok) {
        fprintf(stderr, "nativepce: save %s could not be written (%s); the save before it is kept\n", j->name,
                strerror(errno));
        remove(tmp);
    }
}

static void writer_thread(void *arg)
{
    (void)arg;
    host_mutex_lock(lock);
    for (;;) {
        Job *j = first;
        if (!j) {
            if (stopping)
                break;
            host_cond_wait(wake, lock, HOST_WAIT_FOREVER);
            continue;
        }
        first = j->next;
        if (!first)
            last = NULL;
        busy = 1;
        host_mutex_unlock(lock);
        write_job(j);
        free(j);
        host_mutex_lock(lock);
        busy = 0;
        host_cond_broadcast(idle);
    }
    host_mutex_unlock(lock);
}

void eng_files_start(void)
{
    lock = host_mutex_new();
    wake = host_cond_new();
    idle = host_cond_new();
    host_dir_files(host_save_dir(), saved_scan, NULL);
    writer = host_thread_start(writer_thread, NULL, "npce saves");
}

void eng_files_stop(void)
{
    host_mutex_lock(lock);
    stopping = 1;
    host_cond_broadcast(wake);
    host_mutex_unlock(lock);
    host_thread_join(writer);
}

static int name_ok(const char *call, const char *name)
{
    const char *c;
    if (!name || !*name || strlen(name) >= 128) {
        eng_report(call, "a bad name");
        return 0;
    }
    for (c = name; *c; c++)
        if (*c == '/' || *c == '\\' || (*c == '.' && c[1] == '.')) {
            eng_report(call, "name %s", name);
            return 0;
        }
    return 1;
}

static int enqueue(const char *name, const void *data, uint32_t size, int del)
{
    Job *j = (Job *)malloc(sizeof *j + size);
    if (!j)
        return -1;
    j->next = NULL;
    snprintf(j->name, sizeof j->name, "%s", name);
    j->size = size;
    j->del = del;
    if (size)
        memcpy(j->data, data, size);
    host_mutex_lock(lock);
    if (last)
        last->next = j;
    else
        first = j;
    last = j;
    host_cond_broadcast(wake);
    host_mutex_unlock(lock);
    return 0;
}

int npce_save_write(const char *name, const void *data, uint32_t size)
{
    static const char call[] = "npce_save_write";
    if (!eng_on(call, ENG_GAME) || !name_ok(call, name) || (size && !data))
        return -1;
    if (limit) {
        const Saved *s = saved_find(name);
        uint64_t total = saved_total() - (s ? s->size : 0) + size;
        if (total > limit) {
            /* not an error in the game's use of the API: a full backup memory refused a file the same way */
            fprintf(stderr, "nativepce: %s: %s not written: %u bytes would make the saves %llu bytes, past the limit of %u\n",
                    call, name, size, (unsigned long long)total, limit);
            return -1;
        }
    }
    if (enqueue(name, data, size, 0) != 0)
        return -1;
    saved_set(name, size);
    return 0;
}

void npce_save_delete(const char *name)
{
    static const char call[] = "npce_save_delete";
    if (eng_on(call, ENG_GAME) && name_ok(call, name) && enqueue(name, NULL, 0, 1) == 0)
        saved_remove(name);
}

void npce_save_limit_set(uint32_t bytes)
{
    if (eng_on("npce_save_limit_set", ENG_GAME))
        limit = bytes;
}

/* the room and the list (api.md 8, 1.1): the table above, the folder as it will be once every write and delete already
   asked for is done, so neither depends on how far the writer has got */
uint32_t npce_save_space(void)
{
    uint64_t t;
    if (!eng_on("npce_save_space", ENG_GAME))
        return 0;
    if (!limit)
        return UINT32_MAX;
    t = saved_total();
    return t >= limit ? 0 : (uint32_t)(limit - t);
}

uint32_t npce_save_list(uint32_t index, char *name, uint32_t max, uint32_t *size)
{
    static const char call[] = "npce_save_list";
    const char *n = "";
    size_t len;
    if (size)
        *size = 0;
    if (!eng_on(call, ENG_GAME))
        return 0;
    if (index < nsaved)
        n = saved[index].name;
    if (!name)
        return nsaved;
    len = strlen(n);
    if (len >= max) {
        if (max)
            name[0] = 0;
        eng_report(call, "save %u's name is %u bytes and its 0; the buffer holds %u", index, (unsigned)len, max);
        return nsaved;
    }
    memcpy(name, n, len + 1);
    if (size && index < nsaved)
        *size = saved[index].size > UINT32_MAX ? UINT32_MAX : (uint32_t)saved[index].size;
    return nsaved;
}

int npce_save_read(const char *name, void *data, uint32_t size)
{
    static const char call[] = "npce_save_read";
    char path[1400];
    FILE *f;
    size_t n;
    if (!eng_on(call, ENG_GAME) || !name_ok(call, name) || (size && !data))
        return -1;
    /* the file as this run last wrote it */
    host_mutex_lock(lock);
    while (first || busy)
        host_cond_wait(idle, lock, HOST_WAIT_FOREVER);
    host_mutex_unlock(lock);
    path_of(path, sizeof path, name);
    if (!(f = fopen(path, "rb")))
        return -1;
    n = fread(data, 1, size, f);
    fclose(f);
    return (int)n;
}

int npce_save_in_game_folder(void)
{
    return eng_on("npce_save_in_game_folder", ENG_GAME) ? host_save_in_game_folder() : 0;
}

/* ---- game data ---- */
#define MAX_ASSETS 64
#ifdef __ANDROID__
/* inside the package: the host's (host_android.c) */
void *host_asset_open(const char *path);
uint32_t host_asset_read(void *a, void *data, uint32_t size);
void host_asset_close(void *a);
typedef void AssetFile;
#define ASSET_OPEN(full, path) host_asset_open(path)
#define ASSET_READ(a, d, n) host_asset_read(a, d, n)
#define ASSET_CLOSE(a) host_asset_close(a)
#else
typedef FILE AssetFile;
#define ASSET_OPEN(full, path) fopen(full, "rb")
#define ASSET_READ(a, d, n) ((uint32_t)fread(d, 1, n, a))
#define ASSET_CLOSE(a) fclose(a)
#endif
static AssetFile *assets[MAX_ASSETS + 1];

npce_asset npce_asset_open(const char *path)
{
    static const char call[] = "npce_asset_open";
    npce_asset r = { 0 };
    char full[1400];
    int i;
    if (!eng_on(call, ENG_GAME | ENG_JOB))
        return r;
    if (!path || strstr(path, "..")) {
        eng_report(call, "path %s", path ? path : "(none)");
        return r;
    }
    for (i = 1; i <= MAX_ASSETS && assets[i]; i++)
        ;
    if (i > MAX_ASSETS) {
        eng_report(call, "more than %d open", MAX_ASSETS);
        return r;
    }
    snprintf(full, sizeof full, "%s/%s", host_resource_dir(), path);
    if (!(assets[i] = ASSET_OPEN(full, path)))
        return r;
    r.id = (uint32_t)i;
    return r;
}

uint32_t npce_asset_read(npce_asset a, void *data, uint32_t size)
{
    if (!eng_on("npce_asset_read", ENG_GAME | ENG_JOB) || !a.id || a.id > MAX_ASSETS || !assets[a.id])
        return 0;
    return ASSET_READ(assets[a.id], data, size);
}

/* a file of the game's package as stdio, for the music player's decoders (decoders.c), which read and seek it; called
   off the audio thread */
#ifdef __ANDROID__
int64_t host_asset_seek(void *a, int64_t offset, int whence);
static int asset_fread(void *a, char *buf, int n) { return (int)host_asset_read(a, buf, (uint32_t)n); }
static fpos_t asset_fseek(void *a, fpos_t off, int whence) { return (fpos_t)host_asset_seek(a, (int64_t)off, whence); }
static int asset_fclose(void *a) { host_asset_close(a); return 0; }
#endif
FILE *eng_asset_file(const char *path)
{
    char full[1400];
    if (!path || strstr(path, ".."))
        return NULL;
#ifdef __ANDROID__
    {
        void *a = host_asset_open(path);
        (void)full;
        return a ? funopen(a, asset_fread, NULL, asset_fseek, asset_fclose) : NULL;
    }
#else
    snprintf(full, sizeof full, "%s/%s", host_resource_dir(), path);
    return fopen(full, "rb");
#endif
}

void npce_asset_close(npce_asset a)
{
    if (eng_on("npce_asset_close", ENG_GAME | ENG_JOB) && a.id && a.id <= MAX_ASSETS && assets[a.id]) {
        ASSET_CLOSE(assets[a.id]);
        assets[a.id] = NULL;
    }
}

/* the saves' limit, for an inspection (inspect.c): the game thread's */
uint32_t eng_files_limit(void) { return limit; }
