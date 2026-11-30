/*
 * What was asked of the sound chip, in meaning (tests/modules): for each voice, what is heard of it, and how often it
 * was given a wave or turned on in a step. The record's register writes and the module's voice calls are each read
 * into this, and the two are compared after every step.
 */
#ifndef MODULES_MEANING_H
#define MODULES_MEANING_H

#include <stdint.h>

typedef struct voice_meaning {
    uint8_t on;                 /* playing its wave (not off, not direct) */
    uint8_t level, left, right; /* heard only when on */
    uint16_t period;            /* heard when on and not noise */
    uint8_t noise, rate;        /* noise in place of the wave; its rate when on */
    uint8_t wave[32];
    uint32_t waves, ons;        /* waves given and turnings on, since the last snapshot */
    uint16_t note;              /* the record's only: the table period of the note the track that wrote the period
                                   plays (a percussion voice keeps the period its last note left), to find a documented
                                   pitch difference */
} voice_meaning;

typedef struct psg_meaning {
    voice_meaning voice[6];
    uint8_t left, right;        /* the PSG's balance */
    uint8_t lfo_depth, lfo_rate, lfo_hold;
} psg_meaning;

#endif
