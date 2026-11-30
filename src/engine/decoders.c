/* decoders.c: the music player's four decoders behind one interface (docs/api.md 6.6, plan decision J).
 *
 * WAV, FLAC and MP3 by dr_wav, dr_flac and dr_mp3, Ogg Vorbis by stb_vorbis: small single-file decoders compiled into
 * the engine, so every platform decodes the same file the same way (third_party/, NOTICE). Each reads the file through
 * stdio (files.c opens it from the game's package). Only the decoder thread and the game thread (when it opens a track)
 * call these: they read files and allocate, which the audio thread never does.
 *
 * What a decoder gives is frames of floats, -1 to 1, two channels a frame: a one-channel file's value on both. Its
 * frames are the file's own: dr_mp3 drops an encoder's delay and padding where the file's LAME tag gives them, so an MP3's
 * frame 0 is the first frame of the music it was made from, as the other formats' are. A seek is exact: dr_wav, dr_flac
 * and stb_vorbis seek to the frame; dr_mp3 (with no seek table) decodes from the start to it, so what follows a seek is
 * what a decode from the start gives there. */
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
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_FLOAT_OUTPUT
#define DR_MP3_NO_WCHAR
#include "dr_libs/dr_mp3.h"
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb/stb_vorbis.c"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
/* stb_vorbis.c defines these short names for its own use */
#undef L
#undef C
#undef R

#include "decoders.h"

enum { F_WAV = 1, F_FLAC, F_VORBIS, F_MP3 };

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
        stb_vorbis *vorbis;
        drmp3 mp3;
    } u;
};

/* ---- stdio for the dr_ decoders ---- */

static size_t on_read(void *f, void *out, size_t n) { return fread(out, 1, n, (FILE *)f); }
static int whence(int origin) { return origin == 0 ? SEEK_SET : origin == 1 ? SEEK_CUR : SEEK_END; }
static drwav_bool32 wav_seek(void *f, int off, drwav_seek_origin o) { return fseeko((FILE *)f, off, whence((int)o)) == 0; }
static drflac_bool32 flac_seek(void *f, int off, drflac_seek_origin o) { return fseeko((FILE *)f, off, whence((int)o)) == 0; }
static drmp3_bool32 mp3_seek(void *f, int off, drmp3_seek_origin o) { return fseeko((FILE *)f, off, whence((int)o)) == 0; }
static drwav_bool32 wav_tell(void *f, drwav_int64 *c) { *c = (drwav_int64)ftello((FILE *)f); return *c >= 0; }
static drflac_bool32 flac_tell(void *f, drflac_int64 *c) { *c = (drflac_int64)ftello((FILE *)f); return *c >= 0; }
static drmp3_bool32 mp3_tell(void *f, drmp3_int64 *c) { *c = (drmp3_int64)ftello((FILE *)f); return *c >= 0; }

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
    if (n >= 4 && !memcmp(h, "OggS", 4))
        return F_VORBIS;
    if (n >= 3 && !memcmp(h, "ID3", 3))             /* an ID3v2 tag: MP3's (dr_mp3 skips it) */
        return F_MP3;
    if (n >= 2 && h[0] == 0xFF && (h[1] & 0xE0) == 0xE0)   /* an MPEG audio frame's sync */
        return F_MP3;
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
    case F_VORBIS: {
        int err = 0;
        if ((d->u.vorbis = stb_vorbis_open_file(f, 0, &err, NULL))) {
            stb_vorbis_info in = stb_vorbis_get_info(d->u.vorbis);
            int64_t len = stb_vorbis_stream_length_in_samples64(d->u.vorbis);
            ok = len > 0;
            d->rate = in.sample_rate;
            d->channels = (uint32_t)in.channels;
            d->frames = len > 0 ? (uint64_t)len : 0;
            stb_vorbis_seek_start(d->u.vorbis);
            if (!ok) {
                stb_vorbis_close(d->u.vorbis);
                d->u.vorbis = NULL;
            }
        }
        break;
    }
    case F_MP3:
        if ((ok = drmp3_init(&d->u.mp3, on_read, mp3_seek, mp3_tell, NULL, f, NULL))) {
            d->rate = d->u.mp3.sampleRate;
            d->channels = d->u.mp3.channels;
            d->frames = drmp3_get_pcm_frame_count(&d->u.mp3);     /* reads each frame's header to the end */
        }
        break;
    default:
        snprintf(why, why_n, "not a WAV, FLAC, Ogg Vorbis or MP3 file");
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
    case F_VORBIS:
        got = (uint64_t)stb_vorbis_get_samples_float_interleaved(d->u.vorbis, (int)d->channels, in, (int)(n * d->channels));
        break;
    case F_MP3:
        got = drmp3_read_pcm_frames_f32(&d->u.mp3, n, in);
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
    case F_VORBIS:
        return frame <= 0xFFFFFFFFu && stb_vorbis_seek(d->u.vorbis, (unsigned int)frame) ? 1 : 0;
    case F_MP3:
        return drmp3_seek_to_pcm_frame(&d->u.mp3, frame) ? 1 : 0;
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
    case F_VORBIS:
        if (d->u.vorbis)
            stb_vorbis_close(d->u.vorbis);
        break;
    case F_MP3:
        drmp3_uninit(&d->u.mp3);
        break;
    }
    if (d->file)
        fclose(d->file);
    free(d->tmp);
    free(d);
}
