; @card 00:E6CF run_bank2_tasks
; WHAT IT DOES: Steps the card's PSG BIOS player in bank 2: the sub track (psg_sub_step) when CardPsgMode is not 0, the main track
; (psg_main_step) unless it is 1; a track whose step answers 0 (no channel playing) is marked idle in CardPsgStatus (bit 6 the sub
; track, bit 7 the main). Then, unless the driver is stepped by the vertical sync (CardPsgState's bit 0), the timer is loaded from
; CardPsgTempo once (its bit 7 marks it written), and the PSG's channel select put back from CardPsgSelect.
; HOW: MPR4, MPR5 and MPR6 kept on the stack; MPR4 and MPR5 set from CardPsgBanks, MPR6 to bank 2; the steps called; the MPRs
; pulled back.
; WAITS: no.
; Entry: nothing. Exit: A CardPsgSelect's byte, N and Z from it, C 1; X, Y and V as the last step left them.
run_bank2_tasks:
    tma #$10
    pha
    tma #$20
    pha
    tma #$40
    pha
    lda a:CardPsgBanks
    tam #$10
    lda a:CardPsgBanks+1
    tam #$20
    lda #$02
    tam #$40
    lda a:CardPsgMode
    beq run_bank2_tasks_at0
    jsr psg_sub_step
    cmp #$00
    bne run_bank2_tasks_at0
    lda a:CardPsgStatus
    ora #$40
    sta a:CardPsgStatus
run_bank2_tasks_at0:
    lda a:CardPsgMode
    cmp #$01
    beq run_bank2_tasks_at1
    jsr psg_main_step
    cmp #$00
    bne run_bank2_tasks_at1
    lda a:CardPsgStatus
    ora #$80
    sta a:CardPsgStatus
run_bank2_tasks_at1:
    lda z:CardPsgState
    and #$01
    bne run_bank2_tasks_at2
    lda a:CardPsgTempo
    bmi run_bank2_tasks_at2
    sta a:TimerCounter
    ora #$80
    sta a:CardPsgTempo
run_bank2_tasks_at2:
    pla
    tam #$40
    pla
    tam #$20
    pla
    tam #$10
    lda a:CardPsgSelect
    sta a:PsgSelect
    rts
