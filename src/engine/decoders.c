/* decoders.c: the music player's two decoders behind one interface (docs/api.md 6.6, plan decision J).
 *
 * WAV by dr_wav and FLAC by dr_flac: small single-file decoders compiled into the engine, so every platform decodes the
 * same file the same way (third_party/, NOTICE). Only WAV and FLAC are played (the maintainer, 2026-11-29). Each reads
 * the file through
 * stdio (files.c opens it from the game's package). Only the decoder thread and the game thread (when it opens a track)
 * call these: they read files and allocate, which the audio thread never does.
 *
 * What a decoder gives is frames of floats, -1 to 1, two channels a frame: a one-channel file's value on both. Its
 * frames are the file's own, and a seek is to the frame exactly: both formats are lossless, so what follows a seek is
 * the file's PCM there. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_WCHAR
#include "dr_libs/dr_wav.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_WCHAR
#include "dr_libs/dr_flac.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "decoders.h"

enum { F_WAV = 1, F_FLAC };

struct eng_dec {
    int format;
    FILE *file;
    uint32_t rate, channels;
    uint64_t frames;
    float *tmp;                     /* a read in the file's own channels */
    uint32_t tmp_frames;
    union {
        drwav wav;
        drflac *flac;
    } u;
};

/* ---- stdio for the dr_ decoders ---- */

static size_t on_read(void *f, void *out, size_t n) { return fread(out, 1, n, (FILE *)f); }
static int whence(int origin) { return origin == 0 ? SEEK_SET : origin == 1 ? SEEK_CUR : SEEK_END; }
static drwav_bool32 wav_seek(void *f, int off, drwav_seek_origin o) { return fseeko((FILE *)f, off, whence((int)o)) == 0; }
static drflac_bool32 flac_seek(void *f, int off, drflac_seek_origin o) { return fseeko((FILE *)f, off, whence((int)o)) == 0; }
static drwav_bool32 wav_tell(void *f, drwav_int64 *c) { *c = (drwav_int64)ftello((FILE *)f); return *c >= 0; }
static drflac_bool32 flac_tell(void *f, drflac_int64 *c) { *c = (drflac_int64)ftello((FILE *)f); return *c >= 0; }

/* the format, from the file's first bytes */
static int sniff(FILE *f)
{
    uint8_t h[12] = { 0 };
    size_t n = fread(h, 1, sizeof h, f);
    fseeko(f, 0, SEEK_SET);
    if (n >= 12 && (!memcmp(h, "RIFF", 4) || !memcmp(h, "RF64", 4)) && !memcmp(h + 8, "WAVE", 4))
        return F_WAV;
    if (n >= 4 && !memcmp(h, "riff", 4))            /* Wave64 */
        return F_WAV;
    if (n >= 4 && !memcmp(h, "fLaC", 4))
        return F_FLAC;
    return 0;
}

eng_dec *eng_dec_open(FILE *f, char *why, size_t why_n)
{
    eng_dec *d = (eng_dec *)calloc(1, sizeof *d);
    int fmt = f ? sniff(f) : 0, ok = 0;
    if (!d || !f) {
        snprintf(why, why_n, "%s", f ? "out of memory" : "not found");
        free(d);
        if (f)
            fclose(f);
        return NULL;
    }
    d->file = f;
    d->format = fmt;
    switch (fmt) {
    case F_WAV:
        if ((ok = drwav_init(&d->u.wav, on_read, wav_seek, wav_tell, f, NULL))) {
            d->rate = d->u.wav.sampleRate;
            d->channels = d->u.wav.channels;
            d->frames = d->u.wav.totalPCMFrameCount;
        }
        break;
    case F_FLAC:
        if ((d->u.flac = drflac_open(on_read, flac_seek, flac_tell, f, NULL))) {
            ok = 1;
            d->rate = d->u.flac->sampleRate;
            d->channels = d->u.flac->channels;
            d->frames = d->u.flac->totalPCMFrameCount;
        }
        break;
    default:
        snprintf(why, why_n, "not a WAV or FLAC file");
        fclose(f);
        free(d);
        return NULL;
    }
    if (!ok || !d->rate || !d->frames || d->channels < 1 || d->channels > 2) {
        snprintf(why, why_n, !ok ? "the decoder refused it" : !d->frames ? "no frames" :
                 !d->rate ? "no rate" : "%u channels: one or two are played", d->channels);
        d->format = ok ? fmt : 0;
        eng_dec_close(d);
        return NULL;
    }
    return d;
}

void eng_dec_info(const eng_dec *d, uint32_t *rate, uint32_t *channels, uint64_t *frames)
{
    *rate = d->rate;
    *channels = d->channels;
    *frames = d->frames;
}

/* up to n frames, two floats each; 0 at the end */
uint32_t eng_dec_read(eng_dec *d, float *lr, uint32_t n)
{
    uint64_t got = 0;
    float *in = lr;
    uint32_t i;
    if (d->channels == 1) {                         /* read in one channel, then spread */
        if (d->tmp_frames < n) {
            free(d->tmp);
            d->tmp = (float *)malloc((size_t)n * sizeof *d->tmp);
            d->tmp_frames = d->tmp ? n : 0;
            if (!d->tmp)
                return 0;
        }
        in = d->tmp;
    }
    switch (d->format) {
    case F_WAV:
        got = drwav_read_pcm_frames_f32(&d->u.wav, n, in);
        break;
    case F_FLAC:
        got = drflac_read_pcm_frames_f32(d->u.flac, n, in);
        break;
    }
    if (d->channels == 1)
        for (i = 0; i < (uint32_t)got; i++)
            lr[2 * i] = lr[2 * i + 1] = in[i];
    return (uint32_t)got;
}

int eng_dec_seek(eng_dec *d, uint64_t frame)
{
    switch (d->format) {
    case F_WAV:
        return drwav_seek_to_pcm_frame(&d->u.wav, frame) ? 1 : 0;
    case F_FLAC:
        return drflac_seek_to_pcm_frame(d->u.flac, frame) ? 1 : 0;
    }
    return 0;
}

void eng_dec_close(eng_dec *d)
{
    if (!d)
        return;
    switch (d->format) {
    case F_WAV:
        drwav_uninit(&d->u.wav);
        break;
    case F_FLAC:
        if (d->u.flac)
            drflac_close(d->u.flac);
        break;
    }
    if (d->file)
        fclose(d->file);
    free(d->tmp);
    free(d);
}
