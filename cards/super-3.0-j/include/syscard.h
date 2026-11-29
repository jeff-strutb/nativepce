/*
 * The System Card's BIOS, as typed functions: the one header a caller includes. Names are
 * Hudson's where public notes give them, not yet confirmed from anything but the code.
 */
#ifndef SYSCARD_H
#define SYSCARD_H

#include <stdbool.h>
#include <stdint.h>

/* What ex_memopen found: the Super System Card's RAM, and its first bank. */
typedef struct {
    bool present;
    uint8_t bank;
    uint8_t last_read;  /* the signature byte a failed check last read */
    uint8_t expected;   /* what it was compared with */
} MemOpen;

/* What ad_stat reads from the ADPCM hardware. */
typedef struct {
    uint8_t busy;
    uint8_t playing;
} AdStat;

/* What cd_subrd read: a subcode byte, if one was waiting. */
typedef struct {
    bool ready;
    uint8_t status;
    uint8_t byte;
} CdSubcodeRead;

/* What cd_pcmrd latched: the sample's two bytes, and whether the port has more. */
typedef struct {
    uint8_t low;
    uint8_t high;
    uint8_t more;
} CdPcmRead;
























/*
 * What a routine leaves in the registers and flags, for its exit shim: each register or flag it sets has its
 * set_ flag, and one that is not set is left as the caller had it. nz is the value N and Z come from.
 */
typedef struct {
    uint8_t a, x, y, nz;
    bool c, v;
    bool n, z;      /* N and Z on their own, for what a TSB, TRB or TST leaves: from the byte, not from a result */
    bool set_a, set_x, set_y, set_nz, set_c, set_v, set_n, set_z;
} CardExit;

/* The CD calls the game makes keep the registers and flags they leave, as a CardExit; A is the call's answer. */
typedef CardExit CdPlay;
typedef CardExit CdRead;
typedef CardExit CdSearch;
typedef CardExit CdStat;
typedef CardExit CdPause;
typedef CardExit CdSeek;
typedef CardExit AdTrans;


/* What checking the backup memory's header found, and what it leaves in the registers. */
typedef struct {
    bool formatted;
    CardExit exit;
} BackupCheck;

/* How a backup call ended, and the values its exit shows. */
typedef enum {
    BM_ENDED_NOT_FORMATTED,
    BM_ENDED_NOT_FOUND,     /* no such file, no room for its header, or a wrong password */
    BM_ENDED_NO_ROOM,       /* a write that would run past the memory's end */
    BM_ENDED_PAST_END,      /* a read starting at or past the file's end */
    BM_ENDED_DONE
} BackupEnding;

typedef struct {
    BackupEnding ending;
    uint8_t result;         /* what A gives: 0 done, 1 not found, no room or a wrong password, 2 bad checksum, $FF not formatted */
    CardExit exit;          /* X, Y, C and V as the call leaves them (A and N, Z come from result) */
} BackupAccess;

typedef BackupAccess BackupFree;
typedef BackupAccess BackupFormat;
typedef BackupAccess BackupFiles;

uint8_t bm_open(uint8_t a);
uint8_t bm_close(uint8_t a);
BackupCheck bm_open_formatted(uint8_t a);
uint8_t bm_count_down(void);
CardExit bm_find_file(void);
CardExit bm_sum_file(void);
CardExit bm_place_span(void);
CardExit bm_move_direction(void);
CardExit bm_move(void);
CardExit bm_copy_out(void);
CardExit bm_copy_in(void);
CardExit bm_new_file(void);
BackupAccess bm_read(uint8_t a);
BackupAccess bm_write(uint8_t a);
BackupAccess bm_delete(uint8_t a);
BackupAccess bm_free(uint8_t a);
BackupAccess bm_format(uint8_t a);
BackupAccess bm_files(uint8_t a);
uint8_t bm_files_result(BackupFiles files);
void bm_files_exit_shim(BackupFiles files);



CardExit set_screen_rows(void);
CardExit ex_scrmod(uint8_t mode, uint8_t columns, uint8_t rows);
CardExit ex_scrmod_fallback(void);
CardExit ex_satclr(void);


CardExit ex_sprput(uint8_t y);
CardExit sat_put_sprite(uint8_t y);

/* A byte from ex_rnd, and the bit its last shift carried out. */
typedef struct {
    uint8_t value;
    bool carry;
} RandomByte;

RandomByte ex_rnd(uint8_t flags);

/* The card's version, as ex_getver gives it. */
typedef struct {
    uint8_t major;
    uint8_t minor;
} CardVersion;

/* How ad_play ended. */
typedef enum {
    AD_PLAY_BUSY,       /* ADPCM was already playing: nothing done */
    AD_PLAY_BAD_RATE,   /* a rate of $10 or more: nothing played */
    AD_PLAY_AGAIN,      /* played from what is already latched */
    AD_PLAY_STARTED     /* latched _BX and _AX, then played */
} AdPlayHow;

typedef struct {
    AdPlayHow how;
    CardExit exit;
} AdPlay;

CardVersion ex_getver(void);
uint8_t map_boot_ram(void);
uint8_t map_five_banks(uint8_t first);
CardExit init_card_vectors(uint8_t x, uint8_t y);
CdSubcodeRead reset_cd_unit(void);
void cd_subrd_exit_shim(CdSubcodeRead read);

CardExit clear_vram(void);
CardExit load_font(void);
CardExit boot_display(void);


CardExit text_cursor(uint8_t column, uint8_t row);
CardExit print_text(void);
CardExit print_load_error(void);
CardExit psg_bios(uint8_t x, uint8_t y);
CardExit print_text_run(uint8_t y);

/* What the start screen ended with: run (with the drive's test) or select, and any wait. */
enum { START_RUN = 0, START_SELECT = 1 };


CardExit start_screen(void);
uint8_t ad_reset(void);
AdPlay ad_play(void);
CardExit ad_read(void);
CardExit ad_read_to_banks(uint8_t mode);
CardExit ad_write(void);


CardExit ad_trans_begin(void);
CardExit aim_bx_at_vram_port(void);
uint8_t ad_read_byte(void);
uint8_t write_vram_word_pending(void);

/* The registers and flags a math routine is entered with, or leaves. */
typedef struct {
    uint8_t a, x, y, flags;
} MathRegs;

MathRegs mul_s8(MathRegs r);
MathRegs mul_u16(MathRegs r);
MathRegs mul_s16(MathRegs r);
MathRegs div_u8(MathRegs r);
MathRegs div_u16_core(MathRegs r);
MathRegs div_u16(MathRegs r);
MathRegs div_s16(MathRegs r);
MathRegs sqrt_byte(MathRegs r);
MathRegs sqrt_u16(MathRegs r);
MathRegs sin_byte(MathRegs r);
MathRegs cos_byte(MathRegs r);
MathRegs atan_byte(MathRegs r);
MathRegs ma_mul8s(MathRegs r);
MathRegs ma_mul16s(MathRegs r);
MathRegs ma_mul16u(MathRegs r);
MathRegs ma_div8u(MathRegs r);
MathRegs ma_div16s(MathRegs r);
MathRegs ma_div16u(MathRegs r);
MathRegs ma_sqrt(MathRegs r);
MathRegs ma_cos(MathRegs r);
MathRegs ma_sin(MathRegs r);
MathRegs ma_atni(MathRegs r);

/* ma_mul8u's result: the product, and the A and flags it pulled back (the product's low byte, the flags as pushed). */
typedef struct {
    uint16_t product;
    uint8_t a;
    uint8_t flags;
} MaMul8u;

/*
 * The exits of ad_play, ad_stat and ad_stop: the registers and flags each leaves, for its abi_
 * wrapper and for a caller's wrapper whose routine ends in it. They touch the CPU, so only abi_
 * wrappers call them.
 */
void ad_play_exit_shim(AdPlay play);
void ad_stat_exit_shim(AdStat stat);
void ad_stop_exit_shim(uint8_t control);
void cd_play_exit_shim(CdPlay play);
void cd_read_exit_shim(CdRead read);
void cd_fade_exit_shim(uint8_t nibble);
void ma_mul8u_exit_shim(MaMul8u result);
void bm_read_exit_shim(BackupAccess read);
void bm_write_exit_shim(BackupAccess write);

/* The A each leaves, which the game's callers branch on: the BIOS's status, 0 for success. */
uint8_t cd_play_result(CdPlay play);
uint8_t cd_read_result(CdRead read);
uint8_t bm_read_result(BackupAccess read);
uint8_t bm_write_result(BackupAccess write);
void bm_delete_exit_shim(BackupAccess removal);
uint8_t bm_delete_result(BackupAccess removal);
void bm_free_exit_shim(BackupFree free_space);
uint8_t bm_free_result(BackupFree free_space);
void bm_format_exit_shim(BackupFormat format);
uint8_t bm_format_result(BackupFormat format);
void cd_pause_exit_shim(CdPause pause);
void cd_seek_exit_shim(CdSeek seek);
uint8_t cd_seek_result(CdSeek seek);
uint8_t cd_pause_result(CdPause pause);
void cd_search_exit_shim(CdSearch search);
uint8_t cd_search_result(CdSearch search);
void cd_stat_exit_shim(CdStat stat);
uint8_t cd_stat_result(CdStat stat);
AdStat ad_stat(void);
uint8_t ad_latch_read_address(void);
uint8_t ad_latch_length(void);

/* A byte converted between binary and BCD, and whether it could be. */
typedef struct {
    bool converted;
    uint8_t value;      /* the converted byte, or the one given */
    uint8_t tens;       /* ex_bcdbin: the high digit, or ten times it once it was checked */
} BcdConvert;

BcdConvert ex_bcdbin(uint8_t bcd, uint8_t x);
BcdConvert ex_binbcd(uint8_t value, uint8_t x);


void lba_load_term(uint8_t value);
CardExit lba_double_term(void);
CardExit lba_add_term(void);
CardExit lba_double_and_add(void);
CardExit msf_to_lba(uint8_t x);


CardExit cd_base(uint8_t a, uint8_t x);


CardExit ex_imode(uint8_t mode);
CardExit ex_vmode(void);
CardExit ex_hmode(void);
CardExit ex_vsync(void);
CardExit ex_rcron(void);
CardExit ex_rcroff(void);
CardExit ex_irqon(void);
CardExit ex_irqoff(void);
void ex_bgon(void);
void ex_bgoff(void);
void ex_spron(void);
void ex_sproff(void);
void ex_dspon(void);
void ex_dspoff(void);
CardExit ex_dmamod(uint8_t mode);
CardExit ex_sprdma(void);
CardExit ex_setrcr(uint8_t a, uint8_t x);
CardExit ex_setred(uint8_t a, uint8_t x);
CardExit ex_setwrt(uint8_t a, uint8_t x);
CardExit ex_setdma(void);

/* What sjis_to_font_index leaves: whether it found the glyph (C clear) and the registers and flags either way. */
typedef struct {
    bool found;
    CardExit exit;
} FontIndex;

FontIndex sjis_to_font_index(void);
CardExit put_font_byte(uint8_t byte);
CardExit expand_12dot_glyph(void);
CardExit ex_getfnt(void);


CardExit ex_colorcmd(uint8_t x, uint8_t y);


AdTrans ad_trans(uint8_t a, uint8_t x);
void ad_trans_exit_shim(AdTrans trans);
uint8_t ad_trans_result(AdTrans trans);
/* What one step of continuous ADPCM play did to its counts. */
typedef struct {
    uint32_t left_before;  /* the sectors left, before the step */
    uint8_t step;
} CplayStep;

/* How ad_cplay ended. */
typedef enum { AD_CPLAY_BUSY, AD_CPLAY_BAD_RATE, AD_CPLAY_TRANSFER_FAILED, AD_CPLAY_STARTED } AdCplayHow;

typedef CardExit AdCplay;

CardExit cplay_advance(void);
AdCplay ad_cplay(uint8_t a, uint8_t x);
uint8_t ad_cplay_result(AdCplay play);
void ad_cplay_exit_shim(AdCplay play);
void ad_set_address(uint8_t low, uint8_t high);
uint8_t ad_latch_read_address(void);
uint8_t ad_latch_write_address(void);
uint8_t ad_latch_length(void);
uint8_t ad_read_byte(void);
CardExit add_cd_base(void);
uint8_t write_vram_word_pending(void);
CdRead cd_read(uint8_t a, uint8_t x);
CdSeek cd_seek(uint8_t a, uint8_t x);
uint8_t cd_seek_result(CdSeek seek);
void cd_seek_exit_shim(CdSeek seek);
CardExit cd_read_to_memory(void);
CardExit cd_read_to_vram_fast(void);
CardExit cd_read_to_vram_slow(void);
CardExit cd_bytes_to_sectors(void);
CardExit disc_end_minus_one_frame(uint8_t a);
CdPlay cd_play(uint8_t a, uint8_t x);
CardExit cd_subq(uint8_t a, uint8_t x);
CardExit cd_dinfo(uint8_t a, uint8_t x);
CardExit cd_contnts(uint8_t a, uint8_t x);
CdPause cd_pause(uint8_t x);
CdSearch cd_search(uint8_t a, uint8_t x);
void clear_cd_command(uint8_t x);
void clear_cd_result(uint8_t x);
void save_card_args(uint8_t a, uint8_t x);
void restore_card_args(uint8_t a, uint8_t x);
uint8_t copy_args_to_command(uint8_t from, uint8_t to);
CardExit cd_drop_extra_data(void);
CardExit cd_test_unit(uint8_t x);
CardExit cd_read_data_in(void);
CardExit cd_request_sense(uint8_t x);
CardExit cd_retry_after_error(uint8_t error, uint8_t x);
CdStat cd_stat(uint8_t what, uint8_t x);
CardExit cd_send_command(void);
CardExit cd_read_status(void);
CardExit cd_finish_command(void);
uint8_t cd_ack_pulse(void);
uint8_t cd_ack_on(void);
uint8_t cd_ack_off(void);
CardExit cd_reset(void);
CdSubcodeRead cd_subrd(void);
CdPcmRead cd_pcmrd(uint8_t latch);
MaMul8u ma_mul8u(uint8_t a, uint8_t flags);
uint8_t cd_fade(uint8_t type);
uint8_t ad_stop(void);
AdStat ad_stat(void);
CardExit ex_scrsiz(uint8_t size);
void ex_scrsiz_exit_shim(CardExit e);
CardExit ex_dotmod(uint8_t mode);
MemOpen ex_memopen(void);

uint8_t cd_ack_on(void);
uint8_t cd_ack_off(void);

CardExit ad_trans_select(void);
CardExit ad_trans_command(void);
CardExit ad_trans_start_dma(void);
CardExit ad_trans_finish(void);
CardExit ad_trans_step(void);

/* What ex_setvec leaves: the flags it pulled, and X unless the vector was the soft reset's. */
typedef struct {
    uint8_t flags;
    bool sets_x;
    uint8_t x;
} SetVec;

SetVec ex_setvec(uint8_t which, uint8_t low, uint8_t high, uint8_t flags);


/* The jump table's entries (vectors.c): the game calls these, each a tail call. */
CardExit vec_cd_base(uint8_t a, uint8_t x);
CdRead vec_cd_read(uint8_t a, uint8_t x);
CdPlay vec_cd_play(uint8_t a, uint8_t x);
CdSearch vec_cd_search(uint8_t a, uint8_t x);
CdPause vec_cd_pause(uint8_t x);
CdStat vec_cd_stat(uint8_t what, uint8_t x);
uint8_t vec_cd_fade(uint8_t type);
AdTrans vec_ad_trans(uint8_t a, uint8_t x);
CardExit vec_ad_read(void);
AdPlay vec_ad_play(void);
AdCplay vec_ad_cplay(uint8_t a, uint8_t x);
uint8_t vec_ad_stop(void);
AdStat vec_ad_stat(void);
BackupAccess vec_bm_free(uint8_t a);
BackupAccess vec_bm_read(uint8_t a);
BackupAccess vec_bm_write(uint8_t a);
BackupAccess vec_bm_delete(uint8_t a);
CardVersion vec_ex_getver(void);
SetVec vec_ex_setvec(uint8_t which, uint8_t low, uint8_t high, uint8_t flags);
CardExit vec_ex_getfnt(void);
CardExit vec_ex_scrsiz(uint8_t size);
CardExit vec_ex_dotmod(uint8_t mode);
CardExit vec_ex_scrmod(uint8_t mode, uint8_t columns, uint8_t rows);
CardExit vec_ex_satclr(void);
MaMul8u vec_ma_mul8u(uint8_t a, uint8_t flags);
MemOpen vec_ex_memopen(void);

CardExit ex_joysns(void);
CardExit vec_ex_joysns(void);
void ex_joysns_exit_shim(CardExit e);

CardExit init_card_hardware(void);
CardExit card_boot_init(uint8_t a, uint8_t x, uint8_t y);

CardExit check_boot_disc(uint8_t entry_a, uint8_t entry_x, uint8_t entry_y);

void ad_stop_clear(void);
CardExit ad_play_latch(void);
uint8_t cd_subrd_read(void);

void jump_user_irq2(uint8_t a, uint8_t x, uint8_t y);
void jump_user_hsync(uint8_t a, uint8_t x, uint8_t y);
void jump_user_vsync(uint8_t a, uint8_t x, uint8_t y);
void jump_user_irq1(uint8_t a, uint8_t x, uint8_t y);
CardExit cd_interrupt(uint8_t x, uint8_t y);
void card_irq2(uint8_t a, uint8_t x, uint8_t y);
void card_irq1(uint8_t a, uint8_t x, uint8_t y);

CardExit cd_send_command_start(void);

CardExit run_bank2_tasks(void);

CardExit psg_sub_fade_tick(void);

CardExit psg_sub_wave_offset(uint8_t number);
CardExit psg_sub_write_channels(void);

CardExit psg_sub_slide_channel(void);

CardExit psg_sub_percussion(void);

CardExit psg_sub_pitch_effects(void);
CardExit psg_sub_scale_amount(uint8_t x);
CardExit psg_sub_add_pitch(uint8_t x);

CardExit psg_sub_volume_envelope(void);

CardExit psg_sub_start_song(void);

CardExit psg_main_fade_tick(void);

CardExit psg_main_wave_offset(uint8_t number);
CardExit psg_main_write_channels(void);

CardExit psg_main_slide_channel(void);
CardExit psg_main_percussion(void);
CardExit psg_main_add_pitch(uint8_t x);
CardExit psg_main_scale_amount(uint8_t x);
CardExit psg_main_pitch_effects(void);
CardExit psg_main_volume_envelope(void);

CardExit psg_main_start_song(void);

/* The PSG BIOS's 21 entries (bank 2, psg_bios.c), in Hudson's order. */
CardExit psg_on(void);
CardExit psg_off(void);
CardExit psg_init(uint8_t mode);
CardExit psg_bank(void);
CardExit psg_track(void);
CardExit psg_wave(void);
CardExit psg_env(void);
CardExit psg_fm(void);
CardExit psg_pe(void);
CardExit psg_pc(void);
CardExit psg_tempo(uint8_t number);
CardExit psg_play(uint8_t song);
CardExit psg_mstat(void);
CardExit psg_sstat(void);
CardExit psg_mstop(uint8_t mask);
CardExit psg_sstop(uint8_t mask);
CardExit psg_astop(void);
CardExit psg_mvoff(uint8_t mask);
CardExit psg_cont(uint8_t which);
CardExit psg_fdout(uint8_t step);
CardExit psg_dcnt(uint8_t divider);

/* The two tracks' steps, readers and commands (bank 2, psg_track.c). */
CardExit psg_sub_step(void);
CardExit psg_sub_read_track(uint8_t x);
CardExit psg_sub_note(uint8_t note, uint8_t y);
CardExit psg_sub_note_tone(uint8_t note, uint8_t y);
CardExit psg_sub_cmd_length_unit(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_octave(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_octave_up(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_octave_down(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_tie(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_volume(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_balance(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_quantize(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_volume_add(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_loop(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_loop_mark(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_repeat(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_repeat_end(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_wave(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_envelope(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_fm(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_fm_delay(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_effect_octave(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_pe(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_pe_delay(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_detune(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_sweep_step(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_sweep_time(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_jump(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_call(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_return(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_transpose(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_transpose_add(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_transpose_all(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_volume_slide(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_right_slide(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_left_slide(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_kind(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_fade(uint8_t command, uint8_t y);
CardExit psg_sub_cmd_end(uint8_t command, uint8_t y);
CardExit psg_sub_skip_byte(uint8_t y);
CardExit psg_sub_stack_top(uint8_t x);
CardExit psg_main_step(void);
CardExit psg_main_read_track(uint8_t x);
CardExit psg_main_note(uint8_t note, uint8_t y);
CardExit psg_main_note_tone(uint8_t note, uint8_t y);
CardExit psg_main_cmd_length_unit(uint8_t command, uint8_t y);
CardExit psg_main_cmd_octave(uint8_t command, uint8_t y);
CardExit psg_main_cmd_octave_up(uint8_t command, uint8_t y);
CardExit psg_main_cmd_octave_down(uint8_t command, uint8_t y);
CardExit psg_main_cmd_tie(uint8_t command, uint8_t y);
CardExit psg_main_cmd_tempo(uint8_t command, uint8_t y);
CardExit psg_main_cmd_volume(uint8_t command, uint8_t y);
CardExit psg_main_cmd_balance(uint8_t command, uint8_t y);
CardExit psg_main_cmd_quantize(uint8_t command, uint8_t y);
CardExit psg_main_cmd_volume_add(uint8_t command, uint8_t y);
CardExit psg_main_cmd_loop(uint8_t command, uint8_t y);
CardExit psg_main_cmd_loop_mark(uint8_t command, uint8_t y);
CardExit psg_main_cmd_repeat(uint8_t command, uint8_t y);
CardExit psg_main_cmd_repeat_end(uint8_t command, uint8_t y);
CardExit psg_main_cmd_wave(uint8_t command, uint8_t y);
CardExit psg_main_cmd_envelope(uint8_t command, uint8_t y);
CardExit psg_main_cmd_fm(uint8_t command, uint8_t y);
CardExit psg_main_cmd_fm_delay(uint8_t command, uint8_t y);
CardExit psg_main_cmd_effect_octave(uint8_t command, uint8_t y);
CardExit psg_main_cmd_pe(uint8_t command, uint8_t y);
CardExit psg_main_cmd_pe_delay(uint8_t command, uint8_t y);
CardExit psg_main_cmd_detune(uint8_t command, uint8_t y);
CardExit psg_main_cmd_sweep_step(uint8_t command, uint8_t y);
CardExit psg_main_cmd_sweep_time(uint8_t command, uint8_t y);
CardExit psg_main_cmd_jump(uint8_t command, uint8_t y);
CardExit psg_main_cmd_call(uint8_t command, uint8_t y);
CardExit psg_main_cmd_return(uint8_t command, uint8_t y);
CardExit psg_main_cmd_transpose(uint8_t command, uint8_t y);
CardExit psg_main_cmd_transpose_add(uint8_t command, uint8_t y);
CardExit psg_main_cmd_transpose_all(uint8_t command, uint8_t y);
CardExit psg_main_cmd_volume_slide(uint8_t command, uint8_t y);
CardExit psg_main_cmd_right_slide(uint8_t command, uint8_t y);
CardExit psg_main_cmd_left_slide(uint8_t command, uint8_t y);
CardExit psg_main_cmd_kind(uint8_t command, uint8_t y);
CardExit psg_main_cmd_fade(uint8_t command, uint8_t y);
CardExit psg_main_cmd_end(uint8_t command, uint8_t y);
CardExit psg_main_skip_byte(uint8_t y);
CardExit psg_main_stack_top(uint8_t x);

/* More of the jump table's entries (vectors.c), which the manager calls. */
BackupAccess vec_bm_files(uint8_t a);
BackupAccess vec_bm_format(uint8_t a);
CardExit vec_ex_vsync(void);
CardExit vec_ex_sprdma(void);
CardExit vec_ex_sprput(uint8_t y);
void vec_ex_dspon(void);
void vec_ex_dspoff(void);

/* The backup memory manager's screen (bank 3, bm_manager.c). */
void bm_pad_repeat(void);
void bm_draw_file_row(uint8_t row, uint8_t x);
void bm_draw_row_number(uint8_t row);
void bm_draw_texts(uint8_t number);
void bm_write_words(void);
void bm_decimal(uint8_t value);
void bm_clear_line(void);
void bm_screen_init(uint8_t x);
void bm_load_graphics(uint8_t x, uint8_t y);
void bm_upload_glyph(void);
void bm_count_files(void);
void bm_init_screen_state(void);
void bm_draw_menu_screen(void);
void bm_draw_format_screen(void);
void bm_draw_list_screen(void);
void bm_redraw_list(void);
void bm_draw_page(void);
void bm_fill_vram(uint8_t number);
void bm_move_cursor(void);
void bm_move_menu(void);
void bm_move_yes_no(void);
void bm_move_list(void);
void bm_move_none(void);
void bm_draw_cursors(void);
void bm_draw_cursor(uint8_t cursor);
void bm_act(void);
void bm_act_menu(void);
void bm_menu_list(void);
void bm_menu_format(void);
void bm_menu_exit(void);
void bm_act_format_ask(void);
void bm_act_list(void);
void bm_act_delete_ask(void);
void bm_act_formatted(void);
void bm_act_deleted(void);

/* The graphics routines (bank 3, graphics.c), their entry and its jump table entry. */
enum { GRP_FUNCTIONS = 17 };
CardExit vec_ex_imode(uint8_t mode);
CardExit grp_box(void);
CardExit grp_fill_box(void);
CardExit grp_fill_rows(void);
CardExit grp_line(void);
CardExit grp_vline(void);
CardExit grp_line_sloped(void);
CardExit grp_dot(void);
CardExit grp_dot_read(void);
CardExit grp_dot_cached(void);
CardExit grp_point(void);
CardExit grp_paint(void);
CardExit grp_paint_scan(uint8_t from, uint8_t last);
CardExit grp_paint_border(void);
CardExit grp_paint_border_scan(uint8_t from, uint8_t last);
CardExit grp_border_colors(void);
CardExit grp_clear(void);
CardExit grp_hline(uint8_t first, uint8_t last);
void grp_fill_tiles(uint8_t count);
CardExit grp_plot_mask(uint8_t mask);
CardExit grp_char_dots(void);
CardExit grp_char(void);
CardExit grp_char_plane(uint8_t mask);
CardExit grp_dot_address(void);
void grp_set_base(void);
void grp_forget_dot(void);
void grp_set_mode(void);
CardExit grp_map_fill(void);
void grp_get_base(void);
CardExit grp_order_columns(void);
CardExit grp_order_rows(void);
CardExit grp_load_glyph(void);
CardExit grp_show_text(void);
CardExit grp_bios(void);
CardExit vec_grp_bios(void);

/* The reset, cd_exec and the manager's loop (reset.c, bm_manager.c), and their jump table entries. */
void card_reset(uint8_t y);
void card_start_program17(void);
/* The CD player's start, at $4000 in bank 04 (player_main.c). */
void player_main(void);
void card_start_player(void);
void cd_exec(uint8_t x, uint8_t y);
void bm_manager(uint8_t x);
void vec_cd_boot(uint8_t y);
void vec_cd_exec(uint8_t x, uint8_t y);
CardExit vec_ex_satclr(void);

#endif
