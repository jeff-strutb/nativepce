; @card 04:4106 player_command_play
; WHAT IT DOES: The play button.
; HOW: The button lit, the pause button painted plain and the end of program flag put right. Not paused: in a
; shuffle, stopped, a track is drawn (player_shuffle_draw) and made current; with a span repeated and stopped,
; player_restart_span. A program play (bit 1 of CardPlayerProgramMode) goes on; a program made but not started
; (bit 0) is started from its current place, not paused. Else, with digits typed: in a span,
; digits outside it start the play as it is; digits of a track on the disc make it current, its square marked,
; and it is played. Otherwise player_play_if_stopped.
; WAITS: through the drive and the frames the play takes.
; Entry: X, Y. Exit: as the path taken leaves them.
player_command_play:
    lda #$00
    jsr player_widget_light
    lda #$01
    jsr player_widget_plain
    jsr player_end_program_flag
    bbs0 CardPlayerPaused,player_command_play_at1
    lda z:CardPlayerShuffle
    beq player_command_play_at0
    bbs0 CardPlayerPlaying,player_play_if_stopped
    jsr player_shuffle_draw
    sta z:CardPlayerTrack
    bra player_play_if_stopped
player_command_play_at0:
    bbr1 CardPlayerSpan,player_command_play_at1
    bbs0 CardPlayerPlaying,player_play_if_stopped
    jmp player_restart_span
player_command_play_at1:
    bbs1 CardPlayerProgramMode,player_play_if_stopped
    bbr0 CardPlayerProgramMode,player_command_play_at2
    inc z:CardPlayerProgramMode
    stz z:CardPlayerPaused
    bra player_play_current
player_command_play_at2:
    lda z:CardPlayerDigitTime
    beq player_play_if_stopped
    ora z:CardPlayerPlaying
    beq player_play_if_stopped
    bbr1 CardPlayerSpan,player_command_play_at3
    lda z:CardPlayerDigits
    jsr player_check_repeat_span
    bcs player_start_playing
player_command_play_at3:
    bsr player_take_digit_track
    bcs player_play_if_stopped
    jsr player_show_track_marks
    bra player_play_track

; @card 04:4154 player_play_if_stopped
; WHAT IT DOES: Starts the play, unless one is on; in a shuffle not paused the next track is drawn on the screen
; first.
; HOW: Playing: nothing. A shuffle, not paused: bit 0 of CardPlayerShuffleWhilePaused cleared, so the drawing
; runs two seconds, and player_shuffle_show. Then player_play_current.
; WAITS: through the drawing, the drive and the frames the play takes.
; Entry: X, Y. Exit: as player_play_current's; playing, as entered.
player_play_if_stopped:
    bbs0 CardPlayerPlaying,player_start_playing_at1
    lda z:CardPlayerShuffle
    beq player_play_current
    bbs0 CardPlayerPaused,player_play_current
    stz z:CardPlayerShuffleWhilePaused
    jsr player_shuffle_show

; @card 04:4163 player_play_current
; WHAT IT DOES: Starts the play of the current track, or of the program's current place, or takes up a pause.
; HOW: The squares redrawn and the pause button painted plain; paused, player_start_playing, else
; player_play_track.
; WAITS: for frames, the drive, and with auto pause four seconds.
; Entry: X, Y. Exit: as player_widget_light's; or, on an empty place, A $FF and Y the place.
player_play_current:
    jsr player_show_track_marks
    lda #$01
    jsr player_widget_plain
    bbs0 CardPlayerPaused,player_start_playing

; @card 04:416E player_play_track
; WHAT IT DOES: Sends the drive to the current track, or to the program's current place, and starts the play.
; HOW: In a program the track is the place's (nothing for $FF), its square redrawn; no time is shown, the drive
; is sent to the track, and with auto pause on the screen blinks the track until four seconds have gone. Then
; player_start_playing.
; WAITS: for frames, the drive, and with auto pause four seconds.
; Entry: X, Y. Exit: as player_widget_light's; or, on an empty place, A $FF and Y the place.
player_play_track:
    bbr1 CardPlayerProgramMode,player_play_track_at0
    ldy z:CardPlayerProgramAt
    lda a:CardPlayerProgram,y
    cmp #$FF
    beq player_start_playing_at1
    sta z:CardPlayerTrack
    jsr player_show_track_marks
player_play_track_at0:
    jsr player_show_no_time
    jsr player_clear_seconds
    stz z:CardPlayerBlink
    smb0 z:CardPlayerBlinkFields
    jsr player_seek_track
    bbr0 CardPlayerAutoPause,player_start_playing
player_play_track_at1:
    lda z:CardPlayerSeconds
    cmp #$04
    bmi player_play_track_at1

; @card 04:4195 player_start_playing
; WHAT IT DOES: Starts the play and lights the play button.
; HOW: The digits forgotten; paused, the seconds of the pause put back. player_start_play, then paused, the
; drive's status and the blinking cleared, the seconds started again and the play marked in CardPlayerPlaying;
; after 20 frames the index label and the clock brought up to date and the play button lit.
; WAITS: for the drive and 20 frames.
; Entry: X, Y. Exit: as player_widget_light's.
player_start_playing:
    stz z:CardPlayerDigitTime
    bbr0 CardPlayerPaused,player_start_playing_at0
    lda z:CardPlayerPausedSeconds
    sta z:CardPlayerSeconds
player_start_playing_at0:
    bsr player_start_play
    stz z:CardPlayerPaused
    stz z:CardPlayerSubqStatus
    stz z:CardPlayerBlinkFields
    jsr player_clear_seconds
    smb0 z:CardPlayerPlaying
    ldy #$14
    jsr player_wait_frames
    jsr player_show_index_label
    jsr player_update_time
    lda #$00
    jsr player_widget_light
player_start_playing_at1:
    rts

; @card 04:435D player_command_stop
; WHAT IT DOES: The stop button.
; HOW: The button painted lit and the index label put back, then player_stop.
; WAITS: through the drive.
; Entry: nothing. Exit: as player_stop's.
player_command_stop:
    lda #$02
    jsr player_widget_light
    jsr player_show_index_label

; @card 04:4365 player_stop
; WHAT IT DOES: Stops the play and goes back to its start.
; HOW: The pause button painted plain and the end of program flag put right. Neither playing nor paused, only the
; times and the clock. Else, playing, the play marked off and the drive paused. Then back to: the span's
; first track, the drive sent to the span's start and paused; else the program's first place, or the disc's
; first track. The modes are cleared and the squares redrawn.
; WAITS: through the drive.
; Entry: X, Y. Exit: as player_widget_plain's.
player_stop:
    lda #$01
    jsr player_widget_plain
    jsr player_end_program_flag
    bbs0 CardPlayerPaused,player_stop_at0
    bbr0 CardPlayerPlaying,player_stop_at_disc_start_at1
    jsr player_clear_playing
    stz z:CardPlayerPaused
    jsr cd_pause
    jsr player_drive_result
player_stop_at0:
    bbr1 CardPlayerSpan,player_stop_at1
    jsr player_seek_span_from
    jsr cd_pause
    jsr player_drive_result
    lda z:CardPlayerRepeatFrom
    bra player_stop_at_disc_start_at0
player_stop_at1:
    bbr1 CardPlayerProgramMode,player_stop_at2
    lda #$01
    sta z:CardPlayerProgramMode
player_stop_at2:
    stz z:CardPlayerProgramAt
    lda z:CardPlayerProgramMode
    beq player_stop_at_disc_start
    lda a:CardPlayerProgram
    bra player_stop_at_disc_start_at0

; @card 04:43A0 player_stop_at_disc_start
; WHAT IT DOES: Stops on the disc's first track.
; HOW: The first track becomes the current and the shown one, paused is cleared, the modes cleared, the squares
; redrawn, the drive sent there unless a span is repeated, and the clock brought up to date.
; WAITS: through the drive.
; Entry: X, Y. Exit: as player_widget_plain's.
player_stop_at_disc_start:
    lda a:CardDiscFirstTrack
player_stop_at_disc_start_at0:
    sta z:CardPlayerTrack
    sta z:CardPlayerShownTrack
    smb0 z:CardPlayerBlinkFields
    stz z:CardPlayerPaused
    jsr player_show_no_time
    bsr player_clear_modes
    jsr player_show_track_marks
    bbs1 CardPlayerSpan,player_stop_at_disc_start_at1
    jsr player_seek_track
player_stop_at_disc_start_at1:
    jsr player_track_start_times
    jsr player_update_time
    stz z:CardPlayerBlinkFields
    lda #$02
    jsr player_widget_plain
    rts

; @card 04:46F0 player_command_fade
; WHAT IT DOES: The fade out button.
; HOW: Only while playing, with no intro scan, no span and no fade under way: CardPlayerFading set, the button
; lit, cd_fade with 8, and the fade's seconds counted from 0.
; WAITS: no.
; Entry: X, Y. Exit: as the path taken leaves them.
player_command_fade:
    bbs0 CardPlayerIntroScan,player_command_fade_at0
    bbr0 CardPlayerPlaying,player_command_fade_at0
    lda z:CardPlayerSpan
    bne player_command_fade_at0
    lda z:CardPlayerFading
    bne player_command_fade_at0
    eor #$01
    sta z:CardPlayerFading
    lda #$0A
    jsr player_widget_light
    lda #$08
    jsr cd_fade
    stz a:CardPlayerFadeSeconds
player_command_fade_at0:
    rts

; @card 04:4777 player_command_play_order
; WHAT IT DOES: The play order button: the order goes round normal and the two shuffles.
; HOW: Only with no program, and nothing playing or paused. A span is cleared first, repeat set and its lamp
; lit. CardPlayerShuffle counts 0 to 2; a shuffle turns auto pause off. The button is painted in the palette
; of the order and the program list emptied.
; WAITS: no.
; Entry: X, Y. Exit: as player_program_clear_list's, or as the test that refused.
player_command_play_order:
    lda z:CardPlayerProgramMode
    bne player_command_play_order_at3
    jsr player_busy_or_paused
    bne player_command_play_order_at3
    lda z:CardPlayerSpan
    beq player_command_play_order_at0
    jsr player_clear_span
    smb0 z:CardPlayerRepeat
    lda #$0E
    jsr player_widget_light
player_command_play_order_at0:
    lda z:CardPlayerShuffle
    inc a
    cmp #$03
    bmi player_command_play_order_at1
    cla
player_command_play_order_at1:
    sta z:CardPlayerShuffle
    tax
    beq player_command_play_order_at2
    phx
    stz z:CardPlayerAutoPause
    lda #$11
    jsr player_widget_plain
    plx
player_command_play_order_at2:
    lda #$10
    jsr player_widget_paint_index
    jsr player_program_clear_list
player_command_play_order_at3:
    rts

; @card 04:47AD player_command_repeat
; WHAT IT DOES: The repeat button.
; HOW: With a span, player_clear_span and no more. Else bit 0 of CardPlayerRepeat flips and the button is
; painted to match.
; WAITS: no.
; Entry: X, Y. Exit: as the call's.
player_command_repeat:
    lda z:CardPlayerSpan
    beq player_command_repeat_at0
    jsr player_clear_span
    rts
player_command_repeat_at0:
    lda z:CardPlayerRepeat
    eor #$01
    sta z:CardPlayerRepeat
    tax
    lda #$0E
    jsr player_widget_paint_index
    rts

; @card 04:48E0 player_command_intro_scan
; WHAT IT DOES: The intro scan button: turns the scan on or off, and when turned on while stopped asks how
; many seconds of each track to play.
; HOW: CardPlayerIntroScan flips and the button is painted. On: a span is cleared; stopped with no program the
; disc's squares are marked from its first track. Stopped, the button is lit, the time field shows 10 and
; player_type_scan_length takes two digits; two typed digits are then held until a button is pressed. A value
; of 0, or above 60, starts again (so turning the scan off); else CardPlayerIntroSeconds is one less. Off, or
; playing, the length is 9.
; WAITS: for the digits.
; Entry: nothing. Exit: A the length stored; X, Y as the path left them.
player_command_intro_scan:
    lda z:CardPlayerIntroScan
    eor #$01
    sta z:CardPlayerIntroScan
    tax
    lda #$0D
    jsr player_widget_paint_index
    lda z:CardPlayerIntroScan
    beq player_command_intro_scan_at3
    jsr player_clear_span
    jsr player_busy_or_paused
    bne player_command_intro_scan_at0
    lda z:CardPlayerProgramMode
    bne player_command_intro_scan_at0
    lda z:CardPlayerTrack
    pha
    lda a:CardDiscFirstTrack
    sta z:CardPlayerTrack
    jsr player_mark_disc_tracks
    pla
    sta z:CardPlayerTrack
player_command_intro_scan_at0:
    smb0 z:CardPlayerIntroScan
    jsr player_busy_or_paused
    bne player_command_intro_scan_at3
    lda #$0D
    jsr player_widget_light
    lda #$BB
    sta z:CardPlayerShownMinutes
    lda #$10
    sta z:CardPlayerShownSeconds
    bsr player_type_scan_length
    bcs player_command_intro_scan_at2
    stz a:CardPlayerPressed
player_command_intro_scan_at1:
    lda a:CardPlayerPressed
    beq player_command_intro_scan_at1
player_command_intro_scan_at2:
    lda z:CardPlayerShownSeconds
    beq player_command_intro_scan
    jsr player_bcd_decrement
    cmp #$60
    bcs player_command_intro_scan
    sta z:CardPlayerIntroSeconds
    rts
player_command_intro_scan_at3:
    lda #$09
    sta z:CardPlayerIntroSeconds
    rts

; @card 04:493D player_type_scan_length
; WHAT IT DOES: Takes two digits into the seconds field.
; HOW: The seconds field blinks and the number buttons are shown; each digit command shifts into
; CardPlayerShownSeconds. After two the buttons are put away. Any other command ends the entry at once,
; leaving the buttons shown.
; WAITS: for the buttons, on the vertical sync handler.
; Entry: A, X, Y (pushed). Exit: C 0 two digits typed, C 1 not; the rest as player_blink_stop leaves them.
player_type_scan_length:
    lda #$23
    sta z:CardPlayerBlinkWidget
    lda #$FF
    sta z:CardPlayerCommand
    jsr player_numbers_show
    stz z:CardPlayerSecondDigit
player_type_scan_length_at0:
    lda z:CardPlayerCommand
    cmp #$FF
    beq player_type_scan_length_at0
    cmp #$12
    bcc player_type_scan_length_at1
    cmp #$1C
    bcs player_type_scan_length_at1
    sec
    sbc #$12
    sta z:CardPlayerDigit
    lda z:CardPlayerShownSeconds
    asl a
    asl a
    asl a
    asl a
    clc
    adc z:CardPlayerDigit
    sta z:CardPlayerShownSeconds
    lda #$FF
    sta z:CardPlayerCommand
    lda z:CardPlayerSecondDigit
    eor #$01
    sta z:CardPlayerSecondDigit
    bne player_type_scan_length_at0
    jsr player_numbers_hide
    jsr player_blink_stop
    clc
    rts
player_type_scan_length_at1:
    jsr player_blink_stop
    sec
    rts

; @card 04:4981 player_command_time_mode
; WHAT IT DOES: The time display button: goes to the next of the four time modes.
; HOW: Stopped with a program, player_show_total_with_track instead. Else the lamps are put out,
; CardPlayerTimeMode goes up and wraps at 4, its lamp is lit, the clock is brought up to date (from the drive
; while playing), and with a program its total time worked out again.
; WAITS: through the drive.
; Entry: X, Y. Exit: as the last call's.
player_command_time_mode:
    jsr player_busy_or_paused
    bne player_command_time_mode_at0
    bbs0 CardPlayerProgramMode,player_show_total_with_track
player_command_time_mode_at0:
    bsr player_hide_time_mode
    inc z:CardPlayerTimeMode
    bbr2 CardPlayerTimeMode,player_command_time_mode_at1
    stz z:CardPlayerTimeMode
player_command_time_mode_at1:
    bsr player_show_time_mode
    lda z:CardPlayerPlaying
    beq player_command_time_mode_at2
    jsr player_update_time
    bra player_command_time_mode_at3
player_command_time_mode_at2:
    jsr player_show_time
player_command_time_mode_at3:
    lda z:CardPlayerProgramMode
    beq player_command_time_mode_at4
    jsr player_program_total_time
player_command_time_mode_at4:
    rts

; @card 04:49C0 player_show_total_with_track
; WHAT IT DOES: While button I is held, shows what the program's total would be with the shown track added.
; HOW: The button lit; the shown track's length added to a total kept aside in CardPlayerTimeSaved, the sum
; shown and the total put back; once I is let go the old total is shown, the colon cleared and the button
; painted plain.
; WAITS: for button I to be let go.
; Entry: nothing. Exit: as player_widget_plain's.
player_show_total_with_track:
    lda #$09
    jsr player_widget_light
    lda z:CardPlayerShownTrack
    jsr player_track_length
    tii ZeroPage+CardPlayerTimeSum,ZeroPage+CardPlayerTimeSaved,$0003
    jsr player_msf_add_to_sum
    tii ZeroPage+CardPlayerTimeSum,ZeroPage+CardPlayerShownMinutes,$0003
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardPlayerTimeSum,$0003
player_show_total_with_track_at0:
    lda a:CardPadNow
    and #$01
    bne player_show_total_with_track_at0
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardPlayerShownMinutes,$0003
    stz z:CardPlayerColonShown
    lda #$09
    jsr player_widget_plain
    rts

; @card 04:49F8 player_command_auto_pause
; WHAT IT DOES: The auto pause button.
; HOW: Nothing in a shuffle. Else bit 0 of CardPlayerAutoPause flips and the button is painted to match.
; WAITS: no.
; Entry: X, Y. Exit: as player_widget_paint_index's, or A the shuffle.
player_command_auto_pause:
    lda z:CardPlayerShuffle
    bne player_command_auto_pause_at0
    lda z:CardPlayerAutoPause
    eor #$01
    sta z:CardPlayerAutoPause
    tax
    lda #$11
    jsr player_widget_paint_index
player_command_auto_pause_at0:
    rts

; @card 04:4A09 player_leave_for_disc
; WHAT IT DOES: Button 7: waits for a disc and boots it, or with no data track on it starts the player again.
; HOW: The program list hidden, every widget but the place ($21) and the digits ($12-$1B) painted plain, the track
; sprite put out, the button lit. The pad's presses, the blink and the play cleared, and the next 20 bytes of zero
; page with them; no time shown, no track, the pad off. Then: cd_reset, and the disc lamp blinked until I is
; pressed. cd_stat 1 is tried, the button blinking, 15 frames apart, X counted up before each try; when X has
; come round to 0 without an answer of 0 it goes back to cd_reset. Then cd_contnts, and cd_dinfo 2 for every track from the first to the last: a data track
; (bit 2 of its fourth byte) goes to the reset through $E000. None: both lamps painted plain, the player's state
; cleared with its palette kept, the stack emptied and player_main_resume.
; WAITS: on the pad and the drive; does not return.
; Entry: X, Y; X is the counter of cd_stat's tries, pushed and pulled round each. Exit: does not return.
player_leave_for_disc:
    stz z:CardPlayerProgramShown
    cla
player_leave_for_disc_at0:
    cmp #$21
    beq player_leave_for_disc_at2
    cmp #$12
    bcc player_leave_for_disc_at1
    cmp #$1C
    bcc player_leave_for_disc_at2
player_leave_for_disc_at1:
    jsr player_widget_plain
player_leave_for_disc_at2:
    inc a
    cmp #$3E
    bne player_leave_for_disc_at0
    jsr player_track_sprite_off
    lda #$07
    jsr player_widget_light
    stz a:CardPadPressed
    stz z:CardPlayerBlink
    stz z:CardPlayerPlaying
    tii ZeroPage+CardPlayerPlaying,ZeroPage+CardPlayerPaused,$0014
    jsr player_show_time
    stz z:CardPlayerShownTrack
    smb0 z:CardPlayerPadOff
player_leave_for_disc_at3:
    jsr cd_reset
player_leave_for_disc_at4:
    lda #$24
    bbr0 CardPlayerBlink,player_leave_for_disc_at5
    jsr player_widget_plain
    bra player_leave_for_disc_at6
player_leave_for_disc_at5:
    jsr player_widget_light
player_leave_for_disc_at6:
    lda a:CardPadPressed
    cmp #$01
    bne player_leave_for_disc_at4
    lda #$07
    jsr player_widget_mark
    lda #$24
    jsr player_widget_mark
    clx
player_leave_for_disc_at7:
    inx
    phx
    lda #$07
    bbr0 CardPlayerBlink,player_leave_for_disc_at8
    jsr player_widget_plain
    bra player_leave_for_disc_at9
player_leave_for_disc_at8:
    jsr player_widget_light
player_leave_for_disc_at9:
    lda #$01
    jsr cd_stat
    plx
    cmp #$00
    beq player_leave_for_disc_at10
    cpx #$00
    beq player_leave_for_disc_at3
    ldy #$0F
    jsr player_wait_frames
    bra player_leave_for_disc_at7
player_leave_for_disc_at10:
    jsr cd_contnts
    lda a:CardDiscFirstTrack
player_leave_for_disc_at11:
    pha
    sta z:CardAh
    lda #$02
    sta z:CardAl
    lda #$49
    sta z:CardBl
    lda #$20
    sta z:CardBh
    jsr cd_dinfo
    pla
    tst #$04,z:CardPlayerSubqIndex
    bne player_leave_for_disc_at13
    cmp a:CardDiscFirstTrack+1
    bcs player_leave_for_disc_at12
    sed
    clc
    adc #$01
    cld
    bra player_leave_for_disc_at11
player_leave_for_disc_at12:
    lda #$24
    jsr player_widget_plain
    lda #$07
    jsr player_widget_plain
    lda z:CardPlayerPalette
    pha
    jsr player_clear_state
    pla
    sta z:CardPlayerPalette
    ldx #$FF
    txs
    jmp player_main_resume
player_leave_for_disc_at13:
    jmp vec_cd_boot

; @card 04:4AC9 player_command_program_add
; WHAT IT DOES: The button that adds to the program: the shown track, or with none shown a stop.
; HOW: Refused in a shuffle, in a running program, and at 99 entries. A span is turned off first (and repeat
; flipped). With CardPlayerShownTrack 0 a 0 is entered, shown as $BC, but not first nor after another; else the
; track must be on the disc. The entry goes at the count, which becomes the last place and goes up; the program
; is then shown. A refused entry while stopped makes the disc's first track current.
; WAITS: for a button, in player_show_program.
; Entry: X, Y. Exit: as the path taken leaves them.
player_command_program_add:
    lda z:CardPlayerShuffle
    bne player_command_program_add_at5
    jsr player_busy_or_paused
    beq player_command_program_add_at0
    bbs1 CardPlayerProgramMode,player_command_program_add_at5
player_command_program_add_at0:
    ldy z:CardPlayerProgramCount
    cpy #$63
    bcs player_command_program_add_at5
    lda z:CardPlayerSpan
    beq player_command_program_add_at1
    phy
    jsr player_span_off
    jsr player_command_repeat
    ply
player_command_program_add_at1:
    lda z:CardPlayerShownTrack
    bne player_command_program_add_at2
    cpy #$00
    beq player_command_program_add_at6
    dey
    ldx a:CardPlayerProgram,y
    beq player_command_program_add_at6
    iny
    ldx #$BC
    stx z:CardPlayerShownTrack
    bra player_command_program_add_at3
player_command_program_add_at2:
    jsr player_check_track
    bcs player_command_program_add_at6
player_command_program_add_at3:
    sta a:CardPlayerProgram,y
    sty z:CardPlayerProgramLast
    inc z:CardPlayerProgramCount
    jsr player_busy_or_paused
    beq player_command_program_add_at4
    smb0 z:CardPlayerProgramShown
player_command_program_add_at4:
    jsr player_hide_time_mode
    bsr player_show_program
    jsr player_show_time_mode
player_command_program_add_at5:
    rts
player_command_program_add_at6:
    jsr player_busy_or_paused
    bne player_command_program_add_at5
    lda a:CardDiscFirstTrack
    sta z:CardPlayerTrack
    rts

; @card 04:4B23 player_show_program
; WHAT IT DOES: Shows the program for three seconds or until a button: its count, total time and squares.
; HOW: The place shown, then the count as packed decimal in its stead; CardPlayerProgramMode 1 and the program
; button lit; the total time copied to the clock, the program's squares marked; after the wait the index label
; put back, and with bit 0 of CardPlayerProgramShown set the squares of the play redrawn.
; WAITS: three seconds, or until a button.
; Entry: nothing. Exit: as the last call's.
player_show_program:
    bsr player_show_program_place
    lda z:CardPlayerProgramCount
    jsr vec_ex_binbcd
    sta z:CardPlayerShownIndex
    lda #$01
    sta z:CardPlayerProgramMode
    lda #$0B
    jsr player_widget_light
    jsr player_program_total_time
    tii ZeroPage+CardPlayerTimeSum,ZeroPage+CardPlayerShownMinutes,$0003
    jsr player_clear_program_display
    jsr player_mark_program
    lda #$03
    jsr player_wait_press
    bsr player_show_index_label
    bbr0 CardPlayerProgramShown,player_show_program_at0
    jsr player_clear_program_display
    jsr player_show_track_marks
player_show_program_at0:
    rts

; @card 04:4B76 player_command_program_clear
; WHAT IT DOES: The button that clears the program.
; HOW: Nothing without a program. With the program shown, the end flag is put right and the play button, or
; while paused the pause button, lit. The program goes, and the list is emptied; stopped, the disc's first
; track is taken. The squares, the program button and the clock are redrawn.
; WAITS: through the drive.
; Entry: X, Y. Exit: as player_update_time's, or A 0.
player_command_program_clear:
    lda z:CardPlayerProgramMode
    beq player_command_program_clear_at2
    bbr0 CardPlayerProgramShown,player_command_program_clear_at0
    jsr player_end_program_flag
    lda #$00
    clc
    adc z:CardPlayerPaused
    jsr player_widget_light
player_command_program_clear_at0:
    stz z:CardPlayerProgramMode
    jsr player_program_clear_list
    jsr player_busy_or_paused
    bne player_command_program_clear_at1
    jsr player_show_time_mode
    lda a:CardDiscFirstTrack
    sta z:CardPlayerTrack
    jsr player_track_start_times
player_command_program_clear_at1:
    jsr player_show_track_marks
    lda #$0B
    jsr player_widget_plain
    jsr player_update_time
player_command_program_clear_at2:
    rts

; @card 04:4BA9 player_command_digit
; WHAT IT DOES: A digit button: types a track number, two digits, within seven seconds.
; HOW: Nothing in a shuffle. With no digit still counting, CardPlayerDigits starts at 0. The digit in
; CardPlayerCommand shifts into it; stopped, it becomes the current track and the drive's position is shown at
; its start. CardPlayerCommand is set back to none.
; WAITS: for CardPlayerCommand to hold a digit, which it does on entry from the dispatch.
; Entry: X, Y. Exit: A $FF; X the digits typed, or as on entry in a shuffle; Y as the calls left it.
player_command_digit:
    lda z:CardPlayerShuffle
    bne player_command_digit_at2
    lda z:CardPlayerDigitTime
    bne player_command_digit_at0
    stz z:CardPlayerDigits
player_command_digit_at0:
    lda #$07
    sta z:CardPlayerDigitTime
player_command_digit_at1:
    lda z:CardPlayerCommand
    cmp #$12
    bcc player_command_digit_at1
    cmp #$1C
    bcs player_command_digit_at1
    sec
    sbc #$12
    sta z:CardPlayerDigit
    lda z:CardPlayerDigits
    asl a
    asl a
    asl a
    asl a
    clc
    adc z:CardPlayerDigit
    sta z:CardPlayerDigits
    tax
    jsr player_busy_or_paused
    bne player_command_digit_at2
    lda z:CardPlayerDigits
    sta z:CardPlayerTrack
    jsr player_track_start_times
    jsr player_position_to_track_start
player_command_digit_at2:
    lda #$FF
    sta z:CardPlayerCommand
    rts

; @card 04:55E8 player_leave_for_program17
; WHAT IT DOES: Button 8: leaves the player for the program in banks $17-$1B.
; HOW: The program list hidden, the widgets 0 to $11 painted plain and the button lit; cd_search to the first
; track without playing, its answer to player_drive_result. Interrupts off, bank 1 at $C000 for
; init_card_vectors, the stack emptied and card_start_program17 through $E133.
; WAITS: through cd_search; does not return.
; Entry: X, Y. Exit: does not return.
player_leave_for_program17:
    stz z:CardPlayerProgramShown
    cla
player_leave_for_program17_at0:
    jsr player_widget_plain
    inc a
    cmp #$12
    bne player_leave_for_program17_at0
    lda #$08
    jsr player_widget_light
    lda #$80
    sta z:CardBh
    lda a:CardDiscFirstTrack
    sta z:CardAl
    jsr cd_search
    jsr player_drive_result
    sei
    lda #$01
    tam #$40
    jsr init_card_vectors
    ldx #$FF
    txs
    jmp card_start_program17
