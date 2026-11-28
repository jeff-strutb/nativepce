; @card 00:FDA9 map_math_bank
; WHAT IT DOES: Maps the math routines at $C000, keeping what was there.
; HOW: MPR6 goes to CardSavedMpr6, then bank 3 to MPR6.
; Entry: nothing. Exit: A kept, N and Z from it. X, Y, C, V kept.
map_math_bank:
    pha
    tma #$40
    sta a:CardSavedMpr6
    lda #$03
    tam #$40
    pla
    rts

; @card 00:FDB5 unmap_math_bank
; WHAT IT DOES: Puts back what map_math_bank kept.
; HOW: CardSavedMpr6 to MPR6, with A and the flags saved around it.
; Entry: nothing. Exit: all registers and flags kept.
unmap_math_bank:
    php
    pha
    lda a:CardSavedMpr6
    tam #$40
    pla
    plp
    rts

; @card 00:FDC6 ma_mul8u
; WHAT IT DOES: The BIOS's unsigned byte multiply.
; HOW: Maps the math bank, mul_u8, puts it back.
; Entry: _AL, _BL. Exit: as mul_u8.
ma_mul8u:
    bsr map_math_bank
    jsr mul_u8
    bra unmap_math_bank

; @card 00:E600 ex_bcdbin
; WHAT IT DOES: Turns a two-digit BCD byte into binary.
; HOW: Ten times the high digit, made as twice it plus eight times it in CardPointerLo, plus the
; low digit. A digit of ten or more gives the byte back unchanged, with C set.
; Entry: A. Exit: A the result, C clear, V clear; or A as given, C set, and V kept if the high
; digit was bad, clear if the low one was. N and Z from X, which is kept.
ex_bcdbin:
    phx
    tax
    and #$F0
    cmp #$A0
    bcs ex_bcdbin_at0
    lsr a
    sta z:CardPointerLo
    lsr a
    lsr a
    clc
    adc z:CardPointerLo
    sta z:CardPointerLo
    txa
    and #$0F
    cmp #$0A
    bcs ex_bcdbin_at0
    clc
    adc z:CardPointerLo
    tax
    clc
ex_bcdbin_at0:
    txa
    plx
    rts

; @card 00:E621 ex_binbcd
; WHAT IT DOES: Turns a binary byte below 100 into two BCD digits.
; HOW: Takes tens off counting them, then puts the count in the high digit; the units go
; through CardPointerLo. 100 or more gives the byte back with C set.
; Entry: A. Exit: A the result, C clear, V clear, N and Z from X, which is kept. 100 or more: A
; kept, C set, N and Z from A less 100. V kept.
ex_binbcd:
    cmp #$64
    bcs ex_binbcd_at0
    phx
    ldx #$FF
    sec
ex_binbcd_at1:
    inx
    sbc #$0A
    bcs ex_binbcd_at1
    adc #$0A
    sax
    asl a
    asl a
    asl a
    asl a
    stx z:CardPointerLo
    adc z:CardPointerLo
    plx
    clc
ex_binbcd_at0:
    rts


; @card 03:CD10 mul_s8
; WHAT IT DOES: Multiplies two signed bytes for a signed 16-bit product in _CX.
; HOW: Each operand's size taken, the negative ones counted in Y; mul_u8_ax; the product negated when the count is odd.
; WAITS: no.
; Entry: _AL, _BL. Exit: X the high byte of the sizes' product, Y 0. Count even: A the count's half, C from the multiply in its
; bit 7, C 0. Odd: A the product's high byte, N, Z, C and V from the negation. V else the multiply's adds', or 0.
mul_s8:
    lda z:CardAl
    cly
    bit #$80
    beq mul_s8_at0
    eor #$FF
    inc a
    iny
mul_s8_at0:
    tax
    lda z:CardBl
    bit #$80
    beq mul_s8_at1
    eor #$FF
    inc a
    iny
mul_s8_at1:
    sax
    phy
    bsr mul_u8_ax
    pla
    ror a
    bcc mul_s8_at2
    cla
    sec
    sbc z:CardCl
    sta z:CardCl
    cla
    sbc z:CardCh
    sta z:CardCh
mul_s8_at2:
    rts

; @card 03:CD3A mul_u8
; WHAT IT DOES: Multiplies two unsigned bytes for a 16-bit product in _CX.
; HOW: _AL to A and _BL to X, and on into mul_u8_ax.
; WAITS: no.
; Entry: _AL, _BL. Exit: as mul_u8_ax.
mul_u8:
    lda z:CardAl
    ldx z:CardBl

; @card 03:CD3E mul_u8_ax
; WHAT IT DOES: Multiplies A by X for a 16-bit product in _CX.
; HOW: Shift and add over eight rounds, the multiplier in the high register moving out as the product moves in. _CL takes the
; multiplicand first, is read again at every add, and then takes the product's low byte.
; WAITS: no.
; Entry: A, X. Exit: A the low byte, X the high, Y 0, N 0, Z 1; C from the last round's add, V from the last add (kept if there
; was none).
mul_u8_ax:
    sta z:CardCl
    cla
    ldy #$08
mul_u8_ax_at0:
    asl a
    sax
    rol a
    sax
    bcc mul_u8_ax_at1
    clc
    adc z:CardCl
    bcc mul_u8_ax_at1
    inx
mul_u8_ax_at1:
    dey
    bne mul_u8_ax_at0
    stx z:CardCh
    sta z:CardCl
    rts

; @card 03:CD57 mul_s16
; WHAT IT DOES: Multiplies two signed words, _AX and _BX, for a signed 32-bit product in _CX and _DX.
; HOW: A negative operand negated where it lies and counted in Y; mul_u16; the product negated when the count is odd.
; WAITS: no.
; Entry: _AX, _BX; C (as mul_u16 takes it when neither is negative). Exit: X 0, Y the count. Count even: A its half with
; mul_u16's C in bit 7, C 0, N and Z from A. Odd: A the top byte of the product, N, Z, C and V from the negation.
mul_s16:
    cly
    bbr7 CardAh,mul_s16_at0
    cla
    sec
    sbc z:CardAl
    sta z:CardAl
    cla
    sbc z:CardAh
    sta z:CardAh
    iny
mul_s16_at0:
    bbr7 CardBh,mul_s16_at1
    cla
    sec
    sbc z:CardBl
    sta z:CardBl
    cla
    sbc z:CardBh
    sta z:CardBh
    iny
mul_s16_at1:
    bsr mul_u16
    tya
    ror a
    bcc mul_s16_at2
    cla
    sec
    sbc z:CardCl
    sta z:CardCl
    cla
    sbc z:CardCh
    sta z:CardCh
    cla
    sbc z:CardDl
    sta z:CardDl
    cla
    sbc z:CardDh
    sta z:CardDh
mul_s16_at2:
    rts

; @card 03:CD92 mul_u16
; WHAT IT DOES: Multiplies two unsigned words, _AX and _BX, for a 32-bit product in _CX and _DX.
; HOW: _AX copied to CardPointerLo-Hi and shifted out over sixteen rounds, _BX added to the product's top where a bit is set.
; WAITS: no.
; Entry: _AX, _BX; C, which the first ROR takes into the copy (it is shifted out again before the end). Exit: X 0, N 0, Z 1,
; C the bit last shifted out of _CL; A the last sum's byte, or _AH if there was none; V the last add's, or kept; Y kept.
mul_u16:
    stz z:CardCl
    stz z:CardCh
    stz z:CardDl
    stz z:CardDh
    lda z:CardAl
    sta z:CardPointerLo
    lda z:CardAh
    sta z:CardPointerHi
    ldx #$10
mul_u16_at0:
    ror z:CardPointerHi
    ror z:CardPointerLo
    bcc mul_u16_at1
    clc
    lda z:CardDl
    adc z:CardBl
    sta z:CardDl
    lda z:CardDh
    adc z:CardBh
    sta z:CardDh
mul_u16_at1:
    ror z:CardDh
    ror z:CardDl
    ror z:CardCh
    ror z:CardCl
    dex
    bne mul_u16_at0
    rts

; @card 03:CDC3 div_u8
; WHAT IT DOES: Divides _AL by _BL: the quotient to _CL, the remainder to _DL.
; HOW: Eight rounds of shift and subtract, the dividend and remainder swapped between A and X.
; WAITS: no.
; Entry: _AL, _BL. Exit: A the quotient, X the remainder, Y 0, N 0, Z 1, C 1 when the last round subtracted; V the last
; subtraction's, or kept.
div_u8:
    clx
    ldy #$08
    lda z:CardAl
div_u8_at0:
    asl a
    sax
    rol a
    cmp z:CardBl
    bcc div_u8_at1
    sbc z:CardBl
    inx
div_u8_at1:
    sax
    dey
    bne div_u8_at0
    sta z:CardCl
    stx z:CardDl
    rts

; @card 03:CDDB div_s16
; WHAT IT DOES: Divides the signed word _AX by _BX: the quotient to _CX, the remainder to _DX, which takes the dividend's sign.
; HOW: The dividend's sign and the signs' difference kept as two pushed flag bytes; the sizes to _CX (doubled) and
; CardPointerLo-Hi; div_u16_core; the quotient then the remainder negated as the pulled flags' N says.
; WAITS: no.
; Entry: _AX, _BX. Exit: X 0, Y kept; the flags the second pulled (N the dividend's sign, Z its high byte zero, C and V the
; caller's) unless the remainder was negated, then N, Z, C and V from that; A the last byte the routine loaded.
div_s16:
    lda z:CardAh
    php
    sta z:CardCh
    eor z:CardBh
    php
    lda z:CardAl
    sta z:CardCl
    lda z:CardAh
    bpl div_s16_at0
    sec
    cla
    sbc z:CardAl
    sta z:CardCl
    cla
    sbc z:CardAh
    sta z:CardCh
div_s16_at0:
    lda z:CardBl
    sta z:CardPointerLo
    lda z:CardBh
    sta z:CardPointerHi
    bpl div_s16_at1
    sec
    cla
    sbc z:CardBl
    sta z:CardPointerLo
    cla
    sbc z:CardBh
    sta z:CardPointerHi
div_s16_at1:
    asl z:CardCl
    rol z:CardCh
    bsr div_u16_core
    plp
    bpl div_s16_at2
    sec
    cla
    sbc z:CardCl
    sta z:CardCl
    cla
    sbc z:CardCh
    sta z:CardCh
div_s16_at2:
    plp
    bpl div_s16_at3
    sec
    cla
    sbc z:CardDl
    sta z:CardDl
    cla
    sbc z:CardDh
    sta z:CardDh
div_s16_at3:
    rts

; @card 03:CE2E div_u16
; WHAT IT DOES: Divides the unsigned word _AX by _BX: the quotient to _CX, the remainder to _DX.
; HOW: A divisor of 0 gives _CX 0 and leaves _DX. Else _BX to CardPointerLo-Hi, _AX doubled to _CX, and on into div_u16_core.
; WAITS: no.
; Entry: _AX, _BX. Exit: divisor 0: A 0, N 0, Z 1, the rest kept. Else as div_u16_core.
div_u16:
    lda z:CardBl
    ora z:CardBh
    bne div_u16_at0
    stz z:CardCl
    stz z:CardCh
    rts
div_u16_at0:
    lda z:CardBl
    sta z:CardPointerLo
    lda z:CardBh
    sta z:CardPointerHi
    lda z:CardAl
    asl a
    sta z:CardCl
    lda z:CardAh
    rol a
    sta z:CardCh

; @card 03:CE4B div_u16_core
; WHAT IT DOES: The word divide's sixteen rounds: the dividend in _CX and C, the divisor in CardPointerLo-Hi.
; HOW: Each round the dividend's next bit rolls into the remainder in _DX; where the divisor goes, it is subtracted and a 1
; rolls into the quotient in _CX.
; WAITS: no.
; Entry: _CX the dividend less its top bit, doubled; C that top bit. Exit: X 0, N 0, Z 1, C the bit last shifted out of _CH; A
; the last byte loaded; V the last subtraction's, or kept; Y kept.
div_u16_core:
    stz z:CardDl
    stz z:CardDh
    ldx #$10
div_u16_core_at0:
    rol z:CardDl
    rol z:CardDh
    lda z:CardDh
    cmp z:CardPointerHi
    bne div_u16_core_at1
    lda z:CardDl
    cmp z:CardPointerLo
div_u16_core_at1:
    bcc div_u16_core_at2
    lda z:CardDl
    sbc z:CardPointerLo
    sta z:CardDl
    lda z:CardDh
    sbc z:CardPointerHi
    sta z:CardDh
div_u16_core_at2:
    rol z:CardCl
    rol z:CardCh
    dex
    bne div_u16_core_at0
    rts

; @card 03:CE75 sqrt_u16
; WHAT IT DOES: The square root of the word _AX, to _CL.
; HOW: The work bytes cleared; sqrt_byte for _AH, then on into it for _AL, four bits of the root from each.
; WAITS: no.
; Entry: _AX. Exit: as sqrt_byte.
sqrt_u16:
    stz z:CardPointerHi
    stz z:CardCopyLo
    stz z:CardCopyHi
    stz z:CardFileLo
    stz z:CardCl
    lda z:CardAh
    sta z:CardPointerLo
    bsr sqrt_byte
    lda z:CardAl
    sta z:CardPointerLo

; @card 03:CE89 sqrt_byte
; WHAT IT DOES: Four bits of a square root from the byte in CardPointerLo.
; HOW: Each round the root in _CL and the trial in CardCopyHi and CardFileLo double, two more bits move into the remainder in
; CardPointerHi and CardCopyLo, and the trial plus 1 is subtracted where it goes.
; WAITS: no.
; Entry: CardPointerLo; the root, trial and remainder so far. Exit: Y 0, N 0, Z 1, C 1 when the last round subtracted; A and V
; from the last high subtraction; X kept.
sqrt_byte:
    ldy #$04
sqrt_byte_at0:
    asl z:CardCl
    asl z:CardCopyHi
    rol z:CardFileLo
    asl z:CardPointerLo
    rol z:CardPointerHi
    rol z:CardCopyLo
    asl z:CardPointerLo
    rol z:CardPointerHi
    rol z:CardCopyLo
    inc z:CardCopyHi
    lda z:CardPointerHi
    sec
    sbc z:CardCopyHi
    lda z:CardCopyLo
    sbc z:CardFileLo
    bcs sqrt_byte_at1
    dec z:CardCopyHi
    bra sqrt_byte_at2
sqrt_byte_at1:
    lda z:CardPointerHi
    sec
    sbc z:CardCopyHi
    sta z:CardPointerHi
    lda z:CardCopyLo
    sbc z:CardFileLo
    sta z:CardCopyLo
    inc z:CardCopyHi
    inc z:CardCl
sqrt_byte_at2:
    dey
    bne sqrt_byte_at0
    rts

; @card 03:CEC3 cos_byte
; WHAT IT DOES: The cosine of an angle in degrees, in 256ths.
; HOW: 90 less the angle, by EOR, SEC and ADC, and on into sin_byte.
; WAITS: no.
; Entry: A the angle. Exit: as sin_byte for 90 less it; V from that addition.
cos_byte:
    eor #$FF
    sec
    adc #$5A

; @card 03:CEC8 sin_byte
; WHAT IT DOES: The sine of an angle of 0 to 86 degrees, in 256ths.
; HOW: MathSinTable read at the angle.
; WAITS: no.
; Entry: A the angle. Exit: below 87: A the sine, X the angle, N and Z from A, C 0. Else A the angle, C 1, N and Z from A less
; 87. Y, V kept.
sin_byte:
    cmp #$57
    bcs sin_byte_at0
    tax
    lda a:MathSinTable,x
    clc
sin_byte_at0:
    rts

; @card 03:CED2 atan_byte
; WHAT IT DOES: The angle in degrees whose tangent is X 64ths.
; HOW: _AX is rotated (_AH once into _AL, _AL twice), a result nothing here uses; MathAtanTable read at X.
; WAITS: no.
; Entry: X; _AX and C (rotated). Exit: A the angle, N and Z from it; C the bit the last ROR took from _AL; X, Y, V kept.
atan_byte:
    ror z:CardAh
    ror z:CardAl
    ror z:CardAl
    txa
    lda a:MathAtanTable,x
    rts

; @card 00:FDBF ma_mul8s
; WHAT IT DOES: The BIOS's signed byte multiply: mul_s8.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: _AL, _BL signed; the other registers and the flags as mul_s8 takes them. Exit: _CX the signed product; the
; registers and flags as mul_s8 leaves them, the flags as pushed (T clear, B set).
ma_mul8s:
    bsr map_math_bank
    jsr mul_s8
    bra unmap_math_bank

; @card 00:FDCD ma_mul16s
; WHAT IT DOES: The BIOS's signed word multiply: mul_s16.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: _AX, _BX signed (left as their sizes); the other registers and the flags as mul_s16 takes them. Exit: _CX and
; _DX the signed 32-bit product; the registers and flags as mul_s16 leaves them, the flags as pushed (T clear, B set).
ma_mul16s:
    bsr map_math_bank
    jsr mul_s16
    bra unmap_math_bank

; @card 00:FDD4 ma_mul16u
; WHAT IT DOES: The BIOS's unsigned word multiply: mul_u16.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: _AX, _BX; the other registers and the flags as mul_u16 takes them. Exit: _CX and _DX the 32-bit product; the
; registers and flags as mul_u16 leaves them, the flags as pushed (T clear, B set).
ma_mul16u:
    bsr map_math_bank
    jsr mul_u16
    bra unmap_math_bank

; @card 00:FDDB ma_div8u
; WHAT IT DOES: The BIOS's unsigned byte divide: div_u8.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: _AL the dividend, _BL the divisor; the other registers and the flags as div_u8 takes them. Exit: _CL the
; quotient, _DL the remainder; the registers and flags as div_u8 leaves them, the flags as pushed (T clear, B set).
ma_div8u:
    bsr map_math_bank
    jsr div_u8
    bra unmap_math_bank

; @card 00:FDE2 ma_div16s
; WHAT IT DOES: The BIOS's signed word divide: div_s16.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: _AX the dividend, _BX the divisor; the other registers and the flags as div_s16 takes them. Exit: _CX the
; quotient, _DX the remainder; the registers and flags as div_s16 leaves them, the flags as pushed (T clear, B set).
ma_div16s:
    bsr map_math_bank
    jsr div_s16
    bra unmap_math_bank

; @card 00:FDE9 ma_div16u
; WHAT IT DOES: The BIOS's unsigned word divide: div_u16.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: _AX the dividend, _BX the divisor; the other registers and the flags as div_u16 takes them. Exit: _CX the
; quotient, _DX the remainder; _CX 0 for a divisor of 0; the registers and flags as div_u16 leaves them, the flags as
; pushed (T clear, B set).
ma_div16u:
    bsr map_math_bank
    jsr div_u16
    bra unmap_math_bank

; @card 00:FDF0 ma_sqrt
; WHAT IT DOES: The BIOS's square root: sqrt_u16.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: _AX; the other registers and the flags as sqrt_u16 takes them. Exit: _CL the root; the registers and flags as
; sqrt_u16 leaves them, the flags as pushed (T clear, B set).
ma_sqrt:
    bsr map_math_bank
    jsr sqrt_u16
    bra unmap_math_bank

; @card 00:FDF7 ma_cos
; WHAT IT DOES: The BIOS's cosine: cos_byte.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: A the angle in degrees; the other registers and the flags as cos_byte takes them. Exit: A the cosine in 256ths;
; the registers and flags as cos_byte leaves them, the flags as pushed (T clear, B set).
ma_cos:
    bsr map_math_bank
    jsr cos_byte
    bra unmap_math_bank

; @card 00:FDFE ma_sin
; WHAT IT DOES: The BIOS's sine: sin_byte.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: A the angle in degrees; the other registers and the flags as sin_byte takes them. Exit: A the sine in 256ths;
; the registers and flags as sin_byte leaves them, the flags as pushed (T clear, B set).
ma_sin:
    bsr map_math_bank
    jsr sin_byte
    bra unmap_math_bank

; @card 00:FE05 ma_atni
; WHAT IT DOES: The BIOS's arctangent: atan_byte.
; HOW: map_math_bank, the routine, and a tail jump to unmap_math_bank.
; WAITS: no.
; Entry: X the index, _AX shifted; the other registers and the flags as atan_byte takes them. Exit: A the angle in
; degrees; the registers and flags as atan_byte leaves them, the flags as pushed (T clear, B set).
ma_atni:
    bsr map_math_bank
    jsr atan_byte
    bra unmap_math_bank
