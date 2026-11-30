/* decoders.h: the music player's decoders (decoders.c). Called off the audio thread only. */
#ifndef DECODERS_H
#define DECODERS_H

#include <stdint.h>
#include <stdio.h>

typedef struct eng_dec eng_dec;

/* takes the file (closed with the decoder, or here on failure); NULL with the reason in why */
eng_dec *eng_dec_open(FILE *f, char *why, size_t why_n);
void eng_dec_info(const eng_dec *d, uint32_t *rate, uint32_t *channels, uint64_t *frames);
/* up to n frames, two floats a frame (left, right; one channel on both); 0 at the end */
uint32_t eng_dec_read(eng_dec *d, float *lr, uint32_t n);
int eng_dec_seek(eng_dec *d, uint64_t frame);       /* 1 when done */
void eng_dec_close(eng_dec *d);

#endif
