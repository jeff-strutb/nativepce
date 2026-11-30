/* decode.c: the music player's decoder thread's work (src/engine/decoders.c, as music.c's decoder thread calls it: pieces
 * of 4,096 frames into two floats a frame), timed on its own, since the engine's profiler has no measure for that
 * thread (docs/api.md 9). Each file is decoded whole, again and again for at least two seconds of processor time;
 * the result is the processor time per second of sound.
 *
 *   speed_decode FILE...       prints, for each, DECODE {"file": ..., "rate": ..., "channels": ..., "ms_per_s": ...}
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "decoders.h"

int main(int argc, char **argv)
{
    static float buf[4096 * 2];
    int i;
    for (i = 1; i < argc; i++) {
        double cpu = 0, sound = 0;
        uint32_t rate = 0, ch = 0;
        uint64_t frames = 0;
        while (cpu < 2.0) {
            char why[160];
            FILE *f = fopen(argv[i], "rb");
            eng_dec *d;
            clock_t t0;
            uint64_t got = 0;
            uint32_t n;
            if (!f || !(d = eng_dec_open(f, why, sizeof why))) {
                fprintf(stderr, "speed_decode: %s: %s\n", argv[i], f ? why : "cannot open");
                return 1;
            }
            eng_dec_info(d, &rate, &ch, &frames);
            t0 = clock();
            while ((n = eng_dec_read(d, buf, 4096)) > 0)
                got += n;
            cpu += (double)(clock() - t0) / CLOCKS_PER_SEC;
            eng_dec_close(d);
            sound += (double)got / rate;
            if (!got)
                break;
        }
        printf("DECODE {\"file\": \"%s\", \"rate\": %u, \"channels\": %u, \"ms_per_s\": %.6f}\n", argv[i], rate, ch,
               sound > 0 ? cpu * 1e3 / sound : -1.0);
    }
    return 0;
}
