; @card 17:4202 cdg_vdc_irq
; WHAT IT DOES: The program's VDC interrupt handler: at each vertical blank, the scroll, the colours and the pad,
; and the frame counted.
; HOW: A, X and Y pushed; the VDC's status read into CardVdcStatus, interrupts let in. At the vertical blank: the
; control register's low byte from CardVdcCrLo; BYR CardScrollY plus CardCdgOffsetY plus 256, BXR CardScrollX plus
; CardCdgOffsetX (each chosen with ST0, CardVdcReg left alone); cdg_colors_out, ex_joysns and cdg_pad_repeat; the
; status read until the VDC is not busy; CardFrameTick counted and CardCdgFrame set. Then the register CardVdcReg
; names chosen again, the registers pulled, RTI.
; WAITS: for the VDC to finish what it is busy with.
; Entry: interrupt, through $2202. Exit: RTI, every register as it was.
cdg_vdc_irq:
    pha
    phx
    phy
    lda a:VdcAddress
    cli
    sta z:CardVdcStatus
    and #$20
    beq cdg_vdc_irq_at1
    st0 #$05
    lda z:CardVdcCrLo
    sta a:VdcDataLo
    st0 #$08
    lda a:CardScrollY
    clc
    adc z:CardCdgOffsetY
    sta a:VdcDataLo
    lda a:CardScrollYHi
    adc #$01
    sta a:VdcDataHi
    st0 #$07
    lda a:CardScrollX
    clc
    adc z:CardCdgOffsetX
    sta a:VdcDataLo
    lda a:CardScrollXHi
    adc #$00
    sta a:VdcDataHi
    jsr cdg_colors_out
    jsr ex_joysns
    jsr cdg_pad_repeat
    lda a:VdcAddress
cdg_vdc_irq_at0:
    lda a:VdcAddress
    and #$40
    bne cdg_vdc_irq_at0
    inc a:CardFrameTick
    lda #$01
    sta z:CardCdgFrame
cdg_vdc_irq_at1:
    lda z:CardVdcReg
    sta a:VdcAddress
    ply
    plx
    pla
    rti

; @card 17:425F cdg_colors_out
; WHAT IT DOES: Writes the picture's colours and the border's to the VCE, when they are owed.
; HOW: Only when CardCdgColorsOwed is set: the VCE's address 0 and the 16 colours of CardCdgPalette; the address
; $100, the border, and the colour CardCdgBorderColor names (its offset doubled, as zp,X, wrapping in the page);
; CardCdgColorsOwed cleared.
; WAITS: no.
; Entry: nothing. Exit: as its last load or the test.
cdg_colors_out:
    lda z:CardCdgColorsOwed
    beq cdg_colors_out_at1
    lda #$00
    sta a:VceAddressLo
    lda #$00
    sta a:VceAddressHi
    clx
cdg_colors_out_at0:
    lda z:CardCdgPalette,x
    sta a:VceDataLo
    inx
    lda z:CardCdgPalette,x
    sta a:VceDataHi
    inx
    cpx #$20
    bcc cdg_colors_out_at0
    lda #$00
    sta a:VceAddressLo
    lda #$01
    sta a:VceAddressHi
    lda z:CardCdgBorderColor
    asl a
    tax
    lda z:CardCdgPalette,x
    sta a:VceDataLo
    lda z:CardCdgPalette+1,x
    sta a:VceDataHi
    stz z:CardCdgColorsOwed
cdg_colors_out_at1:
    rts

; @card 17:4299 cdg_pad_repeat
; WHAT IT DOES: Makes the first pad's buttons repeat while held.
; HOW: The buttons now held go to CardPlayerPadKeys. Nothing held: the wait and the keys cleared. First held: the
; keys stand and the wait is 28. Waiting: the keys are cleared until the wait runs out, then they stand again and
; the wait is 4. (Bank 4's player_pad_repeat does the same for five pads.)
; WAITS: no.
; Entry: nothing. Exit: as the path's last load.
cdg_pad_repeat:
    lda a:CardPadNow
    sta a:CardPlayerPadKeys
    bne cdg_pad_repeat_at0
    stz a:CardPlayerPadWait
    bra cdg_pad_repeat_at2
cdg_pad_repeat_at0:
    lda a:CardPlayerPadWait
    bne cdg_pad_repeat_at1
    lda #$1C
    sta a:CardPlayerPadWait
    bra cdg_pad_repeat_at4
cdg_pad_repeat_at1:
    dec a:CardPlayerPadWait
    beq cdg_pad_repeat_at3
cdg_pad_repeat_at2:
    stz a:CardPlayerPadKeys
    bra cdg_pad_repeat_at4
cdg_pad_repeat_at3:
    lda #$04
    sta a:CardPlayerPadWait
cdg_pad_repeat_at4:
    rts
