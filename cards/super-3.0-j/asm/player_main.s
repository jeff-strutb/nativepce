; @card 04:4000 player_main
; WHAT IT DOES: The CD player's start: its state cleared and its screen set up, then the main loop.
; HOW: player_clear_state and player_screen_init, then player_main_resume.
; WAITS: does not return.
; Entry: nothing the player reads. A, X and Y go only onto the stack, pushed by the block moves and pulled back,
; so they are not carried (a stack byte nothing reads is not game state, Jeff 2026-11-28): the C starts from 0.
; Exit: does not return.
player_main:
    jsr player_clear_state
    jsr player_screen_init

; @card 04:4006 player_main_resume
; WHAT IT DOES: Sets the panel up for the disc and runs the player's main loop for ever.
; HOW: The widget's place $0E, $0F, the first style and the cursor's sprite copied in, the cursor put, the program
; emptied and the table of contents read, a seek of one second and time mode 1 set, no command. The first track's
; times and squares; the last track's number with the disc time's seconds 2 shown by player_command_time_mode, four
; seconds or a press waited, then the first track's. The loop: a drive to be reset is reset; a disc gone or changed
; gives command 7 and puts the cursor on its button. Else, stopped or paused, the time (the time mode's lamp put
; out in a program, when it is not); playing, the lamp put back, the clock brought up to date, and with a fade the
; fade's step, else the end of the track, the intro scan's end and the span's end checked. Then the command run.
; WAITS: for ever.
; Entry: X, Y; and from player_leave_for_disc with the stack emptied. Exit: does not return.
player_main_resume:
    lda #$0E
    sta z:CardPlayerWidgetColumn
    lda #$0F
    sta z:CardPlayerWidgetRow
    tii CardPlayerStyleFirst,ZeroPage+CardPlayerWidgetWidth,$0006
    tii CardPlayerCursorSpriteFirst,ZeroPage+CardPlayerCursorSprite,$0008
    jsr player_cursor_first
    jsr player_program_reload
    smb0 z:CardPlayerSeekSeconds
    smb1 z:CardPlayerTimeMode
    lda #$FF
    sta z:CardPlayerCommand
    lda a:CardDiscFirstTrack
    sta z:CardPlayerTrack
    jsr player_track_start_times
    jsr player_show_track_marks
    lda a:CardDiscFirstTrack+1
    sta z:CardPlayerTrack
    lda #$02
    sta z:CardPlayerSubqDiscTime+1
    jsr player_command_time_mode
    lda #$04
    jsr player_wait_press
    lda a:CardDiscFirstTrack
    sta z:CardPlayerTrack
    jsr player_command_time_mode
player_main_resume_at0:
    bbr1 CardPlayerDriveFlags,player_main_resume_at1
    jsr player_reset_drive
    bra player_main_resume_at2
player_main_resume_at1:
    bbr0 CardPlayerDriveFlags,player_main_resume_at2
    lda #$07
    sta z:CardPlayerCommand
    jsr player_cursor_move
    bra player_main_resume_at7
player_main_resume_at2:
    bbs0 CardPlayerPlaying,player_main_resume_at4
    bbs0 CardPlayerPaused,player_main_resume_at3
    bbr0 CardPlayerProgramMode,player_main_resume_at3
    bbs0 CardPlayerTimeModeOff,player_main_resume_at3
    jsr player_hide_time_mode
player_main_resume_at3:
    jsr player_show_time
    bra player_main_resume_at7
player_main_resume_at4:
    bbr0 CardPlayerTimeModeOff,player_main_resume_at5
    jsr player_show_time_mode
player_main_resume_at5:
    jsr player_update_time
    bbr0 CardPlayerFading,player_main_resume_at6
    jsr player_fade_step
    bra player_main_resume_at0
player_main_resume_at6:
    bsr player_check_play_end
    bsr player_check_intro_end
    jsr player_check_span_end
player_main_resume_at7:
    bsr player_run_command
    bra player_main_resume_at0

; @card 04:4092 player_check_play_end
; WHAT IT DOES: Goes on to the next track when the drive has stopped playing by itself.
; HOW: Playing and not paused, with a status from cd_subq other than 0 and no span repeated: player_skip_forward.
; WAITS: through player_skip_forward.
; Entry: X, Y. Exit: as the path taken leaves them.
player_check_play_end:
    bbr0 CardPlayerPlaying,player_check_play_end_at0
    bbs0 CardPlayerPaused,player_check_play_end_at0
    lda z:CardPlayerSubqStatus
    beq player_check_play_end_at0
    bbs1 CardPlayerSpan,player_check_play_end_at0
    jsr player_skip_forward
player_check_play_end_at0:
    rts

; @card 04:40A3 player_check_intro_end
; WHAT IT DOES: In an intro scan, goes on to the next track once the scan's seconds of this one have played.
; HOW: With bit 0 of CardPlayerIntroScan: the time within the track at a minute or more, or its seconds above
; CardPlayerIntroSeconds, or equal with the frames at $74 or more: player_skip_forward.
; WAITS: through player_skip_forward.
; Entry: X, Y. Exit: as the path taken leaves them.
player_check_intro_end:
    bbr0 CardPlayerIntroScan,player_check_intro_end_at1
    lda z:CardPlayerSubqTrackTime
    bne player_check_intro_end_at0
    lda z:CardPlayerSubqTrackTime+1
    cmp z:CardPlayerIntroSeconds
    bcc player_check_intro_end_at1
    bne player_check_intro_end_at0
    lda z:CardPlayerSubqTrackTime+2
    cmp #$74
    bcc player_check_intro_end_at1
player_check_intro_end_at0:
    jsr player_skip_forward
player_check_intro_end_at1:
    rts

; @card 04:40BC player_run_command
; WHAT IT DOES: Runs the command waiting in CardPlayerCommand, if any.
; HOW: $FF is none. Else it is kept at CardPlayerCommandRun; $12 and up go to player_command_digit, the others
; through CardPlayerCommands with X the command doubled, then CardPlayerDigitTime is cleared. Unless a new
; command came while it ran, CardPlayerCommand becomes $FF.
; WAITS: as the command run.
; Entry: X, Y. Exit: A the command left waiting; X, Y as the command leaves them.
player_run_command:
    lda z:CardPlayerCommand
    cmp #$FF
    beq player_run_command_at3
    sta z:CardPlayerCommandRun
    cmp #$12
    bcc player_run_command_at0
    jsr player_command_digit
    bra player_run_command_at1
player_run_command_at0:
    asl a
    tax
    jsr player_run_command_at4
    stz z:CardPlayerDigitTime
player_run_command_at1:
    lda z:CardPlayerCommand
    cmp z:CardPlayerCommandRun
    bne player_run_command_at2
    lda #$FF
player_run_command_at2:
    sta z:CardPlayerCommand
player_run_command_at3:
    rts
player_run_command_at4:
    jmp (CardPlayerCommands,x)
