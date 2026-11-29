; @card 17:44B6 cdg_scroll_preset
; WHAT IT DOES: The CD+G instruction $14, scroll preset: scrolls, filling what comes in with the pack's colour.
; HOW: CardCdgScrollCopy 0, and cdg_scroll, which it runs into.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as cdg_scroll.
cdg_scroll_preset:
    stz z:CardCdgScrollCopy

; @card 17:44B8 cdg_scroll
; WHAT IT DOES: Scrolls the picture as the pack says.
; HOW: cdg_scroll_offsets, and a JMP to cdg_scroll_tiles.
; WAITS: no.
; Entry: CardCdgScrollCopy, the pack in CardCdgPack. Exit: as cdg_scroll_tiles.
cdg_scroll:
    jsr cdg_scroll_offsets
    jmp cdg_scroll_tiles

; @card 17:44BE cdg_scroll_copy
; WHAT IT DOES: The CD+G instruction $18, scroll copy: scrolls, what leaves on one side coming in on the other.
; HOW: CardCdgScrollCopy 1, and a branch to cdg_scroll.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as cdg_scroll.
cdg_scroll_copy:
    lda #$01
    sta z:CardCdgScrollCopy
    bra cdg_scroll

; @card 17:44C4 cdg_scroll_offsets
; WHAT IT DOES: Sets the VDC's scroll for the pack's scroll: the dots within a column and a row, and a column's 6
; dots or a row's 12 moved.
; HOW: CardScrollX and CardScrollY into CardCdgNewScrollX and CardCdgNewScrollY; the offsets from symbol 5 (low three
; bits) and symbol 6 (low four) into CardCdgNewOffsetX and Y; bits 4 and 5 of each: 1 less 6 (or 12), 2 plus 6 (or
; 12). Then with interrupts off, all six stored where the vertical blank takes them.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: A CardCdgNewScrollYHi.
cdg_scroll_offsets:
    lda a:CardScrollX
    sta z:CardCdgNewScrollX
    lda a:CardScrollXHi
    sta z:CardCdgNewScrollXHi
    lda a:CardScrollY
    sta z:CardCdgNewScrollY
    lda a:CardScrollYHi
    sta z:CardCdgNewScrollYHi
    lda z:CardCdgPack+5
    and #$07
    sta z:CardCdgNewOffsetX
    lda z:CardCdgPack+6
    and #$0F
    sta z:CardCdgNewOffsetY
    lda z:CardCdgPack+5
    and #$30
    beq cdg_scroll_offsets_at1
    cmp #$10
    beq cdg_scroll_offsets_at0
    lda z:CardCdgNewScrollX
    clc
    adc #$06
    sta z:CardCdgNewScrollX
    lda z:CardCdgNewScrollXHi
    adc #$00
    sta z:CardCdgNewScrollXHi
    bra cdg_scroll_offsets_at1
cdg_scroll_offsets_at0:
    lda z:CardCdgNewScrollX
    sec
    sbc #$06
    sta z:CardCdgNewScrollX
    lda z:CardCdgNewScrollXHi
    sbc #$00
    sta z:CardCdgNewScrollXHi
cdg_scroll_offsets_at1:
    lda z:CardCdgPack+6
    and #$30
    beq cdg_scroll_offsets_at3
    cmp #$10
    beq cdg_scroll_offsets_at2
    lda z:CardCdgNewScrollY
    clc
    adc #$0C
    sta z:CardCdgNewScrollY
    lda z:CardCdgNewScrollYHi
    adc #$00
    sta z:CardCdgNewScrollYHi
    bra cdg_scroll_offsets_at3
cdg_scroll_offsets_at2:
    lda z:CardCdgNewScrollY
    sec
    sbc #$0C
    sta z:CardCdgNewScrollY
    lda z:CardCdgNewScrollYHi
    sbc #$00
    sta z:CardCdgNewScrollYHi
cdg_scroll_offsets_at3:
    sei
    lda z:CardCdgNewOffsetX
    sta z:CardCdgOffsetX
    lda z:CardCdgNewOffsetY
    sta z:CardCdgOffsetY
    lda z:CardCdgNewScrollX
    sta a:CardScrollX
    lda z:CardCdgNewScrollXHi
    sta a:CardScrollXHi
    lda z:CardCdgNewScrollY
    sta a:CardScrollY
    lda z:CardCdgNewScrollYHi
    sta a:CardScrollYHi
    cli
    rts

; @card 17:454F cdg_scroll_tiles
; WHAT IT DOES: Moves the map a column or a row, as the pack's scroll commands say.
; HOW: Symbol 5's bits 4 and 5: 1 cdg_shift_columns_back, 2 cdg_shift_columns_on. Symbol 6's: 2 cdg_shift_rows_on;
; 1 a JMP to cdg_shift_rows_back.
; WAITS: no.
; Entry: the pack in CardCdgPack. Exit: as the path's last call.
cdg_scroll_tiles:
    lda z:CardCdgPack+5
    and #$30
    beq cdg_scroll_tiles_at1
    cmp #$10
    beq cdg_scroll_tiles_at0
    jsr cdg_shift_columns_on
    bra cdg_scroll_tiles_at1
cdg_scroll_tiles_at0:
    jsr cdg_shift_columns_back
cdg_scroll_tiles_at1:
    lda z:CardCdgPack+6
    and #$30
    beq cdg_scroll_tiles_at3
    cmp #$10
    beq cdg_scroll_tiles_at2
    jsr cdg_shift_rows_on
    bra cdg_scroll_tiles_at3
cdg_scroll_tiles_at2:
    jmp cdg_shift_rows_back
cdg_scroll_tiles_at3:
    rts

; @card 17:4574 cdg_shift_rows_back
; WHAT IT DOES: Moves the map a row back (the scroll command 1 of symbol 6).
; HOW: CardCdgRowShift one less, from 0 to 17; CardCdgScrolledY less 3, halved, the map row R; the rows R+27 and
; R+28 copied to R and R+1 (cdg_map_row_to, cdg_map_row_from, cdg_copy_map_row, the rows pushed between); then a
; JMP to cdg_fill_row with row 0.
; WAITS: no.
; Entry: nothing. Exit: as cdg_fill_row.
cdg_shift_rows_back:
    dec z:CardCdgRowShift
    bpl cdg_shift_rows_back_at0
    lda #$11
    sta z:CardCdgRowShift
cdg_shift_rows_back_at0:
    lda z:CardCdgScrolledY
    sec
    sbc #$03
    sta z:CardCdgScrolledY
    lsr a
    tax
    pha
    jsr cdg_map_row_to
    txa
    clc
    adc #$1B
    pha
    jsr cdg_map_row_from
    jsr cdg_copy_map_row
    pla
    inc a
    jsr cdg_map_row_from
    pla
    inc a
    jsr cdg_map_row_to
    jsr cdg_copy_map_row
    cla
    jmp cdg_fill_row

; @card 17:45A5 cdg_shift_rows_on
; WHAT IT DOES: Moves the map a row on (the scroll command 2 of symbol 6).
; HOW: CardCdgRowShift one more, from 17 to 0; CardCdgScrolledY plus 3, its old value halved the map row R; the rows
; R and R+1 copied to R+27 and R+28; then a JMP to cdg_fill_row with row 17.
; WAITS: no.
; Entry: nothing. Exit: as cdg_fill_row.
cdg_shift_rows_on:
    inc z:CardCdgRowShift
    lda z:CardCdgRowShift
    cmp #$12
    bcc cdg_shift_rows_on_at0
    stz z:CardCdgRowShift
cdg_shift_rows_on_at0:
    lda z:CardCdgScrolledY
    tax
    clc
    adc #$03
    sta z:CardCdgScrolledY
    txa
    lsr a
    tax
    pha
    jsr cdg_map_row_from
    txa
    clc
    adc #$1B
    pha
    jsr cdg_map_row_to
    jsr cdg_copy_map_row
    pla
    inc a
    jsr cdg_map_row_to
    pla
    inc a
    jsr cdg_map_row_from
    jsr cdg_copy_map_row
    lda #$11
    jmp cdg_fill_row

; @card 17:45DB cdg_shift_columns_back
; WHAT IT DOES: Moves the map a column back (the scroll command 1 of symbol 5).
; HOW: CardCdgColumnShift one less, from 0 to 51; CardCdgScrolledX less 3, over four, the map column C; the map
; column C+39 (in 64) copied to C by cdg_copy_map_column; then a JMP to cdg_fill_column with column 0 and Y $32.
; WAITS: no.
; Entry: nothing. Exit: as cdg_fill_column.
cdg_shift_columns_back:
    dec z:CardCdgColumnShift
    bpl cdg_shift_columns_back_at0
    lda #$33
    sta z:CardCdgColumnShift
cdg_shift_columns_back_at0:
    stz z:CardCdgVramToHi
    stz z:CardCdgVramFromHi
    lda z:CardCdgScrolledX
    sec
    sbc #$03
    sta z:CardCdgScrolledX
    lsr a
    lsr a
    sta z:CardCdgVramTo
    clc
    adc #$27
    and #$3F
    sta z:CardCdgVramFrom
    jsr cdg_copy_map_column
    cla
    ldy #$32
    jmp cdg_fill_column

; @card 17:4602 cdg_shift_columns_on
; WHAT IT DOES: Moves the map a column on (the scroll command 2 of symbol 5).
; HOW: CardCdgColumnShift one more, from 51 to 0; CardCdgScrolledX plus 3, its old value over four the map column C;
; C copied to C+39 (in 64) by cdg_copy_map_column; then a JMP to cdg_fill_column with column $31 and Y $FF.
; WAITS: no.
; Entry: nothing. Exit: as cdg_fill_column.
cdg_shift_columns_on:
    inc z:CardCdgColumnShift
    lda z:CardCdgColumnShift
    cmp #$34
    bcc cdg_shift_columns_on_at0
    stz z:CardCdgColumnShift
cdg_shift_columns_on_at0:
    stz z:CardCdgVramToHi
    stz z:CardCdgVramFromHi
    lda z:CardCdgScrolledX
    tax
    clc
    adc #$03
    sta z:CardCdgScrolledX
    txa
    lsr a
    lsr a
    sta z:CardCdgVramFrom
    clc
    adc #$27
    and #$3F
    sta z:CardCdgVramTo
    jsr cdg_copy_map_column
    lda #$31
    ldy #$FF
    jmp cdg_fill_column

; @card 17:462E cdg_map_row_to
; WHAT IT DOES: Makes CardCdgVramTo the address of a row of the map.
; HOW: The row's low five bits times 64.
; WAITS: no.
; Entry: A the row. Exit: A the high byte.
cdg_map_row_to:
    and #$1F
    stz z:CardCdgVramTo
    lsr a
    ror z:CardCdgVramTo
    lsr a
    ror z:CardCdgVramTo
    sta z:CardCdgVramToHi
    rts

; @card 17:463B cdg_map_row_from
; WHAT IT DOES: Makes CardCdgVramFrom the address of a row of the map.
; HOW: The row's low five bits times 64.
; WAITS: no.
; Entry: A the row. Exit: A the high byte.
cdg_map_row_from:
    and #$1F
    stz z:CardCdgVramFrom
    lsr a
    ror z:CardCdgVramFrom
    lsr a
    ror z:CardCdgVramFrom
    sta z:CardCdgVramFromHi
    rts

; @card 17:4648 cdg_copy_map_column
; WHAT IT DOES: Copies a column of the map, 32 words down, from CardCdgVramFrom to CardCdgVramTo.
; HOW: ex_vmode (the VRAM address steps a row), and a branch to cdg_copy_words with 32.
; WAITS: no.
; Entry: CardCdgVramTo, CardCdgVramFrom. Exit: as cdg_copy_words.
cdg_copy_map_column:
    jsr ex_vmode
    ldx #$20
    bra cdg_copy_words

; @card 17:464F cdg_copy_map_row
; WHAT IT DOES: Copies a row of the map, 64 words, from CardCdgVramFrom to CardCdgVramTo.
; HOW: cdg_copy_words with 64, which it runs into.
; WAITS: no.
; Entry: CardCdgVramTo, CardCdgVramFrom. Exit: as cdg_copy_words.
cdg_copy_map_row:
    ldx #$40

; @card 17:4651 cdg_copy_words
; WHAT IT DOES: Copies words in VRAM from CardCdgVramFrom to CardCdgVramTo.
; HOW: The write address CardCdgVramTo, the read address CardCdgVramFrom (each through CardVdcReg); each word read
; and written, low byte first; then a JMP to ex_hmode (the address steps a word again).
; WAITS: no.
; Entry: X the words. Exit: as ex_hmode; X 0.
cdg_copy_words:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardCdgVramTo
    sta a:VdcDataLo
    lda z:CardCdgVramToHi
    sta a:VdcDataHi
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardCdgVramFrom
    sta a:VdcDataLo
    lda z:CardCdgVramFromHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
cdg_copy_words_at0:
    lda a:VdcDataLo
    ldy a:VdcDataHi
    sta a:VdcDataLo
    sty a:VdcDataHi
    dex
    bne cdg_copy_words_at0
    jmp ex_hmode

; @card 17:4929 cdg_fill_row
; WHAT IT DOES: For a scroll preset, fills the row of the picture that came in with the pack's colour.
; HOW: cdg_row_on; for a copy nothing more. Column 0, cdg_tile_place, both colours the pack's symbol 4 and
; cdg_color_planes. An even row: a tile row of whole tiles (cdg_fill_tile_row), and the next tile row's top half
; (cdg_fill_tile_halves) $270 on. An odd row: the bottom half four lines on, then the whole tiles below. (Its
; block holds, at $4976, cdg_fill_column's JMP to cdg_copy_column.)
; WAITS: no.
; Entry: A the row, 0 or 17. Exit: as the last call.
cdg_fill_row:
    jsr cdg_row_on
    lda z:CardCdgScrollCopy
    bne cdg_fill_row_at1
    stz z:CardCdgColumn
    jsr cdg_tile_place
    lda z:CardCdgPack+4
    sta z:CardCdgColor0
    sta z:CardCdgColor1
    jsr cdg_color_planes
    lda z:CardCdgRowHalf
    bne cdg_fill_row_at0
    jsr cdg_fill_tile_row
    lda z:CardCdgTileAt
    clc
    adc #$70
    sta z:CardCdgTileAt
    lda z:CardCdgTileAtHi
    adc #$02
    sta z:CardCdgTileAtHi
    jmp cdg_fill_tile_halves
cdg_fill_row_at0:
    lda z:CardCdgTileAt
    clc
    adc #$04
    sta z:CardCdgTileAt
    lda z:CardCdgTileAtHi
    adc #$00
    sta z:CardCdgTileAtHi
    jsr cdg_fill_tile_halves
    lda z:CardCdgTileAt
    clc
    adc #$6C
    sta z:CardCdgTileAt
    lda z:CardCdgTileAtHi
    adc #$02
    sta z:CardCdgTileAtHi
    jmp cdg_fill_tile_row
cdg_fill_row_at1:
    rts
cdg_fill_column_at0:
    jmp cdg_copy_column

; @card 17:4979 cdg_fill_column
; WHAT IT DOES: Fills the column of the picture that came in: with the pack's colour for a preset, by moving the
; dots for a copy.
; HOW: cdg_column_on; a copy: a JMP (at $4976) to cdg_copy_column with Y. Else row 0, cdg_tile_place and
; cdg_tile_masks, both colours symbol 4, cdg_color_planes; cdg_column_mask_fill with CardCdgMask, CardCdgTileAt a
; tile on, and with CardCdgMaskRight unless it is 0 (cdg_column_mask_fill, which it runs into).
; WAITS: no.
; Entry: A the column, Y the column a copy takes its dots from. Exit: as the path's last step.
cdg_fill_column:
    jsr cdg_column_on
    lda z:CardCdgScrollCopy
    bne cdg_fill_column_at0
    stz z:CardCdgRow
    jsr cdg_tile_place
    jsr cdg_tile_masks
    lda z:CardCdgPack+4
    sta z:CardCdgColor0
    sta z:CardCdgColor1
    jsr cdg_color_planes
    lda z:CardCdgMask
    jsr cdg_column_mask_fill
    lda z:CardCdgTileAt
    clc
    adc #$10
    sta z:CardCdgTileAt
    lda z:CardCdgTileAtHi
    adc #$00
    sta z:CardCdgTileAtHi
    lda z:CardCdgMaskRight
    beq cdg_fill_column_at1

; @card 17:49A7 cdg_column_mask_fill
; WHAT IT DOES: Fills the dots of a mask in a column of tiles, 27 down, with CardCdgColor0.
; HOW: Nothing for a mask of 0. cdg_color_planes; the planes cut to the mask (plane 0 cut to the A it leaves, colour
; 1's plane 3, as the AND finds it); from CardCdgTileAt through CardCdgVramTo, each tile's read and write address
; set and cdg_mask_tile with the mask inverted, a tile row ($270) on each time.
; WAITS: no.
; Entry: A the mask. Exit: X 0, Z 1; or A 0.
cdg_column_mask_fill:
    tay
    beq cdg_fill_column_at1
    jsr cdg_color_planes
    and z:CardCdgColor0Planes
    sta z:CardCdgColor0Planes
    tya
    and z:CardCdgColor0Planes+1
    sta z:CardCdgColor0Planes+1
    tya
    and z:CardCdgColor0Planes+2
    sta z:CardCdgColor0Planes+2
    tya
    and z:CardCdgColor0Planes+3
    sta z:CardCdgColor0Planes+3
    tya
    eor #$FF
    tay
    lda z:CardCdgTileAt
    sta z:CardCdgVramTo
    lda z:CardCdgTileAtHi
    sta z:CardCdgVramToHi
    ldx #$1B
cdg_column_mask_fill_at0:
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardCdgVramTo
    sta a:VdcDataLo
    lda z:CardCdgVramToHi
    sta a:VdcDataHi
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardCdgVramTo
    sta a:VdcDataLo
    lda z:CardCdgVramToHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    jsr cdg_mask_tile
    lda z:CardCdgVramTo
    clc
    adc #$70
    sta z:CardCdgVramTo
    lda z:CardCdgVramToHi
    adc #$02
    sta z:CardCdgVramToHi
    dex
    bne cdg_column_mask_fill_at0
cdg_fill_column_at1:
    rts

; @card 17:4A08 cdg_copy_column
; WHAT IT DOES: For a scroll copy, moves the dots of the column that came round into place in the column coming in.
; HOW: cdg_column_masks for the column come in, kept: its tile address in CardCdgVramFrom, its masks in
; CardCdgMaskKept and CardCdgMaskRightKept; cdg_column_on with Y and cdg_column_masks for the other, whose masks are
; inverted. 32 words read from the first and 16 from the second (the other way round when the kept right mask is 0)
; into CardCdgWordsFrom and CardCdgWordsTo; then 27 tile rows of cdg_shift_column, both addresses $270 on each time.
; WAITS: no.
; Entry: Y the column the dots come from. Exit: A 0, Z 1.
cdg_copy_column:
    jsr cdg_column_masks
    lda z:CardCdgVramTo
    sta z:CardCdgVramFrom
    lda z:CardCdgVramToHi
    sta z:CardCdgVramFromHi
    lda z:CardCdgMask
    sta z:CardCdgMaskKept
    lda z:CardCdgMaskRight
    sta z:CardCdgMaskRightKept
    tya
    jsr cdg_column_on
    jsr cdg_column_masks
    lda z:CardCdgMaskKept
    eor #$FF
    sta z:CardCdgMask
    lda z:CardCdgMaskRightKept
    eor #$FF
    sta z:CardCdgMaskRight
    ldx #$20
    ldy #$10
    lda z:CardCdgMaskRightKept
    bne cdg_copy_column_at0
    sxy
cdg_copy_column_at0:
    stx z:CardCdgWordsFrom
    sty z:CardCdgWordsTo
    lda #$1B
cdg_copy_column_at1:
    pha
    jsr cdg_shift_column
    clc
    lda z:CardCdgVramTo
    adc #$70
    sta z:CardCdgVramTo
    lda z:CardCdgVramToHi
    adc #$02
    sta z:CardCdgVramToHi
    clc
    lda z:CardCdgVramFrom
    adc #$70
    sta z:CardCdgVramFrom
    lda z:CardCdgVramFromHi
    adc #$02
    sta z:CardCdgVramFromHi
    pla
    dec a
    bne cdg_copy_column_at1
    rts

; @card 17:4A60 cdg_shift_column
; WHAT IT DOES: Moves one tile row of a column's dots from the tiles at CardCdgVramTo into those at CardCdgVramFrom.
; HOW: CardCdgWordsFrom words read from CardCdgVramFrom into CardCdgTileBuffer, CardCdgWordsTo from CardCdgVramTo
; into its second half ($40 on); cdg_shift_word for each of the 16 bytes' pairs, Y 0 to 14; the first part written
; back to CardCdgVramFrom.
; WAITS: no.
; Entry: the two addresses and counts. Exit: Y 0, X past the last byte.
cdg_shift_column:
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardCdgVramFrom
    sta a:VdcDataLo
    lda z:CardCdgVramFromHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    clx
    ldy z:CardCdgWordsFrom
cdg_shift_column_at0:
    lda a:VdcDataLo
    sta a:CardCdgTileBuffer,x
    inx
    lda a:VdcDataHi
    sta a:CardCdgTileBuffer,x
    inx
    dey
    bne cdg_shift_column_at0
    lda #$01
    sta z:CardVdcReg
    st0 #$01
    lda z:CardCdgVramTo
    sta a:VdcDataLo
    lda z:CardCdgVramToHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    clx
    ldy z:CardCdgWordsTo
cdg_shift_column_at1:
    lda a:VdcDataLo
    sta a:CardCdgTileBuffer+64,x
    inx
    lda a:VdcDataHi
    sta a:CardCdgTileBuffer+64,x
    inx
    dey
    bne cdg_shift_column_at1
    cly
cdg_shift_column_at2:
    jsr cdg_shift_word
    iny
    iny
    cpy #$10
    bne cdg_shift_column_at2
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardCdgVramFrom
    sta a:VdcDataLo
    lda z:CardCdgVramFromHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    clx
    ldy z:CardCdgWordsFrom
cdg_shift_column_at3:
    lda a:CardCdgTileBuffer,x
    sta a:VdcDataLo
    inx
    lda a:CardCdgTileBuffer,x
    sta a:VdcDataHi
    inx
    dey
    bne cdg_shift_column_at3
    rts

; @card 17:4AE9 cdg_shift_word
; WHAT IT DOES: Moves a row's dots, its four plane bytes, by four dots between the tiles in CardCdgTileBuffer.
; HOW: CardCdgMaskRightKept 0 (at $4AF0): each plane byte of the left tile made of the next tile's byte and the one
; after it shifted four left, cut to CardCdgMaskKept, put in where CardCdgMask keeps the rest. Else (at $4B79): each
; of the second part's bytes shifted four right, the high bits cut to CardCdgMaskKept into the left tile and the low
; bits through CardCdgShiftIn, cut to CardCdgMaskRightKept, into the right tile, each kept outside its mask.
; WAITS: no.
; Entry: Y the row's offset (even, 0 to 14). Exit: as the last step.
cdg_shift_word:
    lda z:CardCdgMaskRightKept
    beq cdg_shift_word_at0
    jmp cdg_shift_word_at1
cdg_shift_word_at0:
    lda a:CardCdgTileBuffer+96,y
    sta z:CardCdgShiftIn
    lda a:CardCdgTileBuffer+64,y
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    and z:CardCdgMaskKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMask
    and a:CardCdgTileBuffer,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer,y
    lda a:CardCdgTileBuffer+97,y
    sta z:CardCdgShiftIn
    lda a:CardCdgTileBuffer+65,y
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    and z:CardCdgMaskKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMask
    and a:CardCdgTileBuffer+1,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer+1,y
    lda a:CardCdgTileBuffer+112,y
    sta z:CardCdgShiftIn
    lda a:CardCdgTileBuffer+80,y
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    and z:CardCdgMaskKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMask
    and a:CardCdgTileBuffer+16,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer+16,y
    lda a:CardCdgTileBuffer+113,y
    sta z:CardCdgShiftIn
    lda a:CardCdgTileBuffer+81,y
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    asl z:CardCdgShiftIn
    rol a
    and z:CardCdgMaskKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMask
    and a:CardCdgTileBuffer+17,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer+17,y
    rts
cdg_shift_word_at1:
    lda a:CardCdgTileBuffer+64,y
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    and z:CardCdgMaskKept
    sta z:CardCdgShiftOut
    lda z:CardCdgMask
    and a:CardCdgTileBuffer,y
    ora z:CardCdgShiftOut
    sta a:CardCdgTileBuffer,y
    lda z:CardCdgShiftIn
    and z:CardCdgMaskRightKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMaskRight
    and a:CardCdgTileBuffer+32,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer+32,y
    lda a:CardCdgTileBuffer+65,y
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    and z:CardCdgMaskKept
    sta z:CardCdgShiftOut
    lda z:CardCdgMask
    and a:CardCdgTileBuffer+1,y
    ora z:CardCdgShiftOut
    sta a:CardCdgTileBuffer+1,y
    lda z:CardCdgShiftIn
    and z:CardCdgMaskRightKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMaskRight
    and a:CardCdgTileBuffer+33,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer+33,y
    lda a:CardCdgTileBuffer+80,y
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    and z:CardCdgMaskKept
    sta z:CardCdgShiftOut
    lda z:CardCdgMask
    and a:CardCdgTileBuffer+16,y
    ora z:CardCdgShiftOut
    sta a:CardCdgTileBuffer+16,y
    lda z:CardCdgShiftIn
    and z:CardCdgMaskRightKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMaskRight
    and a:CardCdgTileBuffer+48,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer+48,y
    lda a:CardCdgTileBuffer+81,y
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    lsr a
    ror z:CardCdgShiftIn
    and z:CardCdgMaskKept
    sta z:CardCdgShiftOut
    lda z:CardCdgMask
    and a:CardCdgTileBuffer+17,y
    ora z:CardCdgShiftOut
    sta a:CardCdgTileBuffer+17,y
    lda z:CardCdgShiftIn
    and z:CardCdgMaskRightKept
    sta z:CardCdgShiftIn
    lda z:CardCdgMaskRight
    and a:CardCdgTileBuffer+49,y
    ora z:CardCdgShiftIn
    sta a:CardCdgTileBuffer+49,y
    rts

; @card 17:4C2E cdg_column_masks
; WHAT IT DOES: Takes a column's first tile in the top tile row, and the masks of the dots a copy moves.
; HOW: CardCdgVramTo $3E00 plus the column's offset from CardCdgColumnsAt; CardCdgMask and CardCdgMaskRight from
; CardCdgMasks by the column's negative in two bits.
; WAITS: no.
; Entry: CardCdgColumn. Exit: A CardCdgMaskRight, X its offset.
cdg_column_masks:
    lda z:CardCdgColumn
    asl a
    tax
    lda a:CardCdgColumnsAt,x
    clc
    adc #$00
    sta z:CardCdgVramTo
    lda a:CardCdgColumnsAt+1,x
    adc #$3E
    sta z:CardCdgVramToHi
    lda z:CardCdgColumn
    eor #$FF
    inc a
    and #$03
    asl a
    tax
    lda a:CardCdgMasks,x
    sta z:CardCdgMask
    lda a:CardCdgMasks+1,x
    sta z:CardCdgMaskRight
    rts

; @card 17:4C55 cdg_fill_tile_row
; WHAT IT DOES: Fills a tile row, 39 tiles, with CardCdgColor0.
; HOW: The write address CardCdgTileAt and cdg_fill_tile 39 times.
; WAITS: no.
; Entry: CardCdgTileAt. Exit: X 0, Z 1.
cdg_fill_tile_row:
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
    ldx #$27
cdg_fill_tile_row_at0:
    jsr cdg_fill_tile
    dex
    bne cdg_fill_tile_row_at0
    rts

; @card 17:4C74 cdg_fill_tile_halves
; WHAT IT DOES: Fills four lines of each of a tile row's 39 tiles with CardCdgColor0, keeping the other four.
; HOW: The write and the read address both CardCdgTileAt, and cdg_fill_half_tile 39 times.
; WAITS: no.
; Entry: CardCdgTileAt. Exit: X 0, Z 1.
cdg_fill_tile_halves:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda z:CardCdgTileAt
    sta a:VdcDataLo
    lda z:CardCdgTileAtHi
    sta a:VdcDataHi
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
    ldx #$27
cdg_fill_tile_halves_at0:
    jsr cdg_fill_half_tile
    dex
    bne cdg_fill_tile_halves_at0
    rts

; @card 17:4CA3 cdg_fill_half_tile
; WHAT IT DOES: Fills the first four lines of a tile with CardCdgColor0 and writes its other four back as they are.
; HOW: For planes 0 and 1, then 2 and 3: four words of the colour's planes, each followed by a read of the high
; byte (the read address steps with the write); then four words read and written back.
; WAITS: no.
; Entry: the read and write address on the tile. Exit: A the last byte.
cdg_fill_half_tile:
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda z:CardCdgColor0Planes
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    lda z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    lda a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    lda a:VdcDataLo
    sta a:VdcDataLo
    lda a:VdcDataHi
    sta a:VdcDataHi
    rts

; @card 17:4D6C cdg_mask_tile
; WHAT IT DOES: Puts CardCdgColor0 into a tile's dots outside a mask, keeping the rest.
; HOW: For each of its 16 words: the word read, the bits of Y kept and the colour's planes or'd in (0 and 1 for the
; first eight, 2 and 3 for the last), written back.
; WAITS: no.
; Entry: Y the bits kept; the read and write address on the tile. Exit: A the last byte.
cdg_mask_tile:
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+1
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    tya
    and a:VdcDataLo
    ora z:CardCdgColor0Planes+2
    sta a:VdcDataLo
    tya
    and a:VdcDataHi
    ora z:CardCdgColor0Planes+3
    sta a:VdcDataHi
    rts
