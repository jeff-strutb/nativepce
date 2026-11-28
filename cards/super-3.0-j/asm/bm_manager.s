; @card 03:CF9A bm_pad_repeat
; WHAT IT DOES: Makes the manager's own button repeat: a pad's buttons count when first held, again 28 frames later,
; then every 4 frames.
; HOW: For the five pads, CardPadNow to CardMgrPadRepeat; the pad's timer starts at $1C or is counted down, and the
; buttons are cleared unless it just started or ran out (then 4). No buttons held clears the timer.
; WAITS: no.
; Entry: CardPadNow. Exit: nothing a caller reads.
bm_pad_repeat:
    clx
bm_pad_repeat_at0:
    lda a:CardPadNow,x
    sta a:CardMgrPadRepeat,x
    bne bm_pad_repeat_at1
    stz a:CardMgrPadTimer,x
    bra bm_pad_repeat_at3
bm_pad_repeat_at1:
    lda a:CardMgrPadTimer,x
    bne bm_pad_repeat_at2
    lda #$1C
    sta a:CardMgrPadTimer,x
    bra bm_pad_repeat_at5
bm_pad_repeat_at2:
    dec a:CardMgrPadTimer,x
    beq bm_pad_repeat_at4
bm_pad_repeat_at3:
    stz a:CardMgrPadRepeat,x
    bra bm_pad_repeat_at5
bm_pad_repeat_at4:
    lda #$04
    sta a:CardMgrPadTimer,x
bm_pad_repeat_at5:
    inx
    cpx #$05
    bcc bm_pad_repeat_at0
    rts

; @card 03:CFC9 bm_draw_file_row
; WHAT IT DOES: Draws one row of the file list: the file's number, name and place, or a blank row past the last file.
; HOW: The line cleared. Past the count (or none) only the row's number is used to place it. Else bm_files gets file A+1;
; its _BX moves to _AX and bm_read takes the file's first byte into CardPointerLo, marking the row with tile $7F if it
; fails; the ten name bytes go in the line, then the number in three digits.
; WAITS: as bm_files and bm_read.
; Entry: A the file from 0, X (pushed by the block move). Exit: nothing a caller reads.
bm_draw_file_row:
    sta z:CardAl
    jsr bm_clear_line
    lda a:CardMgrFiles
    cmp #$FF
    beq bm_draw_file_row_at0
    cmp z:CardAl
    beq bm_draw_file_row_at0
    bcs bm_draw_file_row_at1
bm_draw_file_row_at0:
    lda z:CardAl
    jmp bm_draw_row_number
bm_draw_file_row_at1:
    lda z:CardAl
    pha
    inc a
    sta z:CardAl
    lda #$20
    sta z:CardBl
    lda #$28
    sta z:CardBh
    jsr vec_bm_files
    tii ZeroPage+CardBl,ZeroPage+CardAl,$0002
    lda #$EC
    sta z:CardBl
    lda #$20
    sta z:CardBh
    lda #$01
    sta z:CardCl
    stz z:CardCh
    stz z:CardDl
    stz z:CardDh
    jsr vec_bm_read
    cmp #$00
    beq bm_draw_file_row_at2
    lda #$7F
    sta a:CardMgrLine+6
    lda #$02
    sta a:CardMgrLine+7
bm_draw_file_row_at2:
    clx
    cly
bm_draw_file_row_at3:
    lda a:CardMgrFile+2,x
    sta a:CardMgrLine+8,y
    iny
    iny
    inx
    cpx #$0A
    bcc bm_draw_file_row_at3
    pla
    sta z:CardAl
    inc a
    jsr bm_decimal
    cly
    ldx #$02
bm_draw_file_row_at4:
    lda a:CardMgrFile,x
    clc
    adc #$30
    sta a:CardMgrLine,y
    iny
    iny
    dex
    bpl bm_draw_file_row_at4
    lda z:CardAl
    jmp bm_draw_row_number

; @card 03:D047 bm_draw_row_number
; WHAT IT DOES: Writes the line built in CardMgrLine at the screen place of file A: two columns of ten rows.
; HOW: bm_decimal; the tens digit's low bit picks the column, the ones digit the row; 14 words from CardMgrLine.
; WAITS: no.
; Entry: A the file. Exit: nothing a caller reads.
bm_draw_row_number:
    jsr bm_decimal
    lda a:CardMgrFile+1
    and #$01
    tay
    lda a:CardMgrColumns,y
    sta z:CardAl
    ldy a:CardMgrFile
    lda a:CardMgrRows,y
    sta z:CardAh
    lda #$00
    sta z:CardBl
    lda #$28
    sta z:CardBh
    lda #$0E
    sta z:CardCl
    jmp bm_write_words

; @card 03:D078 bm_draw_texts
; WHAT IT DOES: Draws screen text A of the manager.
; HOW: The text is records of column, row, length, attribute and that many tile codes, ended by $FF. Each record's codes
; go into CardMgrLine with the attribute after each, then bm_write_words writes them.
; WAITS: no.
; Entry: A the text. Exit: nothing a caller reads.
bm_draw_texts:
    asl a
    tay
    lda a:CardMgrTextPointers,y
    sta z:CardDl
    lda a:CardMgrTextPointers+1,y
    sta z:CardDh
    cly
bm_draw_texts_at0:
    lda (CardDl),y
    cmp #$FF
    beq bm_draw_texts_at2
    sta z:CardAl
    iny
    lda (CardDl),y
    sta z:CardAh
    iny
    lda (CardDl),y
    asl a
    sta z:CardCl
    iny
    lda (CardDl),y
    sta z:CardCh
    iny
    clx
bm_draw_texts_at1:
    lda (CardDl),y
    sta a:CardMgrLine,x
    iny
    inx
    lda z:CardCh
    sta a:CardMgrLine,x
    inx
    cpx z:CardCl
    bcc bm_draw_texts_at1
    lsr z:CardCl
    lda #$00
    sta z:CardBl
    lda #$28
    sta z:CardBh
    phy
    jsr bm_write_words
    ply
    bra bm_draw_texts_at0
bm_draw_texts_at2:
    rts

; @card 03:D2E7 bm_write_words
; WHAT IT DOES: Writes _CL words (0 is 256) from _BX to VRAM at column _AL, row _AH of a 32 wide map.
; HOW: _AX becomes the row times 32 plus the column; the VDC's write address, then the words.
; WAITS: no.
; Entry: _AX, _BX, _CL. Exit: nothing a caller reads.
bm_write_words:
    cla
    lsr z:CardAh
    ror a
    lsr z:CardAh
    ror a
    lsr z:CardAh
    ror a
    clc
    adc z:CardAl
    sta z:CardAl
    lda z:CardAh
    adc #$00
    sta z:CardAh
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    lda z:CardAl
    sta a:VdcDataLo
    lda z:CardAh
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    cly
bm_write_words_at0:
    lda (CardBl),y
    sta a:VdcDataLo
    iny
    lda (CardBl),y
    sta a:VdcDataHi
    iny
    dec z:CardCl
    bne bm_write_words_at0
    rts

; @card 03:D326 bm_decimal
; WHAT IT DOES: Splits A into three decimal digits, ones first, at CardMgrFile.
; HOW: Subtracts 100, then 10, counting in the digits' bytes.
; WAITS: no.
; Entry: A. Exit: nothing a caller reads.
bm_decimal:
    stz a:CardMgrFile
    stz a:CardMgrFile+1
    stz a:CardMgrFile+2
bm_decimal_at0:
    cmp #$64
    bcc bm_decimal_at1
    sbc #$64
    inc a:CardMgrFile+2
    bra bm_decimal_at0
bm_decimal_at1:
    cmp #$0A
    bcc bm_decimal_at2
    sbc #$0A
    inc a:CardMgrFile+1
    bra bm_decimal_at1
bm_decimal_at2:
    sta a:CardMgrFile
    rts

; @card 03:D349 bm_clear_line
; WHAT IT DOES: Blanks CardMgrLine: sixteen entries of tile $20, attribute $02.
; HOW: A loop over the 32 bytes.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_clear_line:
    cly
bm_clear_line_at0:
    lda #$20
    sta a:CardMgrLine,y
    iny
    lda #$02
    sta a:CardMgrLine,y
    iny
    cpy #$20
    bcc bm_clear_line_at0
    rts

; @card 03:D35B bm_screen_init
; WHAT IT DOES: Sets the manager's screen up: display off, its sprite colours asked for, a 32 wide map, its tiles and
; glyphs, the cursors' state, the files counted and the menu drawn, display on.
; HOW: ex_dspoff, ex_vsync, CardColorSprites $D689 (two sets), no background sets, command 2, ex_vsync, ex_scrsiz 0,
; bm_load_graphics, bm_init_screen_state, bm_count_files, bm_draw_menu_screen, then a jump to ex_dspon.
; WAITS: yes, two frames through ex_vsync, and as bm_files.
; Entry: X (pushed by a block move). Exit: nothing a caller reads.
bm_screen_init:
    jsr vec_ex_dspoff
    jsr vec_ex_vsync
    lda #$89
    sta a:CardColorSprites
    lda #$D6
    sta a:CardColorSpritesHi
    stz a:CardColorBackgroundSets
    lda #$02
    sta a:CardColorSpritesSets
    sta a:CardColorCommand
    jsr vec_ex_vsync
    cla
    jsr vec_ex_scrsiz
    jsr bm_load_graphics
    jsr bm_init_screen_state
    jsr bm_count_files
    jsr bm_draw_menu_screen
    jmp vec_ex_dspon

; @card 03:D38C bm_load_graphics
; WHAT IT DOES: Loads the manager's cursor tiles at VRAM $3000 and its glyphs from $3080 as sprite patterns.
; HOW: A TIA of 256 bytes from CardMgrTiles; CardMgrCursor holds the glyph address. Each Shift-JIS code of
; CardMgrGlyphCodes is fetched by ex_getfnt to $4000 and uploaded by bm_upload_glyph, until $FF.
; WAITS: no.
; Entry: X, Y (pushed by the block move). Exit: nothing a caller reads.
bm_load_graphics:
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    stz a:VdcDataLo
    lda #$30
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    tia CardMgrTiles,VdcDataLo,$0100
    lda #$80
    sta a:CardMgrCursor
    lda #$30
    sta a:CardMgrCursor+1
    cly
bm_load_graphics_at0:
    lda a:CardMgrGlyphCodes,y
    cmp #$FF
    beq bm_load_graphics_at1
    sta z:CardAl
    iny
    lda a:CardMgrGlyphCodes,y
    sta z:CardAh
    iny
    stz z:CardDh
    lda #$00
    sta z:CardBl
    lda #$40
    sta z:CardBh
    phy
    jsr vec_ex_getfnt
    jsr bm_upload_glyph
    ply
    bra bm_load_graphics_at0
bm_load_graphics_at1:
    rts

; @card 03:D536 bm_upload_glyph
; WHAT IT DOES: Writes the glyph in the buffer at $4000 as a 16 by 16 sprite pattern's two planes, at the glyph address.
; HOW: The write address from CardMgrCursor, which moves on by $40. For each of the four quarters: eight bytes, every
; second byte of the buffer, each written to both halves of a word, and the eight rows again.
; WAITS: no.
; Entry: CardMgrCursor the VRAM address. Exit: nothing a caller reads.
bm_upload_glyph:
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    lda a:CardMgrCursor
    sta a:VdcDataLo
    clc
    adc #$40
    sta a:CardMgrCursor
    lda a:CardMgrCursor+1
    sta a:VdcDataHi
    adc #$00
    sta a:CardMgrCursor+1
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    clx
bm_upload_glyph_at0:
    txa
    asl a
    tay
    lda a:CardMgrGlyphQuarters,y
    sta z:CardAl
    lda a:CardMgrGlyphQuarters+1,y
    sta z:CardAh
    lda #$01
    sta z:CardBl
bm_upload_glyph_at1:
    cly
bm_upload_glyph_at2:
    lda (CardAl),y
    sta a:VdcDataLo
    sta a:VdcDataHi
    iny
    iny
    cpy #$10
    bcc bm_upload_glyph_at2
    dec z:CardBl
    bpl bm_upload_glyph_at1
    inx
    cpx #$04
    bcc bm_upload_glyph_at0
    rts

; @card 03:D58E bm_count_files
; WHAT IT DOES: Counts the backup memory's files into CardMgrFiles; $FF when there are none or it cannot tell.
; HOW: bm_files with file $FF: when it answers 1 (no such file) _AL holds the count.
; WAITS: as bm_files.
; Entry: nothing. Exit: nothing a caller reads.
bm_count_files:
    lda #$FF
    sta z:CardAl
    lda #$20
    sta z:CardBl
    lda #$28
    sta z:CardBh
    jsr vec_bm_files
    cmp #$01
    bne bm_count_files_at0
    lda z:CardAl
    beq bm_count_files_at0
    sta a:CardMgrFiles
    rts
bm_count_files_at0:
    lda #$FF
    sta a:CardMgrFiles
    rts

; @card 03:D5AF bm_init_screen_state
; WHAT IT DOES: Starts the manager on its menu, the first cursor on.
; HOW: CardMgrScreen 0 and eight bytes of CardMgrInitialState to CardMgrCursorOn onward.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_init_screen_state:
    stz a:CardMgrScreen
    ldx #$07
bm_init_screen_state_at0:
    lda a:CardMgrInitialState,x
    sta a:CardMgrCursorOn,x
    dex
    bpl bm_init_screen_state_at0
    rts

; @card 03:D5C6 bm_draw_menu_screen
; WHAT IT DOES: Clears the screen and draws the menu.
; HOW: bm_fill_vram 0, then bm_draw_texts for each of CardMgrMenuTexts.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_draw_menu_screen:
    cla
    jsr bm_fill_vram
    clx
bm_draw_menu_screen_at0:
    lda a:CardMgrMenuTexts,x
    cmp #$FF
    beq bm_draw_menu_screen_at1
    phx
    jsr bm_draw_texts
    plx
    inx
    bra bm_draw_menu_screen_at0
bm_draw_menu_screen_at1:
    rts

; @card 03:D5E0 bm_draw_format_screen
; WHAT IT DOES: Clears the screen and draws the format question.
; HOW: bm_fill_vram 0, then bm_draw_texts for each of CardMgrFormatTexts.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_draw_format_screen:
    cla
    jsr bm_fill_vram
    clx
bm_draw_format_screen_at0:
    lda a:CardMgrFormatTexts,x
    cmp #$FF
    beq bm_draw_format_screen_at1
    phx
    jsr bm_draw_texts
    plx
    inx
    bra bm_draw_format_screen_at0
bm_draw_format_screen_at1:
    rts

; @card 03:D5F9 bm_draw_list_screen
; WHAT IT DOES: Clears the screen and draws the file list.
; HOW: bm_fill_vram 0, then falls into bm_redraw_list.
; WAITS: as bm_redraw_list.
; Entry: nothing. Exit: nothing a caller reads.
bm_draw_list_screen:
    cla
    jsr bm_fill_vram

; @card 03:D5FD bm_redraw_list
; WHAT IT DOES: Draws the list screen's frame and, with no files, says so; then the page of files.
; HOW: bm_draw_texts for each of CardMgrListTexts, text $0F when CardMgrFiles is $FF, then falls into bm_draw_page.
; WAITS: as bm_draw_page.
; Entry: nothing. Exit: nothing a caller reads.
bm_redraw_list:
    clx
bm_redraw_list_at0:
    lda a:CardMgrListTexts,x
    cmp #$FF
    beq bm_redraw_list_at1
    phx
    jsr bm_draw_texts
    plx
    inx
    bra bm_redraw_list_at0
bm_redraw_list_at1:
    lda a:CardMgrFiles
    cmp #$FF
    bne bm_draw_page
    lda #$0F
    jsr bm_draw_texts

; @card 03:D619 bm_draw_page
; WHAT IT DOES: Draws the twenty rows of the page that starts at CardMgrListTop.
; HOW: bm_draw_file_row for 0 to 19 plus the top, X kept on the stack.
; WAITS: as bm_draw_file_row.
; Entry: nothing. Exit: nothing a caller reads.
bm_draw_page:
    clx
bm_draw_page_at0:
    phx
    txa
    clc
    adc a:CardMgrListTop
    jsr bm_draw_file_row
    plx
    inx
    cpx #$14
    bcc bm_draw_page_at0
    rts

; @card 03:D62E bm_fill_vram
; WHAT IT DOES: Fills VRAM by fill number A of CardMgrFills: a word, a count of words and an address.
; HOW: The record's six bytes are read through _AX; the value and count go to _BX and _CX, counted down to 0.
; WAITS: no.
; Entry: A the number. Exit: nothing a caller reads.
bm_fill_vram:
    asl a
    tay
    lda a:CardMgrFills,y
    sta z:CardAl
    lda a:CardMgrFills+1,y
    sta z:CardAh
    cly
    lda (CardAl),y
    sta z:CardBl
    iny
    lda (CardAl),y
    sta z:CardBh
    iny
    lda (CardAl),y
    sta z:CardCl
    iny
    lda (CardAl),y
    sta z:CardCh
    iny
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    lda (CardAl),y
    sta a:VdcDataLo
    iny
    lda (CardAl),y
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
bm_fill_vram_at0:
    lda z:CardBl
    sta a:VdcDataLo
    lda z:CardBh
    sta a:VdcDataHi
    lda z:CardCl
    bne bm_fill_vram_at1
    dec z:CardCh
bm_fill_vram_at1:
    dec z:CardCl
    lda z:CardCl
    ora z:CardCh
    bne bm_fill_vram_at0
    rts

; @card 03:D6C9 bm_move_cursor
; WHAT IT DOES: Moves the screen's cursor by the buttons.
; HOW: A jump through CardMgrMoveTable by CardMgrScreen.
; WAITS: as the routine jumped to.
; Entry: nothing. Exit: nothing a caller reads.
bm_move_cursor:
    lda a:CardMgrScreen
    asl a
    tax
    jmp (CardMgrMoveTable,x)

; @card 03:D6DD bm_move_menu
; WHAT IT DOES: Moves the menu's cursor up or down within its three lines.
; HOW: Up takes 1 from CardMgrCursor unless 0; down adds 1 unless 2 or more.
; WAITS: no.
; Entry: CardMgrPadRepeat. Exit: nothing a caller reads.
bm_move_menu:
    lda a:CardMgrPadRepeat
    tay
    and #$10
    beq bm_move_menu_at0
    lda a:CardMgrCursor
    beq bm_move_menu_at0
    dec a:CardMgrCursor
bm_move_menu_at0:
    tya
    and #$40
    beq bm_move_menu_at1
    lda a:CardMgrCursor
    cmp #$02
    bcs bm_move_menu_at1
    inc a:CardMgrCursor
bm_move_menu_at1:
    rts

; @card 03:D6FD bm_move_yes_no
; WHAT IT DOES: Moves the second cursor between yes (left) and no (right).
; HOW: CardMgrCursor+1 set to 0 for left, then to 1 for right.
; WAITS: no.
; Entry: CardMgrPadRepeat. Exit: nothing a caller reads.
bm_move_yes_no:
    lda a:CardMgrPadRepeat
    tay
    and #$80
    beq bm_move_yes_no_at0
    stz a:CardMgrCursor+1
bm_move_yes_no_at0:
    tya
    and #$20
    beq bm_move_yes_no_at1
    lda #$01
    sta a:CardMgrCursor+1
bm_move_yes_no_at1:
    rts

; @card 03:D713 bm_move_list
; WHAT IT DOES: Moves the file list's cursor: up, down, left and right across two columns of ten, turning the page of
; twenty at its ends.
; HOW: Nothing without files. Up and down move one file, going to the page before or after; left and right move ten.
; A page turn clears the sprites (ex_satclr, ex_sprdma) and jumps to bm_draw_page.
; WAITS: as bm_draw_page when the page turns.
; Entry: CardMgrPadRepeat. Exit: nothing a caller reads.
bm_move_list:
    lda a:CardMgrFiles
    cmp #$FF
    bne bm_move_list_at0
    rts
bm_move_list_at0:
    lda a:CardMgrPadRepeat
    tay
    and #$10
    beq bm_move_list_at2
    lda a:CardMgrCursor
    bne bm_move_list_at1
    lda a:CardMgrListTop
    beq bm_move_list_at2
    lda #$13
    sta a:CardMgrCursor
    lda a:CardMgrListTop
    sec
    sbc #$14
    sta a:CardMgrListTop
    jsr vec_ex_satclr
    jsr vec_ex_sprdma
    jmp bm_draw_page
bm_move_list_at1:
    dec a:CardMgrCursor
bm_move_list_at2:
    tya
    and #$40
    beq bm_move_list_at4
    lda a:CardMgrCursor
    clc
    adc a:CardMgrListTop
    inc a
    cmp a:CardMgrFiles
    bcs bm_move_list_at4
    lda a:CardMgrCursor
    cmp #$13
    bcc bm_move_list_at3
    stz a:CardMgrCursor
    lda a:CardMgrListTop
    clc
    adc #$14
    sta a:CardMgrListTop
    jsr vec_ex_satclr
    jsr vec_ex_sprdma
    jmp bm_draw_page
bm_move_list_at3:
    inc a:CardMgrCursor
bm_move_list_at4:
    tya
    and #$80
    beq bm_move_list_at6
    lda a:CardMgrCursor
    cmp #$0A
    bcs bm_move_list_at5
    lda a:CardMgrListTop
    beq bm_move_list_at6
    lda a:CardMgrCursor
    clc
    adc #$0A
    sta a:CardMgrCursor
    lda a:CardMgrListTop
    sec
    sbc #$14
    sta a:CardMgrListTop
    jsr vec_ex_satclr
    jsr vec_ex_sprdma
    jmp bm_draw_page
bm_move_list_at5:
    sbc #$0A
    sta a:CardMgrCursor
bm_move_list_at6:
    tya
    and #$20
    beq bm_move_list_at8
    lda a:CardMgrFiles
    sec
    sbc a:CardMgrCursor
    sec
    sbc a:CardMgrListTop
    cmp #$0B
    bcc bm_move_list_at8
    lda a:CardMgrCursor
    cmp #$0A
    bcc bm_move_list_at7
    sbc #$0A
    sta a:CardMgrCursor
    lda a:CardMgrListTop
    clc
    adc #$14
    sta a:CardMgrListTop
    jsr vec_ex_satclr
    jsr vec_ex_sprdma
    jmp bm_draw_page
bm_move_list_at7:
    adc #$0A
    sta a:CardMgrCursor
bm_move_list_at8:
    rts

; @card 03:D7E1 bm_move_none
; WHAT IT DOES: Nothing: the screens after a format or delete have no cursor to move.
; HOW: RTS.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_move_none:
    rts

; @card 03:D7E2 bm_draw_cursors
; WHAT IT DOES: Draws the cursors that are on, the second first.
; HOW: bm_draw_cursor for X 1 and 0 where CardMgrCursorOn is set.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_draw_cursors:
    ldx #$01
bm_draw_cursors_at0:
    lda a:CardMgrCursorOn,x
    beq bm_draw_cursors_at1
    jsr bm_draw_cursor
bm_draw_cursors_at1:
    dex
    bpl bm_draw_cursors_at0
    rts

; @card 03:D7F0 bm_draw_cursor
; WHAT IT DOES: Puts cursor X's sprites at its place.
; HOW: Pattern $180, or $182 for the file list's kind (nothing without files). The place is read from the kind's list of
; CardMgrCursorPlaces, plus the screen's 32 and 64. One sprite, or seven 16 apart, with ex_sprput.
; WAITS: no.
; Entry: X the cursor. Exit: nothing a caller reads.
bm_draw_cursor:
    lda #$80
    sta a:CardSpritePattern
    lda a:CardMgrCursorKind,x
    cmp #$02
    bne bm_draw_cursor_at0
    lda #$82
    sta a:CardSpritePattern
    lda a:CardMgrFiles
    cmp #$FF
    bne bm_draw_cursor_at0
    rts
bm_draw_cursor_at0:
    lda a:CardMgrCursorKind,x
    asl a
    tay
    lda a:CardMgrCursorPlaces,y
    sta z:CardAl
    lda a:CardMgrCursorPlaces+1,y
    sta z:CardAh
    lda a:CardMgrCursor,x
    asl a
    tay
    lda (CardAl),y
    clc
    adc #$20
    sta a:CardSpriteX
    cla
    adc #$00
    sta a:CardSpriteXHi
    iny
    lda (CardAl),y
    clc
    adc #$40
    sta a:CardSprite
    cla
    adc #$00
    sta a:CardSpriteYHi
    lda #$01
    sta a:CardSpritePatternHi
    lda a:CardSpritePattern
    lsr a
    and #$01
    tay
    lda a:CardMgrCursorAttributes,y
    sta a:CardSpriteAttribute
    cla
    sta a:CardSpriteAttributeHi
    lda a:CardMgrCursorCounts,y
    tay
bm_draw_cursor_at1:
    jsr vec_ex_sprput
    lda a:CardSpriteX
    clc
    adc #$10
    sta a:CardSpriteX
    lda a:CardSpriteXHi
    adc #$00
    sta a:CardSpriteXHi
    dey
    bpl bm_draw_cursor_at1
    rts

; @card 03:D8AE bm_act
; WHAT IT DOES: Acts on the screen's buttons.
; HOW: A jump through CardMgrActTable by CardMgrScreen.
; WAITS: as the routine jumped to.
; Entry: nothing. Exit: nothing a caller reads.
bm_act:
    lda a:CardMgrScreen
    asl a
    tax
    jmp (CardMgrActTable,x)

; @card 03:D8C2 bm_act_menu
; WHAT IT DOES: On I or Run, runs the menu's line.
; HOW: A jump through CardMgrMenuTable by CardMgrCursor.
; WAITS: as the routine jumped to.
; Entry: CardPadPressed. Exit: nothing a caller reads.
bm_act_menu:
    lda a:CardPadPressed
    and #$09
    bne bm_act_menu_at0
    rts
bm_act_menu_at0:
    lda a:CardMgrCursor
    asl a
    tax
    jmp (CardMgrMenuTable,x)

; @card 03:D8D8 bm_menu_list
; WHAT IT DOES: The menu's first line: shows the files.
; HOW: Screen 2, the list cursor, the sprites cleared, a jump to bm_draw_list_screen.
; WAITS: as bm_draw_list_screen.
; Entry: nothing. Exit: nothing a caller reads.
bm_menu_list:
    lda #$02
    sta a:CardMgrScreen
    lda #$02
    sta a:CardMgrCursorKind
    stz a:CardMgrCursor
    jsr vec_ex_satclr
    jsr vec_ex_sprdma
    jmp bm_draw_list_screen

; @card 03:D8EE bm_menu_format
; WHAT IT DOES: The menu's second line: asks before a format, no chosen.
; HOW: Screen 1, the yes or no cursor, a jump to bm_draw_format_screen.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_menu_format:
    lda #$01
    sta a:CardMgrScreen
    sta a:CardMgrCursorOn+1
    sta a:CardMgrCursorKind+1
    sta a:CardMgrCursor+1
    stz a:CardMgrCursorOn
    jmp bm_draw_format_screen

; @card 03:D902 bm_menu_exit
; WHAT IT DOES: The menu's third line: leaves the manager.
; HOW: CardMgrScreen $FF.
; WAITS: no.
; Entry: nothing. Exit: nothing a caller reads.
bm_menu_exit:
    lda #$FF
    sta a:CardMgrScreen
    rts

; @card 03:D908 bm_act_format_ask
; WHAT IT DOES: The format question: I on yes formats and says how it went; II, or I on no, goes back to the menu.
; HOW: bm_format with "!BM FORMAT!" at $D94F; its result, kept over bm_count_files, picks the text; screen 4.
; WAITS: as bm_format.
; Entry: CardPadPressed. Exit: nothing a caller reads.
bm_act_format_ask:
    lda a:CardPadPressed
    tay
    and #$01
    beq bm_act_format_ask_at0
    lda a:CardMgrCursor+1
    bne bm_act_format_ask_at1
    lda #$4F
    sta z:CardAl
    lda #$D9
    sta z:CardAh
    jsr vec_bm_format
    pha
    jsr bm_count_files
    pla
    tax
    lda a:CardMgrResultTexts,x
    jsr bm_draw_texts
    lda #$04
    sta a:CardMgrScreen
    stz a:CardMgrCursorOn+1
    rts
bm_act_format_ask_at0:
    tya
    and #$02
    beq bm_act_format_ask_at2
bm_act_format_ask_at1:
    stz a:CardMgrScreen
    stz a:CardMgrCursorOn+1
    lda #$01
    sta a:CardMgrCursorOn
    stz a:CardMgrCursorKind
    stz a:CardMgrCursor
    jsr bm_draw_menu_screen
bm_act_format_ask_at2:
    rts

; @card 03:D95C bm_act_list
; WHAT IT DOES: The file list: II goes back to the menu; I asks to delete the file at the cursor.
; HOW: II resets the menu and jumps to bm_draw_menu_screen. I, with files, sets screen 3 with no chosen and jumps to
; bm_draw_texts $0A.
; WAITS: no.
; Entry: CardPadPressed. Exit: nothing a caller reads.
bm_act_list:
    lda a:CardPadPressed
    tay
    and #$02
    beq bm_act_list_at0
    stz a:CardMgrScreen
    lda #$01
    sta a:CardMgrCursorOn
    stz a:CardMgrCursorKind
    stz a:CardMgrListTop
    stz a:CardMgrCursor
    jmp bm_draw_menu_screen
bm_act_list_at0:
    tya
    and #$01
    beq bm_act_list_at1
    lda a:CardMgrFiles
    cmp #$FF
    beq bm_act_list_at1
    lda #$03
    sta a:CardMgrScreen
    sta a:CardMgrCursorKind+1
    lda #$01
    sta a:CardMgrCursorOn+1
    sta a:CardMgrCursor+1
    lda #$0A
    jmp bm_draw_texts
bm_act_list_at1:
    rts

; @card 03:D99A bm_act_delete_ask
; WHAT IT DOES: The delete question: I on yes deletes the file and redraws the list; II, or I on no, goes back to it.
; HOW: bm_files names file top+cursor+1, bm_delete removes it; the cursor or page steps back past the last file; text
; $0D, screen 5 and a redraw of the page. A failure shows text $0E.
; WAITS: as bm_delete and bm_draw_page.
; Entry: CardPadPressed. Exit: nothing a caller reads.
bm_act_delete_ask:
    lda a:CardPadPressed
    tay
    and #$01
    beq bm_act_delete_ask_at3
    lda a:CardMgrCursor+1
    bne bm_act_delete_ask_at4
    lda a:CardMgrListTop
    clc
    adc a:CardMgrCursor
    inc a
    sta z:CardAl
    lda #$20
    sta z:CardBl
    lda #$28
    sta z:CardBh
    jsr vec_bm_files
    cmp #$00
    bne bm_act_delete_ask_at2
    lda #$20
    sta z:CardAl
    lda #$28
    sta z:CardAh
    jsr vec_bm_delete
    cmp #$01
    bcs bm_act_delete_ask_at2
    jsr bm_count_files
    lda a:CardMgrListTop
    clc
    adc a:CardMgrCursor
    cmp a:CardMgrFiles
    bcc bm_act_delete_ask_at1
    lda a:CardMgrCursor
    beq bm_act_delete_ask_at0
    dec a:CardMgrCursor
    bra bm_act_delete_ask_at1
bm_act_delete_ask_at0:
    lda a:CardMgrListTop
    beq bm_act_delete_ask_at1
    sec
    sbc #$14
    sta a:CardMgrListTop
bm_act_delete_ask_at1:
    lda #$0D
    jsr bm_draw_texts
    lda #$05
    sta a:CardMgrScreen
    stz a:CardMgrCursorOn+1
    jsr vec_ex_satclr
    jsr vec_ex_sprdma
    jmp bm_draw_page
bm_act_delete_ask_at2:
    lda #$05
    sta a:CardMgrScreen
    stz a:CardMgrCursorOn+1
    lda #$0E
    jmp bm_draw_texts
bm_act_delete_ask_at3:
    tya
    and #$02
    beq bm_act_delete_ask_at5
bm_act_delete_ask_at4:
    lda #$02
    sta a:CardMgrScreen
    stz a:CardMgrCursorOn+1
    lda #$09
    jsr bm_draw_texts
bm_act_delete_ask_at5:
    rts

; @card 03:DA2B bm_act_formatted
; WHAT IT DOES: After a format: any new button goes back to the menu.
; HOW: The menu's state and bm_draw_menu_screen.
; WAITS: no.
; Entry: CardPadPressed. Exit: nothing a caller reads.
bm_act_formatted:
    lda a:CardPadPressed
    beq bm_act_formatted_at0
    stz a:CardMgrScreen
    lda #$01
    sta a:CardMgrCursorOn
    stz a:CardMgrCursor
    stz a:CardMgrCursorKind
    jsr bm_draw_menu_screen
bm_act_formatted_at0:
    rts

; @card 03:DA42 bm_act_deleted
; WHAT IT DOES: After a delete: any new button goes back to the list.
; HOW: Screen 2 and bm_redraw_list.
; WAITS: as bm_redraw_list.
; Entry: CardPadPressed. Exit: nothing a caller reads.
bm_act_deleted:
    lda a:CardPadPressed
    beq bm_act_deleted_at0
    lda #$02
    sta a:CardMgrScreen
    jsr bm_redraw_list
bm_act_deleted_at0:
    rts
