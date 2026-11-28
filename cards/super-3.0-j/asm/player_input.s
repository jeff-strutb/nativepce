; @card 04:4FC1 player_timer_irq
; WHAT IT DOES: The player's timer interrupt handler.
; HOW: A, X, Y pushed; the timer interrupt acknowledged and masked, interrupts let in, a tick marked owed and
; player_tick run; the mask lifted, the registers pulled, RTI.
; WAITS: no.
; Entry: interrupt, through CardUserTimerVector. Exit: RTI, every register as it was.
player_timer_irq:
    pha
    phx
    phy
    sta a:IrqStatus
    lda #$04
    sta a:IrqDisable
    cli
    lda #$01
    tsb z:CardPlayerTickOwed
    jsr player_tick
    stz a:IrqDisable
    ply
    plx
    pla
    rti

; @card 04:4FDB player_tick
; WHAT IT DOES: Counts a timer tick into halves and whole seconds.
; HOW: Only when a tick is owed (cleared here). At 30 ticks CardPlayerBlink goes up; at 60 it goes up again,
; with CardPlayerSeconds and CardPlayerFadeSeconds, the ticks restart, and while playing CardPlayerDigitTime
; counts down to 0. CardRndStir goes up every tick.
; WAITS: no.
; Entry: nothing. Exit: as the flags of its last step; A the ticks (or CardPlayerDigitTime).
player_tick:
    tst #$01,z:CardPlayerTickOwed
    beq player_tick_at2
    lda #$01
    trb z:CardPlayerTickOwed
    inc z:CardPlayerTicks
    lda z:CardPlayerTicks
    cmp #$1E
    bne player_tick_at0
    inc z:CardPlayerBlink
player_tick_at0:
    cmp #$3C
    bne player_tick_at1
    inc z:CardPlayerBlink
    inc z:CardPlayerSeconds
    inc a:CardPlayerFadeSeconds
    stz z:CardPlayerTicks
    bbr0 CardPlayerPlaying,player_tick_at1
    lda z:CardPlayerDigitTime
    beq player_tick_at1
    dec z:CardPlayerDigitTime
player_tick_at1:
    inc a:CardRndStir
player_tick_at2:
    rts

; @card 04:5008 player_vsync
; WHAT IT DOES: The player's vertical sync handler: the pad acted on and the screen's moving parts drawn.
; HOW: player_pad_repeat; then, unless the main code is writing VRAM, player_pad_act, the level meters, the
; numbers and the two blinks.
; WAITS: for the PCM latch, in the meters.
; Entry: through CardUserVsyncVector. Exit: as the last part leaves them.
player_vsync:
    jsr player_pad_repeat
    bbs0 CardPlayerVramBusy,player_vsync_at0
    jsr player_pad_act
    jsr player_level_meter
    jsr player_draw_numbers
    jsr player_blink_program_flag
    jsr player_blink_step
player_vsync_at0:
    rts

; @card 04:501E player_pad_act
; WHAT IT DOES: Acts on the pad's keys and puts the cursor's sprite.
; HOW: Unless the pad is off: I stores the cursor's button as the command and sets CardPlayerPressed; else II
; turns the number buttons on or off; else SELECT goes to the next colours; else a direction (left, down,
; right or up by bit, tried from bit 7) looks up the button it leads to in CardPlayerCursorMoves.
; WAITS: no.
; Entry: nothing. Exit: as the path taken leaves them.
player_pad_act:
    bbs0 CardPlayerPadOff,player_pad_act_at3
    lda a:CardPlayerPadKeys
    beq player_pad_act_at3
    tax
    and #$01
    beq player_pad_act_at0
    lda #$01
    sta a:CardPlayerPressed
    lda z:CardPlayerCursor
    sta z:CardPlayerCommand
    bra player_pad_act_at3
player_pad_act_at0:
    txa
    and #$02
    beq player_pad_act_at2
    lda z:CardPlayerNumberPad
    eor #$01
    sta z:CardPlayerNumberPad
    beq player_pad_act_at1
    jmp player_numbers_show
player_pad_act_at1:
    jmp player_numbers_hide
player_pad_act_at2:
    txa
    and #$04
    beq player_pad_act_at4
    jsr player_next_palette
player_pad_act_at3:
    jmp player_cursor_move_at0
player_pad_act_at4:
    txa
    and #$F0
    beq player_pad_act_at3
    sta z:CardPlayerDirection
    lda #$03
    bbs7 CardPlayerDirection,player_pad_act_at5
    lda #$02
    bbs6 CardPlayerDirection,player_pad_act_at5
    lda #$01
    bbs5 CardPlayerDirection,player_pad_act_at5
    bbr4 CardPlayerDirection,player_cursor_move_at0
    cla
player_pad_act_at5:
    sta z:CardPlayerDirection
    lda z:CardPlayerCursor
    asl a
    asl a
    clc
    adc z:CardPlayerDirection
    tay
    lda a:CardPlayerCursorMoves,y
    cmp #$FF
    beq player_cursor_move_at0

; @card 04:507F player_cursor_move
; WHAT IT DOES: Moves the cursor to button A.
; HOW: The button's widget loaded; the sprite's x is eight times the column plus the style's cursor column,
; from $20, its y the same of the row from $40; then the sprite put.
; WAITS: no.
; Entry: A the button. Exit: as player_cursor_put's.
player_cursor_move:
    sta z:CardPlayerCursor
    bsr player_widget_load
    stz z:CardPlayerCursorSprite+3
    stz z:CardPlayerCursorSprite+1
    lda z:CardPlayerWidgetCursorX
    clc
    adc z:CardPlayerWidgetColumn
    asl a
    asl a
    asl a
    clc
    adc #$20
    sta z:CardPlayerCursorSprite+2
    lda z:CardPlayerWidgetCursorY
    clc
    adc z:CardPlayerWidgetRow
    asl a
    asl a
    asl a
    clc
    adc #$40
    sta z:CardPlayerCursorSprite
    bcc player_cursor_move_at0
    lda #$01
    sta z:CardPlayerCursorSprite+1
player_cursor_move_at0:
    jsr player_cursor_put
    rts

; @card 04:525B player_numbers_show
; WHAT IT DOES: Shows the number buttons and puts the cursor on them.
; HOW: Their three sprites copied into the sprite table in VRAM, CardPlayerNumberPad's bit 0 set, the cursor's
; button kept, and the cursor moved to button $17.
; WAITS: no.
; Entry: A, X, Y (pushed by the block move). Exit: as player_cursor_move's.
player_numbers_show:
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    st1 #$D4
    st2 #$10
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    tia CardPlayerNumberPadSprites,VdcDataLo,$0018
    smb0 z:CardPlayerNumberPad
    lda z:CardPlayerCursor
    sta z:CardPlayerPadReturn
    lda #$17
    jmp player_cursor_move

; @card 04:5297 player_numbers_hide
; WHAT IT DOES: Puts the number buttons away and the cursor back where it was.
; HOW: Their twelve words of the sprite table zeroed, CardPlayerNumberPad cleared, the cursor moved to the
; button kept.
; WAITS: no.
; Entry: nothing. Exit: as player_cursor_move's.
player_numbers_hide:
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    st1 #$D4
    st2 #$10
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    ldx #$0C
player_numbers_hide_at0:
    st1 #$00
    st2 #$00
    dex
    bne player_numbers_hide_at0
    stz z:CardPlayerNumberPad
    lda z:CardPlayerPadReturn
    sta z:CardPlayerCursor
    jmp player_cursor_move

; @card 04:553E player_wait_press
; WHAT IT DOES: Waits until a button of pad 1 is newly pressed, or A seconds have gone.
; HOW: The pressed byte and CardPlayerSeconds cleared; both polled.
; WAITS: up to A seconds, on the interrupts.
; Entry: A the seconds. Exit: X the buttons and N, Z from it when pressed; else C 0 and the compare's N, Z.
player_wait_press:
    stz a:CardPadPressed
    stz z:CardPlayerSeconds
player_wait_press_at0:
    ldx a:CardPadPressed
    bne player_wait_press_at1
    cmp z:CardPlayerSeconds
    bcs player_wait_press_at0
player_wait_press_at1:
    rts

; @card 04:554D player_wait_frames
; WHAT IT DOES: Waits Y frames.
; HOW: ex_vsync Y times.
; WAITS: for Y vertical syncs.
; Entry: Y (0 means 256). Exit: Y 0, Z 1, N 0; the rest as ex_vsync leaves them.
player_wait_frames:
    jsr CardVecExVsync
    dey
    bne player_wait_frames
    rts

; @card 04:5596 player_pad_repeat
; WHAT IT DOES: Makes each pad's keys repeat while held.
; HOW: Per pad, the buttons now held go to CardPlayerPadKeys. Nothing held: the wait cleared. First held: the
; keys stand and the wait is 28. Waiting: the keys are cleared until the wait runs out, then they stand
; again and the wait is 4.
; WAITS: no.
; Entry: nothing. Exit: X 5, C 1, Z 1, N 0; A the last value loaded.
player_pad_repeat:
    clx
player_pad_repeat_at0:
    lda a:CardPadNow,x
    sta a:CardPlayerPadKeys,x
    bne player_pad_repeat_at1
    stz a:CardPlayerPadWait,x
    bra player_pad_repeat_at3
player_pad_repeat_at1:
    lda a:CardPlayerPadWait,x
    bne player_pad_repeat_at2
    lda #$1C
    sta a:CardPlayerPadWait,x
    bra player_pad_repeat_at5
player_pad_repeat_at2:
    dec a:CardPlayerPadWait,x
    beq player_pad_repeat_at4
player_pad_repeat_at3:
    stz a:CardPlayerPadKeys,x
    bra player_pad_repeat_at5
player_pad_repeat_at4:
    lda #$04
    sta a:CardPlayerPadWait,x
player_pad_repeat_at5:
    inx
    cpx #$05
    bcc player_pad_repeat_at0
    rts
