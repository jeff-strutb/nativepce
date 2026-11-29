; @card 17:4402 cdg_border_preset
; WHAT IT DOES: The CD+G instruction 2, border preset: the border takes a colour.
; HOW: The pack's symbol 4 to CardCdgBorderColor, and the colours owed.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: A 1.
cdg_border_preset:
    lda z:CardCdgPack+4
    sta z:CardCdgBorderColor
    lda #$01
    sta z:CardCdgColorsOwed
    rts

; @card 17:440B cdg_load_colors_low
; WHAT IT DOES: The CD+G instruction $1E: loads colours 0 to 7.
; HOW: X 0, and cdg_load_colors, which it runs into.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as cdg_load_colors.
cdg_load_colors_low:
    clx

; @card 17:440C cdg_load_colors
; WHAT IT DOES: Loads eight colours from the pack into CardCdgPalette, from the offset in X.
; HOW: For each two symbols (the first RRRRGG, the second GGBBBB): the VCE's low byte of the high three bits of red,
; of the green's top bit and of the blue's high three (through CardCdgColorFirst, CardCdgColorLow and
; CardCdgColorSecond), and its high byte the red's bottom bit shifted out of CardCdgColorFirst. Then the colours
; owed. The palette's offset is as zp,X reaches it.
; WAITS: no.
; Entry: X 0 or 16, the pack in CardCdgPack. Exit: A 1, Y 16, X 16 on.
cdg_load_colors:
    cly
cdg_load_colors_at0:
    lda a:ZeroPage+CardCdgPack+4,y
    iny
    sta z:CardCdgColorFirst
    and #$38
    sta z:CardCdgColorLow
    lda a:ZeroPage+CardCdgPack+4,y
    iny
    sta z:CardCdgColorSecond
    lsr a
    and #$07
    ora z:CardCdgColorLow
    sta z:CardCdgColorLow
    lda z:CardCdgColorSecond
    asl a
    asl a
    lsr z:CardCdgColorFirst
    ror a
    and #$C0
    ora z:CardCdgColorLow
    sta z:CardCdgPalette,x
    inx
    lda z:CardCdgColorFirst
    and #$01
    sta z:CardCdgPalette,x
    inx
    cpy #$10
    bcc cdg_load_colors_at0
    lda #$01
    sta z:CardCdgColorsOwed
    rts

; @card 17:4442 cdg_load_colors_high
; WHAT IT DOES: The CD+G instruction $1F: loads colours 8 to 15.
; HOW: X 16, and a branch to cdg_load_colors.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as cdg_load_colors.
cdg_load_colors_high:
    ldx #$10
    bra cdg_load_colors

; @card 17:4446 cdg_tile_block
; WHAT IT DOES: The CD+G instruction 6, tile block: draws a block of six by twelve dots over the picture.
; HOW: CardCdgXor 0, and cdg_draw_tile, which it runs into.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as cdg_draw_tile.
cdg_tile_block:
    stz z:CardCdgXor

; @card 17:4448 cdg_draw_tile
; WHAT IT DOES: Draws the pack's tile block, if it is on the screen and in the channel shown.
; HOW: cdg_tile_off_screen: done. The two colours (symbols 4 and 5) to CardCdgColor0 and CardCdgColor1; their bits
; 4 and 5 make the channel (the first's in CardCdgChannelHigh, the second's shifted down by two and added): not 0
; and not CardCdgChannel, done. Else cdg_color_planes, the row (symbol 6) and the column (symbol 7) through the
; scroll's shifts, cdg_tile_place, cdg_tile_masks, cdg_read_tile; CardCdgPixelsAt at symbol 8, cdg_tile_rows and
; cdg_write_tile.
; WAITS: no.
; Entry: CardCdgXor, the pack in CardCdgPack. Exit: as the path leaves them.
cdg_draw_tile:
    jsr cdg_tile_off_screen
    bcs cdg_draw_tile_at1
    lda z:CardCdgPack+4
    sta z:CardCdgColor0
    and #$30
    sta z:CardCdgChannelHigh
    lda z:CardCdgPack+5
    sta z:CardCdgColor1
    and #$30
    lsr a
    lsr a
    adc z:CardCdgChannelHigh
    beq cdg_draw_tile_at0
    cmp z:CardCdgChannel
    bne cdg_draw_tile_at1
cdg_draw_tile_at0:
    jsr cdg_color_planes
    lda z:CardCdgPack+6
    jsr cdg_row_on
    lda z:CardCdgPack+7
    jsr cdg_column_on
    jsr cdg_tile_place
    jsr cdg_tile_masks
    jsr cdg_read_tile
    lda #$51
    sta z:CardCdgPixelsAt
    lda #$20
    sta z:CardCdgPixelsAtHi
    jsr cdg_tile_rows
    jsr cdg_write_tile
cdg_draw_tile_at1:
    rts

; @card 17:448A cdg_tile_block_xor
; WHAT IT DOES: The CD+G instruction $26, tile block XOR: XORs a block of six by twelve dots onto the picture.
; HOW: CardCdgXor 1, and a branch to cdg_draw_tile.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as cdg_draw_tile.
cdg_tile_block_xor:
    lda #$01
    sta z:CardCdgXor
    bra cdg_draw_tile

; @card 17:4490 cdg_tile_off_screen
; WHAT IT DOES: Tells whether the tile block's place is off the screen: its row 18 or more, or its column 50 or more.
; HOW: Symbol 6 compared with $12, then symbol 7 with $32.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: C 1 off the screen, C 0 on it; A the symbol compared.
cdg_tile_off_screen:
    lda z:CardCdgPack+6
    cmp #$12
    bcs cdg_tile_off_screen_at0
    lda z:CardCdgPack+7
    cmp #$32
cdg_tile_off_screen_at0:
    rts

; @card 17:449B cdg_column_on
; WHAT IT DOES: Turns a column of the picture into the map's column, past the scroll's shift.
; HOW: The column plus one plus CardCdgColumnShift, less 52 when it reaches 52, to CardCdgColumn.
; WAITS: no.
; Entry: A the column. Exit: A the column stored, X the sum.
cdg_column_on:
    inc a
    clc
    adc z:CardCdgColumnShift
    tax
    sec
    sbc #$34
    bcs cdg_column_on_at0
    txa
cdg_column_on_at0:
    sta z:CardCdgColumn
    rts

; @card 17:44A9 cdg_row_on
; WHAT IT DOES: Turns a row of the picture into the map's row, past the scroll's shift.
; HOW: The row plus CardCdgRowShift, less 18 when it reaches 18, to CardCdgRow.
; WAITS: no.
; Entry: A the row. Exit: A the row stored, X the sum.
cdg_row_on:
    clc
    adc z:CardCdgRowShift
    tax
    sec
    sbc #$12
    bcs cdg_row_on_at0
    txa
cdg_row_on_at0:
    sta z:CardCdgRow
    rts

; @card 17:4689 cdg_read_tile
; WHAT IT DOES: Reads the tiles a tile block covers into CardCdgTileBuffer: one or two across, and the same below.
; HOW: The read address CardCdgTileAt; 32 words (16 when CardCdgMaskRight is 0, the block in one tile), the count
; pushed and pulled back; then the address a tile row on ($270) and the same count from offset $40.
; WAITS: no.
; Entry: CardCdgTileAt, CardCdgMaskRight. Exit: Y 0, X past the last byte.
cdg_read_tile:
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardCdgTileAt
    sta a:VdcDataLo
    lda z:CardCdgTileAtHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    clx
    ldy #$20
    lda z:CardCdgMaskRight
    bne cdg_read_tile_at0
    ldy #$10
cdg_read_tile_at0:
    phy
cdg_read_tile_at1:
    lda a:VdcDataLo
    sta a:CardCdgTileBuffer,x
    inx
    lda a:VdcDataHi
    sta a:CardCdgTileBuffer,x
    inx
    dey
    bne cdg_read_tile_at1
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardCdgTileAt
    clc
    adc #$70
    sta a:VdcDataLo
    lda z:CardCdgTileAtHi
    adc #$02
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    ldx #$40
    ply
cdg_read_tile_at2:
    lda a:VdcDataLo
    sta a:CardCdgTileBuffer,x
    inx
    lda a:VdcDataHi
    sta a:CardCdgTileBuffer,x
    inx
    dey
    bne cdg_read_tile_at2
    rts

; @card 17:46EA cdg_tile_place
; WHAT IT DOES: Works out where the block's tile is and how its column lies in the tiles.
; HOW: CardCdgRowHalf bit 0 of the row; CardCdgShiftKind from CardCdgShiftKinds by the column's low two bits;
; CardCdgTileAt the row's address from CardCdgRowsAt plus the column's offset from CardCdgColumnsAt.
; WAITS: no.
; Entry: CardCdgRow, CardCdgColumn. Exit: A the high byte, X the column doubled.
cdg_tile_place:
    lda z:CardCdgRow
    and #$01
    sta z:CardCdgRowHalf
    lda z:CardCdgColumn
    and #$03
    tax
    lda a:CardCdgShiftKinds,x
    sta z:CardCdgShiftKind
    lda z:CardCdgRow
    asl a
    tax
    lda a:CardCdgRowsAt,x
    sta z:CardCdgTileAt
    lda a:CardCdgRowsAt+1,x
    sta z:CardCdgTileAtHi
    lda z:CardCdgColumn
    asl a
    tax
    lda a:CardCdgColumnsAt,x
    clc
    adc z:CardCdgTileAt
    sta z:CardCdgTileAt
    lda a:CardCdgColumnsAt+1,x
    adc z:CardCdgTileAtHi
    sta z:CardCdgTileAtHi
    rts

; @card 17:471C cdg_write_tile
; WHAT IT DOES: Writes CardCdgTileBuffer back to the tiles cdg_read_tile read.
; HOW: As cdg_read_tile, with the write address and the buffer written to the data port.
; WAITS: no.
; Entry: CardCdgTileAt, CardCdgMaskRight. Exit: Y 0, X past the last byte.
cdg_write_tile:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardCdgTileAt
    sta a:VdcDataLo
    lda z:CardCdgTileAtHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    clx
    ldy #$20
    lda z:CardCdgMaskRight
    bne cdg_write_tile_at0
    ldy #$10
cdg_write_tile_at0:
    phy
cdg_write_tile_at1:
    lda a:CardCdgTileBuffer,x
    sta a:VdcDataLo
    inx
    lda a:CardCdgTileBuffer,x
    sta a:VdcDataHi
    inx
    dey
    bne cdg_write_tile_at1
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardCdgTileAt
    clc
    adc #$70
    sta a:VdcDataLo
    lda z:CardCdgTileAtHi
    adc #$02
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    ldx #$40
    ply
cdg_write_tile_at2:
    lda a:CardCdgTileBuffer,x
    sta a:VdcDataLo
    inx
    lda a:CardCdgTileBuffer,x
    sta a:VdcDataHi
    inx
    dey
    bne cdg_write_tile_at2
    rts

; @card 17:47B4 cdg_tile_rows
; WHAT IT DOES: Puts the tile block's twelve rows of dots into CardCdgTileBuffer.
; HOW: CardCdgRowAt from CardCdgRowHalf times four, twelve rows: each byte through CardCdgPixelsAt (moved on),
; cdg_row_bits, cdg_row_planes and cdg_row_merge.
; WAITS: no.
; Entry: CardCdgPixelsAt. Exit: as cdg_row_merge; Z 1.
cdg_tile_rows:
    lda z:CardCdgRowHalf
    asl a
    asl a
    sta z:CardCdgRowAt
    lda #$0C
    sta z:CardCdgRowsLeft
cdg_tile_rows_at0:
    lda (CardCdgPixelsAt)
    inc z:CardCdgPixelsAt
    bne cdg_tile_rows_at1
    inc z:CardCdgPixelsAtHi
cdg_tile_rows_at1:
    jsr cdg_row_bits
    jsr cdg_row_planes
    jsr cdg_row_merge
    dec z:CardCdgRowsLeft
    bne cdg_tile_rows_at0
    rts

; @card 17:47D4 cdg_row_bits
; WHAT IT DOES: Places a row's six dots for the tiles: CardCdgRowBits for the left, CardCdgRowBitsRight for the right.
; HOW: The dots to CardCdgRowBits, CardCdgRowBitsRight 0; by CardCdgShiftKind: 0 two left (two ASLs), 1 as they are,
; 2 two right, 3 four right (LSR and ROR pairs).
; WAITS: no.
; Entry: A the row's dots. Exit: as the last step.
cdg_row_bits:
    sta z:CardCdgRowBits
    stz z:CardCdgRowBitsRight
    lda z:CardCdgShiftKind
    beq cdg_row_bits_at1
    cmp #$02
    bcc cdg_row_bits_at2
    beq cdg_row_bits_at0
    lsr z:CardCdgRowBits
    ror z:CardCdgRowBitsRight
    lsr z:CardCdgRowBits
    ror z:CardCdgRowBitsRight
cdg_row_bits_at0:
    lsr z:CardCdgRowBits
    ror z:CardCdgRowBitsRight
    lsr z:CardCdgRowBits
    ror z:CardCdgRowBitsRight
    bra cdg_row_bits_at2
cdg_row_bits_at1:
    asl z:CardCdgRowBits
    asl z:CardCdgRowBits
cdg_row_bits_at2:
    rts

; @card 17:47F9 cdg_row_planes
; WHAT IT DOES: Makes a row's plane bytes for the left tile, and for the right one when the column spans two.
; HOW: For the left: colour 0's planes where CardCdgMask is and the dots are not, or'd with colour 1's where the dots
; are, into CardCdgLeftPlanes; then, unless CardCdgMaskRight is 0, the same with it and CardCdgRowBitsRight into
; CardCdgRightPlanes.
; WAITS: no.
; Entry: CardCdgRowBits, CardCdgRowBitsRight. Exit: A the last plane byte, or 0.
cdg_row_planes:
    lda z:CardCdgRowBits
    eor #$FF
    and z:CardCdgMask
    tax
    and z:CardCdgColor0Planes
    sta z:CardCdgLeftPlanes
    txa
    and z:CardCdgColor0Planes+1
    sta z:CardCdgLeftPlanes+1
    txa
    and z:CardCdgColor0Planes+2
    sta z:CardCdgLeftPlanes+2
    txa
    and z:CardCdgColor0Planes+3
    sta z:CardCdgLeftPlanes+3
    lda z:CardCdgRowBits
    tax
    and z:CardCdgColor1Planes
    ora z:CardCdgLeftPlanes
    sta z:CardCdgLeftPlanes
    txa
    and z:CardCdgColor1Planes+1
    ora z:CardCdgLeftPlanes+1
    sta z:CardCdgLeftPlanes+1
    txa
    and z:CardCdgColor1Planes+2
    ora z:CardCdgLeftPlanes+2
    sta z:CardCdgLeftPlanes+2
    txa
    and z:CardCdgColor1Planes+3
    ora z:CardCdgLeftPlanes+3
    sta z:CardCdgLeftPlanes+3
    lda z:CardCdgMaskRight
    beq cdg_row_planes_at0
    lda z:CardCdgRowBitsRight
    eor #$FF
    and z:CardCdgMaskRight
    tax
    and z:CardCdgColor0Planes
    sta z:CardCdgRightPlanes
    txa
    and z:CardCdgColor0Planes+1
    sta z:CardCdgRightPlanes+1
    txa
    and z:CardCdgColor0Planes+2
    sta z:CardCdgRightPlanes+2
    txa
    and z:CardCdgColor0Planes+3
    sta z:CardCdgRightPlanes+3
    lda z:CardCdgRowBitsRight
    tax
    and z:CardCdgColor1Planes
    ora z:CardCdgRightPlanes
    sta z:CardCdgRightPlanes
    txa
    and z:CardCdgColor1Planes+1
    ora z:CardCdgRightPlanes+1
    sta z:CardCdgRightPlanes+1
    txa
    and z:CardCdgColor1Planes+2
    ora z:CardCdgRightPlanes+2
    sta z:CardCdgRightPlanes+2
    txa
    and z:CardCdgColor1Planes+3
    ora z:CardCdgRightPlanes+3
    sta z:CardCdgRightPlanes+3
cdg_row_planes_at0:
    rts

; @card 17:486E cdg_tile_masks
; WHAT IT DOES: Takes the column's two masks.
; HOW: CardCdgShiftKind doubled indexes CardCdgMasks: CardCdgMask and CardCdgMaskRight.
; WAITS: no.
; Entry: CardCdgShiftKind. Exit: A CardCdgMaskRight, X the offset.
cdg_tile_masks:
    lda z:CardCdgShiftKind
    asl a
    tax
    lda a:CardCdgMasks,x
    sta z:CardCdgMask
    lda a:CardCdgMasks+1,x
    sta z:CardCdgMaskRight
    rts

; @card 17:487D cdg_row_merge
; WHAT IT DOES: Puts a row's plane bytes into CardCdgTileBuffer, over what is there or XORed onto it.
; HOW: The row's offset from CardCdgRowOffsets at CardCdgRowAt (moved on). Drawn (CardCdgXor 0): each plane byte
; kept outside CardCdgMask and CardCdgLeftPlanes or'd in, at the offset, +1, +$10 and +$11; with CardCdgMaskRight,
; the right tile's at +$20, +$21, +$30 and +$31. XOR: the same bytes XORed with the planes.
; WAITS: no.
; Entry: CardCdgRowAt, the planes. Exit: as the last step.
cdg_row_merge:
    lda z:CardCdgXor
    bne cdg_row_merge_at1
    ldx z:CardCdgRowAt
    inc z:CardCdgRowAt
    lda a:CardCdgRowOffsets,x
    tax
    lda z:CardCdgMask
    eor #$FF
    tay
    and a:CardCdgTileBuffer,x
    ora z:CardCdgLeftPlanes
    sta a:CardCdgTileBuffer,x
    tya
    and a:CardCdgTileBuffer+1,x
    ora z:CardCdgLeftPlanes+1
    sta a:CardCdgTileBuffer+1,x
    tya
    and a:CardCdgTileBuffer+16,x
    ora z:CardCdgLeftPlanes+2
    sta a:CardCdgTileBuffer+16,x
    tya
    and a:CardCdgTileBuffer+17,x
    ora z:CardCdgLeftPlanes+3
    sta a:CardCdgTileBuffer+17,x
    lda z:CardCdgMaskRight
    beq cdg_row_merge_at0
    eor #$FF
    tay
    and a:CardCdgTileBuffer+32,x
    ora z:CardCdgRightPlanes
    sta a:CardCdgTileBuffer+32,x
    tya
    and a:CardCdgTileBuffer+33,x
    ora z:CardCdgRightPlanes+1
    sta a:CardCdgTileBuffer+33,x
    tya
    and a:CardCdgTileBuffer+48,x
    ora z:CardCdgRightPlanes+2
    sta a:CardCdgTileBuffer+48,x
    tya
    and a:CardCdgTileBuffer+49,x
    ora z:CardCdgRightPlanes+3
    sta a:CardCdgTileBuffer+49,x
cdg_row_merge_at0:
    rts
cdg_row_merge_at1:
    ldx z:CardCdgRowAt
    inc z:CardCdgRowAt
    lda a:CardCdgRowOffsets,x
    tax
    lda a:CardCdgTileBuffer,x
    eor z:CardCdgLeftPlanes
    sta a:CardCdgTileBuffer,x
    lda a:CardCdgTileBuffer+1,x
    eor z:CardCdgLeftPlanes+1
    sta a:CardCdgTileBuffer+1,x
    lda a:CardCdgTileBuffer+16,x
    eor z:CardCdgLeftPlanes+2
    sta a:CardCdgTileBuffer+16,x
    lda a:CardCdgTileBuffer+17,x
    eor z:CardCdgLeftPlanes+3
    sta a:CardCdgTileBuffer+17,x
    lda z:CardCdgMaskRight
    beq cdg_row_merge_at2
    lda a:CardCdgTileBuffer+32,x
    eor z:CardCdgRightPlanes
    sta a:CardCdgTileBuffer+32,x
    lda a:CardCdgTileBuffer+33,x
    eor z:CardCdgRightPlanes+1
    sta a:CardCdgTileBuffer+33,x
    lda a:CardCdgTileBuffer+48,x
    eor z:CardCdgRightPlanes+2
    sta a:CardCdgTileBuffer+48,x
    lda a:CardCdgTileBuffer+49,x
    eor z:CardCdgRightPlanes+3
    sta a:CardCdgTileBuffer+49,x
cdg_row_merge_at2:
    rts
