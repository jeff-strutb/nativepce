; @card 04:4226 player_track_start_times
; WHAT IT DOES: Fetches where the current track starts and where the track after it starts.
; HOW: Nothing for a track not on the disc. player_toc_entry puts the track's start in
; CardPlayerTrackStart, then the next number's in CardPlayerNextStart.
; WAITS: no.
; Entry: the track at CardPlayerTrack. Exit: out of range: A the track, C 1, N and Z from its compare.
; Else as player_toc_entry's second call leaves them.
player_track_start_times:
    lda z:CardPlayerTrack
    jsr player_check_track
    bcs player_track_start_times_at0
    pha
    ldx #$56
    stx z:CardPlayerTocTarget
    ldx #$20
    stx z:CardPlayerTocTargetHi
    jsr player_toc_entry
    pla
    jsr player_bcd_increment
    ldx #$53
    stx z:CardPlayerTocTarget
    ldx #$20
    stx z:CardPlayerTocTargetHi
    jsr player_toc_entry
player_track_start_times_at0:
    rts

; @card 04:4249 player_toc_entry
; WHAT IT DOES: Copies where a track starts, three bytes, from the table of contents kept in RAM.
; HOW: The track number made binary, less one, times four, indexes CardPlayerToc; from entry $31 on
; the pointer is moved on $C4 bytes so that the index still fits a byte. The offsets in and out are kept
; in zero page and loaded again for each byte.
; WAITS: no.
; Entry: A the track (packed decimal), the destination at CardPlayerTocTarget. Exit: A the third byte,
; Y 2 and N and Z from it, X $3E (the pointer's high byte, loaded before ex_bcdbin, which keeps it),
; C from the second shift, V from the arithmetic on the way.
player_toc_entry:
    ldx #$20
    stx z:CardPlayerTocPointer
    ldx #$3E
    stx z:CardPlayerTocPointerHi
    jsr vec_ex_bcdbin
    dec a
    cmp #$31
    bcc player_toc_entry_at0
    sec
    sbc #$31
    pha
    clc
    lda z:CardPlayerTocPointer
    adc #$C4
    sta z:CardPlayerTocPointer
    lda z:CardPlayerTocPointerHi
    adc #$00
    sta z:CardPlayerTocPointerHi
    pla
player_toc_entry_at0:
    asl a
    asl a
    sta z:CardPlayerTocFromAt
    tay
    stz z:CardPlayerTocToAt
    lda (CardPlayerTocPointer),y
    inc z:CardPlayerTocFromAt
    ldy z:CardPlayerTocToAt
    sta (CardPlayerTocTarget),y
    inc z:CardPlayerTocToAt
    ldy z:CardPlayerTocFromAt
    lda (CardPlayerTocPointer),y
    inc z:CardPlayerTocFromAt
    ldy z:CardPlayerTocToAt
    sta (CardPlayerTocTarget),y
    inc z:CardPlayerTocToAt
    ldy z:CardPlayerTocFromAt
    lda (CardPlayerTocPointer),y
    ldy z:CardPlayerTocToAt
    sta (CardPlayerTocTarget),y
    rts

; @card 04:41BC player_take_digit_track
; WHAT IT DOES: Makes the typed track number the current track, if the disc has it.
; HOW: player_check_track on CardPlayerDigits; in range it is stored at CardPlayerTrack.
; WAITS: no.
; Entry: nothing. Exit: A the typed number; C 0 taken, C 1 not; N and Z from the check's compare.
player_take_digit_track:
    lda z:CardPlayerDigits
    bsr player_check_track
    bcs player_take_digit_track_at0
    sta z:CardPlayerTrack
    clc
player_take_digit_track_at0:
    rts

; @card 04:41C6 player_check_track
; WHAT IT DOES: Tells whether the disc has a track of the number in A.
; HOW: Below CardDiscFirstTrack or above the last track (the byte after it) gives C set.
; WAITS: no.
; Entry: A. Exit: C 0 in range, C 1 not; N and Z from the last compare. A, X, Y, V kept.
player_check_track:
    cmp a:CardDiscFirstTrack
    bcc player_check_track_at1
    cmp a:CardDiscFirstTrack+1
    beq player_check_track_at0
    bcs player_check_track_at1
player_check_track_at0:
    clc
    rts
player_check_track_at1:
    sec
    rts

; @card 04:41D6 player_check_repeat_span
; WHAT IT DOES: Tells whether the track in A lies in the span being repeated.
; HOW: Below CardPlayerRepeatFrom or above CardPlayerRepeatTo gives C set.
; WAITS: no.
; Entry: A. Exit: C 0 inside, C 1 outside; N and Z from the last compare. A, X, Y, V kept.
player_check_repeat_span:
    cmp z:CardPlayerRepeatFrom
    bcc player_check_repeat_span_at1
    cmp z:CardPlayerRepeatTo
    beq player_check_repeat_span_at0
    bcs player_check_repeat_span_at1
player_check_repeat_span_at0:
    clc
    rts
player_check_repeat_span_at1:
    sec
    rts

; @card 04:4590 player_program_next
; WHAT IT DOES: Moves on in the program list and takes the track there, going back to its start at its end.
; HOW: The place goes up while it is below CardPlayerProgramLast; at the last place, or on an entry of $FF,
; it becomes 0. The entry is stored at CardPlayerTrack.
; WAITS: no.
; Entry: CardPlayerProgramAt. Exit: A the track, Y the place; C 1 when it went back to the start, else 0; N and
; Z from the load, or from the compare with $FF when the place went up. X, V kept.
player_program_next:
    ldy z:CardPlayerProgramAt
    cpy z:CardPlayerProgramLast
    bcc player_program_next_at1
player_program_next_at0:
    cly
    sec
    bra player_program_next_at2
player_program_next_at1:
    iny
player_program_next_at2:
    sty z:CardPlayerProgramAt
    lda a:CardPlayerProgram,y
    bcs player_program_next_at3
    cmp #$FF
    beq player_program_next_at0
player_program_next_at3:
    sta z:CardPlayerTrack
    rts

; @card 04:45A9 player_program_previous
; WHAT IT DOES: Moves back in the program list, if not at its start, and takes the track there.
; HOW: The place goes down by one unless it is 0; the entry is stored at CardPlayerTrack.
; WAITS: no.
; Entry: CardPlayerProgramAt. Exit: A the track and N and Z from it, Y the place. X, C, V kept.
player_program_previous:
    ldy z:CardPlayerProgramAt
    beq player_program_previous_at0
    dey
    sty z:CardPlayerProgramAt
player_program_previous_at0:
    lda a:CardPlayerProgram,y
    sta z:CardPlayerTrack
    rts

; @card 04:4C77 player_position_to_track_start
; WHAT IT DOES: Sets the drive's position, as the player shows it, to the start of the current track.
; HOW: CardPlayerTrackStart copied over the disc time of cd_subq's answer; the time within the track zeroed.
; WAITS: no.
; Entry: A, X, Y (pushed by the block move). Exit: all registers and flags kept.
player_position_to_track_start:
    tii ZeroPage+CardPlayerTrackStart,ZeroPage+CardPlayerSubqDiscTime,$0003
    stz z:CardPlayerSubqTrackTime
    stz z:CardPlayerSubqTrackTime+1
    stz z:CardPlayerSubqTrackTime+2
    rts

; @card 04:4C85 player_busy_or_paused
; WHAT IT DOES: Tells whether a play is on, paused or not.
; HOW: CardPlayerPlaying OR CardPlayerPaused.
; WAITS: no.
; Entry: nothing. Exit: A the two ORed, N and Z from it. X, Y, C, V kept.
player_busy_or_paused:
    lda z:CardPlayerPlaying
    ora z:CardPlayerPaused
    rts

; @card 04:4D66 player_msf_length
; WHAT IT DOES: Gives the time from the drive's position to the end of what is being measured: the track, or,
; by the display mode, the program or the disc.
; HOW: The disc time from cd_subq is the amount taken away. With bit 0 of CardPlayerTimeMode clear it is taken
; from the next track's start. Else, with the program in use and bit 0 of CardPlayerProgramShown clear, it
; goes to player_msf_program_remaining, and otherwise to player_msf_remaining_of_disc.
; WAITS: no.
; Entry: A, X, Y (pushed by the block moves). Exit: the time at CardPlayerTimeResult, as player_msf_subtract
; leaves it, with its registers and flags; X, Y kept.
player_msf_length:
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerTimeResult,$0003
    bbs0 CardPlayerTimeMode,player_msf_length_at0
    tii ZeroPage+CardPlayerNextStart,ZeroPage+CardPlayerTimeFrom,$0003
    bra player_msf_subtract
player_msf_length_at0:
    bbs0 CardPlayerProgramShown,player_msf_remaining_of_disc
    lda z:CardPlayerProgramMode
    beq player_msf_remaining_of_disc

; @card 04:4D80 player_msf_program_remaining
; WHAT IT DOES: Takes the program's elapsed time from the program's total.
; HOW: player_program_elapsed_time leaves the elapsed time at CardPlayerTimeResult; the total at
; CardPlayerTimeSum is what it is taken from.
; WAITS: no.
; Entry: A, X, Y. Exit: as player_msf_subtract's.
player_msf_program_remaining:
    jsr player_program_elapsed_time
    tii ZeroPage+CardPlayerTimeSum,ZeroPage+CardPlayerTimeFrom,$0003
    bra player_msf_subtract

; @card 04:4D8C player_msf_remaining_of_disc
; WHAT IT DOES: Takes the time at CardPlayerTimeResult from the disc's length.
; HOW: CardDiscLength copied to CardPlayerTimeFrom, then player_msf_subtract.
; WAITS: no.
; Entry: A, X, Y (pushed by the block move). Exit: as player_msf_subtract's.
player_msf_remaining_of_disc:
    tii CardDiscLength,ZeroPage+CardPlayerTimeFrom,$0003

; @card 04:4D93 player_msf_subtract
; WHAT IT DOES: Takes one time from another.
; HOW: In decimal, frames then seconds then minutes of CardPlayerTimeFrom less CardPlayerTimeResult, left in
; CardPlayerTimeResult; a borrow makes frames up with 75 and seconds with 60 and is added to the next amount
; taken away.
; WAITS: no (the decimal flag is set inside).
; Entry: the two times. Exit: C 0 the difference stands, C 1 it went below zero; A the last digits worked out,
; N and Z from them. X, Y, V kept.
player_msf_subtract:
    sed
    lda z:CardPlayerTimeFrom+2
    sec
    sbc z:CardPlayerTimeResult+2
    sta z:CardPlayerTimeResult+2
    bcs player_msf_subtract_at0
    adc #$75
    sta z:CardPlayerTimeResult+2
    lda z:CardPlayerTimeResult+1
    clc
    adc #$01
    sta z:CardPlayerTimeResult+1
player_msf_subtract_at0:
    lda z:CardPlayerTimeFrom+1
    sec
    sbc z:CardPlayerTimeResult+1
    sta z:CardPlayerTimeResult+1
    bcs player_msf_subtract_at1
    adc #$60
    sta z:CardPlayerTimeResult+1
    lda z:CardPlayerTimeResult
    clc
    adc #$01
    sta z:CardPlayerTimeResult
player_msf_subtract_at1:
    lda z:CardPlayerTimeFrom
    sec
    sbc z:CardPlayerTimeResult
    sta z:CardPlayerTimeResult
    bcs player_msf_subtract_at2
    cld
    sec
    rts
player_msf_subtract_at2:
    cld
    clc
    rts

; @card 04:4DCB player_program_total_time
; WHAT IT DOES: Adds up the lengths of every track in the program.
; HOW: The sum zeroed, then player_program_sum_times over CardPlayerProgramLast + 1 places.
; WAITS: no.
; Entry: CardPlayerProgramLast. Exit: as player_program_sum_times's.
player_program_total_time:
    stz z:CardPlayerTimeSum
    stz z:CardPlayerTimeSum+1
    stz z:CardPlayerTimeSum+2
    ldx z:CardPlayerProgramLast
    inx

; @card 04:4DD4 player_program_sum_times
; WHAT IT DOES: Adds the lengths of the first X tracks of the program to the sum.
; HOW: From place 0, each entry that is neither 0 nor $FF has its length found and added; X counts the places
; down, so 0 means 256.
; WAITS: no.
; Entry: X, the sum at CardPlayerTimeSum. Exit: X 0, Y the places gone through, Z 1, N 0.
player_program_sum_times:
    cly
player_program_sum_times_at0:
    lda a:CardPlayerProgram,y
    beq player_program_sum_times_at1
    cmp #$FF
    beq player_program_sum_times_at1
    phx
    phy
    bsr player_track_length
    jsr player_msf_add_to_sum
    ply
    plx
player_program_sum_times_at1:
    iny
    dex
    bne player_program_sum_times_at0
    rts

; @card 04:4DEC player_track_length
; WHAT IT DOES: Works out how long a track is.
; HOW: The time zeroed; for a track on the disc, its start goes to CardPlayerTimeResult and the next track's to
; CardPlayerTimeFrom, and one is taken from the other.
; WAITS: no.
; Entry: A the track. Exit: the length at CardPlayerTimeResult. Out of range: A kept, C 1. Else as
; player_msf_subtract leaves them.
player_track_length:
    stz z:CardPlayerTimeResult
    stz z:CardPlayerTimeResult+1
    stz z:CardPlayerTimeResult+2
    jsr player_check_track
    bcs player_track_length_at0
    pha
    ldx #$43
    stx z:CardPlayerTocTarget
    ldx #$20
    stx z:CardPlayerTocTargetHi
    jsr player_toc_entry
    pla
    ldx #$46
    stx z:CardPlayerTocTarget
    ldx #$20
    stx z:CardPlayerTocTargetHi
    jsr player_bcd_increment
    jsr player_toc_entry
    jsr player_msf_subtract
player_track_length_at0:
    rts

; @card 04:4E16 player_program_elapsed_time
; WHAT IT DOES: Works out how far into the program the play is.
; HOW: The sum kept aside; the lengths of the tracks before CardPlayerProgramAt added up afresh; then the time
; within the track from cd_subq, or, in an index 0 gap, the disc time less the track's start (zero when that is
; negative), added to them. The result is copied to CardPlayerTimeResult and the sum kept aside put back.
; WAITS: no.
; Entry: A, X, Y. Exit: A, N and Z, C, V as the arithmetic on the way leaves them (player_msf_add_to_sum last);
; X 0 when tracks were added, else CardPlayerProgramAt.
player_program_elapsed_time:
    tii ZeroPage+CardPlayerTimeSum,ZeroPage+CardPlayerTimeSaved,$0003
    stz z:CardPlayerTimeSum
    stz z:CardPlayerTimeSum+1
    stz z:CardPlayerTimeSum+2
    ldx z:CardPlayerProgramAt
    beq player_program_elapsed_time_at0
    bsr player_program_sum_times
player_program_elapsed_time_at0:
    tii ZeroPage+CardPlayerSubqTrackTime,ZeroPage+CardPlayerTimeResult,$0003
    lda z:CardPlayerSubqIndex
    bne player_program_elapsed_time_at1
    tii ZeroPage+CardPlayerSubqDiscTime,ZeroPage+CardPlayerTimeFrom,$0003
    tii ZeroPage+CardPlayerTrackStart,ZeroPage+CardPlayerTimeResult,$0003
    jsr player_msf_subtract
    bcc player_program_elapsed_time_at1
    stz z:CardPlayerTimeResult
    stz z:CardPlayerTimeResult+1
    stz z:CardPlayerTimeResult+2
player_program_elapsed_time_at1:
    bsr player_msf_add_to_sum
    tii ZeroPage+CardPlayerTimeSum,ZeroPage+CardPlayerTimeResult,$0003
    tii ZeroPage+CardPlayerTimeSaved,ZeroPage+CardPlayerTimeSum,$0003
    rts

; @card 04:4E5E player_msf_add_to_sum
; WHAT IT DOES: Adds the time at CardPlayerTimeResult to the sum at CardPlayerTimeSum.
; HOW: In decimal, frames, seconds, minutes. A carry out of frames (past 74) or seconds (past 59) is added
; to the next amount of CardPlayerTimeResult itself, which is therefore changed.
; WAITS: no (the decimal flag is set inside).
; Entry: the two times. Exit: A the sum's minutes, N and Z from it, C from the last addition. X, Y, V kept.
player_msf_add_to_sum:
    sed
    lda z:CardPlayerTimeSum+2
    clc
    adc z:CardPlayerTimeResult+2
    sta z:CardPlayerTimeSum+2
    bcc player_msf_add_to_sum_at0
    clc
    adc #$25
    sta z:CardPlayerTimeSum+2
    bra player_msf_add_to_sum_at1
player_msf_add_to_sum_at0:
    cmp #$75
    bcc player_msf_add_to_sum_at2
    sec
    sbc #$75
    sta z:CardPlayerTimeSum+2
player_msf_add_to_sum_at1:
    lda z:CardPlayerTimeResult+1
    clc
    adc #$01
    sta z:CardPlayerTimeResult+1
player_msf_add_to_sum_at2:
    lda z:CardPlayerTimeSum+1
    clc
    adc z:CardPlayerTimeResult+1
    sta z:CardPlayerTimeSum+1
    bcc player_msf_add_to_sum_at3
    clc
    adc #$40
    sta z:CardPlayerTimeSum+1
    bra player_msf_add_to_sum_at4
player_msf_add_to_sum_at3:
    cmp #$60
    bcc player_msf_add_to_sum_at5
    sec
    sbc #$60
    sta z:CardPlayerTimeSum+1
player_msf_add_to_sum_at4:
    lda z:CardPlayerTimeResult
    clc
    adc #$01
    sta z:CardPlayerTimeResult
player_msf_add_to_sum_at5:
    lda z:CardPlayerTimeSum
    clc
    adc z:CardPlayerTimeResult
    sta z:CardPlayerTimeSum
    cld
    rts

; @card 04:4EA8 player_bcd_increment
; WHAT IT DOES: Adds one to a packed decimal byte.
; HOW: ADC #1 with the decimal flag set.
; WAITS: no (the decimal flag is set inside).
; Entry: A. Exit: A one more, N, Z, C from the addition. X, Y, V kept.
player_bcd_increment:
    sed
    clc
    adc #$01
    cld
    rts

; @card 04:4EAE player_bcd_decrement
; WHAT IT DOES: Takes one from a packed decimal byte.
; HOW: SBC #1 with the decimal flag set.
; WAITS: no (the decimal flag is set inside).
; Entry: A. Exit: A one less, N, Z, C from the subtraction. X, Y, V kept.
player_bcd_decrement:
    sed
    sec
    sbc #$01
    cld
    rts

; @card 04:4EB4 player_program_reload
; WHAT IT DOES: Empties the program list and reads the disc's table of contents again.
; HOW: player_program_clear_list, then player_read_toc.
; WAITS: through cd_dinfo.
; Entry: A, X, Y. Exit: as player_read_toc's.
player_program_reload:
    bsr player_program_clear_list
    bsr player_read_toc
    rts

; @card 04:4EB9 player_program_clear_list
; WHAT IT DOES: Empties the program list.
; HOW: $FF in the first place, and a block move over itself that carries it through 99 places; the count of
; tracks in the list and the place are zeroed.
; WAITS: no.
; Entry: X, Y (pushed by the block move). Exit: A $FF, N 1, Z 0. X, Y, C, V kept.
player_program_clear_list:
    lda #$FF
    sta a:CardPlayerProgram
    tii CardPlayerProgram,CardPlayerProgram+1,$0062
    stz z:CardPlayerProgramAt
    stz z:CardPlayerProgramCount
    rts

; @card 04:4ECA player_read_toc
; WHAT IT DOES: Reads where every track starts, and the disc's length, into CardPlayerToc.
; HOW: cd_dinfo for each track number from the first to the last, four bytes apart through the pointer at
; _BX; then CardDiscLength after the last track's entry.
; WAITS: through cd_dinfo.
; Entry: X (passed on to cd_dinfo). Exit: A the length's last byte and N and Z from it, Y 6, C 1; X, V as
; the loop leaves them.
player_read_toc:
    lda #$20
    sta z:CardBl
    lda #$3E
    sta z:CardBh
    lda a:CardDiscFirstTrack
    sta z:CardAh
player_read_toc_at0:
    lda #$02
    sta z:CardAl
    jsr vec_cd_dinfo
    lda z:CardAh
    cmp a:CardDiscFirstTrack+1
    beq player_read_toc_at1
    bsr player_bcd_increment
    sta z:CardAh
    clc
    lda z:CardBl
    adc #$04
    sta z:CardBl
    cla
    adc z:CardBh
    sta z:CardBh
    bra player_read_toc_at0
player_read_toc_at1:
    ldy #$04
    lda a:CardDiscLength
    sta (CardBl),y
    iny
    lda a:CardDiscLength+1
    sta (CardBl),y
    iny
    lda a:CardDiscLength+2
    sta (CardBl),y
    rts

; @card 04:4FBE player_clear_seconds
; WHAT IT DOES: Starts the player's count of seconds again.
; HOW: CardPlayerSeconds zeroed.
; WAITS: no.
; Entry: nothing. Exit: all registers and flags kept.
player_clear_seconds:
    stz z:CardPlayerSeconds
    rts
