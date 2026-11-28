; @card 04:4291 player_clear_playing
; WHAT IT DOES: Marks that nothing is playing.
; HOW: CardPlayerPlaying zeroed and the play button painted plain.
; WAITS: no.
; Entry: nothing. Exit: A 0, the rest as player_widget_plain's.
player_clear_playing:
    stz z:CardPlayerPlaying
    lda #$00
    jsr player_widget_plain
    rts

; @card 04:4355 player_set_paused
; WHAT IT DOES: Marks the play paused.
; HOW: Bit 0 of CardPlayerPaused set and the pause button painted lit.
; WAITS: no.
; Entry: nothing. Exit: A 1, the rest as player_widget_light's.
player_set_paused:
    smb0 z:CardPlayerPaused
    lda #$01
    jsr player_widget_light
    rts

; @card 04:43C7 player_clear_modes
; WHAT IT DOES: Turns the intro scan and the shuffle off.
; HOW: CardPlayerIntroScan and CardPlayerShuffle zeroed, their buttons painted plain, and the scan's length
; set back to 9 seconds.
; WAITS: no.
; Entry: nothing. Exit: A 9, N and Z from it; X, Y, C, V as the second paint leaves them.
player_clear_modes:
    stz z:CardPlayerIntroScan
    lda #$0D
    jsr player_widget_plain
    stz z:CardPlayerShuffle
    lda #$10
    jsr player_widget_plain
    lda #$09
    sta z:CardPlayerIntroSeconds
    rts

; @card 04:49A8 player_show_time_mode
; WHAT IT DOES: Lights the lamp of the time mode in use.
; HOW: Widget $1C plus CardPlayerTimeMode painted lit, and CardPlayerTimeModeOff zeroed.
; WAITS: no.
; Entry: nothing. Exit: A the widget; X, Y as player_widget_light's.
player_show_time_mode:
    lda z:CardPlayerTimeMode
    clc
    adc #$1C
    jsr player_widget_light
    stz z:CardPlayerTimeModeOff
    rts

; @card 04:49B3 player_hide_time_mode
; WHAT IT DOES: Puts out the four time mode lamps.
; HOW: Widgets $1C to $1F painted plain, then bit 0 of CardPlayerTimeModeOff set.
; WAITS: no.
; Entry: nothing. Exit: A $20, Z 1, N 0, C 1; X, Y as the last paint leaves them.
player_hide_time_mode:
    lda #$1C
player_hide_time_mode_at0:
    jsr player_widget_plain
    inc a
    cmp #$20
    bcc player_hide_time_mode_at0
    smb0 z:CardPlayerTimeModeOff
    rts

; @card 04:4B56 player_show_program_place
; WHAT IT DOES: Shows the place in the program, counted from 1, where the index is shown.
; HOW: The index label painted plain and the program label lit; CardPlayerProgramAt made packed decimal,
; one added, stored at CardPlayerShownIndex.
; WAITS: no.
; Entry: nothing. Exit: A the number shown; X, Y as player_widget_light's.
player_show_program_place:
    lda #$21
    jsr player_widget_plain
    lda #$20
    jsr player_widget_light
    lda z:CardPlayerProgramAt
    jsr vec_ex_binbcd
    jsr player_bcd_increment
    sta z:CardPlayerShownIndex
    rts

; @card 04:4B6B player_show_index_label
; WHAT IT DOES: Labels the number shown as the index again.
; HOW: The program label painted plain and the index label lit.
; WAITS: no.
; Entry: nothing. Exit: as player_widget_light's.
player_show_index_label:
    lda #$20
    jsr player_widget_plain
    lda #$21
    jsr player_widget_light
    rts

; @card 04:4C99 player_update_time
; WHAT IT DOES: Reads where the drive is and brings the clock up to date.
; HOW: player_read_subq. With the drive's state 0 or 1, player_follow_track; else the index is taken as 1, the
; position as the current track's start, and player_show_time.
; WAITS: through cd_subq.
; Entry: X, Y. Exit: as player_show_time's.
player_update_time:
    bsr player_read_subq
    lda z:CardPlayerSubqStatus
    beq player_follow_track
    cmp #$01
    beq player_follow_track
    lda #$01
    sta z:CardPlayerSubqIndex
    jsr player_position_to_track_start
    bra player_show_time

; @card 04:4CAC player_follow_track
; WHAT IT DOES: Makes the track the drive is in the current one when the play has moved into another, then
; shows the clock.
; HOW: Nothing but the clock in a program play or a shuffle, or when CardPlayerSubqTrack is the current
; track or past the disc's last. A track below the current one is taken. One above it is taken too, but with
; auto pause on the drive's state is set to 3, and then it is taken only while a span is repeated. A change of
; track fetches its times, redraws the squares and restarts the count of seconds.
; WAITS: no.
; Entry: X, Y. Exit: as player_show_time's.
player_follow_track:
    lda z:CardPlayerProgramMode
    and #$02
    ora z:CardPlayerShuffle
    bne player_show_time
    lda z:CardPlayerSubqTrack
    cmp z:CardPlayerTrack
    beq player_show_time
    bcc player_follow_track_at0
    jsr player_check_track
    bcs player_show_time
    bbr0 CardPlayerAutoPause,player_follow_track_at0
    pha
    lda #$03
    sta z:CardPlayerSubqStatus
    pla
    bbr1 CardPlayerSpan,player_follow_track_at1
player_follow_track_at0:
    sta z:CardPlayerTrack
player_follow_track_at1:
    jsr player_track_start_times
    jsr player_show_track_marks
    jsr player_clear_seconds

; @card 04:4CD8 player_show_time
; WHAT IT DOES: Sets the clock's track, index, minutes and seconds.
; HOW: With bit 0 of CardPlayerShuffleDrawing set, player_show_no_time. The track shown is the current one, or, while a
; number is being typed (CardPlayerDigitTime), the typed digits: those show no time while a play is on or
; paused. Stopped, the index is dashes and the time is the program's remaining time, blanks, or the track's as
; below. Playing or paused, the index is cd_subq's, the colon is shown when it and the time mode are 0, and the
; time is the track's gone, left, the disc's or the program's, as CardPlayerTimeMode and the program ask;
; dashes for a track not on the disc, or for time left in a shuffle.
; WAITS: no.
; Entry: X, Y. Exit: as the path taken leaves them.
player_show_time:
    bbs0 CardPlayerShuffleDrawing,player_show_no_time
    lda z:CardPlayerTrack
    ldx z:CardPlayerDigitTime
    beq player_show_no_time_at0
    lda z:CardPlayerDigits
    sta z:CardPlayerShownTrack
    bsr player_busy_or_paused
    beq player_show_no_time_at1

; @card 04:4CE9 player_show_no_time
; WHAT IT DOES: Shows dashes for the index and blanks for the time, with no colon.
; HOW: Bit 0 of CardPlayerColonShown cleared; $AA to the index, $BB to the minutes and seconds.
; WAITS: no.
; Entry: X, Y. Exit: A $BB, N 1, Z 0; X, Y, C, V kept.
player_show_no_time:
    rmb0 z:CardPlayerColonShown
    lda #$AA
    sta z:CardPlayerShownIndex
    lda #$BB
    bra player_show_no_time_at8
player_show_no_time_at0:
    sta z:CardPlayerShownTrack
    bsr player_busy_or_paused
    bne player_show_no_time_at3
player_show_no_time_at1:
    lda #$AA
    sta z:CardPlayerShownIndex
    bbr0 CardPlayerProgramMode,player_show_no_time_at2
    jsr player_msf_program_remaining
    bra player_show_no_time_at12
player_show_no_time_at2:
    lda #$BB
    ldx z:CardPlayerShuffle
    bne player_show_no_time_at8
    bbr1 CardPlayerTimeMode,player_show_no_time_at8
    bra player_show_no_time_at5
player_show_no_time_at3:
    lda z:CardPlayerSubqIndex
    sta z:CardPlayerShownIndex
    ora z:CardPlayerTimeMode
    bne player_show_no_time_at4
    smb0 z:CardPlayerColonShown
    bra player_show_no_time_at5
player_show_no_time_at4:
    stz z:CardPlayerColonShown
player_show_no_time_at5:
    lda z:CardPlayerShownTrack
    jsr player_check_track
    bcs player_show_no_time_at7
    lda z:CardPlayerTimeMode
    bne player_show_no_time_at6
    tii ZeroPage+CardPlayerSubqTrackTime,ZeroPage+CardPlayerShownMinutes,$0003
    rts
player_show_no_time_at6:
    lda z:CardPlayerShuffle
    beq player_show_no_time_at9
    bbr0 CardPlayerTimeMode,player_show_no_time_at9
player_show_no_time_at7:
    lda #$AA
player_show_no_time_at8:
    sta z:CardPlayerShownMinutes
    sta z:CardPlayerShownSeconds
    rts
player_show_no_time_at9:
    bbs1 CardPlayerTimeMode,player_show_no_time_at11
    bbs0 CardPlayerProgramShown,player_show_no_time_at10
    lda z:CardPlayerProgramMode
    beq player_show_no_time_at10
    jsr player_program_elapsed_time
    tii ZeroPage+CardPlayerTimeResult,ZeroPage+CardPlayerShownMinutes,$0003
    rts
player_show_no_time_at10:
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerShownMinutes,$0003
    rts
player_show_no_time_at11:
    bsr player_msf_length
player_show_no_time_at12:
    tii ZeroPage+CardPlayerTimeResult,ZeroPage+CardPlayerShownMinutes,$0003
    rts

; @card 04:4F0B player_show_track_marks
; WHAT IT DOES: Shows the current track's number and marks the squares of what is to be played.
; HOW: Nothing for a track not on the disc. The number to CardPlayerShownTrack and every square cleared;
; then in a shuffle player_mark_current_track; with bit 0 of CardPlayerProgramShown set, or with no program,
; player_mark_disc_tracks; else player_mark_program.
; WAITS: for the vertical sync.
; Entry: X, Y. Exit: not on the disc: A the track, C 1. Else as the marking routine's.
player_show_track_marks:
    lda z:CardPlayerTrack
    jsr player_check_track
    bcc player_show_track_marks_at0
    rts
player_show_track_marks_at0:
    sta z:CardPlayerShownTrack
    bsr player_clear_program_display
    lda z:CardPlayerShuffle
    bne player_mark_current_track
    bbs0 CardPlayerProgramShown,player_mark_disc_tracks
    lda z:CardPlayerProgramMode
    bne player_mark_program
    bra player_mark_disc_tracks

; @card 04:4F35 player_mark_current_track
; WHAT IT DOES: Marks the current track alone.
; HOW: Its number made binary: below $1A the widget $24 plus the number is marked, else player_track_sprite.
; WAITS: no.
; Entry: X, Y. Exit: A the widget, the rest as player_widget_mark's; or as player_track_sprite's.
player_mark_current_track:
    lda z:CardPlayerTrack
    jsr vec_ex_bcdbin
    cmp #$1A
    bcs player_track_sprite
    clc
    adc #$24
    jsr player_widget_mark
    rts
