/*
 * math_check.c: the System Card guide's math (docs/system-card.md 4.10, its "after", extracted by tests/kit/kit.py and
 * linked in) against the record's own math routines (cards/super-3.0-j/src/math.c and system.c), run as they are on a
 * flat machine of their own. Test code only.
 *
 * The machine: rd8 and wr8 on 64 KB, the MPRs ignored (the routines map bank 3 at $C000 for their tables, which the
 * card's image supplies there when given), the record's stack at $2100. Without the image the sine and arctangent
 * tables are held to their formulas instead of to the card's.
 *
 *   math_check [IMAGE]      prints each check; exits 1 on any difference
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "card.h"
#include "card_access.h"
#include "syscard.h"

Cpu cpu;
static uint8_t mem[0x10000];

uint8_t rd8(uint16_t addr) { return mem[addr]; }
void wr8(uint16_t addr, uint8_t value) { mem[addr] = value; }
uint8_t tma(uint8_t mpr_bit) { (void)mpr_bit; return 0; }
void tam(uint8_t mpr_bits, uint8_t bank) { (void)mpr_bits; (void)bank; }
void call_return_point(void) {}

/* the guide's */
uint16_t mul8u(uint8_t a, uint8_t b);
int16_t mul8s(int8_t a, int8_t b);
uint32_t mul16u(uint16_t a, uint16_t b);
int32_t mul16s(int16_t a, int16_t b);
void div8u(uint8_t a, uint8_t b, uint8_t *quotient, uint8_t *remainder);
void div16u(uint16_t a, uint16_t b, uint16_t *quotient, uint16_t *remainder);
void div16s(int16_t a, int16_t b, int16_t *quotient, int16_t *remainder);
uint8_t sqrt16(uint16_t n);
int sin256(uint8_t degrees);
int cos256(uint8_t degrees);
int atan64(uint8_t x);
int bin_to_bcd(uint8_t v);
int bcd_to_bin(uint8_t v);
extern uint8_t random_state[3];
uint8_t random_byte(void);

static int failed;
static void say(int ok, const char *what, long cases)
{
    printf("%s %s (%ld)\n", ok ? "ok  " : "FAIL", what, cases);
    if (!ok)
        failed = 1;
}

static void args(uint16_t a, uint16_t b)
{
    WR8(CZP->a.lo, (uint8_t)a);
    WR8(CZP->a.hi, (uint8_t)(a >> 8));
    WR8(CZP->b.lo, (uint8_t)b);
    WR8(CZP->b.hi, (uint8_t)(b >> 8));
    cpu.s = 0xFF;
}
static uint16_t cx(void) { return (uint16_t)(RD8(CZP->c.lo) | RD8(CZP->c.hi) << 8); }
static uint16_t dx(void) { return (uint16_t)(RD8(CZP->d.lo) | RD8(CZP->d.hi) << 8); }
static MathRegs regs(uint8_t a) { MathRegs r = { a, 0, 0, 0 }; return r; }

static uint32_t seed = 12345;
static uint16_t next16(void) { seed = seed * 1103515245u + 12345u; return (uint16_t)(seed >> 8); }

int main(int argc, char **argv)
{
    long n;
    int ok;

    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        static uint8_t image[262144];
        if (!f || fread(image, 1, sizeof image, f) != sizeof image) {
            fprintf(stderr, "math_check: cannot read %s\n", argv[1]);
            return 2;
        }
        fclose(f);
        memcpy(mem + 0xC000, image + 3 * 0x2000, 0x2000);      /* bank 3, the math bank, where the routines map it */
    }

    ok = 1, n = 0;
    for (unsigned a = 0; a < 256; a++)
        for (unsigned b = 0; b < 256; b++, n++) {
            args((uint16_t)a, (uint16_t)b);
            ok &= ma_mul8u(0, 0).product == mul8u((uint8_t)a, (uint8_t)b);
        }
    say(ok, "ma_mul8u: every pair", n);

    ok = 1, n = 0;
    for (unsigned a = 0; a < 256; a++)
        for (unsigned b = 0; b < 256; b++, n++) {
            args((uint16_t)a, (uint16_t)b);
            (void)ma_mul8s(regs(0));
            ok &= (int16_t)cx() == mul8s((int8_t)a, (int8_t)b);
        }
    say(ok, "ma_mul8s: every pair", n);

    ok = 1, n = 0;
    for (long i = 0; i < 300000; i++, n++) {
        uint16_t a = i < 4 ? (uint16_t)(i & 1 ? 0xFFFF : 0x8000) : next16(), b = i < 4 ? (uint16_t)(i & 2 ? 0xFFFF : 0x8000) : next16();
        args(a, b);
        (void)ma_mul16u(regs(0));
        ok &= ((uint32_t)dx() << 16 | cx()) == mul16u(a, b);
        args(a, b);
        (void)ma_mul16s(regs(0));
        ok &= (int32_t)((uint32_t)dx() << 16 | cx()) == mul16s((int16_t)a, (int16_t)b);
    }
    say(ok, "ma_mul16u and ma_mul16s: random pairs and the extremes", n);

    ok = 1, n = 0;
    for (unsigned a = 0; a < 256; a++)
        for (unsigned b = 0; b < 256; b++, n++) {
            uint8_t q, r;
            args((uint16_t)a, (uint16_t)b);
            (void)ma_div8u(regs(0));
            div8u((uint8_t)a, (uint8_t)b, &q, &r);
            ok &= RD8(CZP->c.lo) == q && RD8(CZP->d.lo) == r;
        }
    say(ok, "ma_div8u: every pair, a divisor of 0 included", n);

    ok = 1, n = 0;
    for (long i = 0; i < 300000; i++, n++) {
        uint16_t a = next16(), b = (i % 7 == 0) ? 0 : (i % 11 == 0 ? (uint16_t)(next16() & 15) : next16());
        uint16_t q, r = 0xBEEF;
        int16_t qs, rs = (int16_t)0xBEEF;
        if (i == 1) a = 0x8000, b = 0xFFFF;          /* -32,768 / -1 */
        args(a, b);
        WR8(CZP->d.lo, 0xEF);
        WR8(CZP->d.hi, 0xBE);
        (void)ma_div16u(regs(0));
        div16u(a, b, &q, &r);
        ok &= cx() == q && dx() == r;
        args(a, b);
        (void)ma_div16s(regs(0));
        div16s((int16_t)a, (int16_t)b, &qs, &rs);
        ok &= (int16_t)cx() == qs && (int16_t)dx() == rs;
    }
    say(ok, "ma_div16u and ma_div16s: random pairs, small and 0 divisors, -32,768 / -1", n);

    ok = 1, n = 0;
    for (unsigned v = 0; v < 65536; v++, n++) {
        args((uint16_t)v, 0);
        (void)ma_sqrt(regs(0));
        ok &= RD8(CZP->c.lo) == sqrt16((uint16_t)v);
    }
    say(ok, "ma_sqrt: every word", n);

    ok = 1, n = 0;
    for (unsigned d = 0; d < 256; d++, n++) {
        int want = d < 87 ? (int)lround(256.0 * sin(d * M_PI / 180.0)) : -1;
        int wantc = sin256((uint8_t)(90 - d));
        ok &= sin256((uint8_t)d) == want && cos256((uint8_t)d) == wantc;
    }
    for (unsigned x = 0; x < 256; x++, n++)
        ok &= atan64((uint8_t)x) == (x <= 64 ? (int)lround(atan(x / 64.0) * 180.0 / M_PI) : -1);
    say(ok, "the sine and arctangent tables: round(256 sin d) and round(atan(x / 64)) in degrees", n);

    if (argc > 1) {
        ok = 1, n = 0;
        for (unsigned d = 0; d < 256; d++, n++) {
            MathRegs s, c;
            cpu.s = 0xFF;
            s = ma_sin(regs((uint8_t)d));
            cpu.s = 0xFF;
            c = ma_cos(regs((uint8_t)d));
            ok &= ((s.flags & P_C) ? -1 : s.a) == sin256((uint8_t)d);
            ok &= ((c.flags & P_C) ? -1 : c.a) == cos256((uint8_t)d);
        }
        for (unsigned x = 0; x <= 64; x++, n++) {
            MathRegs r = regs(0);
            r.x = (uint8_t)x;
            cpu.s = 0xFF;
            ok &= ma_atni(r).a == atan64((uint8_t)x);
        }
        say(ok, "ma_sin, ma_cos (every angle) and ma_atni (0 to 64) against the card's tables", n);
    } else {
        printf("skip ma_sin, ma_cos and ma_atni against the card's tables: no card image given\n");
    }

    ok = 1, n = 0;
    for (unsigned v = 0; v < 256; v++, n++) {
        BcdConvert b = ex_binbcd((uint8_t)v, 0), c = ex_bcdbin((uint8_t)v, 0);
        ok &= (b.converted ? b.value : -1) == bin_to_bcd((uint8_t)v);
        ok &= (c.converted ? c.value : -1) == bcd_to_bin((uint8_t)v);
    }
    say(ok, "ex_binbcd and ex_bcdbin: every byte", n);

    ok = 1, n = 0;
    for (long s = 0; s < 4000; s++) {
        uint8_t st[3] = { (uint8_t)next16(), (uint8_t)next16(), (uint8_t)next16() };
        memcpy(random_state, st, 3);
        for (int k = 0; k < 3; k++)
            wr8((uint16_t)(CardRndSeed + k), st[k]);
        for (int i = 0; i < 64; i++, n++) {
            cpu.s = 0xFF;
            RandomByte r = ex_rnd((uint8_t)(i & 1 ? P_C : 0));
            ok &= r.value == random_byte();
            for (int k = 0; k < 3; k++)
                ok &= rd8((uint16_t)(CardRndSeed + k)) == random_state[k];
        }
    }
    say(ok, "ex_rnd: 4,000 states, 64 bytes each, the state after each", n);

    return failed;
}
