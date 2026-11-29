; @card 04:4301 player_command_pause
; WHAT IT DOES: The pause button: pauses the play, or sends the drive to the chosen track and waits there.
; HOW: Already paused does nothing, unless the program list is shown. The end of program flag put right and the
; pause marked and lit. A program made but not started: the time mode's lamp shown, the program begun at its
; current place. Stopped: in a shuffle a track is drawn and player_skip_to goes to it; else the shown track.
; Playing: typed digits outside a program play are the track; else the seconds kept for the pause, cd_pause,
; and the play marked off. A track is made current and shown, the drive sent to it, the clock and squares
; brought up to date, and the play marked off.
; WAITS: through the drive.
; Entry: X, Y. Exit: as the path taken leaves them.
player_command_pause:
    bbs0 CardPlayerProgramShown,player_command_pause_at0
    bbs0 CardPlayerPaused,player_command_pause_at3
player_command_pause_at0:
    jsr player_end_program_flag
    bsr player_set_paused
    bbs0 CardPlayerProgramMode,player_command_pause_at4
    bbr0 CardPlayerPlaying,player_command_pause_at5
    bbs1 CardPlayerProgramMode,player_command_pause_at1
    lda z:CardPlayerDigitTime
    beq player_command_pause_at1
    lda z:CardPlayerDigits
    bra player_command_pause_at7
player_command_pause_at1:
    lda z:CardPlayerSeconds
    sta z:CardPlayerPausedSeconds
    jsr cd_pause
    jsr player_drive_result
player_command_pause_at2:
    jsr player_clear_playing
player_command_pause_at3:
    rts
player_command_pause_at4:
    jsr player_show_time_mode
    lda #$02
    sta z:CardPlayerProgramMode
    ldy z:CardPlayerProgramAt
    lda a:CardPlayerProgram,y
    bra player_command_pause_at7
player_command_pause_at5:
    lda z:CardPlayerShuffle
    beq player_command_pause_at6
    jsr player_shuffle_draw
    jsr player_skip_to
    rts
player_command_pause_at6:
    lda z:CardPlayerShownTrack
player_command_pause_at7:
    sta z:CardPlayerTrack
    sta z:CardPlayerShownTrack
    jsr player_seek_track
    jsr player_update_time
    jsr player_show_track_marks
    bra player_command_pause_at2

; @card 04:43DA player_command_forward
; WHAT IT DOES: The forward button.
; HOW: The button lit, then player_skip_forward.
; WAITS: as player_skip_forward.
; Entry: X, Y. Exit: as player_skip_forward's.
player_command_forward:
    lda #$04
    jsr player_widget_light

; @card 04:43DF player_skip_forward
; WHAT IT DOES: Goes on to the next track: the next drawn in a shuffle, the program's next place, or the disc's
; next track, wrapping or stopping at the end.
; HOW: In a shuffle, while playing: a track is drawn; all drawn, with repeat the list is emptied and the draw
; made again, else the play stops and wraps. A drawn track goes to player_skip_to, or with bit 0 of the shuffle
; on is taken as the next. Without a shuffle: in a program play the next place, at the last one the first
; again (with repeat, or unless the forward button asked) and a stop without repeat; else the next track, and
; after the last the first with repeat, or a stop when the drive has stopped by itself or in an intro scan. A new
; track outside a repeated span restarts the span. Then on to the track: paused, the drive sent there; stopped,
; its times; playing, the drive paused and the play started again. The forward button painted plain.
; WAITS: through the drive.
; Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
player_skip_forward:
    lda z:CardPlayerShuffle
    beq player_skip_to_at1
player_skip_forward_at0:
    bbr0 CardPlayerPlaying,player_skip_to_at0
    jsr player_shuffle_draw
    bcc player_skip_forward_at2
    bbs0 CardPlayerRepeat,player_skip_forward_at1
    jmp player_skip_to_at10
player_skip_forward_at1:
    jsr player_program_clear_list
    bra player_skip_forward_at0
player_skip_forward_at2:
    bbs0 CardPlayerShuffle,player_skip_to_at8

; @card 04:43F9 player_skip_to
; WHAT IT DOES: In a shuffle, goes to the drawn track and pauses there while the next is drawn on the screen.
; HOW: The track in A made current, the forward button painted plain, the play marked off, the drive sent there
; and the pause marked. No command waiting; bit 0 of CardPlayerShuffleWhilePaused set, so the drawing runs the
; buttons and goes on while paused; player_shuffle_show, the clock brought up to date, and the forward button
; painted plain.
; WAITS: through the drive and the drawing.
; Entry: A the track, X, Y. Exit: as player_widget_plain's.
player_skip_to:
    sta z:CardPlayerTrack
    lda #$04
    jsr player_widget_plain
    jsr player_clear_playing
    jsr player_seek_track
    jsr player_set_paused
    lda #$FF
    sta z:CardPlayerCommand
    smb0 z:CardPlayerShuffleWhilePaused
    jsr player_shuffle_show
    jsr player_update_time
player_skip_to_at0:
    jmp player_skip_to_at21
player_skip_to_at1:
    bbr1 CardPlayerProgramMode,player_skip_to_at7
    bbs0 CardPlayerPaused,player_skip_to_at2
    bbr0 CardPlayerPlaying,player_skip_to_at7
player_skip_to_at2:
    lda z:CardPlayerProgramAt
    cmp z:CardPlayerProgramLast
    beq player_skip_to_at3
    jsr player_program_next
    bra player_skip_to_at17
player_skip_to_at3:
    lda z:CardPlayerCommand
    cmp #$04
    bne player_skip_to_at4
    bbr0 CardPlayerRepeat,player_skip_to_at6
player_skip_to_at4:
    lda #$FF
    sta z:CardPlayerProgramAt
    jsr player_program_next
    jsr player_show_track_marks
    bbs0 CardPlayerRepeat,player_skip_to_at17
    jsr player_stop
player_skip_to_at5:
    jsr player_show_track_marks
    jsr player_clear_playing
    jsr player_seek_track
    jsr player_show_index_label
    jsr player_update_time
player_skip_to_at6:
    bra player_skip_to_at21
player_skip_to_at7:
    lda z:CardPlayerTrack
    cmp a:CardDiscFirstTrack+1
    beq player_skip_to_at9
    jsr player_bcd_increment
player_skip_to_at8:
    bra player_skip_to_at13
player_skip_to_at9:
    bbs0 CardPlayerRepeat,player_skip_to_at11
    bbs0 CardPlayerPaused,player_skip_to_at21
    bbr0 CardPlayerPlaying,player_skip_to_at17
    bbs0 CardPlayerIntroScan,player_skip_to_at10
    lda z:CardPlayerSubqStatus
    beq player_skip_to_at21
player_skip_to_at10:
    jsr player_stop
player_skip_to_at11:
    bbs0 CardPlayerRepeat,player_skip_to_at12
    lda z:CardPlayerProgramMode
    bne player_skip_to_at17
player_skip_to_at12:
    lda a:CardDiscFirstTrack
player_skip_to_at13:
    bbr1 CardPlayerSpan,player_skip_to_at16
    ldx z:CardPlayerPlaying
    bne player_skip_to_at14
    ldx z:CardPlayerPaused
    beq player_skip_to_at16
player_skip_to_at14:
    jsr player_check_repeat_span
    bcc player_skip_to_at16
    bbr0 CardPlayerPaused,player_skip_to_at15
    jsr player_seek_span_from
    jsr player_read_subq
    jsr player_follow_track
    bra player_skip_to_at21
player_skip_to_at15:
    jsr player_restart_span
    bra player_skip_to_at21
player_skip_to_at16:
    sta z:CardPlayerTrack
player_skip_to_at17:
    bbs0 CardPlayerPaused,player_skip_to_at5
    bbs0 CardPlayerPlaying,player_skip_to_at18
    jsr player_track_start_times
    jsr player_position_to_track_start
    bra player_skip_to_at21
player_skip_to_at18:
    lda z:CardPlayerTrack
    bne player_skip_to_at20
    jsr player_program_next
    lda z:CardPlayerProgramAt
    bne player_skip_to_at19
    bbr0 CardPlayerRepeat,player_skip_to_at5
player_skip_to_at19:
    jsr player_set_paused
    bra player_skip_to_at5
player_skip_to_at20:
    jsr cd_pause
    jsr player_drive_result
    stz z:CardPlayerPlaying
    jsr player_play_if_stopped
player_skip_to_at21:
    lda #$04
    jsr player_widget_plain
    rts

; @card 04:44D6 player_command_back
; WHAT IT DOES: The back button: to the start of the track, or to the one before when the play is less than two
; seconds into it.
; HOW: The button lit, the track kept at CardPlayerSkipTrack. In a shuffle the track is started again (paused,
; as below). Else the program's place before (kept at CardPlayerSkipPlace) or the disc's track before; one
; outside a repeated span is put back. Paused: by cd_subq, two seconds or more into the kept track goes back to
; its start, else to the one before, and the drive is sent there. Stopped: the times of the new track. Playing:
; two seconds or more into the kept track, it is started again; else the drive paused and the new track played.
; The button painted plain.
; WAITS: through the drive.
; Entry: X, Y. Exit: as player_widget_plain's.
player_command_back:
    lda #$03
    jsr player_widget_light
    lda z:CardPlayerTrack
    sta a:CardPlayerSkipTrack
    lda z:CardPlayerShuffle
    beq player_command_back_at1
    bbs0 CardPlayerPaused,player_command_back_at10
    bbr0 CardPlayerPlaying,player_command_back_at9
player_command_back_at0:
    stz z:CardPlayerPlaying
    jsr player_play_current
    bra player_command_back_at9
player_command_back_at1:
    bbr1 CardPlayerProgramMode,player_command_back_at2
    lda z:CardPlayerProgramAt
    sta a:CardPlayerSkipPlace
    jsr player_program_previous
    bra player_command_back_at3
player_command_back_at2:
    lda z:CardPlayerTrack
    cmp a:CardDiscFirstTrack
    beq player_command_back_at3
    jsr player_bcd_decrement
    sta z:CardPlayerTrack
player_command_back_at3:
    bbr1 CardPlayerSpan,player_command_back_at4
    jsr player_check_repeat_span
    bcc player_command_back_at4
    lda a:CardPlayerSkipTrack
    sta z:CardPlayerTrack
    bra player_command_back_at9
player_command_back_at4:
    bbs0 CardPlayerPaused,player_command_back_at10
    bbs0 CardPlayerPlaying,player_command_back_at5
    jsr player_track_start_times
    jsr player_position_to_track_start
    bra player_command_back_at9
player_command_back_at5:
    jsr player_read_subq
    lda z:CardPlayerSubqTrack
    cmp a:CardPlayerSkipTrack
    bne player_command_back_at8
    lda z:CardPlayerSubqTrackTime
    bne player_command_back_at6
    lda z:CardPlayerSubqTrackTime+1
    cmp #$02
    bcc player_command_back_at8
player_command_back_at6:
    lda a:CardPlayerSkipTrack
    sta z:CardPlayerTrack
    bbr1 CardPlayerProgramMode,player_command_back_at7
    lda a:CardPlayerSkipPlace
    sta z:CardPlayerProgramAt
player_command_back_at7:
    bra player_command_back_at0
player_command_back_at8:
    jsr cd_pause
    jsr player_drive_result
    stz z:CardPlayerPlaying
    jsr player_play_if_stopped
player_command_back_at9:
    lda #$03
    jsr player_widget_plain
    rts
player_command_back_at10:
    jsr player_read_subq
    lda z:CardPlayerSubqTrack
    cmp a:CardPlayerSkipTrack
    bne player_command_back_at12
    lda z:CardPlayerSubqTrackTime
    bne player_command_back_at11
    lda z:CardPlayerSubqTrackTime+1
    cmp #$02
    bcc player_command_back_at12
player_command_back_at11:
    lda a:CardPlayerSkipTrack
    sta z:CardPlayerTrack
    bbr1 CardPlayerProgramMode,player_command_back_at12
    lda a:CardPlayerSkipPlace
    sta z:CardPlayerProgramAt
    tay
    lda a:CardPlayerProgram,y
    sta z:CardPlayerTrack
player_command_back_at12:
    jsr player_show_track_marks
    jsr player_seek_track
    jsr player_show_index_label
    jsr player_update_time
    bra player_command_back_at9

; @card 04:45B6 player_command_fast_forward
; WHAT IT DOES: The fast forward button: moves the drive on by CardPlayerSeekSeconds, again while I is held.
; HOW: Nothing with the drive stopped (cd_subq's status 3) or nothing playing or paused. The button lit; the
; drive's time from cd_subq kept at CardPlayerTimeSaved and its seconds moved on (packed decimal, the minutes
; carried). Past the disc's end: nothing. Past the next track's start in a program play or a shuffle:
; player_skip_forward. Else player_seek_saved.
; WAITS: through the drive, and while I is held.
; Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
player_command_fast_forward:
    lda z:CardPlayerSubqStatus
    cmp #$03
    beq player_command_fast_forward_at0
    jsr player_busy_or_paused
    bne player_command_fast_forward_at1
player_command_fast_forward_at0:
    jmp player_seek_saved_at5
player_command_fast_forward_at1:
    lda #$06
    jsr player_widget_light
    jsr player_read_subq
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerTimeSaved,$0003
    lda z:CardPlayerTimeSaved+1
    sed
    clc
    adc z:CardPlayerSeekSeconds
    sta z:CardPlayerTimeSaved+1
    cmp #$60
    bcc player_command_fast_forward_at2
    sbc #$60
    sta z:CardPlayerTimeSaved+1
    lda z:CardPlayerTimeSaved
    jsr player_bcd_increment
    sta z:CardPlayerTimeSaved
player_command_fast_forward_at2:
    cld
    tii CardDiscLength,ZeroPage+CardPlayerTimeFrom,$0003
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardPlayerTimeResult,$0003
    jsr player_msf_subtract
    bcc player_command_fast_forward_at3
    jmp player_seek_saved_at5
player_command_fast_forward_at3:
    tii ZeroPage+CardPlayerNextStart,ZeroPage+CardPlayerTimeFrom,$0003
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardPlayerTimeResult,$0003
    jsr player_msf_subtract
    bcc player_seek_saved
    lda z:CardPlayerProgramMode
    and #$02
    ora z:CardPlayerShuffle
    beq player_seek_saved
    lda #$06
    jsr player_widget_plain
    jmp player_skip_forward

; @card 04:4624 player_seek_saved
; WHAT IT DOES: Sends the drive to the time at CardPlayerTimeSaved, and goes on with fast forward or rewind while
; I is held with their command.
; HOW: Paused, the time is also shown as the drive's. The time copied to _AX and _BL; in a program play or a
; shuffle (the track not $99) cd_play from it to the next track's start, playing unless paused; else cd_search
; by time, playing unless paused. The answer to player_drive_result; with the drive's flags clear, cd_subq and the
; clock followed. I held: command 6 fast forward again, command 5 rewind. Else both buttons painted plain.
; WAITS: through the drive, and while I is held.
; Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
player_seek_saved:
    lda z:CardPlayerPaused
    beq player_seek_saved_at0
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardPlayerSubqDiscTime,$0003
player_seek_saved_at0:
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardAl,$0003
    lda z:CardPlayerProgramMode
    and #$02
    ora z:CardPlayerShuffle
    bne player_seek_saved_at2
player_seek_saved_at1:
    lda z:CardPlayerPaused
    eor #$01
    asl a
    ora #$40
    sta z:CardBh
    jsr cd_search
    bra player_seek_saved_at3
player_seek_saved_at2:
    lda #$40
    ora z:CardPlayerPaused
    sta z:CardBh
    lda z:CardPlayerTrack
    cmp #$99
    beq player_seek_saved_at1
    jsr player_bcd_increment
    sta z:CardCl
    lda #$83
    sta z:CardDh
    jsr cd_play
player_seek_saved_at3:
    jsr player_drive_result
    lda z:CardPlayerDriveFlags
    bne player_seek_saved_at5
    jsr player_read_subq
    jsr player_follow_track
    lda a:CardPadNow
    and #$01
    beq player_seek_saved_at5
    lda z:CardPlayerCommand
    cmp #$06
    bne player_seek_saved_at4
    jmp player_command_fast_forward
player_seek_saved_at4:
    cmp #$05
    beq player_command_rewind
player_seek_saved_at5:
    lda #$06
    jsr player_widget_plain
    dec a
    jsr player_widget_plain
    rts

; @card 04:468F player_command_rewind
; WHAT IT DOES: The rewind button: moves the drive back by CardPlayerSeekSeconds, again while I is held.
; HOW: Nothing with the drive stopped (cd_subq's status 3) or nothing playing or paused. The button lit; the
; drive's time from cd_subq kept at CardPlayerTimeSaved and its seconds taken back (packed decimal; below a minute
; the minutes borrowed, and nothing at the disc's start). Before the track's start: nothing in a program play,
; a shuffle or on the first track. Else player_seek_saved.
; WAITS: through the drive, and while I is held.
; Entry: X, Y. Exit: as player_widget_plain's, or as the path taken leaves them.
player_command_rewind:
    lda z:CardPlayerSubqStatus
    cmp #$03
    beq player_command_rewind_at0
    jsr player_busy_or_paused
    bne player_command_rewind_at1
player_command_rewind_at0:
    bra player_command_rewind_at5
player_command_rewind_at1:
    lda #$05
    jsr player_widget_light
    jsr player_read_subq
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerTimeSaved,$0003
    lda z:CardPlayerTimeSaved+1
    sed
    sec
    sbc z:CardPlayerSeekSeconds
    sta z:CardPlayerTimeSaved+1
    cmp #$60
    bcc player_command_rewind_at2
    sbc #$40
    sta z:CardPlayerTimeSaved+1
    lda z:CardPlayerTimeSaved
    jsr player_bcd_decrement
    sta z:CardPlayerTimeSaved
    bcc player_command_rewind_at5
player_command_rewind_at2:
    cld
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardPlayerTimeFrom,$0003
    tii ZeroPage+CardPlayerTrackStart,ZeroPage+CardPlayerTimeResult,$0003
    jsr player_msf_subtract
    bcs player_command_rewind_at4
player_command_rewind_at3:
    jmp player_seek_saved
player_command_rewind_at4:
    lda z:CardPlayerProgramMode
    and #$02
    ora z:CardPlayerShuffle
    bne player_command_rewind_at5
    lda z:CardPlayerTrack
    cmp a:CardDiscFirstTrack
    bne player_command_rewind_at3
player_command_rewind_at5:
    lda #$05
    jsr player_widget_plain
    rts

; @card 04:4710 player_fade_step
; WHAT IT DOES: While a fade runs, blinks its button, and after ten seconds ends it: on to the next track paused,
; or a stop after the last.
; HOW: Only with CardPlayerFading. The button blinked with CardPlayerBlink; from CardPlayerFadeSeconds 10 it is
; painted plain. In a shuffle player_skip_forward with CardPlayerShuffle 2, put back unless it became 0. Else at
; the program's last place or the disc's last track player_stop, and with repeat the pause marked; otherwise the
; play paused, player_skip_forward, the clock brought up to date and the pause marked. Then cd_fade 0 ends the
; fade, CardPlayerFading cleared and no command waiting.
; WAITS: through the drive.
; Entry: X, Y. Exit: as the path taken leaves them.
player_fade_step:
    bbr0 CardPlayerFading,player_fade_step_at8
    bbs0 CardPlayerBlink,player_fade_step_at0
    lda #$0A
    jsr player_widget_light
    bra player_fade_step_at1
player_fade_step_at0:
    lda #$0A
    jsr player_widget_plain
player_fade_step_at1:
    lda a:CardPlayerFadeSeconds
    cmp #$0A
    bmi player_fade_step_at8
    lda #$0A
    jsr player_widget_plain
    lda z:CardPlayerShuffle
    beq player_fade_step_at2
    lda z:CardPlayerShuffle
    pha
    lda #$02
    sta z:CardPlayerShuffle
    jsr player_skip_forward
    pla
    ldx z:CardPlayerShuffle
    beq player_fade_step_at7
    sta z:CardPlayerShuffle
    bra player_fade_step_at7
player_fade_step_at2:
    bbr1 CardPlayerProgramMode,player_fade_step_at3
    lda z:CardPlayerProgramAt
    cmp z:CardPlayerProgramLast
    bne player_fade_step_at5
    bra player_fade_step_at4
player_fade_step_at3:
    lda z:CardPlayerTrack
    cmp a:CardDiscFirstTrack+1
    bne player_fade_step_at5
player_fade_step_at4:
    jsr player_stop
    bbr0 CardPlayerRepeat,player_fade_step_at7
    bra player_fade_step_at6
player_fade_step_at5:
    lda #$01
    sta z:CardPlayerPaused
    jsr player_skip_forward
    jsr player_update_time
player_fade_step_at6:
    jsr player_set_paused
player_fade_step_at7:
    cla
    jsr cd_fade
    stz z:CardPlayerFading
    lda #$FF
    sta z:CardPlayerCommand
player_fade_step_at8:
    rts
