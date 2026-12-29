/* engine.h: what the engine's own parts share. */
#ifndef ENGINE_H
#define ENGINE_H

#include <stdio.h>

#include "npce/npce.h"

/* which of the engine's threads this is, as a bit for eng_on */
enum { ENG_SYSTEM = 1, ENG_GAME = 2, ENG_RENDER = 4, ENG_AUDIO = 8, ENG_JOB = 16 };
extern _Thread_local int eng_role;

/* A game's misuse of the API, naming the call and the bad value: ends the run
   in a debug build; in a release build reported once a call. */
void eng_report(const char *call, const char *fmt, ...);

/* 1 if this thread is one of `roles`, else reported */
int eng_on(const char *call, int roles);

/* the audio thread's calls' own: the report only queued, whatever thread makes it, for another thread to print
   (report.c); and eng_on's for ENG_AUDIO. Nothing on the audio thread writes, locks, allocates or ends the run */
void eng_report_audio(const char *call, const char *fmt, ...);
int eng_on_audio(const char *call);
/* the queue printed: by the report thread (started and stopped with a window's sound; stopping prints what is left),
   or, headless, by the game thread after each update's sound (eng_reports_print) */
void eng_reports_start(void);
void eng_reports_stop(void);
void eng_reports_print(void);
/* run-ahead (ahead.c) */
extern int eng_ahead;           /* the step ahead that is running, from 1; 0 none */
void eng_ahead_start(const npce_game *g, int asked, const char *state_path, int check);
int eng_ahead_may(void);        /* the game may run ahead: what its writes replace is kept */
void eng_ahead_back(void);      /* before a real update and the end: the real world, if a step ahead stands */
void eng_ahead_updated(const npce_input *in, uint64_t update);     /* a real update has run */
void eng_ahead_run(const npce_input *real);    /* the steps ahead, after the last real update due */
uint32_t eng_ahead_done(void);  /* how many updates the world is ahead */
double eng_ahead_ms(void);
int eng_ahead_end(void);        /* 1 if --ahead-check found a difference */

/* the job pool (jobs.c) */
void eng_jobs_start(void);
void eng_jobs_stop(void);

/* the input (input.c); the host's event type is opaque here */
struct host_event;
void eng_input_start(const char *replay_path);
void eng_input_event(const struct host_event *e);
void eng_input_look(void);
void eng_input_sample(npce_input *in, uint64_t n, int headless);
void eng_input_text_on(int on);   /* npce_text_input's, on the game thread: typed text is collected only while on */

/* the picture (picture.c, compose.c) */
struct rr_frame;
void eng_picture_init(void);
void eng_picture_begin(void);           /* draw is about to run */
struct rr_frame *eng_picture_end(uint64_t update);   /* draw has returned, after update `update`: the frame to draw */
void eng_picture_size(int *w, int *h);  /* the screen last drawn */
float eng_picture_aspect(void);
int eng_picture_at(double fx, double fy, int32_t *picture_x, int32_t *picture_y);   /* window_to_picture's (picture.c) */
/* its inverse: the centre of the picture's pixel (x, y) as (fx, fy) of the last picture's screen; 0 where the
   picture has no such pixel (picture.c) */
int eng_picture_place(int32_t picture_x, int32_t picture_y, double *fx, double *fy);
void eng_picture_undo(void);    /* what the steps ahead did to the picture's objects */

/* the picture shaders (picture_shader.c) */
void eng_shader_start(unsigned hz);
void eng_shader_at(uint64_t update, float between);    /* when the picture about to be composed is */
void eng_display_paced(uint64_t ns, int paced); /* the render thread: a picture was handed on at ns, paced by a display or not */

/* saves (files.c) */
void eng_files_start(void);
void eng_files_stop(void);

/* the network (net.c) */
void eng_net_start(const char *lag);    /* --net-lag's, or NULL */
void eng_net_stop(void);
int eng_net_is_open(void);              /* the game's socket is (its machines each keep to the clock) */

/* the sound (sound.c): the PSG's voices and the music code, on the audio thread */
void eng_sound_queue(const npce_music *music);    /* before the game's init: its messages' queue */
void eng_sound_start(const npce_music *music, int headless, const char *sound_path);
void eng_sound_stop(void);
void eng_sound_advance(uint64_t updates, uint32_t update_hz);
double eng_sound_cost_ms(void);
void eng_sound_undo(void);      /* the samples the steps ahead loaded, and the tracks they opened */

/* the music player (music.c): its decoder thread, and its track mixed into the sound */
void eng_music_init(void);              /* before the game's init */
void eng_music_start(uint32_t rate);    /* with the sound, at its rate, before any mix */
void eng_music_stop(void);
void eng_music_service(void);
void eng_music_mix(double *lr, int n);
void eng_music_headless_fill(void);
void eng_music_undo(void);

/* an inspection (inspect.c): the sound's part, taken from the audio thread without waiting (sound.c); the music
   player's (music.c); the drawing pipeline's objects a picture uses (draw.c); the saves' limit (files.c) */
void eng_sound_inspect_ask(void);
int eng_sound_inspect_ready(void);
void eng_sound_inspect_write(FILE *f);
void eng_music_inspect_take(void);      /* the mix's thread, into the copy eng_music_inspect_write writes */
void eng_music_inspect_write(FILE *f);
void eng_draw_inspect(FILE *f, const uint32_t *lists, uint32_t nlists, const uint32_t *images, uint32_t nimages);
uint32_t eng_files_limit(void);

/* a file of the game's package as stdio, for the decoders (files.c); NULL if none */
FILE *eng_asset_file(const char *path);

#endif
