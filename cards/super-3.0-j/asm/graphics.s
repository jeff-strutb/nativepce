; @card 03:C03C grp_box
; WHAT IT DOES: Draws the outline of the box with corners _AX (row _AL, column _AH) and _BX in colour _DL.
; HOW: The corners put in order, a horizontal line along each of the two rows, then a vertical line down each column.
; WAITS: no.
; Entry: _AX, _BX, _DL. Exit: X, Y, V as the last drawing leaves them; C 1 from the last line's end.
grp_box:
    jsr grp_order_columns
    jsr grp_order_rows
    lda z:CardAh
    ldy z:CardBh
    jsr grp_hline
    lda z:CardAl
    pha
    lda z:CardBl
    sta z:CardAl
    lda z:CardAh
    ldy z:CardBh
    jsr grp_hline
    pla
    sta z:CardAl
    pha
    jsr grp_vline
    lda z:CardBh
    sta z:CardAh
    pla
    sta z:CardAl
    bra grp_vline

; @card 03:C067 grp_fill_box
; WHAT IT DOES: Fills the box with corners _AX and _BX in colour _DL.
; HOW: The corners put in order, then falls into grp_fill_rows.
; WAITS: no.
; Entry: _AX, _BX, _DL. Exit: as grp_fill_rows.
grp_fill_box:
    jsr grp_order_columns
    jsr grp_order_rows

; @card 03:C06D grp_fill_rows
; WHAT IT DOES: Draws a horizontal line from column _AH to _BH on every row from _AL to _BL.
; HOW: grp_hline for each row, _AL counting up to _BL and then put back.
; WAITS: no.
; Entry: _AX, _BX, _DL. Exit: C 1; X, Y, V as the last line leaves them.
grp_fill_rows:
    lda z:CardAl
    pha
grp_fill_rows_at0:
    lda z:CardAh
    ldy z:CardBh
    jsr grp_hline
    lda z:CardAl
    cmp z:CardBl
    beq grp_fill_rows_at1
    inc z:CardAl
    bra grp_fill_rows_at0
grp_fill_rows_at1:
    pla
    sta z:CardAl
    rts

; @card 03:C085 grp_line
; WHAT IT DOES: Draws a line from _AX to _BX in colour _DL.
; HOW: Equal rows: the columns put in order and grp_hline. Else unequal columns: grp_line_sloped. Else the rows put in order
; and falls into grp_vline.
; WAITS: no.
; Entry: _AX, _BX, _DL. Exit: as the routine that draws leaves X, Y, C, V.
grp_line:
    lda z:CardAl
    cmp z:CardBl
    bne grp_line_at0
    jsr grp_order_columns
    lda z:CardAh
    ldy z:CardBh
    jmp grp_hline
grp_line_at0:
    lda z:CardAh
    cmp z:CardBh
    bne grp_line_sloped
    jsr grp_order_rows

; @card 03:C09E grp_vline
; WHAT IT DOES: Draws the dots of column _AH from row _AL up to the row before _BL.
; HOW: grp_dot_read for each row, _AL counting up until it is _BL.
; WAITS: no.
; Entry: _AX, _BL, _DL. Exit: C 1; X, Y, V as the last dot leaves them, kept if there was none. _AL is _BL.
grp_vline:
    lda z:CardBl
    cmp z:CardAl
    bne grp_vline_at0
    rts
grp_vline_at0:
    jsr grp_dot_read
    inc z:CardAl
    bra grp_vline

; @card 03:C0AC grp_line_sloped
; WHAT IT DOES: Draws a sloped line from _AX to _BX.
; HOW: Bresenham: the longer distance and the shorter, a step each way, an error of twice the shorter less the longer. A dot,
; then steps across while the error is above zero, then a step along; the last dot by a jump to grp_dot.
; WAITS: no.
; Entry: _AX, _BX, _DL. Exit: as grp_dot. _AX moves along the line.
grp_line_sloped:
    lda z:CardBh
    sec
    sbc z:CardAh
    bcs grp_line_sloped_at0
    lda z:CardAh
    sec
    sbc z:CardBh
grp_line_sloped_at0:
    sta a:CardGrpMajor
    lda z:CardBl
    sec
    sbc z:CardAl
    bcs grp_line_sloped_at1
    lda z:CardAl
    sec
    sbc z:CardBl
grp_line_sloped_at1:
    sta a:CardGrpMinor
    stz a:CardGrpAcross
    lda z:CardBh
    cmp z:CardAh
    beq grp_line_sloped_at3
    bcs grp_line_sloped_at2
    dec a:CardGrpAcross
    bra grp_line_sloped_at3
grp_line_sloped_at2:
    inc a:CardGrpAcross
grp_line_sloped_at3:
    stz a:CardGrpDown
    lda z:CardBl
    cmp z:CardAl
    beq grp_line_sloped_at5
    bcs grp_line_sloped_at4
    dec a:CardGrpDown
    bra grp_line_sloped_at5
grp_line_sloped_at4:
    inc a:CardGrpDown
grp_line_sloped_at5:
    stz a:CardGrpSteep
    lda a:CardGrpMinor
    cmp a:CardGrpMajor
    bcc grp_line_sloped_at6
    tax
    lda a:CardGrpMajor
    sta a:CardGrpMinor
    txa
    sta a:CardGrpMajor
    inc a:CardGrpSteep
grp_line_sloped_at6:
    stz a:CardGrpError
    stz a:CardGrpErrorHi
    lda a:CardGrpMinor
    asl a
    rol a:CardGrpErrorHi
    sec
    sbc a:CardGrpMajor
    sta a:CardGrpError
    lda a:CardGrpErrorHi
    sbc #$00
    sta a:CardGrpErrorHi
    stz a:CardGrpLineCount
grp_line_sloped_at7:
    lda a:CardGrpLineCount
    cmp a:CardGrpMajor
    bne grp_line_sloped_at8
    jmp grp_dot
grp_line_sloped_at8:
    inc a:CardGrpLineCount
    jsr grp_dot
grp_line_sloped_at9:
    lda a:CardGrpErrorHi
    bmi grp_line_sloped_at12
    ora a:CardGrpError
    beq grp_line_sloped_at12
    lda a:CardGrpSteep
    beq grp_line_sloped_at10
    lda a:CardGrpAcross
    clc
    adc z:CardAh
    sta z:CardAh
    bra grp_line_sloped_at11
grp_line_sloped_at10:
    lda a:CardGrpDown
    clc
    adc z:CardAl
    sta z:CardAl
grp_line_sloped_at11:
    stz z:CardCopyHi
    lda a:CardGrpMajor
    asl a
    rol z:CardCopyHi
    sta z:CardCopyLo
    lda a:CardGrpError
    sec
    sbc z:CardCopyLo
    sta a:CardGrpError
    lda a:CardGrpErrorHi
    sbc z:CardCopyHi
    sta a:CardGrpErrorHi
    jmp grp_line_sloped_at9
grp_line_sloped_at12:
    lda a:CardGrpSteep
    clc
    beq grp_line_sloped_at13
    lda a:CardGrpDown
    adc z:CardAl
    sta z:CardAl
    bra grp_line_sloped_at14
grp_line_sloped_at13:
    lda a:CardGrpAcross
    adc z:CardAh
    sta z:CardAh
grp_line_sloped_at14:
    lda a:CardGrpMinor
    stz z:CardCopyHi
    asl a
    rol z:CardCopyHi
    clc
    adc a:CardGrpError
    sta a:CardGrpError
    lda z:CardCopyHi
    adc a:CardGrpErrorHi
    sta a:CardGrpErrorHi
    jmp grp_line_sloped_at7

; @card 03:C1A8 grp_dot
; WHAT IT DOES: Draws the dot at _AX in colour _DL.
; HOW: When its word's planes are the ones held, grp_dot_cached; else grp_dot_read.
; WAITS: no.
; Entry: _AX, _DL. Exit: as the routine jumped to.
grp_dot:
    lda z:CardAl
    cmp z:CardGrpDotRow
    bne grp_dot_read
    lda z:CardAh
    and #$F8
    cmp z:CardGrpDotColumn
    bne grp_dot_read
    jmp grp_dot_cached

; @card 03:C1B9 grp_dot_read
; WHAT IT DOES: Draws the dot at _AX, reading its word from VRAM.
; HOW: The word's place kept in CardGrpDotColumn and CardGrpDotRow, its address made, then a jump to grp_plot_mask.
; WAITS: no.
; Entry: _AX, _DL. Exit: as grp_plot_mask.
grp_dot_read:
    lda z:CardAh
    and #$F8
    sta z:CardGrpDotColumn
    lda z:CardAl
    sta z:CardGrpDotRow
    lda z:CardAl
    lsr a
    lsr a
    lsr a
    tax
    lda z:CardAl
    and #$07
    clc
    adc a:CardGrpBase
    sta z:CardFileLo
    lda a:CardGrpRowHigh,x
    adc a:CardGrpBaseHi
    sta z:CardFileHi
    lda z:CardAh
    and #$F8
    asl a
    stz z:CardPointerLo
    rol z:CardPointerLo
    adc z:CardFileLo
    sta z:CardFileLo
    lda z:CardFileHi
    adc z:CardPointerLo
    sta z:CardFileHi
    lda z:CardAh
    and #$07
    sta a:CardGrpBit
    tax
    lda a:CardGrpBits,x
    jmp grp_plot_mask

; @card 03:C1FC grp_dot_cached
; WHAT IT DOES: Draws the dot at _AX from the plane bytes held in CardGrpPlanes, without reading VRAM.
; HOW: The address and the dot's mask; each plane byte given the colour's bit, kept and written, planes 0 and 1 and then,
; eight words on, 2 and 3.
; WAITS: no.
; Entry: _AX, _DL, CardGrpPlanes. Exit: Y and X the low and high bytes of the second pair's address, C and V from its add.
grp_dot_cached:
    lda z:CardAl
    lsr a
    lsr a
    lsr a
    tax
    lda z:CardAl
    and #$07
    clc
    adc a:CardGrpBase
    sta z:CardFileLo
    lda a:CardGrpRowHigh,x
    adc a:CardGrpBaseHi
    sta z:CardFileHi
    lda z:CardAh
    and #$F8
    asl a
    stz z:CardPointerLo
    rol z:CardPointerLo
    adc z:CardFileLo
    sta z:CardFileLo
    lda z:CardFileHi
    adc z:CardPointerLo
    sta z:CardFileHi
    lda z:CardAh
    and #$07
    sta a:CardGrpBit
    tax
    lda a:CardGrpBits,x
    sta z:CardGrpMask
    eor #$FF
    sta z:CardGrpMaskInverse
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    ldy z:CardFileLo
    sty a:VdcDataLo
    ldx z:CardFileHi
    stx a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda z:CardGrpPlanes
    and z:CardGrpMaskInverse
    bbr0 CardDl,grp_dot_cached_at0
    ora z:CardGrpMask
grp_dot_cached_at0:
    sta z:CardGrpPlanes
    sta a:VdcDataLo
    lda z:CardGrpPlanes+1
    and z:CardGrpMaskInverse
    bbr1 CardDl,grp_dot_cached_at1
    ora z:CardGrpMask
grp_dot_cached_at1:
    sta z:CardGrpPlanes+1
    sta a:VdcDataHi
    clc
    say
    adc #$08
    say
    sax
    adc #$00
    sax
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    sty a:VdcDataLo
    stx a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda z:CardGrpPlanes+2
    and z:CardGrpMaskInverse
    bbr2 CardDl,grp_dot_cached_at2
    ora z:CardGrpMask
grp_dot_cached_at2:
    sta z:CardGrpPlanes+2
    sta a:VdcDataLo
    lda z:CardGrpPlanes+3
    and z:CardGrpMaskInverse
    bbr3 CardDl,grp_dot_cached_at3
    ora z:CardGrpMask
grp_dot_cached_at3:
    sta z:CardGrpPlanes+3
    sta a:VdcDataHi
    rts

; @card 03:C2A2 grp_point
; WHAT IT DOES: Gives the colour of the dot at _AX.
; HOW: Gathered into CardPointerHi's low four bits, bit 7 kept, from CardGrpPlanes when they hold the dot's word, else from
; the four planes read from VRAM into CardGrpPlanes.
; WAITS: no.
; Entry: _AX. Exit: A the colour, X the dot's column in its tile. Held: C 1, V kept. Read: C and V from the address's add.
grp_point:
    lda z:CardPointerHi
    and #$80
    sta z:CardPointerHi
    lda z:CardAl
    cmp z:CardGrpDotRow
    bne grp_point_at4
    lda z:CardAh
    and #$F8
    cmp z:CardGrpDotColumn
    bne grp_point_at4
    lda z:CardAh
    and #$07
    tax
    lda a:CardGrpBits,x
    sta z:CardGrpMask
    lda z:CardGrpPlanes
    and z:CardGrpMask
    beq grp_point_at0
    smb0 z:CardPointerHi
grp_point_at0:
    lda z:CardGrpPlanes+1
    and z:CardGrpMask
    beq grp_point_at1
    smb1 z:CardPointerHi
grp_point_at1:
    lda z:CardGrpPlanes+2
    and z:CardGrpMask
    beq grp_point_at2
    smb2 z:CardPointerHi
grp_point_at2:
    lda z:CardGrpPlanes+3
    and z:CardGrpMask
    beq grp_point_at3
    smb3 z:CardPointerHi
grp_point_at3:
    lda z:CardPointerHi
    and #$0F
    rts
grp_point_at4:
    lda z:CardAh
    and #$F8
    sta z:CardGrpDotColumn
    lda z:CardAl
    sta z:CardGrpDotRow
    lda z:CardAl
    lsr a
    lsr a
    lsr a
    tax
    lda z:CardAl
    and #$07
    clc
    adc a:CardGrpBase
    sta z:CardFileLo
    lda a:CardGrpRowHigh,x
    adc a:CardGrpBaseHi
    sta z:CardFileHi
    lda z:CardAh
    and #$F8
    asl a
    stz z:CardPointerLo
    rol z:CardPointerLo
    adc z:CardFileLo
    sta z:CardFileLo
    lda z:CardFileHi
    adc z:CardPointerLo
    sta z:CardFileHi
    lda z:CardAh
    and #$07
    sta a:CardGrpBit
    tax
    lda a:CardGrpBits,x
    sta z:CardGrpMask
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardFileLo
    sta a:VdcDataLo
    lda z:CardFileHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda a:VdcDataLo
    sta z:CardGrpPlanes
    and z:CardGrpMask
    beq grp_point_at5
    smb0 z:CardPointerHi
grp_point_at5:
    lda a:VdcDataHi
    sta z:CardGrpPlanes+1
    and z:CardGrpMask
    beq grp_point_at6
    smb1 z:CardPointerHi
grp_point_at6:
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardFileLo
    sta a:VdcDataLo
    lda z:CardFileHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda a:VdcDataLo
    sta z:CardGrpPlanes+2
    and z:CardGrpMask
    beq grp_point_at7
    smb2 z:CardPointerHi
grp_point_at7:
    lda a:VdcDataHi
    sta z:CardGrpPlanes+3
    and z:CardGrpMask
    beq grp_point_at8
    smb3 z:CardPointerHi
grp_point_at8:
    lda z:CardPointerHi
    and #$0F
    rts

; @card 03:C390 grp_paint
; WHAT IT DOES: Flood fills from the dot at _AX with colour _DL, over the dots of that dot's colour.
; HOW: Nothing if the dot has the colour already. Seeds on a stack at CardGrpStack: each is widened left and right with
; grp_point, drawn with grp_hline, and the rows above and below scanned for new seeds with grp_paint_scan.
; The card's bugs: a span on row 0 leaves its two ends on the stack, so the RTS returns through them; the scan of the
; row below starts at the column that is that row's number.
; WAITS: no.
; Entry: _AX, _DL, CardGrpStack. Exit: X, Y, C, V as the last instructions leave them. _AX, CardPointerLo changed.
grp_paint:
    jsr grp_point
    sta a:CardGrpSeedColor
    cmp z:CardDl
    bne grp_paint_at0
    rts
grp_paint_at0:
    stz a:CardGrpStackTop
    lda z:CardAh
    ldy a:CardGrpStackTop
    sta (CardGrpStack),y
    iny
    lda z:CardAl
    sta (CardGrpStack),y
    iny
    sty a:CardGrpStackTop
grp_paint_at1:
    ldy a:CardGrpStackTop
    dey
    lda (CardGrpStack),y
    sta a:CardGrpSeedRow
    sta z:CardAl
    dey
    lda (CardGrpStack),y
    sta z:CardAh
    pha
    sty a:CardGrpStackTop
grp_paint_at2:
    jsr grp_point
    cmp a:CardGrpSeedColor
    bne grp_paint_at3
    dec z:CardAh
    lda z:CardAh
    cmp #$FF
    bne grp_paint_at2
grp_paint_at3:
    lda z:CardAh
    inc a
    tay
    pla
    sta z:CardAh
    phy
grp_paint_at4:
    inc z:CardAh
    jsr grp_point
    cmp a:CardGrpSeedColor
    bne grp_paint_at5
    lda z:CardAh
    bne grp_paint_at4
grp_paint_at5:
    lda z:CardAh
    dec a
    tay
    pla
    sta z:CardPointerLo
    cpy z:CardPointerLo
    bcc grp_paint_at7
    phy
    pha
    jsr grp_hline
    lda a:CardGrpSeedRow
    beq grp_paint_at6
    dec a
    sta z:CardAl
    pla
    ply
    jsr grp_paint_scan
grp_paint_at6:
    lda a:CardGrpSeedRow
    cmp #$FF
    beq grp_paint_at7
    inc a
    sta z:CardAl
    jsr grp_paint_scan
grp_paint_at7:
    lda a:CardGrpStackTop
    bne grp_paint_at1
    rts

; @card 03:C418 grp_paint_scan
; WHAT IT DOES: Scans row _AL from column A to column Y for seeds of a flood fill.
; HOW: A dot of the seed's colour that follows one that was not (CardPointerHi bit 7) is pushed on the fill's stack.
; WAITS: no.
; Entry: A first column, Y last, _AL the row. Exit: C 1, Y the last column, X the column's bit or the stack's top.
grp_paint_scan:
    sta z:CardAh
    smb7 z:CardPointerHi
grp_paint_scan_at0:
    jsr grp_point
    cmp a:CardGrpSeedColor
    beq grp_paint_scan_at1
    smb7 z:CardPointerHi
    bra grp_paint_scan_at2
grp_paint_scan_at1:
    bbr7 CardPointerHi,grp_paint_scan_at2
    sxy
    lda z:CardAh
    ldy a:CardGrpStackTop
    sta (CardGrpStack),y
    iny
    lda z:CardAl
    sta (CardGrpStack),y
    iny
    sty a:CardGrpStackTop
    sxy
    rmb7 z:CardPointerHi
grp_paint_scan_at2:
    cpy z:CardAh
    beq grp_paint_scan_at3
    inc z:CardAh
    bra grp_paint_scan_at0
grp_paint_scan_at3:
    rts

; @card 03:C448 grp_paint_border
; WHAT IT DOES: Flood fills from the dot at _AX with colour _DL, up to the colours of _BX's set bits and _DL.
; HOW: Nothing if the dot has colour _DL. grp_border_colors marks the borders in CardGrpGlyph; then as grp_paint, with a
; dot's mark deciding, and both neighbouring rows scanned over the whole span.
; WAITS: no.
; Entry: _AX, _BX, _DL, CardGrpStack. Exit: X, Y, C, V as the last instructions leave them. _AX, _BX changed.
grp_paint_border:
    jsr grp_point
    cmp z:CardDl
    bne grp_paint_border_at0
    rts
grp_paint_border_at0:
    jsr grp_border_colors
    stz a:CardGrpStackTop
    lda z:CardAh
    ldy a:CardGrpStackTop
    sta (CardGrpStack),y
    iny
    lda z:CardAl
    sta (CardGrpStack),y
    iny
    sty a:CardGrpStackTop
grp_paint_border_at1:
    ldy a:CardGrpStackTop
    dey
    lda (CardGrpStack),y
    sta a:CardGrpSeedRow
    sta z:CardAl
    dey
    lda (CardGrpStack),y
    sta z:CardAh
    pha
    sty a:CardGrpStackTop
grp_paint_border_at2:
    jsr grp_point
    tax
    lda a:CardGrpGlyph,x
    bne grp_paint_border_at3
    dec z:CardAh
    lda z:CardAh
    cmp #$FF
    bne grp_paint_border_at2
grp_paint_border_at3:
    lda z:CardAh
    inc a
    tay
    pla
    sta z:CardAh
    phy
grp_paint_border_at4:
    inc z:CardAh
    jsr grp_point
    tax
    lda a:CardGrpGlyph,x
    bne grp_paint_border_at5
    lda z:CardAh
    bne grp_paint_border_at4
grp_paint_border_at5:
    lda z:CardAh
    dec a
    tay
    pla
    sta z:CardPointerLo
    pha
    phy
    cpy z:CardPointerLo
    bcc grp_paint_border_at7
    jsr grp_hline
    lda a:CardGrpSeedRow
    beq grp_paint_border_at6
    dec a
    sta z:CardAl
    ply
    pla
    pha
    phy
    jsr grp_paint_border_scan
grp_paint_border_at6:
    lda a:CardGrpSeedRow
    cmp #$FF
    beq grp_paint_border_at7
    inc a
    sta z:CardAl
    ply
    pla
    jsr grp_paint_border_scan
    pha
    phy
grp_paint_border_at7:
    ply
    pla
    lda a:CardGrpStackTop
    bne grp_paint_border_at1
    rts

; @card 03:C4DA grp_paint_border_scan
; WHAT IT DOES: Scans row A from column A to column Y for seeds of a border fill.
; HOW: As grp_paint_scan, a seed being a dot that is not a border after one that is.
; WAITS: no.
; Entry: A first column, Y last, _AL the row. Exit: A the last mark or the row of a seed pushed, C 1, Y kept.
grp_paint_border_scan:
    sta z:CardAh
    smb7 z:CardPointerHi
grp_paint_border_scan_at0:
    jsr grp_point
    tax
    lda a:CardGrpGlyph,x
    beq grp_paint_border_scan_at1
    smb7 z:CardPointerHi
    bra grp_paint_border_scan_at2
grp_paint_border_scan_at1:
    bbr7 CardPointerHi,grp_paint_border_scan_at2
    sxy
    lda z:CardAh
    ldy a:CardGrpStackTop
    sta (CardGrpStack),y
    iny
    lda z:CardAl
    sta (CardGrpStack),y
    iny
    sty a:CardGrpStackTop
    rmb7 z:CardPointerHi
    sxy
grp_paint_border_scan_at2:
    cpy z:CardAh
    beq grp_paint_border_scan_at3
    inc z:CardAh
    jmp grp_paint_border_scan_at0
grp_paint_border_scan_at3:
    rts

; @card 03:C50C grp_border_colors
; WHAT IT DOES: Marks which colours stop a border fill: those of _BX's set bits, and _DL.
; HOW: CardGrpGlyph's 32 bytes cleared; _BX shifted out a bit a colour; CardGrpGlyph at _DL counted up.
; WAITS: no.
; Entry: _BX, _DL. Exit: X _DL, C 1. _BX 0.
grp_border_colors:
    ldx #$1F
grp_border_colors_at0:
    stz a:CardGrpGlyph,x
    dex
    bpl grp_border_colors_at0
    clx
grp_border_colors_at1:
    lsr z:CardBh
    ror z:CardBl
    bcc grp_border_colors_at2
    inc a:CardGrpGlyph,x
grp_border_colors_at2:
    inx
    cpx #$10
    bne grp_border_colors_at1
    ldx z:CardDl
    inc a:CardGrpGlyph,x
    rts

; @card 03:C529 grp_clear
; WHAT IT DOES: Clears the bitmap: $4000 words of zero from CardGrpBase.
; HOW: The write address, then 64 times 256 words.
; WAITS: no.
; Entry: CardGrpBase. Exit: X 0, Y 0; C, V kept.
grp_clear:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda a:CardGrpBase
    sta a:VdcDataLo
    lda a:CardGrpBaseHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    ldy #$40
grp_clear_at0:
    clx
grp_clear_at1:
    stz a:VdcDataLo
    stz a:VdcDataHi
    dex
    bne grp_clear_at1
    dey
    bne grp_clear_at0
    rts

; @card 03:C551 grp_hline
; WHAT IT DOES: Draws row _AL from column A to column Y.
; HOW: Within one tile: the two edges' masks together, grp_plot_mask. Else the first tile from the column on, the whole
; tiles between with grp_fill_tiles, and the last tile up to the column.
; WAITS: no.
; Entry: A first column (kept in _AH), Y last, _AL the row, _DL. Exit: as grp_plot_mask.
grp_hline:
    sta z:CardAh
    and #$F8
    sta a:CardGrpSpan
    lda z:CardAl
    lsr a
    lsr a
    lsr a
    tax
    lda z:CardAl
    and #$07
    clc
    adc a:CardGrpBase
    sta z:CardFileLo
    lda a:CardGrpRowHigh,x
    adc a:CardGrpBaseHi
    sta z:CardFileHi
    lda z:CardAh
    and #$F8
    asl a
    stz z:CardPointerLo
    rol z:CardPointerLo
    adc z:CardFileLo
    sta z:CardFileLo
    lda z:CardFileHi
    adc z:CardPointerLo
    sta z:CardFileHi
    lda z:CardAh
    and #$07
    sta a:CardGrpBit
    tax
    lda a:CardGrpBits,x
    tya
    and #$F8
    sec
    sbc a:CardGrpSpan
    lsr a
    lsr a
    lsr a
    sta a:CardGrpSpan
    bne grp_hline_at0
    ldx a:CardGrpBit
    lda a:CardGrpFromMasks,x
    sta z:CardGrpMask
    tya
    and #$07
    tax
    lda a:CardGrpToMasks,x
    and z:CardGrpMask
    jmp grp_plot_mask
grp_hline_at0:
    ldx a:CardGrpBit
    lda a:CardGrpFromMasks,x
    phy
    jsr grp_plot_mask
    ldy #$FF
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    ldx a:CardGrpSpan
    jsr grp_fill_tiles
    pla
    and #$07
    tax
    lda a:CardGrpToMasks,x
    jmp grp_plot_mask

; @card 03:C5D9 grp_fill_tiles
; WHAT IT DOES: Writes one row of X less one whole tiles in colour _DL, after the address in CardFileLo.
; HOW: For each tile the two plane words, each byte $FF where the colour has the plane's bit.
; WAITS: no.
; Entry: X the count and one more, CardFileLo, _DL. Exit: nothing a caller reads.
grp_fill_tiles:
    dex
    bne grp_fill_tiles_at0
    rts
grp_fill_tiles_at0:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardFileLo
    sta a:VdcDataLo
    lda z:CardFileHi
    sta a:VdcDataHi
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    bbr0 CardDl,grp_fill_tiles_at1
    sty a:VdcDataLo
    bra grp_fill_tiles_at2
grp_fill_tiles_at1:
    stz a:VdcDataLo
grp_fill_tiles_at2:
    bbr1 CardDl,grp_fill_tiles_at3
    sty a:VdcDataHi
    bra grp_fill_tiles_at4
grp_fill_tiles_at3:
    stz a:VdcDataHi
grp_fill_tiles_at4:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardFileLo
    sta a:VdcDataLo
    lda z:CardFileHi
    sta a:VdcDataHi
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    bbr2 CardDl,grp_fill_tiles_at5
    sty a:VdcDataLo
    bra grp_fill_tiles_at6
grp_fill_tiles_at5:
    stz a:VdcDataLo
grp_fill_tiles_at6:
    bbr3 CardDl,grp_fill_tiles_at7
    sty a:VdcDataHi
    bra grp_fill_tiles
grp_fill_tiles_at7:
    stz a:VdcDataHi
    bra grp_fill_tiles

; @card 03:C64F grp_plot_mask
; WHAT IT DOES: Gives the dots of mask A in the word at CardFileLo the colour _DL, all four planes.
; HOW: Planes 0 and 1 read, changed and written, then those eight words on. The bytes written are kept in CardGrpPlanes.
; WAITS: no.
; Entry: A the mask, CardFileLo, _DL. Exit: X plane 2's byte, Y 2, C and V from the address's add. CardFileLo moved on 8.
grp_plot_mask:
    sta z:CardGrpMask
    eor #$FF
    sta z:CardGrpMaskInverse
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    ldx z:CardFileLo
    stx a:VdcDataLo
    ldy z:CardFileHi
    sty a:VdcDataHi
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    stx a:VdcDataLo
    sty a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda a:VdcDataLo
    and z:CardGrpMaskInverse
    bbr0 CardDl,grp_plot_mask_at0
    ora z:CardGrpMask
grp_plot_mask_at0:
    tax
    lda a:VdcDataHi
    and z:CardGrpMaskInverse
    bbr1 CardDl,grp_plot_mask_at1
    ora z:CardGrpMask
grp_plot_mask_at1:
    ldy #$02
    sty z:CardVdcReg
    st0 #$02
    stx a:VdcDataLo
    stx z:CardGrpPlanes
    sta a:VdcDataHi
    sta z:CardGrpPlanes+1
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    ldx z:CardFileLo
    stx a:VdcDataLo
    ldy z:CardFileHi
    sty a:VdcDataHi
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    stx a:VdcDataLo
    sty a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda a:VdcDataLo
    and z:CardGrpMaskInverse
    bbr2 CardDl,grp_plot_mask_at2
    ora z:CardGrpMask
grp_plot_mask_at2:
    tax
    lda a:VdcDataHi
    and z:CardGrpMaskInverse
    bbr3 CardDl,grp_plot_mask_at3
    ora z:CardGrpMask
grp_plot_mask_at3:
    ldy #$02
    sty z:CardVdcReg
    st0 #$02
    stx a:VdcDataLo
    stx z:CardGrpPlanes+2
    sta a:VdcDataHi
    sta z:CardGrpPlanes+3
    rts

; @card 03:C6F0 grp_char_dots
; WHAT IT DOES: Draws character _BX enlarged: each dot of its glyph a box of _CH's low nibble and one columns by its high
; nibble and one rows, from _AX.
; HOW: grp_load_glyph; set dots in colour _DL unless _CL bit 7, clear dots in _CL's low nibble unless bit 6, each with
; grp_fill_rows, held within the bitmap. The 12 dot font runs a second copy of the loop.
; WAITS: no.
; Entry: _AX, _BX, _CX, _DL. Exit, glyph refused: as grp_load_glyph. Else C 1; X, Y, V as the loop leaves them. _DL changed.
grp_char_dots:
    jsr grp_load_glyph
    ora #$00
    beq grp_char_dots_at0
    rts
grp_char_dots_at0:
    lda z:CardCh
    and #$0F
    sta a:CardGrpAcross
    lda z:CardCh
    and #$F0
    lsr a
    lsr a
    lsr a
    lsr a
    sta a:CardGrpDown
    lda z:CardDl
    sta a:CardGrpDotColor
    clx
    lda a:CardGrpMode
    and #$03
    beq grp_char_dots_at1
    jmp grp_char_dots_at10
grp_char_dots_at1:
    lda z:CardAh
    pha
    lda a:CardGrpGlyph,x
    sta a:CardGrpRowBitsHi
    lda a:CardGrpGlyph+1,x
    sta a:CardGrpRowBitsLo
    ldy #$10
    lda z:CardAl
    clc
    adc a:CardGrpDown
    bcc grp_char_dots_at2
    lda #$FF
grp_char_dots_at2:
    sta z:CardBl
grp_char_dots_at3:
    lda z:CardAh
    clc
    adc a:CardGrpAcross
    bcc grp_char_dots_at4
    lda #$FF
grp_char_dots_at4:
    sta z:CardBh
    asl a:CardGrpRowBitsLo
    rol a:CardGrpRowBitsHi
    bcs grp_char_dots_at5
    bbs6 CardCl,grp_char_dots_at7
    lda z:CardCl
    and #$0F
    sta z:CardDl
    bra grp_char_dots_at6
grp_char_dots_at5:
    bbs7 CardCl,grp_char_dots_at7
    lda a:CardGrpDotColor
    sta z:CardDl
grp_char_dots_at6:
    phx
    phy
    jsr grp_fill_rows
    ply
    plx
grp_char_dots_at7:
    lda z:CardBh
    cmp #$FF
    beq grp_char_dots_at8
    inc a
    sta z:CardAh
    dey
    bne grp_char_dots_at3
grp_char_dots_at8:
    pla
    sta z:CardAh
    lda z:CardBl
    cmp #$FF
    beq grp_char_dots_at9
    inc a
    sta z:CardAl
    inx
    inx
    cpx #$20
    beq grp_char_dots_at9
    jmp grp_char_dots_at1
grp_char_dots_at9:
    rts
grp_char_dots_at10:
    lda z:CardAh
    pha
    lda a:CardGrpGlyph,x
    sta a:CardGrpRowBitsHi
    lda a:CardGrpGlyph+1,x
    sta a:CardGrpRowBitsLo
    ldy #$0C
    lda z:CardAl
    clc
    adc a:CardGrpDown
    bcc grp_char_dots_at11
    lda #$FF
grp_char_dots_at11:
    sta z:CardBl
grp_char_dots_at12:
    lda z:CardAh
    clc
    adc a:CardGrpAcross
    bcc grp_char_dots_at13
    lda #$FF
grp_char_dots_at13:
    sta z:CardBh
    asl a:CardGrpRowBitsLo
    rol a:CardGrpRowBitsHi
    bcs grp_char_dots_at14
    bbs6 CardCl,grp_char_dots_at16
    lda z:CardCl
    and #$0F
    sta z:CardDl
    bra grp_char_dots_at15
grp_char_dots_at14:
    bbs7 CardCl,grp_char_dots_at16
    lda a:CardGrpDotColor
    sta z:CardDl
grp_char_dots_at15:
    phx
    phy
    jsr grp_fill_rows
    ply
    plx
grp_char_dots_at16:
    lda z:CardBh
    cmp #$FF
    beq grp_char_dots_at17
    inc a
    sta z:CardAh
    dey
    bne grp_char_dots_at12
grp_char_dots_at17:
    pla
    sta z:CardAh
    lda z:CardBl
    cmp #$FF
    beq grp_char_dots_at18
    inc a
    sta z:CardAl
    inx
    inx
    cpx #$18
    beq grp_char_dots_at18
    jmp grp_char_dots_at10
grp_char_dots_at18:
    rts

; @card 03:C7F4 grp_char
; WHAT IT DOES: Draws character _BX with its top left dot at _AX: set dots in colour _DL unless _CL bit 7, the others in
; _CL's low nibble unless bit 6.
; HOW: grp_load_glyph; each row's bits and their inverse shifted to the column over three bytes, drawn a tile apart with
; grp_char_plane, stopping at the bitmap's right and bottom. The 12 dot font runs a second copy of the loop.
; WAITS: no.
; Entry: _AX, _BX, _CL, _DL. Exit, glyph refused: as grp_load_glyph. Else C 1 after the last row, 0 at the bottom; X the
; glyph's offset; Y, V as the loop leaves them.
grp_char:
    jsr grp_load_glyph
    ora #$00
    beq grp_char_at0
    rts
grp_char_at0:
    lda z:CardAl
    lsr a
    lsr a
    lsr a
    tax
    lda z:CardAl
    and #$07
    clc
    adc a:CardGrpBase
    sta z:CardFileLo
    lda a:CardGrpRowHigh,x
    adc a:CardGrpBaseHi
    sta z:CardFileHi
    lda z:CardAh
    and #$F8
    asl a
    stz z:CardPointerLo
    rol z:CardPointerLo
    adc z:CardFileLo
    sta z:CardFileLo
    lda z:CardFileHi
    adc z:CardPointerLo
    sta z:CardFileHi
    lda z:CardAh
    and #$07
    sta a:CardGrpBit
    tax
    lda a:CardGrpBits,x
    clx
    lda z:CardAl
    sta a:CardGrpDown
    lda a:CardGrpMode
    and #$03
    beq grp_char_at1
    jmp grp_char_at11
grp_char_at1:
    lda a:CardGrpGlyph,x
    sta z:CardGrpDotColumn
    eor #$FF
    sta z:CardGrpPlanes+1
    lda a:CardGrpGlyph+1,x
    sta z:CardGrpDotRow
    eor #$FF
    sta z:CardGrpPlanes+2
    stz z:CardGrpPlanes
    stz z:CardGrpPlanes+3
    lda a:CardGrpBit
grp_char_at2:
    beq grp_char_at3
    lsr z:CardGrpDotColumn
    ror z:CardGrpDotRow
    ror z:CardGrpPlanes
    lsr z:CardGrpPlanes+1
    ror z:CardGrpPlanes+2
    ror z:CardGrpPlanes+3
    dec a
    bra grp_char_at2
grp_char_at3:
    phx
    lda z:CardFileLo
    pha
    lda z:CardFileHi
    pha
    bbs7 CardCl,grp_char_at5
    lda z:CardAh
    sta a:CardGrpAcross
    lda z:CardGrpDotColumn
    jsr grp_char_plane
    beq grp_char_at4
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpDotRow
    jsr grp_char_plane
    beq grp_char_at4
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpPlanes
    jsr grp_char_plane
grp_char_at4:
    pla
    sta z:CardFileHi
    plx
    stx z:CardFileLo
    phx
    pha
grp_char_at5:
    bbs6 CardCl,grp_char_at7
    lda z:CardAh
    sta a:CardGrpAcross
    lda z:CardDl
    pha
    lda z:CardCl
    and #$0F
    sta z:CardDl
    lda z:CardGrpPlanes+1
    jsr grp_char_plane
    beq grp_char_at6
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpPlanes+2
    jsr grp_char_plane
    beq grp_char_at6
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpPlanes+3
    jsr grp_char_plane
grp_char_at6:
    pla
    sta z:CardDl
grp_char_at7:
    pla
    sta z:CardFileHi
    pla
    sta z:CardFileLo
    plx
    inx
    inx
    cpx #$20
    beq grp_char_at10
    inc a:CardGrpDown
    beq grp_char_at10
    lda a:CardGrpDown
    and #$07
    bne grp_char_at8
    clc
    lda #$F9
    adc z:CardFileLo
    sta z:CardFileLo
    lda #$01
    adc z:CardFileHi
    sta z:CardFileHi
    jmp grp_char_at1
grp_char_at8:
    inc z:CardFileLo
    bne grp_char_at9
    inc z:CardFileHi
grp_char_at9:
    jmp grp_char_at1
grp_char_at10:
    lda #$FF
    sta z:CardGrpDotColumn
    sta z:CardGrpDotRow
    rts
grp_char_at11:
    lda a:CardGrpGlyph,x
    sta z:CardGrpDotColumn
    eor #$FF
    sta z:CardGrpPlanes+1
    lda a:CardGrpGlyph+1,x
    and #$F0
    sta z:CardGrpDotRow
    eor #$FF
    and #$F0
    sta z:CardGrpPlanes+2
    stz z:CardGrpPlanes
    stz z:CardGrpPlanes+3
    lda a:CardGrpBit
grp_char_at12:
    beq grp_char_at13
    lsr z:CardGrpDotColumn
    ror z:CardGrpDotRow
    ror z:CardGrpPlanes
    lsr z:CardGrpPlanes+1
    ror z:CardGrpPlanes+2
    ror z:CardGrpPlanes+3
    dec a
    bra grp_char_at12
grp_char_at13:
    phx
    lda z:CardFileLo
    pha
    lda z:CardFileHi
    pha
    bbs7 CardCl,grp_char_at15
    lda z:CardAh
    sta a:CardGrpAcross
    lda z:CardGrpDotColumn
    jsr grp_char_plane
    beq grp_char_at14
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpDotRow
    jsr grp_char_plane
    beq grp_char_at14
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpPlanes
    jsr grp_char_plane
grp_char_at14:
    pla
    sta z:CardFileHi
    plx
    stx z:CardFileLo
    phx
    pha
grp_char_at15:
    bbs6 CardCl,grp_char_at17
    lda z:CardAh
    sta a:CardGrpAcross
    lda z:CardDl
    pha
    lda z:CardCl
    and #$0F
    sta z:CardDl
    lda z:CardGrpPlanes+1
    jsr grp_char_plane
    beq grp_char_at16
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpPlanes+2
    jsr grp_char_plane
    beq grp_char_at16
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda z:CardGrpPlanes+3
    jsr grp_char_plane
grp_char_at16:
    pla
    sta z:CardDl
grp_char_at17:
    pla
    sta z:CardFileHi
    pla
    sta z:CardFileLo
    plx
    inx
    inx
    cpx #$18
    beq grp_char_at20
    inc a:CardGrpDown
    beq grp_char_at20
    lda a:CardGrpDown
    and #$07
    bne grp_char_at18
    clc
    lda #$F9
    adc z:CardFileLo
    sta z:CardFileLo
    lda #$01
    adc z:CardFileHi
    sta z:CardFileHi
    jmp grp_char_at11
grp_char_at18:
    inc z:CardFileLo
    bne grp_char_at19
    inc z:CardFileHi
grp_char_at19:
    jmp grp_char_at11
grp_char_at20:
    lda #$FF
    sta z:CardGrpDotColumn
    sta z:CardGrpDotRow
    rts

; @card 03:CA0E grp_char_plane
; WHAT IT DOES: Gives the dots of mask A in the word at CardFileLo the colour _DL, for a character's row, and says whether
; the next tile is still on the bitmap.
; HOW: As grp_plot_mask without keeping the bytes; then CardGrpCharColumn is moved on 8.
; WAITS: no.
; Entry: A the mask, CardFileLo, _DL. Exit: A the column moved on, with its low bits clear: 0 past the right edge; Z from
; it. X plane 2's byte, Y 2, C and V from the column's add.
grp_char_plane:
    sta z:CardGrpMask
    eor #$FF
    sta z:CardGrpMaskInverse
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    ldx z:CardFileLo
    stx a:VdcDataLo
    ldy z:CardFileHi
    sty a:VdcDataHi
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    stx a:VdcDataLo
    sty a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda a:VdcDataLo
    and z:CardGrpMaskInverse
    bbr0 CardDl,grp_char_plane_at0
    ora z:CardGrpMask
grp_char_plane_at0:
    tax
    lda a:VdcDataHi
    and z:CardGrpMaskInverse
    bbr1 CardDl,grp_char_plane_at1
    ora z:CardGrpMask
grp_char_plane_at1:
    ldy #$02
    sty z:CardVdcReg
    st0 #$02
    stx a:VdcDataLo
    sta a:VdcDataHi
    clc
    lda #$08
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    ldx z:CardFileLo
    stx a:VdcDataLo
    ldy z:CardFileHi
    sty a:VdcDataHi
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    stx a:VdcDataLo
    sty a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    lda a:VdcDataLo
    and z:CardGrpMaskInverse
    bbr2 CardDl,grp_char_plane_at2
    ora z:CardGrpMask
grp_char_plane_at2:
    tax
    lda a:VdcDataHi
    and z:CardGrpMaskInverse
    bbr3 CardDl,grp_char_plane_at3
    ora z:CardGrpMask
grp_char_plane_at3:
    ldy #$02
    sty z:CardVdcReg
    st0 #$02
    stx a:VdcDataLo
    sta a:VdcDataHi
    clc
    lda a:CardGrpAcross
    adc #$08
    sta a:CardGrpAcross
    and #$F8
    rts

; @card 03:CAB2 grp_dot_address
; WHAT IT DOES: Gives the VRAM address of the dot at _AX and its column in the tile.
; HOW: The address made in CardFileLo, then moved to _AX; the column to _BH.
; WAITS: no.
; Entry: _AX. Exit: X the column, Y kept, C and V from the address's add.
grp_dot_address:
    lda z:CardAl
    lsr a
    lsr a
    lsr a
    tax
    lda z:CardAl
    and #$07
    clc
    adc a:CardGrpBase
    sta z:CardFileLo
    lda a:CardGrpRowHigh,x
    adc a:CardGrpBaseHi
    sta z:CardFileHi
    lda z:CardAh
    and #$F8
    asl a
    stz z:CardPointerLo
    rol z:CardPointerLo
    adc z:CardFileLo
    sta z:CardFileLo
    lda z:CardFileHi
    adc z:CardPointerLo
    sta z:CardFileHi
    lda z:CardAh
    and #$07
    sta a:CardGrpBit
    tax
    lda a:CardGrpBits,x
    stx z:CardBh
    lda z:CardFileLo
    sta z:CardAl
    lda z:CardFileHi
    sta z:CardAh
    rts

; @card 03:CAF3 grp_set_base
; WHAT IT DOES: Sets where the bitmap is (_AX, its low five bits cleared) and where flood fills keep their stack (_BX).
; HOW: Stores them, then falls into grp_forget_dot.
; WAITS: no.
; Entry: _AX, _BX. Exit: X, Y, C, V kept.
grp_set_base:
    lda z:CardAl
    and #$E0
    sta a:CardGrpBase
    lda z:CardAh
    sta a:CardGrpBaseHi
    lda z:CardBl
    sta z:CardGrpStack
    lda z:CardBh
    sta z:CardGrpStackHi

; @card 03:CB07 grp_forget_dot
; WHAT IT DOES: Forgets the word whose planes are held, so the next dot reads VRAM.
; HOW: CardGrpDotColumn and CardGrpDotRow $FF.
; WAITS: no.
; Entry: nothing. Exit: X, Y, C, V kept.
grp_forget_dot:
    lda #$FF
    sta z:CardGrpDotColumn
    sta z:CardGrpDotRow
    rts

; @card 03:CB0E grp_set_mode
; WHAT IT DOES: Sets the character mode: bits 0-1 a 12 dot font, bit 2 glyphs from the caller.
; HOW: _AL to CardGrpMode.
; WAITS: no.
; Entry: _AL. Exit: X, Y, C, V kept.
grp_set_mode:
    lda z:CardAl
    sta a:CardGrpMode
    rts

; @card 03:CB14 grp_map_fill
; WHAT IT DOES: Fills a rectangle of the background map, _CH wide and _CL high from _BL, _BH, with the tiles of the bitmap
; from the dot _AX on, in palette _DL.
; HOW: The dot's address over 16 is the first tile; the map address from _BL shifted by the map's width setting and _BH.
; Each row counts the tile up and the next starts 32 tiles on.
; WAITS: no.
; Entry: _AX, _BX, _CX, _DL. Exit: X _CH, Y 0, C and V from the last map row's add. CardPointerLo, CardCopyLo changed.
grp_map_fill:
    lda z:CardAl
    lsr a
    lsr a
    lsr a
    tax
    lda z:CardAl
    and #$07
    clc
    adc a:CardGrpBase
    sta z:CardFileLo
    lda a:CardGrpRowHigh,x
    adc a:CardGrpBaseHi
    sta z:CardFileHi
    lda z:CardAh
    and #$F8
    asl a
    stz z:CardPointerLo
    rol z:CardPointerLo
    adc z:CardFileLo
    sta z:CardFileLo
    lda z:CardFileHi
    adc z:CardPointerLo
    sta z:CardFileHi
    lda z:CardAh
    and #$07
    sta a:CardGrpBit
    tax
    lda a:CardGrpBits,x
    cla
    jsr vec_ex_imode
    lda a:CardVdcMwr
    and #$30
    lsr a
    lsr a
    lsr a
    lsr a
    tax
    lda a:CardGrpMapSteps,x
    sta a:CardGrpAcross
    stx a:CardGrpDown
    lsr z:CardFileHi
    ror z:CardFileLo
    lsr z:CardFileHi
    ror z:CardFileLo
    lsr z:CardFileHi
    ror z:CardFileLo
    lsr z:CardFileHi
    ror z:CardFileLo
    lda z:CardDl
    asl a
    asl a
    asl a
    asl a
    ora z:CardFileHi
    sta z:CardFileHi
    lda z:CardBl
    and #$7F
    stz z:CardPointerLo
    ldx a:CardGrpDown
    cpx #$03
    beq grp_map_fill_at0
    inx
grp_map_fill_at0:
    lsr a
    ror z:CardPointerLo
    dex
    bne grp_map_fill_at0
    sta z:CardPointerHi
    lda z:CardBh
    and #$3F
    ora z:CardPointerLo
    sta z:CardPointerLo
    ldx z:CardCh
    ldy z:CardCl
grp_map_fill_at1:
    lda z:CardFileLo
    sta z:CardCopyLo
    lda z:CardFileHi
    sta z:CardCopyHi
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardPointerLo
    sta a:VdcDataLo
    lda z:CardPointerHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    phx
grp_map_fill_at2:
    lda z:CardCopyLo
    sta a:VdcDataLo
    lda z:CardCopyHi
    sta a:VdcDataHi
    inc z:CardCopyLo
    bne grp_map_fill_at3
    inc z:CardCopyHi
grp_map_fill_at3:
    dex
    bne grp_map_fill_at2
    plx
    clc
    lda #$20
    adc z:CardFileLo
    sta z:CardFileLo
    cla
    adc z:CardFileHi
    sta z:CardFileHi
    clc
    lda a:CardGrpAcross
    adc z:CardPointerLo
    sta z:CardPointerLo
    cla
    adc z:CardPointerHi
    sta z:CardPointerHi
    dey
    bne grp_map_fill_at1
    rts

; @card 03:CBED grp_get_base
; WHAT IT DOES: Gives back the bitmap's address in _AX and the fill stack's in _BX.
; HOW: Four bytes moved.
; WAITS: no.
; Entry: nothing. Exit: X, Y, C, V kept.
grp_get_base:
    lda a:CardGrpBase
    sta z:CardAl
    lda a:CardGrpBaseHi
    sta z:CardAh
    lda z:CardGrpStack
    sta z:CardBl
    lda z:CardGrpStackHi
    sta z:CardBh
    rts

; @card 03:CC00 grp_order_columns
; WHAT IT DOES: Puts _AH and _BH in order, the lower in _AH.
; HOW: Swaps them through X when _AH is not below.
; WAITS: no.
; Entry: _AH, _BH. Exit: swapped: X the old _AH, C 1. Else C 0, X kept.
grp_order_columns:
    lda z:CardAh
    cmp z:CardBh
    bcc grp_order_columns_at0
    tax
    lda z:CardBh
    sta z:CardAh
    stx z:CardBh
grp_order_columns_at0:
    rts

; @card 03:CC0E grp_order_rows
; WHAT IT DOES: Puts _AL and _BL in order, the lower in _AL.
; HOW: Swaps them through X when _AL is not below.
; WAITS: no.
; Entry: _AL, _BL. Exit: swapped: X the old _AL, C 1. Else C 0, X kept.
grp_order_rows:
    lda z:CardAl
    cmp z:CardBl
    bcc grp_order_rows_at0
    tax
    lda z:CardBl
    sta z:CardAl
    stx z:CardBl
grp_order_rows_at0:
    rts

; @card 03:CC1C grp_load_glyph
; WHAT IT DOES: Puts character _BX's glyph in CardGrpGlyph.
; HOW: _AX, _CX and _DL kept on the stack. Mode bit 2: 32 bytes from the address _BX. Else ex_getfnt of the code _BX, 12 dots
; when the mode says so, into CardGrpGlyph, with _BX left pointing there.
; WAITS: no.
; Entry: _BX, CardGrpMode. Exit: A and X 0 or ex_getfnt's refusal; Y, C, V as ex_getfnt or the copy leaves them.
grp_load_glyph:
    lda z:CardAh
    pha
    lda z:CardAl
    pha
    lda z:CardDl
    pha
    lda z:CardCh
    pha
    lda z:CardCl
    pha
    stz z:CardDh
    lda a:CardGrpMode
    and #$04
    bne grp_load_glyph_at1
    lda a:CardGrpMode
    and #$03
    beq grp_load_glyph_at0
    inc z:CardDh
grp_load_glyph_at0:
    lda z:CardBh
    sta z:CardAh
    lda z:CardBl
    sta z:CardAl
    lda #$19
    sta z:CardBl
    lda #$26
    sta z:CardBh
    jsr vec_ex_getfnt
    tax
    bra grp_load_glyph_at3
grp_load_glyph_at1:
    ldx #$20
    cly
grp_load_glyph_at2:
    lda (CardBl),y
    sta a:CardGrpGlyph,y
    iny
    dex
    bne grp_load_glyph_at2
    clx
grp_load_glyph_at3:
    pla
    sta z:CardCl
    pla
    sta z:CardCh
    pla
    sta z:CardDl
    pla
    sta z:CardAl
    pla
    sta z:CardAh
    txa
    rts

; @card 03:CC71 grp_show_text
; WHAT IT DOES: Sets a bitmap up at VRAM $1000 and draws on it the text in bank $1F at $BAE1: the card's own function 16.
; HOW: grp_set_base, ex_imode 0, grp_map_fill of 32 by 32, grp_clear, mode 0; then characters 16 columns apart and lines 32
; rows apart from row 32, colour 15. A zero ends a line, $FF the text. MPR5 is put back.
; WAITS: no.
; Entry: nothing. Exit: C 1, V 0, Y the text's end; X as the calls left it.
grp_show_text:
    lda #$00
    sta z:CardAl
    lda #$10
    sta z:CardAh
    lda #$00
    sta z:CardBl
    lda #$3F
    sta z:CardBh
    jsr grp_set_base
    cla
    jsr vec_ex_imode
    lda #$00
    sta z:CardAh
    lda #$00
    sta z:CardAl
    lda #$00
    sta z:CardBh
    lda #$00
    sta z:CardBl
    lda #$00
    sta z:CardDl
    lda #$20
    sta z:CardCh
    lda #$20
    sta z:CardCl
    lda #$07
    jsr grp_map_fill
    jsr grp_clear
    tma #$20
    pha
    lda #$1F
    tam #$20
    lda #$00
    sta z:CardAl
    jsr grp_set_mode
    lda #$20
    sta a:CardGrpTextRow
    cly
grp_show_text_at0:
    stz a:CardGrpTextColumn
grp_show_text_at1:
    lda #$E1
    sta z:CardPointerLo
    lda #$DA
    sec
    sbc #$20
    sta z:CardPointerHi
    lda a:CardGrpTextColumn
    sta z:CardAh
    lda a:CardGrpTextRow
    sta z:CardAl
    lda #$0F
    sta z:CardDl
    lda #$00
    sta z:CardCl
    lda (CardPointerLo),y
    beq grp_show_text_at2
    cmp #$FF
    beq grp_show_text_at3
    iny
    sta z:CardBh
    lda (CardPointerLo),y
    sta z:CardBl
    iny
    phy
    jsr grp_char
    ply
    lda a:CardGrpTextColumn
    clc
    adc #$10
    sta a:CardGrpTextColumn
    bra grp_show_text_at1
grp_show_text_at2:
    iny
    lda a:CardGrpTextRow
    clc
    adc #$20
    sta a:CardGrpTextRow
    bra grp_show_text_at0
grp_show_text_at3:
    pla
    tam #$20
    rts

; @card 00:FE57 grp_bios
; WHAT IT DOES: The graphics entry: runs the function _DH names, 0 to 16; a number of 17 or more runs nothing.
; HOW: MPR6 kept on the stack and set to bank 3; below 17 the number doubled indexes CardGrpEntries, through a JMP (table,X)
; that is called with a JSR; MPR6 pulled back.
; WAITS: as the function.
; Entry: _DH the function, and its arguments. Exit: A the bank pulled, N and Z from it; X, Y, V as the function left them,
; C too; a function that leaves them: X the number doubled, C 0, Y and V kept. 17 or more: C 1, X, Y, V kept.
grp_bios:
    tma #$40
    pha
    lda #$03
    tam #$40
    lda z:CardDh
    cmp #$11
    bcs grp_bios_at0
    asl a
    tax
    jsr grp_bios_at1
grp_bios_at0:
    pla
    tam #$40
    rts
grp_bios_at1:
    jmp (CardGrpEntries,x)
