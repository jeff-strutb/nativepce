; @card 17:566D cdg_frame
; WHAT IT DOES: Once a frame: watches the subcode, acts on the pad, and follows the play.
; HOW: Only after a vertical blank (CardCdgFrame, cleared). The subcode byte the same as the frame before for 128
; frames: cdg_restart. A button: cdg_pad_act, then cdg_channel_if_shown, which it runs into (the JSR at $569E lies
; in cdg_numbers_if_shown's block). Else, playing and not paused: cdg_check_end, the track from CardCdgSubq shown,
; and cdg_numbers_if_shown, which it runs into.
; WAITS: as what it calls.
; Entry: nothing. Exit: as the path leaves them.
cdg_frame:
    lda z:CardCdgFrame
    beq cdg_frame_at3
    stz z:CardCdgFrame
    lda z:CardCdgSubcodeLast
    cmp z:CardCdgSubcodeBefore
    bne cdg_frame_at0
    inc z:CardCdgSameFrames
    bpl cdg_frame_at1
    jmp cdg_restart
cdg_frame_at0:
    sta z:CardCdgSubcodeBefore
    stz z:CardCdgSameFrames
cdg_frame_at1:
    lda a:CardPlayerPadKeys
    bne cdg_frame_at2
    bbr0 CardCdgPlaying,cdg_frame_at3
    bbs0 CardCdgPaused,cdg_frame_at3
    jsr cdg_check_end
    lda a:CardCdgSubq+1
    sta a:CardCdgTrack

; @card 17:5698 cdg_numbers_if_shown
; WHAT IT DOES: Shows the track and the time, if they are shown.
; HOW: Bit 0 of CardCdgTimeShown: a JMP to cdg_show_numbers. (Its block holds cdg_frame's JSR to cdg_pad_act at
; $569E, which runs into cdg_channel_if_shown.)
; WAITS: no.
; Entry: nothing. Exit: as cdg_show_numbers, or the test.
cdg_numbers_if_shown:
    bbr0 CardCdgTimeShown,cdg_frame_at3
    jmp cdg_show_numbers
cdg_frame_at2:
    jsr cdg_pad_act

; @card 17:56A1 cdg_channel_if_shown
; WHAT IT DOES: Shows the channel, the track and the time, if they are shown.
; HOW: Bit 0 of CardCdgTimeShown: cdg_show_channel.
; WAITS: no.
; Entry: nothing. Exit: as cdg_show_channel, or the test.
cdg_channel_if_shown:
    bbr0 CardCdgTimeShown,cdg_frame_at3
    jsr cdg_show_channel
cdg_frame_at3:
    rts

; @card 17:56A8 cdg_item_play
; WHAT IT DOES: The menu's play: plays from the pause, or plays the chosen track from its start.
; HOW: Paused: cdg_ring_reset, not paused, playing; the menu's lights and ex_sprdma while it shows; cdg_resume.
; Else, unless already playing: the same, then CardCdgPlayAfterSeek 1 and cdg_seek_track. Then cdg_subcode_start.
; WAITS: on the drive.
; Entry: nothing. Exit: A $10, or the test.
cdg_item_play:
    bbs0 CardCdgPaused,cdg_item_play_at1
    bbs0 CardCdgPlaying,cdg_item_play_at4
    jsr cdg_ring_reset
    stz z:CardCdgPaused
    smb0 z:CardCdgPlaying
    lda a:CardCdgMenuShown
    beq cdg_item_play_at0
    jsr cdg_menu_lights
    jsr ex_sprdma
cdg_item_play_at0:
    lda #$01
    sta a:CardCdgPlayAfterSeek
    jsr cdg_seek_track
    bra cdg_item_play_at3
cdg_item_play_at1:
    jsr cdg_ring_reset
    stz z:CardCdgPaused
    smb0 z:CardCdgPlaying
    lda a:CardCdgMenuShown
    beq cdg_item_play_at2
    jsr cdg_menu_lights
    jsr ex_sprdma
cdg_item_play_at2:
    jsr cdg_resume
cdg_item_play_at3:
    jsr cdg_subcode_start
cdg_item_play_at4:
    rts

; @card 17:56E3 cdg_item_pause
; WHAT IT DOES: The menu's pause.
; HOW: Only playing and not paused: cdg_ring_reset, cd_pause (X only pushed: 0), cdg_check_drive with its answer
; (A as it was, 2, where cd_pause leaves A alone), paused, and the menu's lights.
; WAITS: on the drive.
; Entry: A 2, the item doubled (cdg_menu_dispatch). Exit: as cdg_menu_lights, or the test.
cdg_item_pause:
    bbr0 CardCdgPlaying,cdg_item_pause_at0
    bbs0 CardCdgPaused,cdg_item_pause_at0
    jsr cdg_ring_reset
    jsr cd_pause
    jsr cdg_check_drive
    smb0 z:CardCdgPaused
    jsr cdg_menu_lights
cdg_item_pause_at0:
    rts

; @card 17:56F8 cdg_item_stop
; WHAT IT DOES: The menu's stop: goes back to the first track, paused at its start, and blanks the picture.
; HOW: Only playing: cdg_ring_reset, not playing nor paused; the menu's lights while it shows; cdg_seek_first and
; cdg_subcode_start; cdg_decode_pack until the subcode's track is the disc's first; cdg_ring_reset, that track
; chosen, cdg_track_start_time, cdg_numbers_if_shown and cdg_blank.
; WAITS: on the drive and the subcode.
; Entry: nothing. Exit: as cdg_blank, or the test.
cdg_item_stop:
    bbr0 CardCdgPlaying,cdg_item_stop_at2
    jsr cdg_ring_reset
    stz z:CardCdgPlaying
    stz z:CardCdgPaused
    lda a:CardCdgMenuShown
    beq cdg_item_stop_at0
    jsr cdg_menu_lights
cdg_item_stop_at0:
    jsr cdg_seek_first
    jsr cdg_subcode_start
cdg_item_stop_at1:
    jsr cdg_decode_pack
    lda a:CardCdgSubq+1
    cmp a:CardDiscFirstTrack
    bne cdg_item_stop_at1
    jsr cdg_ring_reset
    sta a:CardCdgTrack
    jsr cdg_track_start_time
    jsr cdg_numbers_if_shown
    jsr cdg_blank
cdg_item_stop_at2:
    rts

; @card 17:572B cdg_item_back
; WHAT IT DOES: The menu's back: the track before, or the start of this one.
; HOW: Stopped: the track before (none before the first) chosen, cdg_track_start_time and a JMP to
; cdg_numbers_if_shown. Playing: CardCdgPlayAfterSeek 1, 0 when paused; within the track's first three seconds the
; track before (at the first, nothing more is done), else this one again; cdg_ring_reset, the back icon lit at
; once, cdg_seek_track, cdg_subcode_start unless paused, and the icon unlit.
; WAITS: on the drive.
; Entry: nothing. Exit: as the path's last call.
cdg_item_back:
    lda a:CardCdgTrack
    bbr0 CardCdgPlaying,cdg_item_back_at4
    lda #$01
    sta a:CardCdgPlayAfterSeek
    bbr0 CardCdgPaused,cdg_item_back_at0
    stz a:CardCdgPlayAfterSeek
cdg_item_back_at0:
    lda a:CardCdgSubq+3
    bne cdg_item_back_at1
    lda a:CardCdgSubq+4
    cmp #$03
    bcs cdg_item_back_at1
    lda a:CardCdgTrack
    cmp a:CardDiscFirstTrack
    beq cdg_item_back_at3
    jsr cdg_bcd_decrement
    sta a:CardCdgTrack
cdg_item_back_at1:
    jsr cdg_ring_reset
    lda #$04
    jsr cdg_light_at_once
    jsr cdg_seek_track
    bbs0 CardCdgPaused,cdg_item_back_at2
    jsr cdg_subcode_start
cdg_item_back_at2:
    lda #$04
    jsr cdg_light_off
cdg_item_back_at3:
    rts
cdg_item_back_at4:
    cmp a:CardDiscFirstTrack
    beq cdg_item_back_at5
    jsr cdg_bcd_decrement
cdg_item_back_at5:
    sta a:CardCdgTrack
    jsr cdg_track_start_time
    jmp cdg_numbers_if_shown

; @card 17:577E cdg_item_forward
; WHAT IT DOES: The menu's forward: the next track; after the last, the first when repeating.
; HOW: Stopped: the next track (at the last, the first when repeating, else the last again) chosen,
; cdg_track_start_time and a JMP to cdg_numbers_if_shown. Playing: the next track (at the last and not repeating,
; nothing is done); cdg_ring_reset, the forward icon lit at once, CardCdgPlayAfterSeek 1 (0 when paused),
; cdg_seek_track, cdg_subcode_start unless paused, and the icon unlit.
; WAITS: on the drive.
; Entry: nothing. Exit: as the path's last call.
cdg_item_forward:
    lda a:CardCdgTrack
    bbr0 CardCdgPlaying,cdg_item_forward_at5
    lda a:CardCdgTrack
    cmp a:CardDiscFirstTrack+1
    bne cdg_item_forward_at0
    bbr0 CardCdgRepeat,cdg_item_forward_at4
    lda a:CardDiscFirstTrack
    bra cdg_item_forward_at1
cdg_item_forward_at0:
    jsr cdg_bcd_increment
cdg_item_forward_at1:
    sta a:CardCdgTrack
    jsr cdg_ring_reset
    lda #$05
    jsr cdg_light_at_once
    lda #$01
    sta a:CardCdgPlayAfterSeek
    bbr0 CardCdgPaused,cdg_item_forward_at2
    stz a:CardCdgPlayAfterSeek
cdg_item_forward_at2:
    jsr cdg_seek_track
    bbs0 CardCdgPaused,cdg_item_forward_at3
    jsr cdg_subcode_start
cdg_item_forward_at3:
    lda #$05
    jsr cdg_light_off
cdg_item_forward_at4:
    rts
cdg_item_forward_at5:
    cmp a:CardDiscFirstTrack+1
    beq cdg_item_forward_at6
    jsr cdg_bcd_increment
    bra cdg_item_forward_at7
cdg_item_forward_at6:
    bbr0 CardCdgRepeat,cdg_item_forward_at7
    lda a:CardDiscFirstTrack
cdg_item_forward_at7:
    sta a:CardCdgTrack
    jsr cdg_track_start_time
    jmp cdg_numbers_if_shown

; @card 17:57D5 cdg_item_channel_up
; WHAT IT DOES: The menu's channel up, to 15 at most.
; HOW: CardCdgChannel's channel plus one in four bits; 0 (past 15) becomes 15; then a JMP to cdg_channel_if_shown.
; WAITS: no.
; Entry: nothing. Exit: as cdg_channel_if_shown.
cdg_item_channel_up:
    lda z:CardCdgChannel
    lsr a
    lsr a
    inc a
    and #$0F
    bne cdg_item_channel_up_at0
    lda #$0F
    bra cdg_item_channel_up_at0

; @card 17:57E2 cdg_item_channel_down
; WHAT IT DOES: The menu's channel down, to 1 at least.
; HOW: CardCdgChannel's channel less one in four bits; 0 becomes 1; then a JMP to cdg_channel_if_shown.
; WAITS: no.
; Entry: nothing. Exit: as cdg_channel_if_shown.
cdg_item_channel_down:
    lda z:CardCdgChannel
    lsr a
    lsr a
    dec a
    and #$0F
    bne cdg_item_channel_up_at0
    lda #$01
cdg_item_channel_up_at0:
    asl a
    asl a
    sta z:CardCdgChannel
    jmp cdg_channel_if_shown

; @card 17:57F4 cdg_item_time
; WHAT IT DOES: The menu's time: on a new press, the time shown goes from none to the track's to the disc's and back.
; HOW: No new press of the first pad: a JMP to cdg_numbers_if_shown. CardCdgTimeChoice past 3 (bit 2): back to 0
; and a JMP to cdg_menu_lights. Else plus 3 with bit 0 set (0, 3, 7), into CardCdgTimeChoice and
; CardCdgTimeShown; the menu's lights; then TXA: cdg_numbers_reset when the X the lights leave (CardCdgRepeat,
; not the choice kept before them) is 0; and a JMP to cdg_numbers_if_shown.
; WAITS: no.
; Entry: nothing. Exit: as the path's last call.
cdg_item_time:
    lda a:CardPadPressed
    beq cdg_item_time_at0
    bbs2 CardCdgTimeChoice,cdg_item_time_at1
    lda z:CardCdgTimeChoice
    tax
    clc
    adc #$03
    ora #$01
    sta z:CardCdgTimeChoice
    sta z:CardCdgTimeShown
    jsr cdg_menu_lights
    txa
    bne cdg_item_time_at0
    jsr cdg_numbers_reset
cdg_item_time_at0:
    jmp cdg_numbers_if_shown
cdg_item_time_at1:
    stz z:CardCdgTimeChoice
    jmp cdg_menu_lights

; @card 17:5819 cdg_item_repeat
; WHAT IT DOES: The menu's repeat: on a new press, turns it on or off.
; HOW: A new press of the first pad: bit 0 of CardCdgRepeat flipped and the menu's lights. Then a JMP to
; cdg_numbers_if_shown.
; WAITS: no.
; Entry: nothing. Exit: as cdg_numbers_if_shown.
cdg_item_repeat:
    lda a:CardPadPressed
    beq cdg_item_repeat_at0
    lda z:CardCdgRepeat
    eor #$01
    sta z:CardCdgRepeat
    jsr cdg_menu_lights
cdg_item_repeat_at0:
    jmp cdg_numbers_if_shown

; @card 17:582A cdg_item_disc
; WHAT IT DOES: The menu's disc item, also where a drive error or a stopped subcode leads: waits for a disc and
; button I, then starts again; a disc with a data track goes to the card's reset.
; HOW: The subcode watch cleared, cdg_ring_reset, channel 1, track 1 chosen and in CardCdgSubq, the subcode's track
; and disc times cleared; cdg_show_channel, cdg_lights_clear, cdg_blank, the disc icon lit (palette 3),
; cdg_cursor_put and ex_sprdma. Then: cd_reset, the first pad's new presses cleared and waited on until they are I
; alone; cd_stat 1 (X the try, pushed around it) up to 255 times 16 frames apart until it answers 0, else cd_reset
; again. cd_contnts; cd_dinfo 2 of each track from the first to the last into CardCdgTrackInfo: a data track goes to
; vec_cd_boot ($E000); none, cdg_seek_first and a JMP to cdg_start ($4000).
; WAITS: on the user and the drive.
; Entry: nothing. Exit: does not return. The X and Y the calls are given after cd_stat are those the calls before
; leave (only pushed).
cdg_item_disc:
    stz z:CardCdgSameFrames
    stz z:CardCdgSubcodeLast
    stz z:CardCdgSubcodeBefore
    jsr cdg_ring_reset
    lda #$04
    sta z:CardCdgChannel
    lda #$01
    sta a:CardCdgTrack
    sta a:CardCdgSubq+1
    stz a:CardCdgSubq+3
    stz a:CardCdgSubq+4
    stz a:CardCdgSubq+5
    stz a:CardCdgSubq+7
    stz a:CardCdgSubq+8
    stz a:CardCdgSubq+9
    jsr cdg_show_channel
    jsr cdg_lights_clear
    jsr cdg_blank
    lda #$0A
    ldx #$03
    jsr cdg_light
    jsr cdg_cursor_put
    jsr ex_sprdma
cdg_item_disc_at0:
    jsr cd_reset
    stz a:CardPadPressed
cdg_item_disc_at1:
    lda a:CardPadPressed
    cmp #$01
    bne cdg_item_disc_at1
    clx
cdg_item_disc_at2:
    inx
    phx
    lda #$01
    jsr cd_stat
    plx
    cmp #$00
    beq cdg_item_disc_at3
    cpx #$00
    beq cdg_item_disc_at0
    ldy #$10
    jsr cdg_wait_frames
    bra cdg_item_disc_at2
cdg_item_disc_at3:
    jsr cd_contnts
    lda a:CardDiscFirstTrack
cdg_item_disc_at4:
    pha
    sta z:CardAh
    lda #$02
    sta z:CardAl
    lda #$B2
    sta z:CardBl
    lda #$3D
    sta z:CardBh
    jsr cd_dinfo
    pla
    tst #$04,a:CardCdgTrackInfo+3
    bne cdg_item_disc_at6
    cmp a:CardDiscFirstTrack+1
    bcs cdg_item_disc_at5
    sed
    clc
    adc #$01
    cld
    bra cdg_item_disc_at4
cdg_item_disc_at5:
    jsr cdg_seek_first
    jmp cdg_start
cdg_item_disc_at6:
    jmp vec_cd_boot

; @card 17:58C0 cdg_item_leave
; WHAT IT DOES: The menu's last item: back to the CD player.
; HOW: cdg_lights_clear, its icon lit at once, and cdg_leave, which it runs into.
; WAITS: as cdg_leave.
; Entry: nothing. Exit: does not return.
cdg_item_leave:
    jsr cdg_lights_clear
    lda #$0B
    jsr cdg_light_at_once

; @card 17:58C8 cdg_leave
; WHAT IT DOES: Leaves for the CD player, the disc at the start of its first track, paused.
; HOW: cdg_ring_reset, cdg_blank, the first track chosen and cdg_seek_track without play; SEI, the CD unit's
; interrupts off, the scroll 0; bank 1 at MPR6, init_card_vectors (X and Y only pushed by its block move: 0) and
; init_card_hardware; the stack emptied and a JMP to card_start_player ($E12C), the reset's start of the CD player.
; WAITS: on the drive.
; Entry: nothing (cdg_check_end branches here at the disc's end when not repeating). Exit: does not return.
cdg_leave:
    jsr cdg_ring_reset
    jsr cdg_blank
    lda a:CardDiscFirstTrack
    sta a:CardCdgTrack
    stz a:CardCdgPlayAfterSeek
    jsr cdg_seek_track
    sei
    stz a:CdIrqControl
    stz a:CardScrollX
    stz a:CardScrollXHi
    stz a:CardScrollY
    stz a:CardScrollYHi
    lda #$01
    tam #$40
    jsr init_card_vectors
    jsr init_card_hardware
    ldx #$FF
    txs
    jmp card_start_player

; @card 17:58FA cdg_check_end
; WHAT IT DOES: At the disc's end: plays it again from the first track when repeating, else leaves for the CD player.
; HOW: The subcode's disc time against CardCdgDiscLast, minutes, seconds and frames, each at least its own. At the
; end: not repeating, a branch to cdg_leave; repeating, cdg_item_stop and cdg_item_play.
; WAITS: on the drive.
; Entry: nothing. Exit: as the path leaves them.
cdg_check_end:
    lda a:CardCdgSubq+7
    cmp a:CardCdgDiscLast
    bcc cdg_check_end_at0
    lda a:CardCdgSubq+8
    cmp a:CardCdgDiscLast+1
    bcc cdg_check_end_at0
    lda a:CardCdgSubq+9
    cmp a:CardCdgDiscLast+2
    bcc cdg_check_end_at0
    bbr0 CardCdgRepeat,cdg_leave
    jsr cdg_item_stop
    jsr cdg_item_play
cdg_check_end_at0:
    rts

; @card 17:591C cdg_bcd_increment
; WHAT IT DOES: Adds one to a packed decimal byte: a copy of bank 4's player_bcd_increment (04:4EA8), its bytes
; the same and counted once; the C of bank 17 calls that routine's.
; HOW: ADC #1 with the decimal flag set.
; WAITS: no (the decimal flag is set inside).
; Entry: A. Exit: A one more, N, Z, C from the addition. X, Y, V kept.
cdg_bcd_increment:
    sed
    clc
    adc #$01
    cld
    rts

; @card 17:5922 cdg_bcd_decrement
; WHAT IT DOES: Takes one from a packed decimal byte: a copy of bank 4's player_bcd_decrement (04:4EAE), its
; bytes the same and counted once; the C of bank 17 calls that routine's.
; HOW: SBC #1 with the decimal flag set.
; WAITS: no (the decimal flag is set inside).
; Entry: A. Exit: A one less, N, Z, C from the subtraction. X, Y, V kept.
cdg_bcd_decrement:
    sed
    sec
    sbc #$01
    cld
    rts

; @card 17:5928 cdg_resume
; WHAT IT DOES: Plays on from where the disc is, to the end of the disc.
; HOW: _BH $C0, _DH $C3 and cd_play (A $C3; X only pushed: 0); a JMP to cdg_check_drive with its answer.
; WAITS: on the drive.
; Entry: nothing. Exit: as cdg_check_drive.
cdg_resume:
    lda #$C0
    sta z:CardBh
    lda #$C3
    sta z:CardDh
    jsr cd_play
    jmp cdg_check_drive

; @card 17:5936 cdg_seek_track
; WHAT IT DOES: Seeks to the chosen track, and plays or pauses there; then the times from its start.
; HOW: _BH $80 (by track) with CardCdgPlayAfterSeek in bit 1, _AL the track; cd_search (A the track; X only
; pushed: 0), cdg_check_drive with its answer; then cdg_track_start_time, which it runs into.
; WAITS: on the drive.
; Entry: nothing. Exit: as cdg_track_start_time.
cdg_seek_track:
    lda a:CardCdgPlayAfterSeek
    asl a
    ora #$80
    sta z:CardBh
    lda a:CardCdgTrack
    sta z:CardAl
    jsr cd_search
    jsr cdg_check_drive

; @card 17:5949 cdg_track_start_time
; WHAT IT DOES: Sets the times shown to the chosen track's start.
; HOW: The subcode's track time cleared; cd_dinfo 2 for the track (A $3C; X only pushed: 0) writes its start into
; the subcode's disc time; a JMP to cdg_check_drive with its answer.
; WAITS: on the drive.
; Entry: nothing. Exit: as cdg_check_drive.
cdg_track_start_time:
    stz a:CardCdgSubq+3
    stz a:CardCdgSubq+4
    stz a:CardCdgSubq+5
    lda #$02
    sta z:CardAl
    lda a:CardCdgTrack
    sta z:CardAh
    lda #$E3
    sta z:CardBl
    lda #$3C
    sta z:CardBh
    jsr cd_dinfo
    jmp cdg_check_drive

; @card 17:5969 cdg_wait_disc
; WHAT IT DOES: Waits for the drive to be ready, then stops there with the first track chosen.
; HOW: cd_test_unit (X only pushed: 0) until it answers well; an answer of 4 tries again, any other failure
; returns. Ready: not playing nor paused, CardCdgPlayAfterSeek 0, cd_contnts, the first track chosen, and a JMP to
; cdg_track_start_time.
; WAITS: on the drive.
; Entry: nothing. Exit: failed: C 1, A the answer. Else as cdg_track_start_time.
cdg_wait_disc:
    jsr cd_test_unit
    bcc cdg_wait_disc_at0
    cmp #$04
    beq cdg_wait_disc
    rts
cdg_wait_disc_at0:
    stz z:CardCdgPlaying
    stz z:CardCdgPaused
    stz a:CardCdgPlayAfterSeek
    jsr cd_contnts
    lda a:CardDiscFirstTrack
    sta a:CardCdgTrack
    jmp cdg_track_start_time

; @card 17:5986 cdg_menu_start
; WHAT IT DOES: Starts the menu: the disc's end worked out, the drive waited on, the numbers and the menu shown.
; HOW: The subcode watch cleared; cdg_disc_last, ex_sproff, channel 1, ex_satclr, cdg_wait_disc, ex_spron; nothing
; shown, cdg_numbers_reset; item 0 and the cursor at $118, $54; cdg_menu_toggle, then cdg_show_channel, which it
; runs into.
; WAITS: on the drive.
; Entry: nothing. Exit: as cdg_show_channel.
cdg_menu_start:
    stz z:CardCdgSameFrames
    stz z:CardCdgSubcodeLast
    stz z:CardCdgSubcodeBefore
    jsr cdg_disc_last
    jsr ex_sproff
    lda #$04
    sta z:CardCdgChannel
    jsr ex_satclr
    jsr cdg_wait_disc
    jsr ex_spron
    stz z:CardCdgTimeShown
    jsr cdg_numbers_reset
    stz a:CardCdgMenuItem
    lda #$18
    sta a:CardCdgCursorX
    lda #$01
    sta a:CardCdgCursorXHi
    lda #$54
    sta a:CardCdgCursorY
    stz a:CardCdgCursorYHi
    jsr cdg_menu_toggle

; @card 17:59BC cdg_show_channel
; WHAT IT DOES: Shows the channel's two digits, then the track and the time.
; HOW: The number sprites' Y and attribute, from sprite table entry 1; the channel made packed decimal by
; ex_binbcd (X only pushed: 0) and kept in Y; its low digit at X $E0 and its high at $D8 by sat_put_sprite; then
; cdg_show_numbers, which it runs into.
; WAITS: no.
; Entry: nothing. Exit: as cdg_show_numbers.
cdg_show_channel:
    lda #$38
    sta a:CardSprite
    stz a:CardSpriteYHi
    stz a:CardSpriteAttributeHi
    lda #$01
    sta a:CardSatFlag
    lda z:CardCdgChannel
    lsr a
    lsr a
    jsr ex_binbcd
    tay
    and #$0F
    asl a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$E0
    sta a:CardSpriteX
    stz a:CardSpriteXHi
    jsr sat_put_sprite
    tya
    and #$F0
    lsr a
    lsr a
    lsr a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$D8
    sta a:CardSpriteX
    stz a:CardSpriteXHi
    jsr sat_put_sprite

; @card 17:59FF cdg_show_numbers
; WHAT IT DOES: Shows the chosen track and the time chosen.
; HOW: From sprite table entry 4: the track's two digits at X $108 and $100; the byte CardCdgTimeShown on in
; CardCdgSubq (the seconds) at $138 and $130; an entry skipped; the byte before it (the minutes) at $120 and $118;
; each by sat_put_sprite with the byte in Y. A JMP to ex_sprdma.
; WAITS: no.
; Entry: nothing. Exit: as ex_sprdma.
cdg_show_numbers:
    lda #$38
    sta a:CardSprite
    stz a:CardSpriteYHi
    stz a:CardSpriteAttributeHi
    lda #$04
    sta a:CardSatFlag
    lda a:CardCdgTrack
    tay
    and #$0F
    asl a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$08
    sta a:CardSpriteX
    lda #$01
    sta a:CardSpriteXHi
    jsr sat_put_sprite
    tya
    and #$F0
    lsr a
    lsr a
    lsr a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$00
    sta a:CardSpriteX
    lda #$01
    sta a:CardSpriteXHi
    jsr sat_put_sprite
    ldx z:CardCdgTimeShown
    lda a:CardCdgSubq+1,x
    tay
    and #$0F
    asl a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$38
    sta a:CardSpriteX
    lda #$01
    sta a:CardSpriteXHi
    jsr sat_put_sprite
    tya
    and #$F0
    lsr a
    lsr a
    lsr a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$30
    sta a:CardSpriteX
    lda #$01
    sta a:CardSpriteXHi
    jsr sat_put_sprite
    inc a:CardSatFlag
    lda a:CardCdgSubq,x
    tay
    and #$0F
    asl a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$20
    sta a:CardSpriteX
    lda #$01
    sta a:CardSpriteXHi
    jsr sat_put_sprite
    tya
    and #$F0
    lsr a
    lsr a
    lsr a
    clc
    adc #$80
    sta a:CardSpritePattern
    lda #$18
    sta a:CardSpriteX
    lda #$01
    sta a:CardSpriteXHi
    jsr sat_put_sprite
    jmp ex_sprdma

; @card 17:5AB0 cdg_menu_run
; WHAT IT DOES: Runs a menu item.
; HOW: The item doubled into X and cdg_menu_dispatch.
; WAITS: as the item.
; Entry: A the item (cdg_pad_act jumps here). Exit: as the item.
cdg_menu_run:
    asl a
    tax
    jsr cdg_menu_dispatch
    rts

; @card 17:5AB6 cdg_menu_dispatch
; WHAT IT DOES: Jumps to a menu item's routine.
; HOW: JMP through CardCdgMenuItems at X: the C reads the word, low byte first, and dispatches on it; the table is
; the card's ROM, so its last entry is the default.
; WAITS: as the item.
; Entry: X the item doubled. Exit: as the item.
cdg_menu_dispatch:
    jmp (CardCdgMenuItems,x)

; @card 17:5ACF cdg_pad_act
; WHAT IT DOES: Acts on the pad's buttons: I runs the item, SELECT shows or hides the menu, a direction moves the
; cursor.
; HOW: I: with the menu shown, a JMP to cdg_menu_run with the item ($5AB0). SELECT: a JMP to
; cdg_menu_toggle_on_press. Else, the menu shown: the first of left, down, right and up held, as 3, 2, 1 or 0, in
; CardCdgDirection; the item four times plus it indexes CardCdgMenuMoves; an item there is the cursor's, put in
; place by cdg_cursor_place and cdg_cursor_put.
; WAITS: as what it runs.
; Entry: A the buttons. Exit: as the path leaves them.
cdg_pad_act:
    tax
    and #$01
    beq cdg_pad_act_at0
    lda a:CardCdgMenuShown
    beq cdg_pad_act_at1
    lda a:CardCdgMenuItem
    jmp cdg_menu_run
cdg_pad_act_at0:
    txa
    and #$04
    beq cdg_pad_act_at2
    jmp cdg_menu_toggle_on_press
cdg_pad_act_at1:
    jmp cdg_pad_act_at4
cdg_pad_act_at2:
    lda a:CardCdgMenuShown
    beq cdg_pad_act_at1
    txa
    and #$F0
    beq cdg_pad_act_at1
    sta z:CardCdgDirection
    lda #$03
    bbs7 CardCdgDirection,cdg_pad_act_at3
    lda #$02
    bbs6 CardCdgDirection,cdg_pad_act_at3
    lda #$01
    bbs5 CardCdgDirection,cdg_pad_act_at3
    bbr4 CardCdgDirection,cdg_pad_act_at4
    cla
cdg_pad_act_at3:
    sta z:CardCdgDirection
    lda a:CardCdgMenuItem
    asl a
    asl a
    clc
    adc z:CardCdgDirection
    tay
    lda a:CardCdgMenuMoves,y
    cmp #$FF
    beq cdg_pad_act_at4
    sta a:CardCdgMenuItem
    jsr cdg_cursor_place
    jsr cdg_cursor_put
cdg_pad_act_at4:
    rts

; @card 17:5B25 cdg_cursor_put
; WHAT IT DOES: Puts the menu's cursor sprite, and sends the sprites unless the numbers will.
; HOW: The sprite from CardCdgCursorY and CardCdgCursorX, its pattern and attribute from the first of
; CardCdgMenuSpritesStart; put by sat_put_sprite at entry 11 (Y only pushed and pulled by it: 0). Unless bit 0 of
; CardCdgTimeShown, a JMP to ex_sprdma.
; WAITS: no.
; Entry: nothing. Exit: as ex_sprdma, or the test.
cdg_cursor_put:
    lda a:CardCdgCursorY
    sta a:CardSprite
    lda a:CardCdgCursorYHi
    sta a:CardSpriteYHi
    lda a:CardCdgCursorX
    sta a:CardSpriteX
    lda a:CardCdgCursorXHi
    sta a:CardSpriteXHi
    lda a:CardCdgMenuSpritesStart+4
    sta a:CardSpritePattern
    lda a:CardCdgMenuSpritesStart+5
    sta a:CardSpritePatternHi
    lda a:CardCdgMenuSpritesStart+6
    sta a:CardSpriteAttribute
    lda a:CardCdgMenuSpritesStart+7
    sta a:CardSpriteAttributeHi
    lda #$0B
    sta a:CardSatFlag
    jsr sat_put_sprite
    bbs0 CardCdgTimeShown,cdg_cursor_put_at0
    jmp ex_sprdma
cdg_cursor_put_at0:
    rts

; @card 17:5B64 cdg_cursor_place
; WHAT IT DOES: Puts the cursor where an item's is.
; HOW: The item times four indexes CardCdgCursorPlaces: X low and high to CardCdgCursorX, then Y to CardCdgCursorY.
; WAITS: no.
; Entry: A the item. Exit: A the last byte, Y its offset.
cdg_cursor_place:
    asl a
    asl a
    tay
    lda a:CardCdgCursorPlaces,y
    sta a:CardCdgCursorX
    iny
    lda a:CardCdgCursorPlaces,y
    sta a:CardCdgCursorXHi
    iny
    lda a:CardCdgCursorPlaces,y
    sta a:CardCdgCursorY
    iny
    lda a:CardCdgCursorPlaces,y
    sta a:CardCdgCursorYHi
    rts

; @card 17:5B83 cdg_menu_toggle_on_press
; WHAT IT DOES: Shows or hides the menu on a new press.
; HOW: A new press of the first pad: cdg_menu_toggle, which it runs into.
; WAITS: no.
; Entry: nothing (cdg_pad_act jumps here). Exit: as cdg_menu_toggle, or the test.
cdg_menu_toggle_on_press:
    lda a:CardPadPressed
    beq cdg_menu_toggle_on_press_at0

; @card 17:5B88 cdg_menu_toggle
; WHAT IT DOES: Shows the menu if it is hidden, hides it if it shows.
; HOW: CardCdgMenuShown flipped; shown, cdg_menu_show, which it runs into. Hidden (at $5BAC, in cdg_menu_show's
; block): the menu sprites' Y words zeroed and sent by cdg_menu_sprites_out; the time chosen shown again; unless it
; is shown, cdg_numbers_hide and a JMP to ex_sprdma.
; WAITS: no.
; Entry: nothing. Exit: as the path leaves them.
cdg_menu_toggle:
    lda a:CardCdgMenuShown
    eor #$01
    sta a:CardCdgMenuShown
    beq cdg_menu_toggle_at0

; @card 17:5B92 cdg_menu_show
; WHAT IT DOES: Shows the menu, with at least the track's time.
; HOW: CardCdgTimeShown kept in CardCdgTimeChoice and shown with bits 0 and 1 set; cdg_numbers_reset; the menu's
; sprites from CardCdgMenuSpritesStart, and a JMP to cdg_menu_lights.
; WAITS: no.
; Entry: nothing. Exit: as cdg_menu_lights.
cdg_menu_show:
    lda z:CardCdgTimeShown
    sta z:CardCdgTimeChoice
    ora #$03
    sta z:CardCdgTimeShown
    jsr cdg_numbers_reset
    cly
cdg_menu_show_at0:
    lda a:CardCdgMenuSpritesStart,y
    sta a:CardCdgMenuSprites,y
    iny
    cpy #$68
    bne cdg_menu_show_at0
    jmp cdg_menu_lights
cdg_menu_toggle_at0:
    cly
cdg_menu_show_at1:
    cla
    sta a:CardCdgMenuSprites,y
    iny
    sta a:CardCdgMenuSprites,y
    tya
    clc
    adc #$07
    tay
    cpy #$68
    bne cdg_menu_show_at1
    jsr cdg_menu_sprites_out
    lda z:CardCdgTimeChoice
    sta z:CardCdgTimeShown
    bbs0 CardCdgTimeShown,cdg_menu_toggle_on_press_at0
    jsr cdg_numbers_hide
    jmp ex_sprdma
cdg_menu_toggle_on_press_at0:
    rts

; @card 17:5BCF cdg_menu_sprites_out
; WHAT IT DOES: Writes the menu's 13 sprites to the sprite table, from entry 11.
; HOW: The VRAM write address $0F2C (chosen through CardVdcReg with ST0), then CardCdgMenuSprites a word at a time.
; WAITS: no.
; Entry: nothing. Exit: A the last byte, Y $68.
cdg_menu_sprites_out:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda #$2C
    sta a:VdcDataLo
    lda #$0F
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    cly
cdg_menu_sprites_out_at0:
    lda a:CardCdgMenuSprites,y
    sta a:VdcDataLo
    iny
    lda a:CardCdgMenuSprites,y
    sta a:VdcDataHi
    iny
    cpy #$68
    bne cdg_menu_sprites_out_at0
    rts

; @card 17:5BF9 cdg_menu_lights
; WHAT IT DOES: Lights the menu's icons as the player stands: play, pause, the time chosen and repeat.
; HOW: Icon 0 with palette playing EOR paused, icon 2 with paused, icon 8 with the time chosen (0, 1 for the
; track's, 2 for the disc's), icon 9 with repeat, each by cdg_light; a JMP to cdg_cursor_put.
; WAITS: no.
; Entry: nothing. Exit: X CardCdgRepeat, loaded for its icon (cdg_item_time tests it); the rest as
; cdg_cursor_put.
cdg_menu_lights:
    lda z:CardCdgPlaying
    eor z:CardCdgPaused
    tax
    cla
    jsr cdg_light
    lda #$02
    ldx z:CardCdgPaused
    jsr cdg_light
    lda z:CardCdgTimeChoice
    beq cdg_menu_lights_at0
    clc
    adc #$01
    lsr a
    lsr a
cdg_menu_lights_at0:
    tax
    lda #$08
    jsr cdg_light
    lda #$09
    ldx z:CardCdgRepeat
    jsr cdg_light
    jmp cdg_cursor_put

; @card 17:5C22 cdg_light
; WHAT IT DOES: Gives a menu icon a palette, and sends the menu's sprites.
; HOW: The icon times 8 indexes the attribute byte of CardCdgMenuSprites' next sprite; the palette with bit 7 (in
; front) stored there, and for icon 0 in the sprite after too (play is two sprites); a branch to
; cdg_menu_sprites_out.
; WAITS: no.
; Entry: A the icon, X the palette. Exit: as cdg_menu_sprites_out.
cdg_light:
    asl a
    asl a
    asl a
    tay
    txa
    ora #$80
    sta a:CardCdgMenuSprites+14,y
    cpy #$00
    bne cdg_light_at0
    tya
    clc
    adc #$08
    tay
    txa
    ora #$80
    sta a:CardCdgMenuSprites+14,y
cdg_light_at0:
    bra cdg_menu_sprites_out

; @card 17:5C3D cdg_light_at_once
; WHAT IT DOES: Lights a menu icon and sends the sprites at once, whether or not the numbers show.
; HOW: cdg_light with palette 1; cdg_cursor_put with CardCdgTimeShown 0 for the time (pushed and pulled back).
; WAITS: no.
; Entry: A the icon. Exit: A CardCdgTimeShown.
cdg_light_at_once:
    ldx #$01
    jsr cdg_light
    lda z:CardCdgTimeShown
    pha
    stz z:CardCdgTimeShown
    jsr cdg_cursor_put
    pla
    sta z:CardCdgTimeShown
    rts

; @card 17:5C4E cdg_light_off
; WHAT IT DOES: Unlights a menu icon.
; HOW: cdg_light with palette 0, and a JMP to cdg_cursor_put.
; WAITS: no.
; Entry: A the icon. Exit: as cdg_cursor_put.
cdg_light_off:
    clx
    jsr cdg_light
    jmp cdg_cursor_put

; @card 17:5C55 cdg_lights_clear
; WHAT IT DOES: Stops everything the menu lights: not playing, paused or repeating, no time chosen.
; HOW: CardCdgPlaying, CardCdgPaused, CardCdgRepeat and CardCdgTimeChoice cleared, and cdg_menu_lights.
; WAITS: no.
; Entry: nothing. Exit: as cdg_menu_lights.
cdg_lights_clear:
    stz z:CardCdgPlaying
    stz z:CardCdgPaused
    stz z:CardCdgRepeat
    stz z:CardCdgTimeChoice
    jsr cdg_menu_lights
    rts

; @card 17:5C61 cdg_numbers_reset
; WHAT IT DOES: Puts the number sprites back as they start, and sends them.
; HOW: CardCdgNumberSpritesStart copied to CardCdgNumberSprites; a branch to cdg_number_sprites_out.
; WAITS: no.
; Entry: nothing. Exit: as cdg_number_sprites_out.
cdg_numbers_reset:
    cly
cdg_numbers_reset_at0:
    lda a:CardCdgNumberSpritesStart,y
    sta a:CardCdgNumberSprites,y
    iny
    cpy #$58
    bne cdg_numbers_reset_at0
    bra cdg_number_sprites_out

; @card 17:5C6F cdg_numbers_hide
; WHAT IT DOES: Hides the number sprites.
; HOW: Their Y words zeroed; then cdg_number_sprites_out, which it runs into.
; WAITS: no.
; Entry: nothing. Exit: as cdg_number_sprites_out.
cdg_numbers_hide:
    cly
cdg_numbers_hide_at0:
    cla
    sta a:CardCdgNumberSprites,y
    iny
    sta a:CardCdgNumberSprites,y
    tya
    clc
    adc #$07
    tay
    cpy #$58
    bne cdg_numbers_hide_at0

; @card 17:5C81 cdg_number_sprites_out
; WHAT IT DOES: Writes the 11 number sprites to the sprite table's first entries.
; HOW: The VRAM write address $0F00 (chosen through CardVdcReg with ST0), then CardCdgNumberSprites a word at a time.
; WAITS: no.
; Entry: nothing (cdg_numbers_reset branches here). Exit: A the last byte, Y $58.
cdg_number_sprites_out:
    lda #$00
    sta z:CardVdcReg
    st0 #$00
    lda #$00
    sta a:VdcDataLo
    lda #$0F
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    st0 #$02
    cly
cdg_number_sprites_out_at0:
    lda a:CardCdgNumberSprites,y
    sta a:VdcDataLo
    iny
    lda a:CardCdgNumberSprites,y
    sta a:VdcDataHi
    iny
    cpy #$58
    bne cdg_number_sprites_out_at0
    rts

; @card 17:5CAB cdg_blank
; WHAT IT DOES: Blanks the picture.
; HOW: cdg_wait_frame, cdg_set_colors and cdg_fill_screen 0.
; WAITS: for a vertical blank.
; Entry: nothing. Exit: as cdg_fill_screen.
cdg_blank:
    jsr cdg_wait_frame
    jsr cdg_set_colors
    cla
    jsr cdg_fill_screen
    rts

; @card 17:5CB6 cdg_wait_frames
; WHAT IT DOES: Waits for a number of vertical blanks.
; HOW: cdg_wait_frame Y times (256 for 0).
; WAITS: yes, for the vertical blanks.
; Entry: Y the frames. Exit: Y 0, Z 1.
cdg_wait_frames:
    jsr cdg_wait_frame
    dey
    bne cdg_wait_frames
    rts

; @card 17:5CBD cdg_disc_last
; WHAT IT DOES: Works out the disc's last frame: its length less one frame.
; HOW: CardDiscLength's minutes and seconds copied to CardCdgDiscLast; in decimal, its frames less one; past $74
; (a borrow), $74 and the seconds less one; past $59, $59 and the minutes less one.
; WAITS: no.
; Entry: nothing. Exit: A the last byte worked out, C from its compare.
cdg_disc_last:
    lda a:CardDiscLength
    sta a:CardCdgDiscLast
    lda a:CardDiscLength+1
    sta a:CardCdgDiscLast+1
    sed
    lda a:CardDiscLength+2
    sec
    sbc #$01
    sta a:CardCdgDiscLast+2
    cmp #$75
    bcc cdg_disc_last_at0
    lda #$74
    sta a:CardCdgDiscLast+2
    lda a:CardDiscLength+1
    sec
    sbc #$01
    sta a:CardCdgDiscLast+1
    cmp #$60
    bcc cdg_disc_last_at0
    lda #$59
    sta a:CardCdgDiscLast+1
    lda a:CardDiscLength
    sec
    sbc #$01
    sta a:CardCdgDiscLast
cdg_disc_last_at0:
    cld
    rts

; @card 17:5CF9 cdg_check_drive
; WHAT IT DOES: Starts the player again after an answer of the drive that means the disc has gone or cannot be read.
; HOW: The answer $0D, $0B, $1C, $04 or $21: cdg_restart ($5D0E). Else nothing.
; WAITS: as cdg_restart.
; Entry: A the drive's answer. Exit: A kept, Z and C from the last compare; or does not return.
cdg_check_drive:
    cmp #$0D
    beq cdg_restart
    cmp #$0B
    beq cdg_restart
    cmp #$1C
    beq cdg_restart
    cmp #$04
    beq cdg_restart
    cmp #$21
    beq cdg_restart
    rts

; @card 17:5D0E cdg_restart
; WHAT IT DOES: Shows the menu with the cursor on the disc item, and runs it.
; HOW: cdg_menu_show, item 9, cdg_cursor_place and cdg_cursor_put; a JMP to cdg_item_disc.
; WAITS: as cdg_item_disc.
; Entry: nothing (cdg_frame and cdg_check_drive go here). Exit: does not return.
cdg_restart:
    jsr cdg_menu_show
    lda #$09
    sta a:CardCdgMenuItem
    jsr cdg_cursor_place
    jsr cdg_cursor_put
    jmp cdg_item_disc

; @card 17:5D1F cdg_seek_first
; WHAT IT DOES: Seeks to the disc's first track and pauses there.
; HOW: The first track chosen, CardCdgPlayAfterSeek 0, and a JMP to cdg_seek_track.
; WAITS: on the drive.
; Entry: nothing. Exit: as cdg_seek_track.
cdg_seek_first:
    lda a:CardDiscFirstTrack
    sta a:CardCdgTrack
    stz a:CardCdgPlayAfterSeek
    jmp cdg_seek_track
