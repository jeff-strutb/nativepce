; @card 04:47C2 player_command_span
; WHAT IT DOES: The span button: marks the start, then the end, then drops the span.
; HOW: Refused with a program or a shuffle. Stopped, only a complete span is dropped. Playing or paused,
; CardPlayerSpan goes up and wraps at 3 and the button is painted to match: 1 marks the current track and the
; drive's position as the start, turning repeat and the intro scan off; 2 marks the end; 0 clears.
; WAITS: for frames and the drive.
; Entry: X, Y. Exit: as the path taken leaves them.
player_command_span:
    lda z:CardPlayerProgramMode
    ora z:CardPlayerShuffle
    bne player_span_off_at1
    jsr player_busy_or_paused
    bne player_command_span_at0
    bbs1 CardPlayerSpan,player_clear_span
    bra player_span_off_at1
player_command_span_at0:
    lda z:CardPlayerSpan
    inc a
    cmp #$03
    bmi player_span_off_at0

; @card 04:47D9 player_span_off
; WHAT IT DOES: Sets the span button back to off.
; HOW: CardPlayerSpan 0, the button painted, then player_clear_span.
; WAITS: for frames and the drive.
; Entry: X, Y. Exit: as player_clear_span's.
player_span_off:
    cla
player_span_off_at0:
    sta z:CardPlayerSpan
    tax
    lda #$0F
    jsr player_widget_paint_index
    ldx z:CardPlayerTrack
    lda z:CardPlayerSpan
    beq player_clear_span
    cmp #$01
    bne player_span_off_at2
    stx z:CardPlayerRepeatFrom
    stz z:CardPlayerRepeat
    lda #$0E
    jsr player_widget_plain
    stz z:CardPlayerIntroScan
    lda #$0D
    jsr player_widget_plain
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerSpanFrom,$0003
    ldy #$0A
    jsr player_wait_frames
player_span_off_at1:
    rts
player_span_off_at2:
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerSpanTo,$0003
    stx z:CardPlayerRepeatTo
    cpx z:CardPlayerRepeatFrom
    bcs player_span_off_at3
    lda z:CardPlayerRepeatFrom
    sta z:CardPlayerRepeatTo
    stx z:CardPlayerRepeatFrom
    bra player_span_off_at4
player_span_off_at3:
    tii ZeroPage+CardPlayerSpanTo,ZeroPage+CardPlayerTimeFrom,$0003
    tii ZeroPage+CardPlayerSpanFrom,ZeroPage+CardPlayerTimeResult,$0003
    jsr player_msf_subtract
    bcc player_span_off_at5
player_span_off_at4:
    tii ZeroPage+CardPlayerSpanFrom,ZeroPage+CardPlayerTimeResult,$0003
    tii ZeroPage+CardPlayerSpanTo,ZeroPage+CardPlayerSpanFrom,$0003
    tii ZeroPage+CardPlayerTimeResult,ZeroPage+CardPlayerSpanTo,$0003
player_span_off_at5:
    jsr player_show_track_marks
    bbs0 CardPlayerPaused,player_span_off_at1
    jmp player_restart_span

; @card 04:484F player_clear_span
; WHAT IT DOES: Forgets the span and lets the play go on.
; HOW: The button painted plain and both times zeroed. Playing: the play resumed and the squares redrawn.
; Else, with a complete span and not paused, back to the disc's first track; then the squares redrawn.
; CardPlayerSpan is cleared.
; WAITS: through the drive.
; Entry: nothing. Exit: as player_show_track_marks's.
player_clear_span:
    lda #$0F
    jsr player_widget_plain
    stz z:CardPlayerSpanFrom
    tii ZeroPage+CardPlayerSpanFrom,ZeroPage+CardPlayerSpanFrom+1,$0005
    bbr0 CardPlayerPlaying,player_clear_span_at0
    stz z:CardPlayerSpan
    jsr player_resume_play
    jsr player_show_track_marks
    rts
player_clear_span_at0:
    lda z:CardPlayerPaused
    bne player_clear_span_at1
    bbr1 CardPlayerSpan,player_clear_span_at1
    stz z:CardPlayerSpan
    jsr player_stop_at_disc_start
player_clear_span_at1:
    stz z:CardPlayerSpan
    jsr player_show_track_marks
    rts

; @card 04:487B player_check_span_end
; WHAT IT DOES: Goes back to the span's start when the play has left the span.
; HOW: Only with a complete span: the drive's position less the start, then the end less the position; either
; below zero goes to player_restart_span.
; WAITS: as player_restart_span.
; Entry: A, X, Y (pushed). Exit: as the path taken leaves them.
player_check_span_end:
    bbs1 CardPlayerSpan,player_check_span_end_at0
    rts
player_check_span_end_at0:
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerTimeFrom,$0003
    tii ZeroPage+CardPlayerSpanFrom,ZeroPage+CardPlayerTimeResult,$0003
    jsr player_msf_subtract
    bcs player_restart_span
    tii ZeroPage+CardPlayerSpanTo,ZeroPage+CardPlayerTimeFrom,$0003
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerTimeResult,$0003
    jsr player_msf_subtract
    bcc player_restart_span_at2

; @card 04:48A5 player_restart_span
; WHAT IT DOES: Plays the span again from its start.
; HOW: The seconds cleared, the play marked off and the drive sent to the start. With auto pause on, the
; start's track is shown and blinked for four seconds. Then the play is resumed, and after 15 frames marked.
; WAITS: through the drive, for frames, and with auto pause four seconds.
; Entry: X, Y. Exit: as player_wait_frames's.
player_restart_span:
    jsr player_clear_seconds
    stz z:CardPlayerPlaying
    bsr player_seek_span_from
    bbr0 CardPlayerAutoPause,player_restart_span_at1
    lda z:CardPlayerRepeatFrom
    sta z:CardPlayerTrack
    jsr player_update_time
    jsr player_show_track_marks
    smb0 z:CardPlayerBlinkFields
player_restart_span_at0:
    lda z:CardPlayerSeconds
    cmp #$04
    bmi player_restart_span_at0
    stz z:CardPlayerBlinkFields
player_restart_span_at1:
    jsr player_resume_play
    ldy #$0F
    jsr player_wait_frames
    smb0 z:CardPlayerPlaying
player_restart_span_at2:
    rts
