; @card 17:4000 cdg_start
; WHAT IT DOES: Starts the CD+G player: the CPU, the RAM, the video and the interrupts, then the main loop.
; HOW: SEI, CSH, CLD, I/O at MPR0 and work RAM at MPR1, the stack from $FF; cdg_clear_ram, cdg_setup and a JMP to
; cdg_main_loop.
; WAITS: as cdg_main_loop.
; Entry: nothing (the reset's $E133 has mapped banks $17-$1B at $4000; cdg_item_disc jumps here again). Exit: does
; not return.
cdg_start:
    sei
    csh
    cld
    lda #$FF
    tam #$01
    lda #$F8
    tam #$02
    ldx #$FF
    txs
    bsr cdg_clear_ram
    bsr cdg_setup
    jmp cdg_main_loop

; @card 17:4015 cdg_clear_ram
; WHAT IT DOES: Clears the zero page up to $20EB and the RAM from $22D0 to $3FFF.
; HOW: The return address pulled into X and Y; a zero stored at each start and spread up by a TII; the return
; address pushed again. The TIIs' pushes of Y, A and X lie below the stack pointer and are not read: not carried.
; WAITS: no.
; Entry: nothing. Exit: the return address as it was, X its low byte and Y its high byte; A as on entry.
cdg_clear_ram:
    plx
    ply
    stz z:<ZeroPage
    tii ZeroPage,ZeroPage+1,$00EB
    stz a:CardRamStart+$D0
    tii CardRamStart+$D0,CardRamStart+$D1,$1D2F
    phy
    phx
    rts

; @card 17:402D cdg_set_vectors
; WHAT IT DOES: Makes the program's own handlers the IRQ1 (VDC) and IRQ2 (CD) interrupts' handlers.
; HOW: cdg_vdc_irq ($4202) at $2202 and cdg_cd_irq ($54D8) at $2200, low bytes first; bits 0 and 1 of CardIrqFlags
; set, so that the card's handlers jump to them.
; WAITS: no.
; Entry: nothing. Exit: A CardIrqFlags.
cdg_set_vectors:
    lda #$02
    sta a:CardIrqVectors+2
    lda #$42
    sta a:CardIrqVectors+3
    lda #$D8
    sta a:CardIrqVectors
    lda #$54
    sta a:CardIrqVectors+1
    lda z:CardIrqFlags
    ora #$03
    sta z:CardIrqFlags
    rts

; @card 17:4048 cdg_setup
; WHAT IT DOES: Sets the video up, the interrupts on and the screen's size.
; HOW: From CardCdgVdcSetup, through CardCdgVdcList: the VCE's control byte, then each VDC register (kept in
; CardVdcReg as it is chosen) and its two bytes, to $FF. The sprite table at VRAM $0F00, the VDC control 0, no
; interrupt masked, the timer off; cdg_set_vectors, ex_dspoff, cdg_subcode_stop, ex_irqon, CLI, cdg_scroll_home and
; ex_scrsiz 1.
; WAITS: no.
; Entry: nothing. Exit: as ex_scrsiz.
cdg_setup:
    lda #$A0
    sta z:CardCdgVdcList
    lda #$40
    sta z:CardCdgVdcListHi
    cly
    lda (CardCdgVdcList),y
    sta a:VceControl
    iny
cdg_setup_at0:
    lda (CardCdgVdcList),y
    cmp #$FF
    beq cdg_setup_at1
    iny
    sta z:CardVdcReg
    sta a:VdcAddress
    lda (CardCdgVdcList),y
    iny
    sta a:VdcDataLo
    lda (CardCdgVdcList),y
    iny
    sta a:VdcDataHi
    bra cdg_setup_at0
cdg_setup_at1:
    lda #$00
    sta a:CardSatAddress
    lda #$0F
    sta a:CardSatAddressHi
    lda #$00
    sta z:CardVdcCrHi
    lda #$00
    sta z:CardVdcCrLo
    stz a:IrqDisable
    lda #$00
    sta a:TimerControl
    bsr cdg_set_vectors
    jsr ex_dspoff
    jsr cdg_subcode_stop
    jsr ex_irqon
    cli
    jsr cdg_scroll_home
    lda #$01
    jsr ex_scrsiz
    rts

; @card 17:40C0 cdg_scroll_home
; WHAT IT DOES: Puts the picture's scroll back where it starts.
; HOW: CardScrollX and CardScrollY $000C; CardCdgOffsetX and CardCdgOffsetY 0.
; WAITS: no.
; Entry: nothing. Exit: A $0C.
cdg_scroll_home:
    lda #$0C
    sta a:CardScrollX
    stz a:CardScrollXHi
    sta a:CardScrollY
    stz a:CardScrollYHi
    stz z:CardCdgOffsetX
    stz z:CardCdgOffsetY
    rts

; @card 17:40D3 cdg_make_map
; WHAT IT DOES: Writes the background map: 28 rows of 39 tiles, numbered on from $3E0, each row filled out to 64
; words with zeros.
; HOW: The VRAM write address 0 (chosen with ST0 after CardVdcReg), then for each row the 39 words of
; CardCdgTileNumber, which counts up, and 25 zero words with ST1 and ST2.
; WAITS: no.
; Entry: nothing. Exit: X 0, Y 0, Z 1.
cdg_make_map:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    st1 #$00
    st2 #$00
    lda #$E0
    sta z:CardCdgTileNumber
    lda #$03
    sta z:CardCdgTileNumberHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    ldx #$1C
cdg_make_map_at0:
    ldy #$27
cdg_make_map_at1:
    lda z:CardCdgTileNumber
    sta a:VdcDataLo
    lda z:CardCdgTileNumberHi
    sta a:VdcDataHi
    inc z:CardCdgTileNumber
    bne cdg_make_map_at2
    inc z:CardCdgTileNumberHi
cdg_make_map_at2:
    dey
    bne cdg_make_map_at1
    ldy #$19
cdg_make_map_at3:
    st1 #$00
    st2 #$00
    dey
    bne cdg_make_map_at3
    dex
    bne cdg_make_map_at0
    rts

; @card 17:410F cdg_wait_frame
; WHAT IT DOES: Waits for the next vertical blank.
; HOW: Until CardFrameTick, which cdg_vdc_irq counts, is no longer what it was.
; WAITS: yes, for the VDC's interrupt.
; Entry: nothing. Exit: A CardFrameTick as it was, Z 0.
cdg_wait_frame:
    lda a:CardFrameTick
cdg_wait_frame_at0:
    cmp a:CardFrameTick
    beq cdg_wait_frame_at0
    rts

; @card 17:4118 cdg_main_loop
; WHAT IT DOES: Sets the screen and the menu up, then decodes the subcode and runs the menu for good.
; HOW: cdg_load_sprites, cdg_make_map, cdg_fill_screen 0, ex_dspon, cdg_menu_start, cdg_make_map and
; cdg_fill_screen 0 again, cdg_subcode_stop, cdg_subcode_start and cdg_ring_reset; then cdg_decode_pack and
; cdg_frame, over and over.
; WAITS: yes, on the drive and the user, in what it calls.
; Entry: nothing. Exit: does not return.
cdg_main_loop:
    bsr cdg_load_sprites
    jsr cdg_make_map
    cla
    jsr cdg_fill_screen
    jsr ex_dspon
    jsr cdg_menu_start
    jsr cdg_make_map
    cla
    jsr cdg_fill_screen
    jsr cdg_subcode_stop
    jsr cdg_subcode_start
    jsr cdg_ring_reset
cdg_main_loop_at0:
    jsr cdg_decode_pack
    jsr cdg_frame
    bra cdg_main_loop_at0

; @card 17:413F cdg_load_sprites
; WHAT IT DOES: Loads the sprites' patterns into VRAM, then the colours.
; HOW: Bank 7 at MPR5; the VRAM write address $1000 (chosen through CardVdcReg with ST0) and a TIA of $1400 bytes
; from CardCdgSpriteTiles to the VDC's data port; then cdg_set_colors, which it runs into. The TIA's pushes of Y, A
; and X are not read: not carried.
; WAITS: no.
; Entry: nothing. Exit: as cdg_set_colors.
cdg_load_sprites:
    lda #$07
    tam #$20
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda #$00
    sta a:VdcDataLo
    lda #$10
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    tia CardCdgSpriteTiles,VdcDataLo,$1400

; @card 17:4160 cdg_set_colors
; WHAT IT DOES: Sets every background colour to $002, and the first four sprite palettes.
; HOW: The VCE's address 0 and 256 colours of $0002; then the address $100 and a TIA of $80 bytes from
; CardCdgSpriteColors to the VCE's data port. The TIA's pushes are not read: not carried.
; WAITS: no.
; Entry: nothing. Exit: A 1, X 0.
cdg_set_colors:
    stz a:VceAddressLo
    stz a:VceAddressHi
    clx
    lda #$02
cdg_set_colors_at0:
    sta a:VceDataLo
    stz a:VceDataHi
    dex
    bne cdg_set_colors_at0
    stz a:VceAddressLo
    lda #$01
    sta a:VceAddressHi
    tia CardCdgSpriteColors,VceDataLo,$0080
    rts
