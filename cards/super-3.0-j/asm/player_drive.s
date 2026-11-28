; @card 04:41E4 player_start_play
; WHAT IT DOES: Starts playing: to the end of the current track in a program or a shuffle, else on from
; where the play was paused, or from the start of the current track.
; HOW: With bit 1 of CardPlayerProgramMode or CardPlayerShuffle set, and the track not $99, cd_play from
; here to the next track's start, and its answer to player_drive_result. Otherwise, paused, player_resume_play;
; else cd_search to the track, playing.
; WAITS: through cd_play and cd_search.
; Entry: X, Y. Exit: as player_drive_result's, or player_resume_play's.
player_start_play:
    lda z:CardPlayerProgramMode
    and #$02
    ora z:CardPlayerShuffle
    bne player_start_play_at0
    bra player_start_play_at1
player_start_play_at0:
    lda z:CardPlayerTrack
    cmp #$99
    beq player_start_play_at1
    jsr player_bcd_increment
    sta z:CardCl
    lda #$83
    sta z:CardDh
    lda #$C0
    sta z:CardBh
    jsr cd_play
    jsr player_drive_result
    rts
player_start_play_at1:
    bbs0 CardPlayerPaused,player_resume_play
    lda z:CardPlayerTrack
    sta z:CardAl
    lda #$82
    sta z:CardBh
    jsr cd_search
    jsr player_drive_result
    rts

; @card 04:421A player_resume_play
; WHAT IT DOES: Plays on from where the drive is to the end of the disc.
; HOW: cd_play with _BH $C0 and _DH $C3. Its answer is not looked at.
; WAITS: through cd_play.
; Entry: X, Y. Exit: as cd_play leaves them.
player_resume_play:
    lda #$C0
    sta z:CardBh
    lda #$C3
    sta z:CardDh
    jsr cd_play
    rts

; @card 04:4299 player_seek_track
; WHAT IT DOES: Moves the drive to the start of the current track, going to the disc's first track if the
; current one is not on it.
; HOW: In a program play (bit 1 of CardPlayerProgramMode) player_show_program_place first. A track not on the
; disc becomes the first, also at CardPlayerShownTrack. cd_search without playing, its answer to
; player_drive_result, then player_track_start_times.
; WAITS: through cd_search.
; Entry: X, Y. Exit: as player_track_start_times's.
player_seek_track:
    bbr1 CardPlayerProgramMode,player_seek_track_at0
    jsr player_show_program_place
player_seek_track_at0:
    lda z:CardPlayerTrack
    jsr player_check_track
    bcs player_seek_track_at2
player_seek_track_at1:
    sta z:CardAl
    lda #$80
    sta z:CardBh
    jsr cd_search
    jsr player_drive_result
    jsr player_track_start_times
    rts
player_seek_track_at2:
    lda a:CardDiscFirstTrack
    sta z:CardPlayerTrack
    sta z:CardPlayerShownTrack
    bra player_seek_track_at1

; @card 04:42BF player_drive_result
; WHAT IT DOES: Notes what a call to the drive says has happened to the disc or the drive.
; HOW: Answers $0B and $0D set bit 0 of CardPlayerDriveFlags, $1C and $21 bit 1. Otherwise, when
; CardCdNotReady is 4, cd_contnts is tried until it answers 0, and the disc's tracks and length are compared
; with those at CardPlayerDiscInfo through _AX and _BX: any difference sets bit 0.
; WAITS: while cd_contnts fails.
; Entry: A the drive's answer, X, Y. Exit: A, X, Y as the path leaves them. No caller reads its flags.
player_drive_result:
    cmp #$0D
    beq player_drive_result_at0
    cmp #$0B
    beq player_drive_result_at0
    cmp #$1C
    beq player_drive_result_at1
    cmp #$21
    beq player_drive_result_at1
    lda a:CardCdNotReady
    cmp #$04
    beq player_drive_result_at2
    rts
player_drive_result_at0:
    smb0 z:CardPlayerDriveFlags
    rts
player_drive_result_at1:
    smb1 z:CardPlayerDriveFlags
    rts
player_drive_result_at2:
    jsr cd_contnts
    cmp #$00
    bne player_drive_result_at2
    lda #$6A
    sta z:CardAl
    lda #$22
    sta z:CardAh
    lda #$70
    sta z:CardBl
    lda #$20
    sta z:CardBh
    cly
player_drive_result_at3:
    lda (CardAl),y
    cmp (CardBl),y
    bne player_drive_result_at0
    iny
    cpy #$05
    bcc player_drive_result_at3
    rts

; @card 04:48CE player_seek_span_from
; WHAT IT DOES: Moves the drive to where the span being repeated starts.
; HOW: CardPlayerSpanFrom copied to _AX and _BL, cd_search by time without playing, its answer to
; player_drive_result.
; WAITS: through cd_search.
; Entry: A, X, Y (pushed by the block move). Exit: as player_drive_result's.
player_seek_span_from:
    tii ZeroPage+CardPlayerSpanFrom,ZeroPage+CardAl,$0003
    lda #$40
    sta z:CardBh
    jsr cd_search
    jsr player_drive_result
    rts

; @card 04:4C8A player_read_subq
; WHAT IT DOES: Reads where the drive is.
; HOW: cd_subq to CardPlayerSubqStatus, its answer to player_drive_result.
; WAITS: through cd_subq.
; Entry: X, Y. Exit: as player_drive_result's.
player_read_subq:
    lda #$49
    sta z:CardBl
    lda #$20
    sta z:CardBh
    jsr vec_cd_subq
    jsr player_drive_result
    rts

; @card 04:55C5 player_reset_drive
; WHAT IT DOES: Resets the CD unit and reads the disc afresh.
; HOW: cd_reset; cd_stat 1 until it answers 0, 15 frames apart; cd_contnts; CardCdNotReady and
; CardPlayerDriveFlags cleared; the disc's tracks and length copied to CardPlayerDiscInfo.
; WAITS: until the drive is ready.
; Entry: nothing. Exit: as cd_contnts leaves the registers.
player_reset_drive:
    jsr cd_reset
player_reset_drive_at0:
    lda #$01
    jsr cd_stat
    cmp #$00
    beq player_reset_drive_at1
    ldy #$0F
    jsr player_wait_frames
    bra player_reset_drive_at0
player_reset_drive_at1:
    jsr cd_contnts
    stz a:CardCdNotReady
    stz z:CardPlayerDriveFlags
    tii CardDiscFirstTrack,ZeroPage+CardPlayerDiscInfo,$0005
    rts
