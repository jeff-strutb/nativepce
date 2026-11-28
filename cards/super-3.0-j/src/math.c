/* The BIOS's math entries: bank 0 maps bank 3, where the routines lie, at $C000. */
#include "card.h"
#include "card_access.h"
#include "syscard.h"

enum { MATH_BANK = 3, SIN_LIMIT = 0x57, RIGHT_ANGLE = 0x5A };

static MathRegs math_regs_entry(void)
{
    MathRegs r = { cpu.a, cpu.x, cpu.y, cpu.p };

    return r;
}

static void math_regs_exit_shim(MathRegs r)
{
    cpu.a = r.a;
    cpu.x = r.x;
    cpu.y = r.y;
    cpu.p = r.flags;
}

/*
 * @card 00:FDA9 map_math_bank
 * WHAT IT DOES: Maps the math routines at $C000, keeping what was there.
 * HOW: A is pushed, MPR6 goes to CardSavedMpr6, bank 3 to MPR6, A is pulled.
 * WAITS: no.
 * Entry: A (only kept: it goes on the stack and comes back). Exit: A as given, N and Z from it. X, Y,
 * C, V kept. Returns the byte pulled, which is A.
 */
static uint8_t map_math_bank(uint8_t a)
{
    push8(a);
    WR8(CRAM->saved_mpr6, tma(MPR6));
    tam(MPR6, MATH_BANK);
    return pull8();
}

void abi_map_math_bank(void)
{
    cpu.a = map_math_bank(cpu.a);
    abi_nz(cpu.a);
}

/* What unmap_math_bank leaves in A and the flags: the bytes it pulled. */
typedef struct {
    uint8_t a;
    uint8_t flags;
} KeptRegisters;

/*
 * @card 00:FDB5 unmap_math_bank
 * WHAT IT DOES: Puts back what map_math_bank kept.
 * HOW: The flags and A are pushed, CardSavedMpr6 goes to MPR6, A and the flags are pulled.
 * WAITS: no.
 * Entry: A and the flags, which are only kept. Exit: all registers kept, the flags as pushed (T clear,
 * B set).
 */
static KeptRegisters unmap_math_bank(uint8_t a, uint8_t flags)
{
    KeptRegisters kept;
    uint8_t saved;

    push8(php_byte(flags));
    push8(a);
    saved = RD8(CRAM->saved_mpr6);
    tam(MPR6, saved);
    kept.a = pull8();
    kept.flags = pull8();
    return kept;
}

void abi_unmap_math_bank(void)
{
    KeptRegisters kept = unmap_math_bank(cpu.a, cpu.p);

    cpu.a = kept.a;
    cpu.p = kept.flags;
}

/* What mul_u8 made, and what its adds left in V and C. */
typedef struct {
    uint16_t product;
    bool added;     /* an add ran: V is its overflow */
    bool overflow;  /* the last add's V */
    bool carry;     /* C at the end: the last round's add carried */
} Mul8;

enum { MUL_ROUNDS = 8 };

/* The flags mul_u8 leaves, from the ones it was entered with: N clear, Z set, C and V as it made them. */
static uint8_t mul_flags(uint8_t flags, Mul8 m)
{
    uint8_t p = (uint8_t)((flags & ~(P_N | P_C)) | P_Z);

    if (m.carry) {
        p |= P_C;
    }
    if (m.added) {
        p = (uint8_t)((p & ~P_V) | (m.overflow ? P_V : 0));
    }
    return p;
}

/*
 * @card 03:CD3E mul_u8_ax
 * WHAT IT DOES: Multiplies A by X for a 16-bit product in _CX.
 * HOW: Shift and add over eight rounds, the multiplier in the high register moving out as the product moves in. _CL takes the
 * multiplicand first, is read again at every add, and then takes the product's low byte.
 * WAITS: no.
 * Entry: A, X. Exit: A the low byte, X the high, Y 0, N 0, Z 1; C from the last round's add, V from the last add (kept if there
 * was none).
 */
static Mul8 mul_u8_ax(uint8_t multiplicand, uint8_t multiplier)
{
    Mul8 m = { 0, false, false, false };
    uint8_t low = 0;
    uint8_t high = multiplier;

    WR8(CZP->c.lo, multiplicand);
    for (unsigned round = 0; round < MUL_ROUNDS; round++) {
        bool shifted = (low & 0x80) != 0;
        bool bit;

        low = (uint8_t)(low << 1);
        bit = (high & 0x80) != 0;
        high = (uint8_t)((high << 1) | (shifted ? 1 : 0));
        m.carry = false;
        if (bit) {
            uint8_t addend = RD8(CZP->c.lo);
            unsigned sum = (unsigned)low + addend;

            m.added = true;
            m.overflow = (~(low ^ addend) & (low ^ sum) & 0x80) != 0;
            m.carry = sum > 0xFF;
            low = (uint8_t)sum;
            if (m.carry) {
                high++;
            }
        }
    }
    WR8(CZP->c.hi, high);
    WR8(CZP->c.lo, low);
    m.product = (uint16_t)(low | (high << 8));
    return m;
}

/*
 * @card 03:CD3A mul_u8
 * WHAT IT DOES: Multiplies two unsigned bytes for a 16-bit product in _CX.
 * HOW: _AL to A and _BL to X, and on into mul_u8_ax.
 * WAITS: no.
 * Entry: _AL, _BL. Exit: as mul_u8_ax.
 */
static Mul8 mul_u8(void)
{
    uint8_t al = RD8(CZP->a.lo);
    uint8_t bl = RD8(CZP->b.lo);

    return mul_u8_ax(al, bl);       /* it runs on into mul_u8_ax: not a call */
}

void abi_mul_u8_ax(void)
{
    Mul8 m = mul_u8_ax(cpu.a, cpu.x);

    cpu.a = (uint8_t)m.product;
    cpu.x = (uint8_t)(m.product >> 8);
    cpu.y = 0;
    cpu.p = mul_flags(cpu.p, m);
}

void abi_mul_u8(void)
{
    Mul8 m = mul_u8();

    cpu.a = (uint8_t)m.product;
    cpu.x = (uint8_t)(m.product >> 8);
    cpu.y = 0;
    cpu.p = mul_flags(cpu.p, m);
}

/*
 * @card 00:FDC6 ma_mul8u
 * WHAT IT DOES: The BIOS's unsigned byte multiply.
 * HOW: Maps the math bank, mul_u8, puts it back (a tail jump to the unmap).
 * WAITS: no.
 * Entry: _AL, _BL; A and the flags are only kept (A goes on the stack in the map). Exit: _CX the product,
 * A its low byte, X its high, Y 0, and the flags as mul_u8 leaves them, as pushed (T clear, B set).
 */
MaMul8u ma_mul8u(uint8_t a, uint8_t flags)
{
    MaMul8u out;
    Mul8 m;
    KeptRegisters kept;

    jsr_push(0xFDC8);
    (void)map_math_bank(a);
    jsr_pop();
    jsr_push(0xFDCB);
    m = mul_u8();
    jsr_pop();
    kept = unmap_math_bank((uint8_t)m.product, mul_flags(flags, m));
    out.product = m.product;
    out.a = kept.a;
    out.flags = kept.flags;
    return out;
}

/* ma_mul8u's exit: A, X, Y and the flags it leaves. Also the exit of a caller that ends as the callee left it. */
void ma_mul8u_exit_shim(MaMul8u result)
{
    cpu.a = result.a;
    cpu.x = (uint8_t)(result.product >> 8);
    cpu.y = 0;
    cpu.p = result.flags;
}

void abi_ma_mul8u(void)
{
    ma_mul8u_exit_shim(ma_mul8u(cpu.a, cpu.p));
}

/*
 * The rest of bank 3's math. Each routine takes the registers and flags it is entered with and gives the ones it leaves
 * (MathRegs); its operands and results are the BIOS's zero page arguments, _AX to _DX. Decimal mode clear.
 */
static void put_flag(MathRegs *r, uint8_t flag, bool on)
{
    r->flags = (uint8_t)(on ? (r->flags | flag) : (r->flags & ~flag));
}

static void put_nz(MathRegs *r, uint8_t v)
{
    put_flag(r, P_N, (v & 0x80) != 0);
    put_flag(r, P_Z, v == 0);
}

static bool carry_of(const MathRegs *r)
{
    return (r->flags & P_C) != 0;
}

/* ADC or SBC's result into A, with N, Z, C and V from it. */
static void put_sum(MathRegs *r, Sum s)
{
    r->a = s.value;
    put_nz(r, s.value);
    put_flag(r, P_C, s.carry);
    put_flag(r, P_V, s.overflow);
}

/* ROL, ASL (a carry of false) and ROR on a byte of memory: one read, one write. The bit shifted out. */
static bool rol_at(uint16_t addr, bool carry)
{
    uint8_t value = rd8(addr);

    wr8(addr, (uint8_t)((value << 1) | (carry ? 1 : 0)));
    return (value & 0x80) != 0;
}

static bool ror_at(uint16_t addr, bool carry)
{
    uint8_t value = rd8(addr);

    wr8(addr, (uint8_t)((value >> 1) | (carry ? 0x80 : 0)));
    return (value & 0x01) != 0;
}

/* CLA; SBC from; STA to: one byte of 0 less a number, the borrow in C. The two may be the same byte. */
static void negate_byte(MathRegs *r, uint16_t from, uint16_t to)
{
    put_sum(r, sub8(0, rd8(from), carry_of(r)));
    wr8(to, r->a);
}

/*
 * @card 03:CD10 mul_s8
 * WHAT IT DOES: Multiplies two signed bytes for a signed 16-bit product in _CX.
 * HOW: Each operand's size taken, the negative ones counted in Y; mul_u8_ax; the product negated when the count is odd.
 * WAITS: no.
 * Entry: _AL, _BL. Exit: X the high byte of the sizes' product, Y 0. Count even: A the count's half, C from the multiply in its
 * bit 7, C 0. Odd: A the product's high byte, N, Z, C and V from the negation. V else the multiply's adds', or 0.
 */
MathRegs mul_s8(MathRegs r)
{
    uint8_t multiplicand;
    uint8_t multiplier;
    uint8_t negatives = 0;
    uint8_t kept;
    Mul8 m;

    multiplicand = RD8(CZP->a.lo);
    if ((multiplicand & 0x80) != 0) {
        multiplicand = (uint8_t)(0 - multiplicand);
        negatives++;
    }
    multiplier = RD8(CZP->b.lo);
    if ((multiplier & 0x80) != 0) {
        multiplier = (uint8_t)(0 - multiplier);
        negatives++;
    }
    put_flag(&r, P_V, false);       /* BIT #$80 */
    push8(negatives);
    jsr_push(0xCD2A);
    m = mul_u8_ax(multiplicand, multiplier);
    jsr_pop();
    r.flags = mul_flags(r.flags, m);
    r.x = (uint8_t)(m.product >> 8);
    r.y = 0;
    kept = pull8();
    r.a = (uint8_t)((kept >> 1) | (m.carry ? 0x80 : 0));
    put_nz(&r, r.a);
    put_flag(&r, P_C, (kept & 1) != 0);
    if ((kept & 1) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->c.lo), ADDR_OF8(CZP->c.lo));
        negate_byte(&r, ADDR_OF8(CZP->c.hi), ADDR_OF8(CZP->c.hi));
    }
    return r;
}

/*
 * @card 03:CD92 mul_u16
 * WHAT IT DOES: Multiplies two unsigned words, _AX and _BX, for a 32-bit product in _CX and _DX.
 * HOW: _AX copied to CardPointerLo-Hi and shifted out over sixteen rounds, _BX added to the product's top where a bit is set.
 * WAITS: no.
 * Entry: _AX, _BX; C, which the first ROR takes into the copy (it is shifted out again before the end). Exit: X 0, N 0, Z 1,
 * C the bit last shifted out of _CL; A the last sum's byte, or _AH if there was none; V the last add's, or kept; Y kept.
 */
MathRegs mul_u16(MathRegs r)
{
    bool carry;
    uint8_t value;

    WR8(CZP->c.lo, 0);
    WR8(CZP->c.hi, 0);
    WR8(CZP->d.lo, 0);
    WR8(CZP->d.hi, 0);
    value = RD8(CZP->a.lo);
    WR8(CZP->pointer.lo, value);
    value = RD8(CZP->a.hi);
    WR8(CZP->pointer.hi, value);
    r.a = value;
    carry = carry_of(&r);
    for (int x = 16; x > 0; x--) {
        carry = ror_at(ADDR_OF8(CZP->pointer.hi), carry);
        carry = ror_at(ADDR_OF8(CZP->pointer.lo), carry);
        if (carry) {
            uint8_t left;
            uint8_t right;
            Sum sum;

            left = RD8(CZP->d.lo);
            right = RD8(CZP->b.lo);
            sum = add8(left, right, false);
            WR8(CZP->d.lo, sum.value);
            left = RD8(CZP->d.hi);
            right = RD8(CZP->b.hi);
            put_sum(&r, add8(left, right, sum.carry));
            WR8(CZP->d.hi, r.a);
            carry = carry_of(&r);
        }
        carry = ror_at(ADDR_OF8(CZP->d.hi), carry);
        carry = ror_at(ADDR_OF8(CZP->d.lo), carry);
        carry = ror_at(ADDR_OF8(CZP->c.hi), carry);
        carry = ror_at(ADDR_OF8(CZP->c.lo), carry);
    }
    r.x = 0;
    put_nz(&r, 0);
    put_flag(&r, P_C, carry);
    return r;
}

/*
 * @card 03:CD57 mul_s16
 * WHAT IT DOES: Multiplies two signed words, _AX and _BX, for a signed 32-bit product in _CX and _DX.
 * HOW: A negative operand negated where it lies and counted in Y; mul_u16; the product negated when the count is odd.
 * WAITS: no.
 * Entry: _AX, _BX; C (as mul_u16 takes it when neither is negative). Exit: X 0, Y the count. Count even: A its half with
 * mul_u16's C in bit 7, C 0, N and Z from A. Odd: A the top byte of the product, N, Z, C and V from the negation.
 */
MathRegs mul_s16(MathRegs r)
{
    uint8_t value;
    uint8_t negatives;

    r.y = 0;
    value = RD8(CZP->a.hi);
    if ((value & 0x80) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->a.lo), ADDR_OF8(CZP->a.lo));
        negate_byte(&r, ADDR_OF8(CZP->a.hi), ADDR_OF8(CZP->a.hi));
        r.y++;
    }
    value = RD8(CZP->b.hi);
    if ((value & 0x80) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->b.lo), ADDR_OF8(CZP->b.lo));
        negate_byte(&r, ADDR_OF8(CZP->b.hi), ADDR_OF8(CZP->b.hi));
        r.y++;
    }
    jsr_push(0xCD78);
    r = mul_u16(r);
    jsr_pop();
    negatives = r.y;
    r.a = (uint8_t)((negatives >> 1) | (carry_of(&r) ? 0x80 : 0));
    put_nz(&r, r.a);
    put_flag(&r, P_C, (negatives & 1) != 0);
    if ((negatives & 1) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->c.lo), ADDR_OF8(CZP->c.lo));
        negate_byte(&r, ADDR_OF8(CZP->c.hi), ADDR_OF8(CZP->c.hi));
        negate_byte(&r, ADDR_OF8(CZP->d.lo), ADDR_OF8(CZP->d.lo));
        negate_byte(&r, ADDR_OF8(CZP->d.hi), ADDR_OF8(CZP->d.hi));
    }
    return r;
}

/*
 * @card 03:CDC3 div_u8
 * WHAT IT DOES: Divides _AL by _BL: the quotient to _CL, the remainder to _DL.
 * HOW: Eight rounds of shift and subtract, the dividend and remainder swapped between A and X.
 * WAITS: no.
 * Entry: _AL, _BL. Exit: A the quotient, X the remainder, Y 0, N 0, Z 1, C 1 when the last round subtracted; V the last
 * subtraction's, or kept.
 */
MathRegs div_u8(MathRegs r)
{
    uint8_t a;
    uint8_t x = 0;              /* the remainder, and in A's turns the dividend giving way to the quotient */
    bool carry = false;

    a = RD8(CZP->a.lo);
    for (int y = 8; y > 0; y--) {
        bool bit = (a & 0x80) != 0;
        uint8_t held;
        uint8_t divisor;

        a = (uint8_t)(a << 1);
        held = a;               /* SAX: A the remainder, X the dividend */
        a = x;
        x = held;
        a = (uint8_t)((a << 1) | (bit ? 1 : 0));
        divisor = RD8(CZP->b.lo);
        carry = a >= divisor;
        if (carry) {
            Sum difference;

            divisor = RD8(CZP->b.lo);
            difference = sub8(a, divisor, true);
            a = difference.value;
            carry = difference.carry;
            put_flag(&r, P_V, difference.overflow);
            x++;
        }
        held = a;               /* SAX back */
        a = x;
        x = held;
    }
    WR8(CZP->c.lo, a);
    WR8(CZP->d.lo, x);
    r.a = a;
    r.x = x;
    r.y = 0;
    put_nz(&r, 0);
    put_flag(&r, P_C, carry);
    return r;
}

/*
 * @card 03:CE4B div_u16_core
 * WHAT IT DOES: The word divide's sixteen rounds: the dividend in _CX and C, the divisor in CardPointerLo-Hi.
 * HOW: Each round the dividend's next bit rolls into the remainder in _DX; where the divisor goes, it is subtracted and a 1
 * rolls into the quotient in _CX.
 * WAITS: no.
 * Entry: _CX the dividend less its top bit, doubled; C that top bit. Exit: X 0, N 0, Z 1, C the bit last shifted out of _CH; A
 * the last byte loaded; V the last subtraction's, or kept; Y kept.
 */
MathRegs div_u16_core(MathRegs r)
{
    bool carry = carry_of(&r);

    WR8(CZP->d.lo, 0);
    WR8(CZP->d.hi, 0);
    for (int x = 16; x > 0; x--) {
        uint8_t divisor;

        carry = rol_at(ADDR_OF8(CZP->d.lo), carry);
        (void)rol_at(ADDR_OF8(CZP->d.hi), carry);
        r.a = RD8(CZP->d.hi);
        divisor = RD8(CZP->pointer.hi);
        if (r.a == divisor) {
            r.a = RD8(CZP->d.lo);
            divisor = RD8(CZP->pointer.lo);
        }
        carry = r.a >= divisor;
        if (carry) {
            Sum difference;

            r.a = RD8(CZP->d.lo);
            divisor = RD8(CZP->pointer.lo);
            difference = sub8(r.a, divisor, true);
            WR8(CZP->d.lo, difference.value);
            r.a = RD8(CZP->d.hi);
            divisor = RD8(CZP->pointer.hi);
            put_sum(&r, sub8(r.a, divisor, difference.carry));
            WR8(CZP->d.hi, r.a);
            carry = carry_of(&r);
        }
        carry = rol_at(ADDR_OF8(CZP->c.lo), carry);
        carry = rol_at(ADDR_OF8(CZP->c.hi), carry);
    }
    r.x = 0;
    put_nz(&r, 0);
    put_flag(&r, P_C, carry);
    return r;
}

/*
 * @card 03:CE2E div_u16
 * WHAT IT DOES: Divides the unsigned word _AX by _BX: the quotient to _CX, the remainder to _DX.
 * HOW: A divisor of 0 gives _CX 0 and leaves _DX. Else _BX to CardPointerLo-Hi, _AX doubled to _CX, and on into div_u16_core.
 * WAITS: no.
 * Entry: _AX, _BX. Exit: divisor 0: A 0, N 0, Z 1, the rest kept. Else as div_u16_core.
 */
MathRegs div_u16(MathRegs r)
{
    uint8_t value;
    bool bit;

    value = RD8(CZP->b.lo);
    value = (uint8_t)(value | RD8(CZP->b.hi));
    if (value == 0) {
        WR8(CZP->c.lo, 0);
        WR8(CZP->c.hi, 0);
        r.a = 0;
        put_nz(&r, 0);
        return r;
    }
    value = RD8(CZP->b.lo);
    WR8(CZP->pointer.lo, value);
    value = RD8(CZP->b.hi);
    WR8(CZP->pointer.hi, value);
    value = RD8(CZP->a.lo);
    bit = (value & 0x80) != 0;
    WR8(CZP->c.lo, (uint8_t)(value << 1));
    value = RD8(CZP->a.hi);
    r.a = (uint8_t)((value << 1) | (bit ? 1 : 0));
    WR8(CZP->c.hi, r.a);
    put_flag(&r, P_C, (value & 0x80) != 0);
    return div_u16_core(r);     /* it runs on into the core: not a call */
}

/*
 * @card 03:CDDB div_s16
 * WHAT IT DOES: Divides the signed word _AX by _BX: the quotient to _CX, the remainder to _DX, which takes the dividend's sign.
 * HOW: The dividend's sign and the signs' difference kept as two pushed flag bytes; the sizes to _CX (doubled) and
 * CardPointerLo-Hi; div_u16_core; the quotient then the remainder negated as the pulled flags' N says.
 * WAITS: no.
 * Entry: _AX, _BX. Exit: X 0, Y kept; the flags the second pulled (N the dividend's sign, Z its high byte zero, C and V the
 * caller's) unless the remainder was negated, then N, Z, C and V from that; A the last byte the routine loaded.
 */
MathRegs div_s16(MathRegs r)
{
    uint8_t value;
    bool carry;

    r.a = RD8(CZP->a.hi);
    put_nz(&r, r.a);
    push8(php_byte(r.flags));       /* the dividend's sign: the remainder's */
    WR8(CZP->c.hi, r.a);
    value = RD8(CZP->b.hi);
    r.a = (uint8_t)(r.a ^ value);
    put_nz(&r, r.a);
    push8(php_byte(r.flags));       /* the signs differ: the quotient's */
    r.a = RD8(CZP->a.lo);
    WR8(CZP->c.lo, r.a);
    r.a = RD8(CZP->a.hi);
    if ((r.a & 0x80) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->a.lo), ADDR_OF8(CZP->c.lo));
        negate_byte(&r, ADDR_OF8(CZP->a.hi), ADDR_OF8(CZP->c.hi));
    }
    r.a = RD8(CZP->b.lo);
    WR8(CZP->pointer.lo, r.a);
    r.a = RD8(CZP->b.hi);
    WR8(CZP->pointer.hi, r.a);
    if ((r.a & 0x80) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->b.lo), ADDR_OF8(CZP->pointer.lo));
        negate_byte(&r, ADDR_OF8(CZP->b.hi), ADDR_OF8(CZP->pointer.hi));
    }
    carry = rol_at(ADDR_OF8(CZP->c.lo), false);
    carry = rol_at(ADDR_OF8(CZP->c.hi), carry);
    put_flag(&r, P_C, carry);
    jsr_push(0xCE11);
    r = div_u16_core(r);
    jsr_pop();
    r.flags = pull8();
    if ((r.flags & P_N) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->c.lo), ADDR_OF8(CZP->c.lo));
        negate_byte(&r, ADDR_OF8(CZP->c.hi), ADDR_OF8(CZP->c.hi));
    }
    r.flags = pull8();
    if ((r.flags & P_N) != 0) {
        put_flag(&r, P_C, true);
        negate_byte(&r, ADDR_OF8(CZP->d.lo), ADDR_OF8(CZP->d.lo));
        negate_byte(&r, ADDR_OF8(CZP->d.hi), ADDR_OF8(CZP->d.hi));
    }
    return r;
}

/*
 * @card 03:CE89 sqrt_byte
 * WHAT IT DOES: Four bits of a square root from the byte in CardPointerLo.
 * HOW: Each round the root in _CL and the trial in CardCopyHi and CardFileLo double, two more bits move into the remainder in
 * CardPointerHi and CardCopyLo, and the trial plus 1 is subtracted where it goes.
 * WAITS: no.
 * Entry: CardPointerLo; the root, trial and remainder so far. Exit: Y 0, N 0, Z 1, C 1 when the last round subtracted; A and V
 * from the last high subtraction; X kept.
 */
MathRegs sqrt_byte(MathRegs r)
{
    bool carry = false;

    for (int y = 4; y > 0; y--) {
        uint8_t left;
        uint8_t right;
        Sum difference;

        (void)rol_at(ADDR_OF8(CZP->c.lo), false);
        carry = rol_at(ADDR_OF8(CZP->copy.hi), false);
        (void)rol_at(ADDR_OF8(CZP->file.lo), carry);
        for (int pair = 0; pair < 2; pair++) {
            carry = rol_at(ADDR_OF8(CZP->pointer.lo), false);
            carry = rol_at(ADDR_OF8(CZP->pointer.hi), carry);
            (void)rol_at(ADDR_OF8(CZP->copy.lo), carry);
        }
        INC8(CZP->copy.hi);
        left = RD8(CZP->pointer.hi);
        right = RD8(CZP->copy.hi);
        difference = sub8(left, right, true);
        left = RD8(CZP->copy.lo);
        right = RD8(CZP->file.lo);
        put_sum(&r, sub8(left, right, difference.carry));
        carry = carry_of(&r);
        if (!carry) {
            DEC8(CZP->copy.hi);
        } else {
            left = RD8(CZP->pointer.hi);
            right = RD8(CZP->copy.hi);
            difference = sub8(left, right, true);
            WR8(CZP->pointer.hi, difference.value);
            left = RD8(CZP->copy.lo);
            right = RD8(CZP->file.lo);
            put_sum(&r, sub8(left, right, difference.carry));
            WR8(CZP->copy.lo, r.a);
            carry = carry_of(&r);
            INC8(CZP->copy.hi);
            INC8(CZP->c.lo);
        }
    }
    r.y = 0;
    put_nz(&r, 0);
    put_flag(&r, P_C, carry);
    return r;
}

/*
 * @card 03:CE75 sqrt_u16
 * WHAT IT DOES: The square root of the word _AX, to _CL.
 * HOW: The work bytes cleared; sqrt_byte for _AH, then on into it for _AL, four bits of the root from each.
 * WAITS: no.
 * Entry: _AX. Exit: as sqrt_byte.
 */
MathRegs sqrt_u16(MathRegs r)
{
    uint8_t value;

    WR8(CZP->pointer.hi, 0);
    WR8(CZP->copy.lo, 0);
    WR8(CZP->copy.hi, 0);
    WR8(CZP->file.lo, 0);
    WR8(CZP->c.lo, 0);
    value = RD8(CZP->a.hi);
    WR8(CZP->pointer.lo, value);
    r.a = value;
    jsr_push(0xCE85);
    r = sqrt_byte(r);
    jsr_pop();
    value = RD8(CZP->a.lo);
    WR8(CZP->pointer.lo, value);
    r.a = value;
    return sqrt_byte(r);        /* it runs on into sqrt_byte: not a call */
}

/*
 * @card 03:CEC8 sin_byte
 * WHAT IT DOES: The sine of an angle of 0 to 86 degrees, in 256ths.
 * HOW: MathSinTable read at the angle.
 * WAITS: no.
 * Entry: A the angle. Exit: below 87: A the sine, X the angle, N and Z from A, C 0. Else A the angle, C 1, N and Z from A less
 * 87. Y, V kept.
 */
MathRegs sin_byte(MathRegs r)
{
    put_nz(&r, (uint8_t)(r.a - SIN_LIMIT));
    put_flag(&r, P_C, r.a >= SIN_LIMIT);
    if (r.a >= SIN_LIMIT) {
        return r;
    }
    r.x = r.a;
    r.a = RD8_IDX(COL(CMATHTABLES->sin), r.x);
    put_nz(&r, r.a);
    put_flag(&r, P_C, false);
    return r;
}

/*
 * @card 03:CEC3 cos_byte
 * WHAT IT DOES: The cosine of an angle in degrees, in 256ths.
 * HOW: 90 less the angle, by EOR, SEC and ADC, and on into sin_byte.
 * WAITS: no.
 * Entry: A the angle. Exit: as sin_byte for 90 less it; V from that addition.
 */
MathRegs cos_byte(MathRegs r)
{
    put_sum(&r, add8((uint8_t)(r.a ^ 0xFF), RIGHT_ANGLE, true));
    return sin_byte(r);         /* it runs on into sin_byte: not a call */
}

/*
 * @card 03:CED2 atan_byte
 * WHAT IT DOES: The angle in degrees whose tangent is X 64ths.
 * HOW: _AX is rotated (_AH once into _AL, _AL twice), a result nothing here uses; MathAtanTable read at X.
 * WAITS: no.
 * Entry: X; _AX and C (rotated). Exit: A the angle, N and Z from it; C the bit the last ROR took from _AL; X, Y, V kept.
 */
MathRegs atan_byte(MathRegs r)
{
    bool carry;

    carry = ror_at(ADDR_OF8(CZP->a.hi), carry_of(&r));
    carry = ror_at(ADDR_OF8(CZP->a.lo), carry);
    carry = ror_at(ADDR_OF8(CZP->a.lo), carry);
    r.a = RD8_IDX(COL(CMATHTABLES->atan), r.x);
    put_nz(&r, r.a);
    put_flag(&r, P_C, carry);
    return r;
}

/* A bank 0 math entry: the math bank mapped (a BSR), the routine called (a JSR), and a tail jump to put the bank back. */
static MathRegs math_entry(MathRegs r, uint16_t map_return, uint16_t call_return, MathRegs (*routine)(MathRegs))
{
    KeptRegisters kept;

    jsr_push(map_return);
    r.a = map_math_bank(r.a);
    jsr_pop();
    put_nz(&r, r.a);
    jsr_push(call_return);
    r = routine(r);
    jsr_pop();
    kept = unmap_math_bank(r.a, r.flags);
    r.a = kept.a;
    r.flags = kept.flags;
    return r;
}

void abi_mul_s8(void)
{
    math_regs_exit_shim(mul_s8(math_regs_entry()));
}

void abi_mul_u16(void)
{
    math_regs_exit_shim(mul_u16(math_regs_entry()));
}

void abi_mul_s16(void)
{
    math_regs_exit_shim(mul_s16(math_regs_entry()));
}

void abi_div_u8(void)
{
    math_regs_exit_shim(div_u8(math_regs_entry()));
}

void abi_div_u16_core(void)
{
    math_regs_exit_shim(div_u16_core(math_regs_entry()));
}

void abi_div_u16(void)
{
    math_regs_exit_shim(div_u16(math_regs_entry()));
}

void abi_div_s16(void)
{
    math_regs_exit_shim(div_s16(math_regs_entry()));
}

void abi_sqrt_byte(void)
{
    math_regs_exit_shim(sqrt_byte(math_regs_entry()));
}

void abi_sqrt_u16(void)
{
    math_regs_exit_shim(sqrt_u16(math_regs_entry()));
}

void abi_sin_byte(void)
{
    math_regs_exit_shim(sin_byte(math_regs_entry()));
}

void abi_cos_byte(void)
{
    math_regs_exit_shim(cos_byte(math_regs_entry()));
}

void abi_atan_byte(void)
{
    math_regs_exit_shim(atan_byte(math_regs_entry()));
}

/*
 * @card 00:FDBF ma_mul8s
 * WHAT IT DOES: The BIOS's signed byte multiply: mul_s8.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: _AL, _BL signed; the other registers and the flags as mul_s8 takes them. Exit: _CX the signed product; the
 * registers and flags as mul_s8 leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_mul8s(MathRegs r)
{
    return math_entry(r, 0xFDC1, 0xFDC4, mul_s8);
}

void abi_ma_mul8s(void)
{
    math_regs_exit_shim(ma_mul8s(math_regs_entry()));
}

/*
 * @card 00:FDCD ma_mul16s
 * WHAT IT DOES: The BIOS's signed word multiply: mul_s16.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: _AX, _BX signed (left as their sizes); the other registers and the flags as mul_s16 takes them. Exit: _CX and
 * _DX the signed 32-bit product; the registers and flags as mul_s16 leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_mul16s(MathRegs r)
{
    return math_entry(r, 0xFDCF, 0xFDD2, mul_s16);
}

void abi_ma_mul16s(void)
{
    math_regs_exit_shim(ma_mul16s(math_regs_entry()));
}

/*
 * @card 00:FDD4 ma_mul16u
 * WHAT IT DOES: The BIOS's unsigned word multiply: mul_u16.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: _AX, _BX; the other registers and the flags as mul_u16 takes them. Exit: _CX and _DX the 32-bit product; the
 * registers and flags as mul_u16 leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_mul16u(MathRegs r)
{
    return math_entry(r, 0xFDD6, 0xFDD9, mul_u16);
}

void abi_ma_mul16u(void)
{
    math_regs_exit_shim(ma_mul16u(math_regs_entry()));
}

/*
 * @card 00:FDDB ma_div8u
 * WHAT IT DOES: The BIOS's unsigned byte divide: div_u8.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: _AL the dividend, _BL the divisor; the other registers and the flags as div_u8 takes them. Exit: _CL the
 * quotient, _DL the remainder; the registers and flags as div_u8 leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_div8u(MathRegs r)
{
    return math_entry(r, 0xFDDD, 0xFDE0, div_u8);
}

void abi_ma_div8u(void)
{
    math_regs_exit_shim(ma_div8u(math_regs_entry()));
}

/*
 * @card 00:FDE2 ma_div16s
 * WHAT IT DOES: The BIOS's signed word divide: div_s16.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: _AX the dividend, _BX the divisor; the other registers and the flags as div_s16 takes them. Exit: _CX the
 * quotient, _DX the remainder; the registers and flags as div_s16 leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_div16s(MathRegs r)
{
    return math_entry(r, 0xFDE4, 0xFDE7, div_s16);
}

void abi_ma_div16s(void)
{
    math_regs_exit_shim(ma_div16s(math_regs_entry()));
}

/*
 * @card 00:FDE9 ma_div16u
 * WHAT IT DOES: The BIOS's unsigned word divide: div_u16.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: _AX the dividend, _BX the divisor; the other registers and the flags as div_u16 takes them. Exit: _CX the
 * quotient, _DX the remainder; _CX 0 for a divisor of 0; the registers and flags as div_u16 leaves them, the flags as
 * pushed (T clear, B set).
 */
MathRegs ma_div16u(MathRegs r)
{
    return math_entry(r, 0xFDEB, 0xFDEE, div_u16);
}

void abi_ma_div16u(void)
{
    math_regs_exit_shim(ma_div16u(math_regs_entry()));
}

/*
 * @card 00:FDF0 ma_sqrt
 * WHAT IT DOES: The BIOS's square root: sqrt_u16.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: _AX; the other registers and the flags as sqrt_u16 takes them. Exit: _CL the root; the registers and flags as
 * sqrt_u16 leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_sqrt(MathRegs r)
{
    return math_entry(r, 0xFDF2, 0xFDF5, sqrt_u16);
}

void abi_ma_sqrt(void)
{
    math_regs_exit_shim(ma_sqrt(math_regs_entry()));
}

/*
 * @card 00:FDF7 ma_cos
 * WHAT IT DOES: The BIOS's cosine: cos_byte.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: A the angle in degrees; the other registers and the flags as cos_byte takes them. Exit: A the cosine in 256ths;
 * the registers and flags as cos_byte leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_cos(MathRegs r)
{
    return math_entry(r, 0xFDF9, 0xFDFC, cos_byte);
}

void abi_ma_cos(void)
{
    math_regs_exit_shim(ma_cos(math_regs_entry()));
}

/*
 * @card 00:FDFE ma_sin
 * WHAT IT DOES: The BIOS's sine: sin_byte.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: A the angle in degrees; the other registers and the flags as sin_byte takes them. Exit: A the sine in 256ths;
 * the registers and flags as sin_byte leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_sin(MathRegs r)
{
    return math_entry(r, 0xFE00, 0xFE03, sin_byte);
}

void abi_ma_sin(void)
{
    math_regs_exit_shim(ma_sin(math_regs_entry()));
}

/*
 * @card 00:FE05 ma_atni
 * WHAT IT DOES: The BIOS's arctangent: atan_byte.
 * HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
 * WAITS: no.
 * Entry: X the index, _AX shifted; the other registers and the flags as atan_byte takes them. Exit: A the angle in
 * degrees; the registers and flags as atan_byte leaves them, the flags as pushed (T clear, B set).
 */
MathRegs ma_atni(MathRegs r)
{
    return math_entry(r, 0xFE07, 0xFE0A, atan_byte);
}

void abi_ma_atni(void)
{
    math_regs_exit_shim(ma_atni(math_regs_entry()));
}

enum { BCD_DIGIT_LIMIT = 0x0A, BCD_HIGH_LIMIT = 0xA0, BCD_LOW_DIGIT = 0x0F, BCD_HIGH_DIGIT = 0xF0,
       BINBCD_LIMIT = 100 };

/*
 * @card 00:E600 ex_bcdbin
 * WHAT IT DOES: Turns a two-digit BCD byte into binary.
 * HOW: X is pushed; ten times the high digit, made as twice it plus eight times it in CardPointerLo, plus the
 * low digit; X is pulled. A digit of ten or more gives the byte back unchanged, with C set.
 * WAITS: no.
 * Entry: A; X (only kept). Exit: A the result, C clear, V clear; or A as given, C set, and V kept if the high
 * digit was bad, clear if the low one was. N and Z from X, which is kept.
 */
BcdConvert ex_bcdbin(uint8_t bcd, uint8_t x)
{
    BcdConvert out = { false, bcd, 0 };
    uint8_t tens;

    push8(x);
    if ((bcd & BCD_HIGH_DIGIT) < BCD_HIGH_LIMIT) {
        tens = (uint8_t)((bcd & BCD_HIGH_DIGIT) >> 1);
        WR8(CZP->pointer.lo, tens);
        tens = (uint8_t)(((tens >> 1) >> 1) + RD8(CZP->pointer.lo));
        WR8(CZP->pointer.lo, tens);
        out.tens = tens;
        if ((bcd & BCD_LOW_DIGIT) < BCD_DIGIT_LIMIT) {
            uint8_t sum = (uint8_t)((bcd & BCD_LOW_DIGIT) + RD8(CZP->pointer.lo));

            out.converted = true;
            out.value = sum;
        }
    }
    (void)pull8();
    return out;
}

void abi_ex_bcdbin(void)
{
    bool high_bad = (cpu.a & BCD_HIGH_DIGIT) >= BCD_HIGH_LIMIT;
    BcdConvert out = ex_bcdbin(cpu.a, cpu.x);

    cpu.a = out.value;
    abi_nz(cpu.x);
    abi_flag(P_C, !out.converted);
    if (!high_bad) {
        abi_flag(P_V, false);
    }
}

/*
 * @card 00:E621 ex_binbcd
 * WHAT IT DOES: Turns a binary byte below 100 into two BCD digits.
 * HOW: Takes tens off counting them, then puts the count in the high digit; the units go
 * through CardPointerLo. 100 or more gives the byte back with C set.
 * WAITS: no.
 * Entry: A; X (pushed below 100, and kept). Exit: A the result, C clear, V clear, N and Z from X, which is
 * kept. 100 or more: A kept, C set, N and Z from A less 100. V kept.
 * Not run by any script.
 */
BcdConvert ex_binbcd(uint8_t value, uint8_t x)
{
    BcdConvert out = { false, value, 0 };
    uint8_t units;

    if (value >= BINBCD_LIMIT) {
        return out;
    }
    push8(x);
    out.tens = value / 10;
    units = value % 10;
    WR8(CZP->pointer.lo, units);
    (void)RD8(CZP->pointer.lo);
    out.converted = true;
    out.value = (uint8_t)((out.tens << 4) | units);
    (void)pull8();
    return out;
}

void abi_ex_binbcd(void)
{
    uint8_t given = cpu.a;
    BcdConvert out = ex_binbcd(given, cpu.x);

    cpu.a = out.value;
    abi_flag(P_C, !out.converted);
    if (out.converted) {
        abi_nz(cpu.x);
        abi_flag(P_V, false);
    } else {
        abi_nz((uint8_t)(given - BINBCD_LIMIT));
    }
}
