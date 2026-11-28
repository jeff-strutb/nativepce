; @card 04:50AB player_widget_load
; WHAT IT DOES: Reads a widget's place and its style.
; HOW: Two bytes a widget in CardPlayerWidgets: the first has the style's offset (bits 5-7) and the column
; (bits 0-4), the second the row. Seven bytes of the style go to CardPlayerWidgetWidth and after.
; WAITS: no.
; Entry: A the widget. Exit: A the style's last byte, X the widget's first byte, Y past the style, N and Z from
; Y; C from the shifts.
player_widget_load:
    asl a
    tay
    lda a:CardPlayerWidgets,y
    iny
    tax
    lsr a
    lsr a
    and #$38
    sta z:CardPlayerStyleAt
    txa
    and #$1F
    sta z:CardPlayerWidgetColumn
    lda a:CardPlayerWidgets,y
    sta z:CardPlayerWidgetRow
    ldy z:CardPlayerStyleAt
    lda a:CardPlayerStyles,y
    iny
    sta z:CardPlayerWidgetWidth
    lda a:CardPlayerStyles,y
    iny
    sta z:CardPlayerWidgetHeight
    lda a:CardPlayerStyles,y
    iny
    sta z:CardPlayerWidgetCursorX
    lda a:CardPlayerStyles,y
    iny
    sta z:CardPlayerWidgetCursorY
    lda a:CardPlayerStyles,y
    iny
    sta z:CardPlayerWidgetPlain
    lda a:CardPlayerStyles,y
    iny
    sta z:CardPlayerWidgetLit
    lda a:CardPlayerStyles,y
    iny
    sta z:CardPlayerWidgetMarked
    rts

; @card 04:52BB player_widget_paint_index
; WHAT IT DOES: Paints a widget in the palette of its style that X picks: 0 plain, 1 lit, 2 marked.
; HOW: Interrupts off; the widget loaded, the palette taken from CardPlayerWidgetPlain,X, and painted.
; WAITS: no.
; Entry: A the widget, X the palette's number. Exit: as player_widget_paint's; interrupts on.
player_widget_paint_index:
    sei
    phx
    jsr player_widget_load
    plx
    lda z:CardPlayerWidgetPlain,x
    sta z:CardPlayerPaintPalette
    bsr player_widget_paint
    cli
    rts

; @card 04:52C9 player_widget_light
; WHAT IT DOES: Paints a widget lit.
; HOW: Interrupts off; the widget loaded and painted with CardPlayerWidgetLit.
; WAITS: no.
; Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
player_widget_light:
    sei
    pha
    jsr player_widget_load
    lda z:CardPlayerWidgetLit
    sta z:CardPlayerPaintPalette
    bsr player_widget_paint
    pla
    cli
    rts

; @card 04:52D7 player_widget_plain
; WHAT IT DOES: Paints a widget plain.
; HOW: As player_widget_light, with CardPlayerWidgetPlain.
; WAITS: no.
; Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
player_widget_plain:
    sei
    pha
    jsr player_widget_load
    lda z:CardPlayerWidgetPlain
    sta z:CardPlayerPaintPalette
    bsr player_widget_paint
    pla
    cli
    rts

; @card 04:52E5 player_widget_mark
; WHAT IT DOES: Paints a widget marked.
; HOW: As player_widget_light, with CardPlayerWidgetMarked.
; WAITS: no.
; Entry: A the widget. Exit: A kept, N and Z from it; X, Y, C, V as player_widget_paint leaves them; interrupts on.
player_widget_mark:
    sei
    pha
    jsr player_widget_load
    lda z:CardPlayerWidgetMarked
    sta z:CardPlayerPaintPalette
    bsr player_widget_paint
    pla
    cli
    rts

; @card 04:52F3 player_widget_paint
; WHAT IT DOES: Gives the loaded widget's cells the palette at CardPlayerPaintPalette.
; HOW: The VRAM address is the row times 32 with the column. Each row is read into CardPlayerCells, the top
; four bits of each word replaced, and written back; the address then goes down 32 cells.
; WAITS: no.
; Entry: the widget loaded. Exit: A the address's high byte, X twice the width, N and Z from the rows' count
; (0), Y the row; C from the address step.
player_widget_paint:
    ldy z:CardPlayerWidgetRow
    stz z:CardPlayerPaintAt
    sty z:CardPlayerPaintAtHi
    lsr z:CardPlayerPaintAtHi
    ror z:CardPlayerPaintAt
    lsr z:CardPlayerPaintAtHi
    ror z:CardPlayerPaintAt
    lsr z:CardPlayerPaintAtHi
    ror z:CardPlayerPaintAt
    lda z:CardPlayerWidgetColumn
    and #$3F
    tsb z:CardPlayerPaintAt
    lda z:CardPlayerWidgetHeight
    sta z:CardPlayerPaintRows
player_widget_paint_at0:
    lda z:CardPlayerWidgetWidth
    sta z:CardPlayerPaintCells
    bsr player_row_read
    clx
player_widget_paint_at1:
    lda z:CardPlayerCells+1,x
    and #$0F
    ora z:CardPlayerPaintPalette
    sta z:CardPlayerCells+1,x
    inx
    inx
    dec z:CardPlayerPaintCells
    bne player_widget_paint_at1
    lda z:CardPlayerWidgetWidth
    bsr player_row_write
    lda #$20
    clc
    adc z:CardPlayerPaintAt
    sta z:CardPlayerPaintAt
    cla
    adc z:CardPlayerPaintAtHi
    sta z:CardPlayerPaintAtHi
    dec z:CardPlayerPaintRows
    bne player_widget_paint_at0
    rts

; @card 04:5339 player_row_write
; WHAT IT DOES: Writes A words from CardPlayerCells to VRAM at CardPlayerPaintAt.
; HOW: MAWR set, then the words low byte first, X going on through the buffer. CardPlayerVramBusy's bit 0
; is set the while, so the vertical sync handler leaves the VDC alone.
; WAITS: no.
; Entry: A the count. Exit: A the last byte, X twice the count, N 0, Z 1.
player_row_write:
    smb0 z:CardPlayerVramBusy
    sta z:CardPlayerPaintWords
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    lda z:CardPlayerPaintAt
    sta a:VdcDataLo
    lda z:CardPlayerPaintAtHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    clx
player_row_write_at0:
    lda z:CardPlayerCells,x
    inx
    sta a:VdcDataLo
    lda z:CardPlayerCells,x
    inx
    sta a:VdcDataHi
    dec z:CardPlayerPaintWords
    bne player_row_write_at0
    stz z:CardPlayerVramBusy
    rts

; @card 04:5369 player_row_read
; WHAT IT DOES: Reads A words of VRAM at CardPlayerPaintAt into CardPlayerCells.
; HOW: As player_row_write, through MARR.
; WAITS: no.
; Entry: A the count. Exit: A the last byte read, X twice the count, N 0, Z 1.
player_row_read:
    smb0 z:CardPlayerVramBusy
    sta z:CardPlayerPaintWords
    lda #$01
    sta z:CardVdcReg
    sta a:VdcAddress
    lda z:CardPlayerPaintAt
    sta a:VdcDataLo
    lda z:CardPlayerPaintAtHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    clx
player_row_read_at0:
    lda a:VdcDataLo
    sta z:CardPlayerCells,x
    inx
    lda a:VdcDataHi
    sta z:CardPlayerCells,x
    inx
    dec z:CardPlayerPaintWords
    bne player_row_read_at0
    stz z:CardPlayerVramBusy
    rts

; @card 04:5399 player_screen_init
; WHAT IT DOES: Builds the player's screen and sets its interrupt handlers going.
; HOW: Display off; VRAM from $2000 copied from CardPlayerBackgroundTiles and 4096 words zeroed at $4000;
; 39 rows from CardPlayerRowData, each an address and 64 words, copied by player_copy_to_vram; the screen
; 32 by 32, DMA mode $10, the sprite table at $1000 and cleared; the background filled and the panel's
; sprites put; the sprite patterns copied to VRAM $0020; the timer handler set at $2204 and the timer
; started; the palettes set, the display on and the vertical sync handler set at $2208.
; WAITS: through ex_vsync, and ex_satclr's.
; Entry: A, X, Y (pushed by the block moves). Exit: as ex_dspon leaves the registers, then A the high byte of
; the vertical sync handler's address.
player_screen_init:
    jsr CardVecExDspOff
    jsr CardVecExVsync
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    st1 #$00
    st2 #$20
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    tia CardPlayerBackgroundTiles,VdcDataLo,$2FA0
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    st1 #$00
    st2 #$40
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    ldy #$10
player_screen_init_at0:
    clx
player_screen_init_at1:
    st1 #$00
    st2 #$00
    dex
    bne player_screen_init_at1
    dey
    bne player_screen_init_at0
    lda #$4D
    sta z:CardAl
    lda #$88
    sta z:CardAh
    lda #$27
    sta z:CardCl
player_screen_init_at2:
    cly
    lda (CardAl),y
    sta z:CardBl
    iny
    lda (CardAl),y
    sta z:CardBh
    clc
    lda z:CardAl
    adc #$02
    sta z:CardAl
    lda z:CardAh
    adc #$00
    sta z:CardAh
    jsr player_copy_to_vram
    clc
    lda z:CardAl
    adc #$80
    sta z:CardAl
    lda z:CardAh
    adc #$00
    sta z:CardAh
    dec z:CardCl
    bne player_screen_init_at2
    cla
    jsr vec_ex_scrsiz
    lda #$10
    jsr CardVecExDmaMod
    lda #$00
    sta a:CardSatAddress
    lda #$10
    sta a:CardSatAddressHi
    jsr vec_ex_satclr
    jsr player_fill_background
    bsr player_panel_sprites
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    st1 #$20
    st2 #$00
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    tia CardPlayerSpriteTiles,VdcDataLo,$06C0
    lda #$C1
    sta a:CardUserTimerVector
    lda #$4F
    sta a:CardUserTimerVector+1
    smb2 z:CardIrqFlags
    lda #$70
    sta a:TimerCounter
    lda #$01
    sta a:TimerControl
    stz a:IrqDisable
    jsr player_set_palette
    jsr CardVecExDspOn
    lda #$08
    sta a:CardUserVsyncVector
    lda #$50
    sta a:CardUserVsyncVector+1
    smb4 z:CardIrqFlags
    rts

; @card 04:546E player_clear_state
; WHAT IT DOES: Clears the player's zero page and work RAM.
; HOW: Zeroes spread by block moves: zero page $00-$92, and $3DBC for $20B bytes; CardCdNotReady cleared and
; the disc's tracks and length copied to CardPlayerDiscInfo.
; WAITS: no.
; Entry: A, X, Y (pushed by the block moves). Exit: all registers and flags kept.
player_clear_state:
    stz z:CardPlayerCommand
    tii ZeroPage,ZeroPage+CardPlayerCommandRun,$0092
    stz a:CardPlayerProgram
    tii CardPlayerProgram,CardPlayerProgram+1,$020A
    stz a:CardCdNotReady
    tii CardDiscFirstTrack,ZeroPage+CardPlayerDiscInfo,$0005
    rts

; @card 04:548C player_panel_sprites
; WHAT IT DOES: Puts a row of sprites across the screen from sprite $38.
; HOW: CardPlayerPanelSprite copied to CardSprite and put, its x moved on 16 until it is $C0.
; WAITS: no.
; Entry: A, X, Y. Exit: A $C0, Z 1, N 0, C 1; X kept, Y as ex_sprput leaves it.
player_panel_sprites:
    lda #$38
    sta a:CardSatFlag
    tii CardPlayerPanelSprite,CardSprite,$0008
player_panel_sprites_at0:
    jsr CardVecExSprPut
    lda a:CardSpriteX
    clc
    adc #$10
    sta a:CardSpriteX
    cmp #$C0
    bne player_panel_sprites_at0
    rts

; @card 04:54B1 player_cursor_first
; WHAT IT DOES: Puts the cursor's sprite where it starts.
; HOW: CardPlayerCursorSpriteFirst copied to CardSprite and put as sprite 0.
; WAITS: no.
; Entry: A, X, Y. Exit: as ex_sprput's.
player_cursor_first:
    tii CardPlayerCursorSpriteFirst,CardSprite,$0008
player_cursor_first_at0:
    stz a:CardSatFlag
    jsr CardVecExSprPut
    rts

; @card 04:54BF player_cursor_put
; WHAT IT DOES: Puts the cursor's sprite where it stands.
; HOW: CardPlayerCursorSprite copied to CardSprite, then as player_cursor_first.
; WAITS: no.
; Entry: A, X, Y. Exit: as ex_sprput's.
player_cursor_put:
    tii ZeroPage+CardPlayerCursorSprite,CardSprite,$0008
    bra player_cursor_first_at0

; @card 04:54D0 player_next_palette
; WHAT IT DOES: Goes to the next of the seven colour sets.
; HOW: CardPlayerPalette counted round 0 to 6, then player_set_palette.
; WAITS: no.
; Entry: nothing. Exit: as player_set_palette's.
player_next_palette:
    lda z:CardPlayerPalette
    inc a
    cmp #$07
    bne player_next_palette_at0
    cla
player_next_palette_at0:
    sta z:CardPlayerPalette
    bsr player_set_palette
    rts

; @card 04:54DD player_set_palette
; WHAT IT DOES: Asks for the colours of the set CardPlayerPalette numbers to be loaded.
; HOW: The background colours' address $9C1B plus $120 a set, nine sets of sixteen; the sprites' $A3FB, two;
; CardColorCommand 2 has the card's interrupt load them.
; WAITS: no.
; Entry: CardPlayerPalette. Exit: A 2, X 0 (the set counted down), N and Z from the last load; C, V from the
; additions when the set is not 0.
player_set_palette:
    lda #$1B
    sta a:CardColorBackground
    lda #$9C
    sta a:CardColorBackgroundHi
    lda #$FB
    sta a:CardColorSprites
    lda #$A3
    sta a:CardColorSpritesHi
    ldx z:CardPlayerPalette
    beq player_set_palette_at1
player_set_palette_at0:
    clc
    lda a:CardColorBackground
    adc #$20
    sta a:CardColorBackground
    lda a:CardColorBackgroundHi
    adc #$01
    sta a:CardColorBackgroundHi
    dex
    bne player_set_palette_at0
player_set_palette_at1:
    lda #$09
    sta a:CardColorBackgroundSets
    lda #$02
    sta a:CardColorSpritesSets
    sta a:CardColorCommand
    rts

; @card 04:5517 player_fill_background
; WHAT IT DOES: Fills the background's 4096 cells with the blank one.
; HOW: MAWR 0, then the word $8234 written 64 times 64.
; WAITS: no.
; Entry: nothing. Exit: A $82, X 0, Y 0, N 0, Z 1.
player_fill_background:
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    st1 #$00
    st2 #$00
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    ldy #$40
player_fill_background_at0:
    ldx #$40
player_fill_background_at1:
    lda #$34
    sta a:VdcDataLo
    lda #$82
    sta a:VdcDataHi
    dex
    bne player_fill_background_at1
    dey
    bne player_fill_background_at0
    rts

; @card 04:5554 player_copy_to_vram
; WHAT IT DOES: Copies $80 bytes from the address at _AX to VRAM at the address in _BX.
; HOW: A TIA to the VDC's data port and an RTS are built at CardPlayerCopyStub and called, with MAWR set and
; interrupts off.
; WAITS: no.
; Entry: _AX, _BX, A, X, Y (pushed by the block move). Exit: A 2, N 0, Z 0; X, Y, C, V kept; interrupts on.
player_copy_to_vram:
    lda #$E3
    sta a:CardPlayerCopyStub
    lda z:CardAl
    sta a:CardPlayerCopyStub+1
    lda z:CardAh
    sta a:CardPlayerCopyStub+2
    lda #$02
    sta a:CardPlayerCopyStub+3
    stz a:CardPlayerCopyStub+4
    lda #$80
    sta a:CardPlayerCopyStub+5
    stz a:CardPlayerCopyStub+6
    lda #$60
    sta a:CardPlayerCopyStub+7
    sei
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    lda z:CardBl
    sta a:VdcDataLo
    lda z:CardBh
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    jsr CardPlayerCopyStub
    cli
    rts

; @card 04:4F24 player_clear_program_display
; WHAT IT DOES: Paints every track's square plain and puts the track sprite away.
; HOW: After a vertical sync, player_widget_plain for widgets $25 to $3D, then player_track_sprite_off.
; WAITS: for the vertical sync.
; Entry: X, Y. Exit: as player_track_sprite_off's.
player_clear_program_display:
    jsr CardVecExVsync
    lda #$25
player_clear_program_display_at0:
    jsr player_widget_plain
    inc a
    cmp #$3E
    bcc player_clear_program_display_at0
    jsr player_track_sprite_off
    rts

; @card 04:4F45 player_mark_program
; WHAT IT DOES: Marks the squares of the tracks in the program from the place CardPlayerProgramAt to its last.
; HOW: Each entry's number made binary: below $1A its widget ($24 plus the number) is marked, else
; player_track_sprite shows it. The place goes up while it is not above CardPlayerProgramLast.
; WAITS: no.
; Entry: CardPlayerProgramAt. Exit: Y past the last place, N and Z and C from its compare with the last.
player_mark_program:
    ldy z:CardPlayerProgramAt
player_mark_program_at0:
    phy
    lda a:CardPlayerProgram,y
    jsr CardVecExBcdbin
    cmp #$1A
    bcc player_mark_program_at1
    bsr player_track_sprite
    bra player_mark_program_at2
player_mark_program_at1:
    clc
    adc #$24
    jsr player_widget_mark
player_mark_program_at2:
    ply
    iny
    cpy z:CardPlayerProgramLast
    bcc player_mark_program_at0
    beq player_mark_program_at0
    rts

; @card 04:4F65 player_mark_disc_tracks
; WHAT IT DOES: Marks the squares of the tracks that are to be played: from the current one to the last, or,
; while a span is repeated, within the span.
; HOW: The first widget past the end is $25 plus the last track (or CardPlayerRepeatTo with bit 1 of
; CardPlayerSpan set); widgets from $24 plus the current track (at least the span's first) are marked up to it,
; player_track_sprite taking over at widget $3E.
; WAITS: no.
; Entry: nothing. Exit: A the widget reached, N, Z, C from its last compare; at $3E as player_track_sprite
; leaves them.
player_mark_disc_tracks:
    lda a:CardDiscFirstTrack+1
    bbr1 CardPlayerSpan,player_mark_disc_tracks_at0
    lda z:CardPlayerRepeatTo
player_mark_disc_tracks_at0:
    jsr CardVecExBcdbin
    clc
    adc #$25
    sta z:CardPlayerScratch
    lda z:CardPlayerTrack
    bbr1 CardPlayerSpan,player_mark_disc_tracks_at1
    cmp z:CardPlayerRepeatFrom
    bcs player_mark_disc_tracks_at1
    lda z:CardPlayerRepeatFrom
player_mark_disc_tracks_at1:
    jsr CardVecExBcdbin
    clc
    adc #$24
player_mark_disc_tracks_at2:
    cmp #$3E
    bcs player_track_sprite
    jsr player_widget_mark
    inc a
    cmp z:CardPlayerScratch
    bcc player_mark_disc_tracks_at2
    rts

; @card 04:4F93 player_track_sprite
; WHAT IT DOES: Shows the sprite that marks a track past the squares.
; HOW: CardPlayerMarkSprite copied to CardSprite; from track $26 its attribute is $81; put as sprite $0A.
; WAITS: no.
; Entry: A, X, Y. Exit: as ex_sprput's.
player_track_sprite:
    tii CardPlayerMarkSprite,CardSprite,$0008
player_track_sprite_at0:
    lda z:CardPlayerTrack
    cmp #$26
    bcc player_track_sprite_at1
    lda #$81
    sta a:CardSpriteAttribute
player_track_sprite_at1:
    lda #$0A
    sta a:CardSatFlag
    jsr CardVecExSprPut
    rts

; @card 04:4FAE player_track_sprite_off
; WHAT IT DOES: Puts the track sprite away.
; HOW: Its y zeroed, then put as player_track_sprite puts it.
; WAITS: no.
; Entry: Y. Exit: as ex_sprput's.
player_track_sprite_off:
    stz a:CardSprite
    stz a:CardSpriteYHi
    bra player_track_sprite_at0

; @card 04:5151 player_draw_numbers
; WHAT IT DOES: Draws the track, index, minutes and seconds, and the clock's colon.
; HOW: Each two-digit field by player_draw_number, a number below $10 shown with a blank or small first
; digit (the minutes not while CardPlayerBlinkWidget is $22), each blinking on its bit of
; CardPlayerBlinkFields; the colon is sprite 9, its y zeroed while CardPlayerColonShown's bit 0 is clear.
; WAITS: no.
; Entry: the fields. Exit: as player_draw_number's after the seconds.
player_draw_numbers:
    stz z:CardPlayerDigitPattern
    lda z:CardPlayerBlinkFields
    and #$01
    sta z:CardPlayerBlinkThis
    ldx #$38
    ldy #$01
    lda z:CardPlayerShownTrack
    cmp #$10
    bcs player_draw_numbers_at0
    ora #$B0
player_draw_numbers_at0:
    bsr player_draw_number
    lda #$20
    sta z:CardPlayerDigitPattern
    lda z:CardPlayerBlinkFields
    and #$02
    sta z:CardPlayerBlinkThis
    ldx #$4C
    ldy #$03
    lda z:CardPlayerShownIndex
    cmp #$10
    bcs player_draw_numbers_at1
    ora #$A0
player_draw_numbers_at1:
    bsr player_draw_number
    lda #$09
    sta a:CardSatFlag
    tii CardPlayerColonSprite,CardSprite,$0008
    bbs0 CardPlayerColonShown,player_draw_numbers_at2
    stz a:CardSprite
    stz a:CardSpriteYHi
player_draw_numbers_at2:
    jsr CardVecExSprPut
    stz z:CardPlayerDigitPattern
    lda z:CardPlayerBlinkFields
    and #$04
    sta z:CardPlayerBlinkThis
    lda z:CardPlayerShownMinutes
    cmp #$10
    bcs player_draw_numbers_at3
    ldx z:CardPlayerBlinkWidget
    cpx #$22
    beq player_draw_numbers_at3
    ora #$B0
player_draw_numbers_at3:
    ldx #$6C
    ldy #$05
    bsr player_draw_number
    lda z:CardPlayerBlinkFields
    and #$08
    sta z:CardPlayerBlinkThis
    ldx #$80
    ldy #$07
    lda z:CardPlayerShownSeconds
    bsr player_draw_number
    rts

; @card 04:51CA player_draw_number
; WHAT IT DOES: Draws a two-digit packed decimal number as two sprites.
; HOW: The first sprite shows the high digit, the second the low one 8 pixels on, their patterns the digit times
; two with CardPlayerDigitPattern; while bits 0-3 of CardPlayerBlinkThis are set and the blink is on, both
; show the blank pattern.
; WAITS: no.
; Entry: A the number, X the x of the first digit, Y the sprite's number. Exit: as ex_sprput's after the second.
player_draw_number:
    pha
    tst #$0F,z:CardPlayerBlinkThis
    beq player_draw_number_at0
    bbr0 CardPlayerBlink,player_draw_number_at0
    lda #$16
    bra player_draw_number_at1
player_draw_number_at0:
    and #$F0
    lsr a
    lsr a
    lsr a
    ora z:CardPlayerDigitPattern
player_draw_number_at1:
    sta a:CardSpritePattern
    lda #$02
    sta a:CardSpritePatternHi
    lda #$90
    sta a:CardSprite
    stz a:CardSpriteYHi
    stx a:CardSpriteX
    stz a:CardSpriteXHi
    lda #$80
    sta a:CardSpriteAttribute
    stz a:CardSpriteAttributeHi
    sty a:CardSatFlag
    jsr CardVecExSprPut
    pla
    tst #$0F,z:CardPlayerBlinkThis
    beq player_draw_number_at2
    bbr0 CardPlayerBlink,player_draw_number_at2
    ldy a:CardSpritePattern
    cpy #$16
    beq player_draw_number_at3
player_draw_number_at2:
    and #$0F
    asl a
    ora z:CardPlayerDigitPattern
    sta a:CardSpritePattern
player_draw_number_at3:
    lda a:CardSpriteX
    clc
    adc #$08
    sta a:CardSpriteX
    jsr CardVecExSprPut
    rts

; @card 04:5227 player_blink_stop
; WHAT IT DOES: Stops the blinking widget, leaving it plain.
; HOW: CardPlayerBlinkWidget taken and zeroed, then that widget painted plain.
; WAITS: no.
; Entry: CardPlayerBlinkWidget. Exit: as player_widget_plain's.
player_blink_stop:
    lda z:CardPlayerBlinkWidget
    stz z:CardPlayerBlinkWidget
    bra player_blink_step_at0

; @card 04:522D player_blink_step
; WHAT IT DOES: Paints the blinking widget lit or plain, by the blink's phase.
; HOW: Nothing when there is none; bit 0 of CardPlayerBlink lights it.
; WAITS: no.
; Entry: nothing. Exit: A the widget (0 when none), N and Z from it; else as the paint leaves them.
player_blink_step:
    lda z:CardPlayerBlinkWidget
    beq player_blink_step_at2
    bbs0 CardPlayerBlink,player_blink_step_at1
player_blink_step_at0:
    jsr player_widget_plain
    rts
player_blink_step_at1:
    jsr player_widget_light
player_blink_step_at2:
    rts

; @card 04:523C player_end_program_flag
; WHAT IT DOES: Ends the blinking of widget 0 (the play button's), leaving it lit while playing.
; HOW: Nothing unless CardPlayerProgramShown's bit 0 is set; it is cleared, and widget 0 lit if
; CardPlayerPlaying's bit 0 is set, else plain.
; WAITS: no.
; Entry: nothing. Exit: kept when nothing is done; else A 0, and the paint's.
player_end_program_flag:
    bbr0 CardPlayerProgramShown,player_blink_program_flag_at2
    stz z:CardPlayerProgramShown
    lda #$00
    bbs0 CardPlayerPlaying,player_blink_program_flag_at0
    bra player_blink_program_flag_at1

; @card 04:5248 player_blink_program_flag
; WHAT IT DOES: While CardPlayerProgramShown's bit 0 is set, blinks widget 0, or widget 1 while paused.
; HOW: Widget CardPlayerPaused (0 or 1) is lit or plain by bit 0 of CardPlayerBlink.
; WAITS: no.
; Entry: nothing. Exit: kept when nothing is done; else A the widget, and the paint's.
player_blink_program_flag:
    bbr0 CardPlayerProgramShown,player_blink_program_flag_at2
    lda #$00
    clc
    adc z:CardPlayerPaused
    bbs0 CardPlayerBlink,player_blink_program_flag_at1
player_blink_program_flag_at0:
    jsr player_widget_light
    rts
player_blink_program_flag_at1:
    jsr player_widget_plain
player_blink_program_flag_at2:
    rts
