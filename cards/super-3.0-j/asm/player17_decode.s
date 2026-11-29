; @card 17:42C2 cdg_decode_pack
; WHAT IT DOES: Decodes the next pack of the subcode, if there is one, and runs its CD+G instruction.
; HOW: Only while CardCdgTaking. cdg_next_pack into CardCdgPack (none: done); cdg_unscramble and cdg_correct_pack;
; then for command 9 and an instruction not 0, CardCdgInstructions is looked through to $FF and, where the number
; is the pack's instruction, cdg_run_instruction.
; WAITS: no.
; Entry: nothing. Exit: as the path leaves them.
cdg_decode_pack:
    bbr0 CardCdgTaking,cdg_decode_pack_at2
    lda #$49
    sta z:CardCdgPackTo
    lda #$20
    sta z:CardCdgPackToHi
    jsr cdg_next_pack
    bcs cdg_decode_pack_at2
    jsr cdg_unscramble
    jsr cdg_correct_pack
    lda z:CardCdgPack
    cmp #$09
    bne cdg_decode_pack_at2
    lda z:CardCdgPack+1
    beq cdg_decode_pack_at2
    cly
cdg_decode_pack_at0:
    lda a:CardCdgInstructions,y
    bmi cdg_decode_pack_at2
    cmp z:CardCdgPack+1
    bne cdg_decode_pack_at1
    jsr cdg_run_instruction
    bra cdg_decode_pack_at2
cdg_decode_pack_at1:
    iny
    iny
    iny
    bra cdg_decode_pack_at0
cdg_decode_pack_at2:
    rts

; @card 17:42F7 cdg_unscramble
; WHAT IT DOES: Puts back the three symbols of the pack that the disc's interleave moved.
; HOW: Symbols 1 and 18, 2 and 5, and 3 and 23 swapped.
; WAITS: no.
; Entry: nothing. Exit: A and Y the old symbol 3.
cdg_unscramble:
    lda z:CardCdgPack+1
    tay
    lda z:CardCdgPack+18
    sta z:CardCdgPack+1
    tya
    sta z:CardCdgPack+18
    lda z:CardCdgPack+2
    tay
    lda z:CardCdgPack+5
    sta z:CardCdgPack+2
    tya
    sta z:CardCdgPack+5
    lda z:CardCdgPack+3
    tay
    lda z:CardCdgPack+23
    sta z:CardCdgPack+3
    tya
    sta z:CardCdgPack+23
    rts

; @card 17:4316 cdg_run_instruction
; WHAT IT DOES: Runs the routine of a CD+G instruction.
; HOW: Its word from the entry of CardCdgInstructions at Y into CardCdgHandler, and a JMP through it: the C
; dispatches on the word, low byte read first. Only $43EA, the memory preset, is filed; the other seven
; routines lie in code the map does not reach (it follows the table's first entry only) and are not filed.
; WAITS: as the routine.
; Entry: Y the entry's offset. Exit: as the routine.
cdg_run_instruction:
    lda a:CardCdgInstructions+1,y
    sta z:CardCdgHandler
    lda a:CardCdgInstructions+2,y
    sta z:CardCdgHandlerHi
    jmp (ZeroPage+CardCdgHandler)

; @card 17:4323 cdg_fill_screen
; WHAT IT DOES: Fills the picture's tiles with one colour.
; HOW: The colour's low four bits to CardCdgColor0, cdg_color_planes; the VRAM write address $3E00, the first
; tile's (chosen through CardVdcReg with ST0), and cdg_fill_tile 28 times 39 times.
; WAITS: no.
; Entry: A the colour. Exit: X 0, Y 0, Z 1.
cdg_fill_screen:
    and #$0F
    sta z:CardCdgColor0
    jsr cdg_color_planes
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    cla
    st1 #$00
    st2 #$3E
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    ldx #$1C
cdg_fill_screen_at0:
    ldy #$27
cdg_fill_screen_at1:
    jsr cdg_fill_tile
    dey
    bne cdg_fill_screen_at1
    dex
    bne cdg_fill_screen_at0
    rts

; @card 17:4349 cdg_fill_tile
; WHAT IT DOES: Writes one tile of CardCdgColor0 to VRAM.
; HOW: Eight words of its planes 0 and 1, then eight of planes 2 and 3, each byte read for each write.
; WAITS: no.
; Entry: the VDC's data register chosen. Exit: A plane 3's byte.
cdg_fill_tile:
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    rts

; @card 17:43EA cdg_memory_preset
; WHAT IT DOES: The CD+G instruction 1, memory preset: clears the picture to one colour.
; HOW: Only when the pack's repeat count (symbol 5) is 0: cdg_fill_screen with symbol 4's colour, cdg_make_map and
; cdg_scroll_home; the shifts and scrolls the scroll routines keep, cleared.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: A 0 (the repeat count) or as cdg_scroll_home.
cdg_memory_preset:
    lda z:CardCdgPack+5
    bne cdg_memory_preset_at0
    lda z:CardCdgPack+4
    jsr cdg_fill_screen
    jsr cdg_make_map
    jsr cdg_scroll_home
    stz z:CardCdgColumnShift
    stz z:CardCdgRowShift
    stz z:CardCdgScrolledX
    stz z:CardCdgScrolledY
cdg_memory_preset_at0:
    rts

; @card 17:477D cdg_color_planes
; WHAT IT DOES: Makes the plane bytes of the two colours, CardCdgColor0 and CardCdgColor1.
; HOW: Each colour's low four bits times four index CardCdgColorPlanes; its four bytes go to CardCdgColor0Planes or
; CardCdgColor1Planes.
; WAITS: no.
; Entry: nothing. Exit: A the last plane byte, X its offset.
cdg_color_planes:
    lda z:CardCdgColor0
    and #$0F
    asl a
    asl a
    tax
    lda a:CardCdgColorPlanes,x
    sta z:CardCdgColor0Planes
    lda a:CardCdgColorPlanes+1,x
    sta z:CardCdgColor0Planes+1
    lda a:CardCdgColorPlanes+2,x
    sta z:CardCdgColor0Planes+2
    lda a:CardCdgColorPlanes+3,x
    sta z:CardCdgColor0Planes+3
    lda z:CardCdgColor1
    and #$0F
    asl a
    asl a
    tax
    lda a:CardCdgColorPlanes,x
    sta z:CardCdgColor1Planes
    lda a:CardCdgColorPlanes+1,x
    sta z:CardCdgColor1Planes+1
    lda a:CardCdgColorPlanes+2,x
    sta z:CardCdgColor1Planes+2
    lda a:CardCdgColorPlanes+3,x
    sta z:CardCdgColor1Planes+3
    rts

; @card 17:4F8E cdg_correct_pack
; WHAT IT DOES: Puts right up to two wrong symbols of the pack by its P parity, then one of its first two by its Q
; parity.
; HOW: The four syndromes: the plain sum of the 24 symbols, and their sums weighted by the powers of alpha, alpha
; squared and alpha cubed (Horner's rule through CardCdgTimesAlpha, CardCdgTimesAlpha2 and CardCdgTimesAlpha3).
; All 0: no error. Else their logs, and the three error terms S1 S1 + S0 S2, S1 S2 + S0 S3, S2 S2 + S1 S3. All 0:
; one error, at 23 less log S2 over S1, put right by S0. Else two: their locators' logs from the terms (a root of
; y y + y = c through CardCdgRootLogs), and their values; if they give back S1, each in place is put right. Then
; the Q check: the sum of the first four symbols and their sum weighted by alpha; the log of the second over the
; first, 3 or 2, puts symbol 0 or 1 right. Every carry is as the ADCs and SBCs chain it: the ASL before an ADC
; gives it bit 7 of a log.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as the Q check's last step.
cdg_correct_pack:
    lda z:CardCdgPack
    eor z:CardCdgPack+1
    eor z:CardCdgPack+2
    eor z:CardCdgPack+3
    eor z:CardCdgPack+4
    eor z:CardCdgPack+5
    eor z:CardCdgPack+6
    eor z:CardCdgPack+7
    eor z:CardCdgPack+8
    eor z:CardCdgPack+9
    eor z:CardCdgPack+10
    eor z:CardCdgPack+11
    eor z:CardCdgPack+12
    eor z:CardCdgPack+13
    eor z:CardCdgPack+14
    eor z:CardCdgPack+15
    eor z:CardCdgPack+16
    eor z:CardCdgPack+17
    eor z:CardCdgPack+18
    eor z:CardCdgPack+19
    eor z:CardCdgPack+20
    eor z:CardCdgPack+21
    eor z:CardCdgPack+22
    eor z:CardCdgPack+23
    and #$3F
    sta z:CardCdgSyndromes
    ldx z:CardCdgPack
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+1
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+2
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+3
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+4
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+5
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+6
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+7
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+8
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+9
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+10
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+11
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+12
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+13
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+14
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+15
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+16
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+17
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+18
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+19
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+20
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+21
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+22
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+23
    and #$3F
    sta z:CardCdgSyndromes+1
    ldx z:CardCdgPack
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+1
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+2
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+3
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+4
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+5
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+6
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+7
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+8
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+9
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+10
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+11
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+12
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+13
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+14
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+15
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+16
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+17
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+18
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+19
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+20
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+21
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+22
    tax
    lda a:CardCdgTimesAlpha2,x
    eor z:CardCdgPack+23
    and #$3F
    sta z:CardCdgSyndromes+2
    ldx z:CardCdgPack
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+1
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+2
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+3
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+4
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+5
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+6
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+7
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+8
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+9
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+10
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+11
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+12
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+13
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+14
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+15
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+16
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+17
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+18
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+19
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+20
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+21
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+22
    tax
    lda a:CardCdgTimesAlpha3,x
    eor z:CardCdgPack+23
    and #$3F
    sta z:CardCdgSyndromes+3
    ora z:CardCdgSyndromes
    ora z:CardCdgSyndromes+1
    ora z:CardCdgSyndromes+2
    bne cdg_correct_pack_at0
    jmp cdg_correct_pack_at10
cdg_correct_pack_at0:
    ldx z:CardCdgSyndromes
    lda a:CardCdgLog,x
    sta z:CardCdgSyndromeLogs
    ldx z:CardCdgSyndromes+1
    lda a:CardCdgLog,x
    sta z:CardCdgSyndromeLogs+1
    ldx z:CardCdgSyndromes+2
    lda a:CardCdgLog,x
    sta z:CardCdgSyndromeLogs+2
    ldx z:CardCdgSyndromes+3
    lda a:CardCdgLog,x
    sta z:CardCdgSyndromeLogs+3
    lda z:CardCdgSyndromeLogs+1
    asl a
    tax
    lda a:CardCdgExp,x
    sta z:CardCdgProduct
    lda z:CardCdgSyndromeLogs
    adc z:CardCdgSyndromeLogs+2
    tax
    lda a:CardCdgExp,x
    eor z:CardCdgProduct
    sta z:CardCdgErrorTerms
    lda z:CardCdgSyndromeLogs+1
    adc z:CardCdgSyndromeLogs+2
    tax
    lda a:CardCdgExp,x
    sta z:CardCdgProduct
    lda z:CardCdgSyndromeLogs
    adc z:CardCdgSyndromeLogs+3
    tax
    lda a:CardCdgExp,x
    eor z:CardCdgProduct
    sta z:CardCdgErrorTerms+1
    lda z:CardCdgSyndromeLogs+2
    asl a
    tax
    lda a:CardCdgExp,x
    sta z:CardCdgProduct
    lda z:CardCdgSyndromeLogs+1
    adc z:CardCdgSyndromeLogs+3
    tax
    lda a:CardCdgExp,x
    eor z:CardCdgProduct
    sta z:CardCdgErrorTerms+2
    ora z:CardCdgErrorTerms
    ora z:CardCdgErrorTerms+1
    bne cdg_correct_pack_at3
    lda z:CardCdgSyndromeLogs+2
    sec
    sbc z:CardCdgSyndromeLogs+1
    bpl cdg_correct_pack_at1
    sbc #$C0
    bmi cdg_correct_pack_at2
cdg_correct_pack_at1:
    eor #$FF
    clc
    adc #$18
    bmi cdg_correct_pack_at2
    tax
    lda z:CardCdgPack,x
    eor z:CardCdgSyndromes
    sta z:CardCdgPack,x
cdg_correct_pack_at2:
    jmp cdg_correct_pack_at10
cdg_correct_pack_at3:
    ldx z:CardCdgErrorTerms
    lda a:CardCdgLog,x
    sta z:CardCdgErrorTermLogs
    ldx z:CardCdgErrorTerms+1
    lda a:CardCdgLog,x
    sta z:CardCdgErrorTermLogs+1
    ldx z:CardCdgErrorTerms+2
    lda a:CardCdgLog,x
    sta z:CardCdgErrorTermLogs+2
    lda z:CardCdgErrorTermLogs+1
    sec
    sbc z:CardCdgErrorTermLogs
    bpl cdg_correct_pack_at4
    sbc #$C0
cdg_correct_pack_at4:
    sta z:CardCdgRatioLog
    tax
    lda a:CardCdgExp,x
    sta z:CardCdgRatio
    lda z:CardCdgErrorTermLogs+2
    sec
    sbc z:CardCdgErrorTermLogs+1
    bpl cdg_correct_pack_at5
    sbc #$C0
cdg_correct_pack_at5:
    clc
    adc z:CardCdgErrorTermLogs
    cmp #$3F
    bmi cdg_correct_pack_at6
    sbc #$3F
cdg_correct_pack_at6:
    sec
    sbc z:CardCdgErrorTermLogs+1
    bpl cdg_correct_pack_at7
    sbc #$C0
cdg_correct_pack_at7:
    tax
    lda a:CardCdgRootLogs,x
    clc
    adc z:CardCdgRatioLog
    cmp #$3F
    bmi cdg_correct_pack_at8
    sbc #$3F
cdg_correct_pack_at8:
    sta z:CardCdgFirstErrorLog
    tax
    lda a:CardCdgExp,x
    eor z:CardCdgRatio
    tax
    lda a:CardCdgLog,x
    sta z:CardCdgSecondErrorLog
    lda z:CardCdgFirstErrorLog
    clc
    adc z:CardCdgSyndromeLogs
    tax
    lda a:CardCdgExp,x
    eor z:CardCdgSyndromes+1
    tax
    lda a:CardCdgLog,x
    sec
    sbc z:CardCdgRatioLog
    bpl cdg_correct_pack_at9
    sbc #$C0
cdg_correct_pack_at9:
    tax
    lda a:CardCdgExp,x
    sta z:CardCdgSecondError
    eor z:CardCdgSyndromes
    sta z:CardCdgFirstError
    tax
    lda a:CardCdgLog,x
    clc
    adc z:CardCdgFirstErrorLog
    tax
    lda a:CardCdgExp,x
    sta z:CardCdgProduct
    lda z:CardCdgSecondError
    tax
    lda a:CardCdgLog,x
    clc
    adc z:CardCdgSecondErrorLog
    tax
    lda a:CardCdgExp,x
    eor z:CardCdgProduct
    cmp z:CardCdgSyndromes+1
    bne cdg_correct_pack_at10
    lda z:CardCdgFirstErrorLog
    eor #$FF
    clc
    adc #$18
    bmi cdg_correct_pack_at10
    tax
    lda z:CardCdgPack,x
    eor z:CardCdgFirstError
    sta z:CardCdgPack,x
    lda z:CardCdgSecondErrorLog
    eor #$FF
    clc
    adc #$18
    bmi cdg_correct_pack_at10
    tax
    lda z:CardCdgPack,x
    eor z:CardCdgSecondError
    sta z:CardCdgPack,x
cdg_correct_pack_at10:
    lda z:CardCdgPack
    eor z:CardCdgPack+1
    eor z:CardCdgPack+2
    eor z:CardCdgPack+3
    sta z:CardCdgQSum
    tax
    lda a:CardCdgLog,x
    sta z:CardCdgQSumLog
    ldx z:CardCdgPack
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+1
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+2
    tax
    lda a:CardCdgTimesAlpha,x
    eor z:CardCdgPack+3
    sta z:CardCdgQWeighted
    tax
    lda a:CardCdgLog,x
    sta z:CardCdgQWeightedLog
    sec
    sbc z:CardCdgQSumLog
    bpl cdg_correct_pack_at11
    sbc #$C0
cdg_correct_pack_at11:
    cmp #$03
    bne cdg_correct_pack_at12
    lda z:CardCdgPack
    eor z:CardCdgQSum
    sta z:CardCdgPack
    bra cdg_correct_pack_at13
cdg_correct_pack_at12:
    cmp #$02
    bne cdg_correct_pack_at13
    lda z:CardCdgPack+1
    eor z:CardCdgQSum
    sta z:CardCdgPack+1
cdg_correct_pack_at13:
    rts
