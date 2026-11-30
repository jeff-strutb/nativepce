/*
 * The record run as it is (tests/modules): the System Card's own C for the PSG player, the font and the drawing
 * routines (cards/super-3.0-j/src), given a small machine of its own to run on, and what it asked of the hardware read
 * back in meaning. Test code only: never part of the engine or a module.
 *
 * The machine is what the record's C names and no more: its rd8 and wr8 on logical addresses through eight banks
 * (I/O, the card's RAM, the card's image, a test program's own banks), its emulated stack, and of the hardware only
 * what these routines write: the PSG's registers, read into what each voice was asked (meaning.h); the timer's count;
 * the video controller's address and data ports and its video memory, for the drawing routines. The card's image
 * supplies its ROM: its tables, its built-in waves and envelopes, its font.
 */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "card.h"
#include "card_access.h"
#include "syscard.h"
#include "meaning.h"
#include "record.h"

Cpu cpu;

static const uint8_t *image;            /* the card, 32 banks */
static uint8_t ram[0x2000];             /* bank $F8, the card's RAM at $2000 */
static uint8_t game[4][0x2000];         /* banks $80-$83: a test program's own data */
static uint8_t mpr[8];
static jmp_buf *escape;
static uint16_t last_ram_read;          /* the last byte of the card's RAM read: which track a period write is of */
static unsigned long reads_left;

/* ---- the PSG, read into meaning ---- */

static struct {
    uint8_t select, main_balance, lfo_freq, lfo_control;
    struct { uint8_t control, freq_lo, freq_hi, balance, noise, wave[32], index; uint8_t on_before; } v[6];
    psg_meaning m;
} psg;

static void psg_voice_update(int n)
{
    voice_meaning *vm = &psg.m.voice[n];
    uint8_t c = psg.v[n].control;
    uint8_t on = (c & 0x80) && !(c & 0x40);

    if (on && !vm->on)
        vm->ons++;
    vm->on = on;
    vm->level = (uint8_t)(c & 0x1F);
    vm->left = (uint8_t)(psg.v[n].balance >> 4);
    vm->right = (uint8_t)(psg.v[n].balance & 0x0F);
    vm->period = (uint16_t)(((psg.v[n].freq_hi & 0x0F) << 8) | psg.v[n].freq_lo);
    vm->noise = (uint8_t)(psg.v[n].noise >> 7);
    vm->rate = (uint8_t)(psg.v[n].noise & 0x1F);
}

static void psg_write(uint8_t reg, uint8_t value)
{
    int n = psg.select;

    switch (reg) {
    case 0: psg.select = (uint8_t)(value & 0x07); return;
    case 1: psg.main_balance = value; break;
    case 8: psg.lfo_freq = value; break;
    case 9: psg.lfo_control = value; break;
    default:
        if (n > 5)
            return;
        switch (reg) {
        case 2: psg.v[n].freq_lo = value; break;
        case 3: {
            /* the period's high byte, just read from a track's freq_hi column: that track's note, for the check */
            uint16_t base = last_ram_read >= 0x248B ? 0x248B : 0x22EE;

            psg.v[n].freq_hi = (uint8_t)(value & 0x0F);
            psg.m.voice[n].note = (uint16_t)(ram[(base + 0x12 + n) & 0x1FFF] | (ram[(base + 0x18 + n) & 0x1FFF] << 8));
            break;
        }
        case 4:
            psg.v[n].control = value;
            if ((value & 0xC0) == 0x40)
                psg.v[n].index = 0;     /* off and direct: the step counter reset (hardware-rules P-3) */
            break;
        case 5: psg.v[n].balance = value; break;
        case 6:
            if ((psg.v[n].control & 0xC0) == 0) {   /* off, not direct: written at the counter (P-3) */
                psg.v[n].wave[psg.v[n].index] = (uint8_t)(value & 0x1F);
                psg.v[n].index = (uint8_t)((psg.v[n].index + 1) & 31);
                if (psg.v[n].index == 0) {
                    memcpy(psg.m.voice[n].wave, psg.v[n].wave, 32);
                    psg.m.voice[n].waves++;
                }
            }
            break;
        case 7: psg.v[n].noise = value; break;
        default: return;
        }
        psg_voice_update(n);
        return;
    }
    psg.m.left = (uint8_t)(psg.main_balance >> 4);
    psg.m.right = (uint8_t)(psg.main_balance & 0x0F);
    psg.m.lfo_depth = (uint8_t)(psg.lfo_control & 0x03);
    psg.m.lfo_hold = (uint8_t)(psg.lfo_control >> 7);
    psg.m.lfo_rate = psg.lfo_freq;
}

/* ---- the timer ---- */

static uint8_t timer_count, timer_control;

/* ---- the video controller: its ports and its memory, as these routines drive them ---- */

static uint16_t vram[0x8000];
static struct { uint8_t reg, lo; uint16_t mawr, marr, latch, step; } vdc = { 0, 0, 0, 0, 0, 1 };

static void vdc_write(uint8_t port, uint8_t value)
{
    if (port == 0) {
        vdc.reg = (uint8_t)(value & 0x1F);
        return;
    }
    if (port == 2) {
        vdc.lo = value;
        return;
    }
    if (port != 3)
        return;
    {
        uint16_t word = (uint16_t)(vdc.lo | (value << 8));

        switch (vdc.reg) {
        case 0: vdc.mawr = word; break;
        case 1: vdc.marr = word; vdc.latch = vram[vdc.marr & 0x7FFF]; break;
        case 2:
            vram[vdc.mawr & 0x7FFF] = word;
            vdc.mawr = (uint16_t)(vdc.mawr + vdc.step);
            break;
        default: break;
        }
    }
}

static uint8_t vdc_read(uint8_t port)
{
    if (port == 2)
        return (uint8_t)vdc.latch;
    if (port == 3) {
        uint8_t hi = (uint8_t)(vdc.latch >> 8);

        if (vdc.reg == 2) {
            vdc.marr = (uint16_t)(vdc.marr + vdc.step);
            vdc.latch = vram[vdc.marr & 0x7FFF];
        }
        return hi;
    }
    return 0;
}

/* ---- the machine the record's C names ---- */

static void fail(const char *what, unsigned value)
{
    if (escape)
        longjmp(*escape, 1);
    fprintf(stderr, "record: %s %04X\n", what, value);
    exit(2);
}

uint8_t rd8(uint16_t addr)
{
    uint8_t bank = mpr[addr >> 13];
    uint16_t off = (uint16_t)(addr & 0x1FFF);

    if (reads_left && --reads_left == 0)
        fail("read past the limit at", addr);
    if (bank == 0xFF) {
        if (off < 0x400)
            return vdc_read((uint8_t)(off & 3));
        return 0;
    }
    if (bank == 0xF8) {
        last_ram_read = addr;
        return ram[off];
    }
    if (bank < 0x20)
        return image[bank * 0x2000 + off];
    if (bank >= 0x80 && bank < 0x84)
        return game[bank - 0x80][off];
    return 0xFF;
}

void wr8(uint16_t addr, uint8_t value)
{
    uint8_t bank = mpr[addr >> 13];
    uint16_t off = (uint16_t)(addr & 0x1FFF);

    if (bank == 0xFF) {
        if (off < 0x400)
            vdc_write((uint8_t)(off & 3), value);
        else if (off >= 0x800 && off < 0xC00)
            psg_write((uint8_t)(off & 0x0F), value);
        else if (off >= 0xC00 && off < 0x1000)
            (off & 1) ? (void)(timer_control = value) : (void)(timer_count = (uint8_t)(value & 0x7F));
        return;
    }
    if (bank == 0xF8)
        ram[off] = value;
    else if (bank >= 0x80 && bank < 0x84)
        game[bank - 0x80][off] = value;
}

void st0(uint8_t value) { vdc_write(0, value); }
void st1(uint8_t value) { vdc_write(2, value); }
void st2(uint8_t value) { vdc_write(3, value); }

uint8_t tma(uint8_t mpr_bit)
{
    for (int i = 0; i < 8; i++)
        if (mpr_bit & (1 << i))
            return mpr[i];
    return 0;
}

void tam(uint8_t mpr_bits, uint8_t bank)
{
    for (int i = 0; i < 8; i++)
        if (mpr_bits & (1 << i))
            mpr[i] = bank;
}

void call_orig(uint16_t ret, uint16_t addr) { (void)ret; fail("a call into code the card does not hold:", addr); }
void call_original_at(uint16_t from, uint16_t addr) { (void)from; fail("a jump into code the card does not hold:", addr); }
void call_return_point(void) {}
void cli(void) {}
void csl(void) {}
void csh(void) {}

/* The jump table's entry for ex_getfnt is a JMP to it (vectors.c); ex_imode sets how far the VRAM address moves. */
CardExit vec_ex_getfnt(void)
{
    return ex_getfnt();
}

CardExit vec_ex_imode(uint8_t mode)
{
    static const uint16_t steps[4] = { 1, 32, 64, 128 };
    CardExit e = { 0 };

    vdc.step = steps[mode & 3];
    return e;
}

void rec_init(const uint8_t *card_image)
{
    image = card_image;
    memset(ram, 0, sizeof ram);
    memset(&psg, 0, sizeof psg);
    memset(vram, 0, sizeof vram);
    memset(&cpu, 0, sizeof cpu);
    cpu.s = 0xFF;
    timer_count = timer_control = 0;
    mpr[0] = 0xFF;
    mpr[1] = 0xF8;
    mpr[2] = 0x80;
    mpr[3] = 0x81;
    mpr[4] = 0x82;
    mpr[5] = 0x83;
    mpr[6] = 0x02;
    mpr[7] = 0x00;
}

/* A test program's data at $8000-$BFFF (banks $82 and $83). */
void rec_game(const uint8_t *bytes, uint32_t size)
{
    memset(game, 0, sizeof game);
    memcpy(&game[2][0], bytes, size > 0x4000 ? 0x4000 : size);
}

enum { AL, AH, BL, BH, CL, CH, DL, DH };

static void arg(int which, uint8_t value)
{
    wr8((uint16_t)(0x20F8 + which), value);
}

/* ---- the PSG player, through its entries ---- */

void rec_songs_reset(uint8_t setup)
{
    (void)psg_init(setup);
}

void rec_songs_banks(void)
{
    arg(AL, 0x82);
    arg(AH, 0x83);
    (void)psg_bank();
}

static void pair(CardExit (*entry)(void), uint16_t value)
{
    arg(AL, (uint8_t)value);
    arg(AH, (uint8_t)(value >> 8));
    (void)entry();
}

void rec_songs_tables(uint16_t songs, uint16_t waves, uint16_t envelopes, uint16_t fm, uint16_t pe, uint16_t pc)
{
    pair(psg_track, songs);
    pair(psg_wave, waves);
    pair(psg_env, envelopes);
    pair(psg_fm, fm);
    pair(psg_pe, pe);
    pair(psg_pc, pc);
}

void rec_songs_on(uint8_t by_picture) { arg(AL, by_picture); (void)psg_on(); }
void rec_songs_off(void) { (void)psg_off(); }
void rec_songs_play(uint8_t song, uint8_t wave) { arg(AH, wave); (void)psg_play(song); }
uint8_t rec_songs_playing(uint8_t track) { return track == 0 ? psg_mstat().a : psg_sstat().a; }
void rec_songs_stop(uint8_t track, uint8_t voices) { (void)(track == 0 ? psg_mstop(voices) : psg_sstop(voices)); }
void rec_songs_stop_all(void) { (void)psg_astop(); }
void rec_songs_pause(uint8_t voices) { (void)psg_mvoff(voices); }
void rec_songs_resume(uint8_t which) { (void)psg_cont(which); }
void rec_songs_fade(uint8_t step) { (void)psg_fdout(step); }
void rec_songs_divider(uint8_t steps) { (void)psg_dcnt(steps); }
void rec_songs_tempo(uint8_t tempo) { (void)psg_tempo(tempo); }

/* A step as the interrupt ran it: run_bank2_tasks, when the player runs (CardPsgState's bit 7 clear). A step that would
 * hang the console (a read with no end) or leave the card's code is reported, not run on: 1 then. */
int rec_songs_step(void)
{
    jmp_buf here;
    int bad;

    if (rd8(0x20E7) & 0x80)
        return 0;
    escape = &here;
    reads_left = 4000000;
    bad = setjmp(here);
    if (!bad)
        (void)run_bank2_tasks();
    escape = 0;
    reads_left = 0;
    return bad;
}

uint8_t rec_timer_count(void) { return timer_count; }
uint8_t rec_ram(uint16_t addr) { return rd8(addr); }

void rec_psg(psg_meaning *out, int clear_counts)
{
    *out = psg.m;
    if (clear_counts)
        for (int v = 0; v < 6; v++)
            psg.m.voice[v].waves = psg.m.voice[v].ons = 0;
}


/* ---- the font ---- */

/* sjis_to_font_index: a code's glyph number in the card's font, or -1 when refused */
int32_t rec_font_index(uint16_t code)
{
    FontIndex i;

    arg(AL, (uint8_t)code);
    arg(AH, (uint8_t)(code >> 8));
    i = sjis_to_font_index();
    if (!i.found)
        return -1;
    return rd8(0x20F8) | (rd8(0x20F9) << 8);
}

/* ex_getfnt of a code at 16 or 12 dots, into out; 0 when the card refuses the code. */
int rec_font(uint16_t code, int twelve, uint8_t out[32])
{
    CardExit e;

    arg(AL, (uint8_t)code);
    arg(AH, (uint8_t)(code >> 8));
    arg(BL, 0x00);
    arg(BH, 0x30);              /* the buffer at $3000, in the card's RAM */
    arg(DH, twelve ? 1 : 0);
    memset(&ram[0x1000], 0xA5, 32);
    e = ex_getfnt();
    if (e.a != 0)
        return 0;
    memcpy(out, &ram[0x1000], 32);
    return 1;
}

/* ---- the drawing routines ---- */

#define GRP_BASE 0x1000         /* where the bitmap is in video memory */
#define GRP_STACK 0x3800        /* the flood fill's stack, in the card's RAM */

void rec_canvas_start(void)
{
    tam(0x40, 3);               /* bank 3 at 0xC000, as grp_bios maps it: the routines and their tables */
    arg(AL, (uint8_t)GRP_BASE);
    arg(AH, (uint8_t)(GRP_BASE >> 8));
    arg(BL, (uint8_t)GRP_STACK);
    arg(BH, (uint8_t)(GRP_STACK >> 8));
    grp_set_base();
    (void)vec_ex_imode(0);
}

static void corners(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
    arg(AL, y0);
    arg(AH, x0);
    arg(BL, y1);
    arg(BH, x1);
}

void rec_canvas_clear(void) { (void)grp_clear(); }
void rec_canvas_forget(void) { grp_forget_dot(); }
void rec_canvas_dot(uint8_t x, uint8_t y, uint8_t c) { corners(x, y, 0, 0); arg(DL, c); (void)grp_dot(); }
uint8_t rec_canvas_point(uint8_t x, uint8_t y) { corners(x, y, 0, 0); return grp_point().a; }
void rec_canvas_line(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t c)
{
    corners(x0, y0, x1, y1);
    arg(DL, c);
    (void)grp_line();
}
void rec_canvas_box(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t c)
{
    corners(x0, y0, x1, y1);
    arg(DL, c);
    (void)grp_box();
}
void rec_canvas_fill_box(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t c)
{
    corners(x0, y0, x1, y1);
    arg(DL, c);
    (void)grp_fill_box();
}

/* A flood fill; 1 when the card would have left its code (a span on row 0: its RTS returns through the span's ends). */
int rec_canvas_paint(uint8_t x, uint8_t y, uint8_t c)
{
    jmp_buf here;
    int bad;

    corners(x, y, 0, 0);
    arg(DL, c);
    escape = &here;
    bad = setjmp(here);
    if (!bad)
        (void)grp_paint();
    escape = 0;
    cpu.s = 0xFF;
    return bad;
}

void rec_canvas_paint_border(uint8_t x, uint8_t y, uint8_t c, uint16_t borders)
{
    corners(x, y, (uint8_t)(borders >> 8), (uint8_t)borders);
    arg(BL, (uint8_t)borders);
    arg(BH, (uint8_t)(borders >> 8));
    arg(DL, c);
    (void)grp_paint_border();
}

/* A character (a code the font refuses draws nothing): mode bits 0-1 the 12-dot font, bit 2 the glyph from `glyph` (else the font's, by `code`). */
void rec_canvas_char(uint8_t x, uint8_t y, uint8_t mode, uint16_t code, const uint8_t glyph[32], uint8_t flags_bg,
                    uint8_t fg, int dots, uint8_t across, uint8_t down)
{
    arg(AL, mode);
    grp_set_mode();
    if (mode & 4) {
        memcpy(&ram[0x1100], glyph, 32);
        code = 0x3100;
    }
    corners(x, y, 0, 0);
    arg(BL, (uint8_t)code);
    arg(BH, (uint8_t)(code >> 8));
    arg(CL, flags_bg);
    arg(CH, (uint8_t)((down << 4) | (across & 0x0F)));
    arg(DL, fg);
    (void)(dots ? grp_char_dots() : grp_char());
}

void rec_canvas_map(uint8_t x, uint8_t y, uint8_t map_x, uint8_t map_y, uint8_t w, uint8_t h, uint8_t palette,
                    uint8_t map_width_bits)
{
    wr8(0x2242, (uint8_t)(map_width_bits << 4));    /* CardVdcMwr: the map's width setting */
    corners(x, y, map_x, map_y);
    arg(CL, h);
    arg(CH, w);
    arg(DL, palette);
    (void)grp_map_fill();
    (void)vec_ex_imode(0);
}

const uint16_t *rec_vram(void) { return vram; }
uint16_t rec_canvas_base(void) { return GRP_BASE; }
