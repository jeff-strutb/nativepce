; @card 02:C2EF psg_main_step
; WHAT IT DOES: Steps the main track once a divider's count of ticks: starts a song asked for, and unless the track is idle counts the tick and, once the count reaches CardPsgDivider, reads, slides, sounds and shapes each playing channel, fades it and writes the PSG; answers which channels play.
; HOW: psg_main_start_song; CardPsgStatus bit 7 (idle) set: nothing; else INC CardPsgStatus, and when its old low nibble is not below CardPsgDivider, TRB #$0F, then for CardPsgChannel 5 down to 0 with CardPsgMainState not 0: psg_main_read_track, psg_main_slide_channel, psg_main_percussion, psg_main_volume_envelope, psg_main_pitch_effects; psg_main_fade_tick, psg_main_write_channels; a tail jump to psg_mstat.
; WAITS: no.
; Entry: nothing. Exit: as psg_mstat leaves, over the calls': A the mask of playing channels, which run_bank2_tasks tests for 0.
psg_main_step:
    jsr psg_main_start_song
    lda a:CardPsgStatus
    bmi psg_main_step_at2
    inc a:CardPsgStatus
    and #$0F
    cmp a:CardPsgDivider
    bcc psg_main_step_at2
    lda #$0F
    trb a:CardPsgStatus
    lda #$05
    sta a:CardPsgChannel
psg_main_step_at0:
    ldx a:CardPsgChannel
    lda a:CardPsgMainState,x
    beq psg_main_step_at1
    jsr psg_main_read_track
    jsr psg_main_slide_channel
    jsr psg_main_percussion
    jsr psg_main_volume_envelope
    jsr psg_main_pitch_effects
psg_main_step_at1:
    dec a:CardPsgChannel
    bpl psg_main_step_at0
    jsr psg_main_fade_tick
    jsr psg_main_write_channels
psg_main_step_at2:
    jmp psg_mstat

; @card 02:C3E7 psg_main_read_track
; WHAT IT DOES: A channel's step of the main track's reader: counts its note down, and at the note's end reads the track on from the channel's place: its commands, until a note or the track's end.
; HOW: DEC CardPsgMainLengthLeft; at 0, SXY and CardPsgMainTrackLo and Hi to CardPsgPtr; then each byte read and stepped past (main_read_next): pushed; below $D0 psg_main_note; else pulled and a JMP through PsgMainCommands by the command less $D0, doubled (a word to the read itself is a command of nothing).
; WAITS: no.
; Entry: X the channel. Exit: counting, N and Z from the count, the rest as they were; else as the note or the track's end leaves.
psg_main_read_track:
    dec a:CardPsgMainLengthLeft,x
    beq psg_main_read_track_at0
    rts
psg_main_read_track_at0:
    sxy
    lda a:CardPsgMainTrackLo,y
    sta z:CardPsgPtr
    lda a:CardPsgMainTrackHi,y
    sta z:CardPsgPtrHi
psg_main_read_next:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_main_read_track_at1
    inc z:CardPsgPtrHi
psg_main_read_track_at1:
    pha
    cmp #$D0
    bcc psg_main_note
    sec
    sbc #$D0
    asl a
    tax
    pla
    jmp (PsgMainCommands,x)

; @card 02:C46E psg_main_note
; WHAT IT DOES: A note of the main track: its length and gate, then a rest, a percussion sound, a noise or a tone, and the channel's place kept for its next read.
; HOW: Length: the low nibble plus one times CardPsgMainLengthUnit (by adds), or with no unit the next byte, to CardPsgMainLengthLeft. Gate: the length, less (a byte at the place not $DA, the tie) CardPsgMainQuantize times an eighth of it, to CardPsgMainGateLeft. The note's byte pulled: high nibble 0 a rest (state 0); else the note less 1 doubled, and by CardPsgMainKind's high nibble: 0 a tone (psg_main_note_tone); 1 its percussion stream's address, from CardPsgPcTable's word, to CardPsgMainDrumLo and Hi; other kinds on channels 4 and 5 the note plus CardPsgMainTranspose halved, the noise; on 0 to 3 a tone. A tied note (state 3) held (1); any other given state 2 with its effects' places and delays reset. The place to CardPsgMainTrackLo and Hi.
; WAITS: no.
; Entry: A the note's byte, which is also on the stack; Y the channel; CardPsgPtr past the byte. Exit: A {T}TrackHi, N and Z from it, Y the channel; X and C as the path left them (the note state's compare, or for a rest the gate's last); V as the last add or subtract left it.
psg_main_note:
    ldx a:CardPsgMainLengthUnit,y
    beq psg_main_note_at2
    and #$0F
    inc a
    cmp a:CardPsgMainLengthUnit,y
    bcs psg_main_note_at0
    sax
psg_main_note_at0:
    sta z:CardPsgWork
    clc
psg_main_note_at1:
    dex
    beq psg_main_note_at3
    adc z:CardPsgWork
    bra psg_main_note_at1
psg_main_note_at2:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_main_note_at3
    inc z:CardPsgPtrHi
psg_main_note_at3:
    sta a:CardPsgMainLengthLeft,y
    tax
    lda (<CardPsgPtr)
    sax
    cpx #$DA
    beq psg_main_note_at5
    lsr a
    lsr a
    lsr a
    sta z:CardPsgWork
    sec
    lda a:CardPsgMainLengthLeft,y
    ldx a:CardPsgMainQuantize,y
psg_main_note_at4:
    beq psg_main_note_at5
    sbc z:CardPsgWork
    dex
    bra psg_main_note_at4
psg_main_note_at5:
    sta a:CardPsgMainGateLeft,y
    pla
    and #$F0
    bne psg_main_note_at6
    cla
    jmp psg_main_note_state
psg_main_note_at6:
    sec
    sbc #$10
    lsr a
    lsr a
    lsr a
    tax
    lda a:CardPsgMainKind,y
    and #$F0
    sax
    beq psg_main_note_tone
    cpx #$10
    bne psg_main_note_at8
    clc
    adc a:CardPsgPcTable
    sta z:CardPsgWork
    cla
    adc a:CardPsgPcTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork)
    sta a:CardPsgMainDrumLo,y
    inc z:CardPsgWork
    bne psg_main_note_at7
    inc z:CardPsgWorkHi
psg_main_note_at7:
    lda (<CardPsgWork)
    sta a:CardPsgMainDrumHi,y
    bra psg_main_note_start
psg_main_note_at8:
    cpy #$04
    bcc psg_main_note_tone
    clc
    adc a:CardPsgMainTranspose,y
    lsr a
    sta a:CardPsgMainNoise-4,y
    bra psg_main_note_start

; @card 02:C4FF psg_main_note_tone
; WHAT IT DOES: A tone of the main track: its frequency from its octave, the note and the transpose, then the note started or held.
; HOW: PsgMainOctaves-1 by CardPsgMainOctave plus the note plus CardPsgMainTranspose indexes PsgNoteFreqs: the word to CardPsgMainNoteFreqLo and Hi; channels 4 and 5 set to tones (CardPsgMainNoise $80); then as psg_main_note: the state and the place.
; WAITS: no.
; Entry: A the note less 1, doubled; Y the channel. Exit: as psg_main_note's, X the frequency's index.
psg_main_note_tone:
    ldx a:CardPsgMainOctave,y
    clc
    adc a:PsgMainOctaves-1,x
    adc a:CardPsgMainTranspose,y
    tax
    lda a:PsgNoteFreqs,x
    sta a:CardPsgMainNoteFreqLo,y
    lda a:PsgNoteFreqs+1,x
    sta a:CardPsgMainNoteFreqHi,y
    cpy #$04
    bcc psg_main_note_start
    lda #$80
    sta a:CardPsgMainNoise-4,y
psg_main_note_start:
    lda a:CardPsgMainNoteState,y
    cmp #$03
    bne psg_main_note_tone_at0
    lda #$01
    bra psg_main_note_state
psg_main_note_tone_at0:
    cla
    sta a:CardPsgMainFmAt,y
    sta a:CardPsgMainPeAt,y
    sta a:CardPsgMainSweepLo,y
    sta a:CardPsgMainSweepHi,y
    lda a:CardPsgMainFmDelay,y
    sta a:CardPsgMainFmCount,y
    lda a:CardPsgMainPeDelay,y
    sta a:CardPsgMainPeCount,y
    lda a:CardPsgMainSweepTime,y
    sta a:CardPsgMainSweepCount,y
    lda #$02
psg_main_note_state:
    sta a:CardPsgMainNoteState,y
    lda z:CardPsgPtr
    sta a:CardPsgMainTrackLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgMainTrackHi,y
    rts
; @card 02:C559 psg_main_cmd_length_unit
; WHAT IT DOES: Command $D0: Sets the channel's length unit: each note's length is its low nibble plus one, times the unit; 0 takes the length from the byte after the note.
; HOW: The operand's low nibble to CardPsgMainLengthUnit; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_length_unit:
    lda (<CardPsgPtr)
    and #$0F
    sta a:CardPsgMainLengthUnit,y
    jmp psg_main_skip_byte
; @card 02:C563 psg_main_cmd_octave
; WHAT IT DOES: Command $D1-$D7: Sets the channel's octave from the command itself.
; HOW: The command's low three bits to CardPsgMainOctave; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_octave:
    and #$07
    sta a:CardPsgMainOctave,y
    jmp psg_main_read_next
; @card 02:C56B psg_main_cmd_octave_up
; WHAT IT DOES: Command $D8: Moves the channel's octave up one.
; HOW: INC CardPsgMainOctave of CardPsgChannel's channel; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_octave_up:
    ldx a:CardPsgChannel
    inc a:CardPsgMainOctave,x
    jmp psg_main_read_next
; @card 02:C574 psg_main_cmd_octave_down
; WHAT IT DOES: Command $D9: Moves the channel's octave down one.
; HOW: DEC CardPsgMainOctave of CardPsgChannel's channel; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_octave_down:
    ldx a:CardPsgChannel
    dec a:CardPsgMainOctave,x
    jmp psg_main_read_next
; @card 02:C57D psg_main_cmd_tie
; WHAT IT DOES: Command $DA: Ties the next note to this one: it is held, not started again.
; HOW: CardPsgMainNoteState 3; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_tie:
    lda #$03
    sta a:CardPsgMainNoteState,y
    jmp psg_main_read_next
; @card 02:C585 psg_main_cmd_tempo
; WHAT IT DOES: Command $DB: Sets the tempo from the track: the timer's reload for the operand's tempo number ($23 and up; a smaller number is taken as $23).
; HOW: PsgTempos's byte to CardPsgTempo, bit 7 clear, for run_bank2_tasks to write; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_tempo:
    lda (<CardPsgPtr)
    cmp #$23
    bcs psg_main_cmd_tempo_at0
    lda #$23
psg_main_cmd_tempo_at0:
    tax
    lda a:PsgTempos-$23,x
    sta a:CardPsgTempo
    jmp psg_main_skip_byte
; @card 02:C597 psg_main_cmd_volume
; WHAT IT DOES: Command $DC: Sets the channel's volume: the operand's low five bits, 0 down to $1F less, and stops its volume slide.
; HOW: The bits less $1F to CardPsgMainVolume, CardPsgMainVolumeSlide 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_volume:
    lda (<CardPsgPtr)
    and #$1F
    sec
    sbc #$1F
    sta a:CardPsgMainVolume,y
    cla
    sta a:CardPsgMainVolumeSlide,y
    jmp psg_main_skip_byte
; @card 02:C5A8 psg_main_cmd_balance
; WHAT IT DOES: Command $DD: Sets the channel's balance and stops both its balance slides.
; HOW: The operand to CardPsgMainBalance, CardPsgMainRightSlide and LeftSlide 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_balance:
    lda (<CardPsgPtr)
    sta a:CardPsgMainBalance,y
    cla
    sta a:CardPsgMainRightSlide,y
    sta a:CardPsgMainLeftSlide,y
    jmp psg_main_skip_byte
; @card 02:C5B7 psg_main_cmd_quantize
; WHAT IT DOES: Command $DE: Sets how much of each note is held before its release: an operand of 1 to 8 eighths.
; HOW: 8 less the operand's count (the operand less 1 in three bits, less 8, inverted) to CardPsgMainQuantize; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_quantize:
    lda (<CardPsgPtr)
    dec a
    and #$07
    sec
    sbc #$08
    eor #$FF
    sta a:CardPsgMainQuantize,y
    jmp psg_main_skip_byte
; @card 02:C5C7 psg_main_cmd_volume_add
; WHAT IT DOES: Command $DF: Adds the signed operand to the channel's volume, kept between $E1 (-31) and 0.
; HOW: CardPsgMainVolume plus the operand: not negative made 0, below $E1 made $E1; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_volume_add:
    lda a:CardPsgMainVolume,y
    clc
    adc (<CardPsgPtr)
    bmi psg_main_cmd_volume_add_at0
    cla
    bra psg_main_cmd_volume_add_at1
psg_main_cmd_volume_add_at0:
    cmp #$E1
    bcs psg_main_cmd_volume_add_at1
    lda #$E1
psg_main_cmd_volume_add_at1:
    sta a:CardPsgMainVolume,y
    jmp psg_main_skip_byte
; @card 02:C5DE psg_main_cmd_loop
; WHAT IT DOES: Command $E1: Sends the track back to its loop point: its start, or where command $E2 marked.
; HOW: CardPsgMainLoopLo and Hi to CardPsgPtr; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_loop:
    lda a:CardPsgMainLoopLo,y
    sta z:CardPsgPtr
    lda a:CardPsgMainLoopHi,y
    sta z:CardPsgPtrHi
    jmp psg_main_read_next
; @card 02:C5EB psg_main_cmd_loop_mark
; WHAT IT DOES: Command $E2: Marks the track's loop point here.
; HOW: CardPsgPtr to CardPsgMainLoopLo and Hi; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_loop_mark:
    lda z:CardPsgPtr
    sta a:CardPsgMainLoopLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgMainLoopHi,y
    jmp psg_main_read_next
; @card 02:C5F8 psg_main_cmd_repeat
; WHAT IT DOES: Command $E3: Starts a repeat of what follows, the operand's count of times (0 taken as 2).
; HOW: The place after the operand and the count pushed on the channel's call stack (psg_main_stack_top), its depth in CardPsgMainKind's low nibble 3 more; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_repeat:
    sxy
    lda (<CardPsgPtr)
    bne psg_main_cmd_repeat_at0
    lda #$02
psg_main_cmd_repeat_at0:
    pha
    inc z:CardPsgPtr
    bne psg_main_cmd_repeat_at1
    inc z:CardPsgPtrHi
psg_main_cmd_repeat_at1:
    jsr psg_main_stack_top
    lda z:CardPsgPtr
    sta (<CardPsgWork),y
    iny
    lda z:CardPsgPtrHi
    sta (<CardPsgWork),y
    iny
    pla
    sta (<CardPsgWork),y
    iny
    sty z:CardPsgWork
    lda a:CardPsgMainKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgMainKind,x
    sxy
    jmp psg_main_read_next
; @card 02:C627 psg_main_cmd_repeat_end
; WHAT IT DOES: Command $E4: Ends a repeat: while its count lasts the track goes back to the repeat's start; at its end the repeat is dropped.
; HOW: The count on the channel's call stack less 1: not 0, kept, and CardPsgPtr from the stack; 0, the depth in CardPsgMainKind 3 less; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_repeat_end:
    sxy
    jsr psg_main_stack_top
    dey
    lda (<CardPsgWork),y
    dec a
    beq psg_main_cmd_repeat_end_at0
    sta (<CardPsgWork),y
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtrHi
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtr
    sxy
    jmp psg_main_read_next
psg_main_cmd_repeat_end_at0:
    dey
    dey
    sty z:CardPsgWork
    lda a:CardPsgMainKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgMainKind,x
    sxy
    jmp psg_main_read_next
; @card 02:C653 psg_main_cmd_wave
; WHAT IT DOES: Command $E5: Sets the channel's waveform, written to the PSG at its next step (bit 7 clear).
; HOW: The operand to CardPsgMainWave; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_wave:
    lda (<CardPsgPtr)
    sta a:CardPsgMainWave,y
    jmp psg_main_skip_byte
; @card 02:C65B psg_main_cmd_envelope
; WHAT IT DOES: Command $E6: Sets the channel's volume envelope: below $10 one of bank 2's, else from CardPsgEnvelopeTable's list; a list that starts $FB gives the release's rate first.
; HOW: The list's address (PsgEnvelopeList, or the table's word for the operand less $10) to CardPsgWork; CardPsgMainReleaseLo and Hi 0, or the two bytes after a $FB, which the list then starts past; the list to CardPsgMainEnvelopeLo and Hi, SegmentLeft, LevelHi, RateLo and Hi 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_envelope:
    sxy
    lda (<CardPsgPtr)
    cmp #$10
    bcs psg_main_cmd_envelope_at0
    asl a
    tay
    lda a:PsgEnvelopeList,y
    sta z:CardPsgWork
    lda a:PsgEnvelopeList+1,y
    sta z:CardPsgWorkHi
    bra psg_main_cmd_envelope_at2
psg_main_cmd_envelope_at0:
    sec
    sbc #$10
    asl a
    clc
    adc a:CardPsgEnvelopeTable
    sta z:CardPsgWork
    cla
    adc a:CardPsgEnvelopeTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork)
    tay
    inc z:CardPsgWork
    bne psg_main_cmd_envelope_at1
    inc z:CardPsgWorkHi
psg_main_cmd_envelope_at1:
    lda (<CardPsgWork)
    sta z:CardPsgWorkHi
    sty z:CardPsgWork
psg_main_cmd_envelope_at2:
    stz a:CardPsgMainReleaseLo,x
    stz a:CardPsgMainReleaseHi,x
    lda (<CardPsgWork)
    cmp #$FB
    bne psg_main_cmd_envelope_at3
    ldy #$01
    lda (<CardPsgWork),y
    sta a:CardPsgMainReleaseLo,x
    iny
    lda (<CardPsgWork),y
    sta a:CardPsgMainReleaseHi,x
    lda #$03
    clc
    adc z:CardPsgWork
    sta z:CardPsgWork
    cla
    adc z:CardPsgWorkHi
    sta z:CardPsgWorkHi
psg_main_cmd_envelope_at3:
    lda z:CardPsgWork
    sta a:CardPsgMainEnvelopeLo,x
    lda z:CardPsgWorkHi
    sta a:CardPsgMainEnvelopeHi,x
    stz a:CardPsgMainSegmentLeft,x
    stz a:CardPsgMainLevelHi,x
    stz a:CardPsgMainRateLo,x
    stz a:CardPsgMainRateHi,x
    sxy
    jmp psg_main_skip_byte
; @card 02:C6CE psg_main_cmd_fm
; WHAT IT DOES: Command $E7: Sets the channel's frequency modulation list from CardPsgFmTable, from its start.
; HOW: The table's word for the operand to CardPsgMainFmLo and Hi, CardPsgMainFmAt 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_fm:
    sxy
    lda (<CardPsgPtr)
    asl a
    tay
    lda a:CardPsgFmTable
    sta z:CardPsgWork
    lda a:CardPsgFmTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork),y
    sta a:CardPsgMainFmLo,x
    iny
    lda (<CardPsgWork),y
    sta a:CardPsgMainFmHi,x
    stz a:CardPsgMainFmAt,x
    sxy
    jmp psg_main_skip_byte
; @card 02:C6EF psg_main_cmd_fm_delay
; WHAT IT DOES: Command $E8: Sets the frames from a note's start before its modulation.
; HOW: The operand to CardPsgMainFmDelay; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_fm_delay:
    lda (<CardPsgPtr)
    sta a:CardPsgMainFmDelay,y
    jmp psg_main_skip_byte
; @card 02:C6F7 psg_main_cmd_effect_octave
; WHAT IT DOES: Command $E9: Sets the octave the channel's effects' amounts are written for.
; HOW: The operand's low three bits to CardPsgMainEffectOctave; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_effect_octave:
    lda (<CardPsgPtr)
    and #$07
    sta a:CardPsgMainEffectOctave,y
    jmp psg_main_skip_byte
; @card 02:C701 psg_main_cmd_pe
; WHAT IT DOES: Command $EA: Sets the channel's pitch envelope list from CardPsgPeTable, from its start.
; HOW: The table's word for the operand to CardPsgMainPeLo and Hi, CardPsgMainPeAt 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_pe:
    sxy
    lda (<CardPsgPtr)
    asl a
    tay
    lda a:CardPsgPeTable
    sta z:CardPsgWork
    lda a:CardPsgPeTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork),y
    sta a:CardPsgMainPeLo,x
    iny
    lda (<CardPsgWork),y
    sta a:CardPsgMainPeHi,x
    stz a:CardPsgMainPeAt,x
    sxy
    jmp psg_main_skip_byte
; @card 02:C722 psg_main_cmd_pe_delay
; WHAT IT DOES: Command $EB: Sets the frames from a note's start before its pitch envelope.
; HOW: The operand to CardPsgMainPeDelay; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_pe_delay:
    lda (<CardPsgPtr)
    sta a:CardPsgMainPeDelay,y
    jmp psg_main_skip_byte
; @card 02:C72A psg_main_cmd_detune
; WHAT IT DOES: Command $EC: Sets an amount added to the channel's every frequency.
; HOW: The operand to CardPsgMainDetune; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_detune:
    lda (<CardPsgPtr)
    sta a:CardPsgMainDetune,y
    jmp psg_main_skip_byte
; @card 02:C732 psg_main_cmd_sweep_step
; WHAT IT DOES: Command $ED: Sets the channel's pitch sweep's step.
; HOW: The operand to CardPsgMainSweepStep; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_sweep_step:
    lda (<CardPsgPtr)
    sta a:CardPsgMainSweepStep,y
    jmp psg_main_skip_byte
; @card 02:C73A psg_main_cmd_sweep_time
; WHAT IT DOES: Command $EE: Sets the frames the channel's pitch sweep moves before it holds.
; HOW: The operand to CardPsgMainSweepTime; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_sweep_time:
    lda (<CardPsgPtr)
    sta a:CardPsgMainSweepTime,y
    jmp psg_main_skip_byte
; @card 02:C742 psg_main_cmd_jump
; WHAT IT DOES: Command $EF: Sends the track to the address in its two operand bytes.
; HOW: The word, low byte first, to CardPsgPtr; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_jump:
    lda (<CardPsgPtr)
    tax
    inc z:CardPsgPtr
    bne psg_main_cmd_jump_at0
    inc z:CardPsgPtrHi
psg_main_cmd_jump_at0:
    lda (<CardPsgPtr)
    sta z:CardPsgPtrHi
    stx z:CardPsgPtr
    jmp psg_main_read_next
; @card 02:C754 psg_main_cmd_call
; WHAT IT DOES: Command $F0: Calls a part of the track at the address in its two operand bytes: the place of the address is pushed, to come back to.
; HOW: CardPsgPtr pushed on the channel's call stack (psg_main_stack_top), its depth in CardPsgMainKind 2 more, the word to CardPsgPtr; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_call:
    sxy
    jsr psg_main_stack_top
    lda z:CardPsgPtr
    sta (<CardPsgWork),y
    iny
    lda z:CardPsgPtrHi
    sta (<CardPsgWork),y
    iny
    sty z:CardPsgWork
    lda a:CardPsgMainKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgMainKind,x
    lda (<CardPsgPtr)
    tay
    inc z:CardPsgPtr
    bne psg_main_cmd_call_at0
    inc z:CardPsgPtrHi
psg_main_cmd_call_at0:
    lda (<CardPsgPtr)
    sta z:CardPsgPtrHi
    sty z:CardPsgPtr
    sxy
    jmp psg_main_read_next
; @card 02:C781 psg_main_cmd_return
; WHAT IT DOES: Command $F1: Returns from a call to the place after the call's address.
; HOW: CardPsgPtr pulled from the channel's call stack, its depth in CardPsgMainKind 2 less, stepped past the address's first byte; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_return:
    sxy
    jsr psg_main_stack_top
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtrHi
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtr
    sty z:CardPsgWork
    lda a:CardPsgMainKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgMainKind,x
    inc z:CardPsgPtr
    bne psg_main_cmd_return_at0
    inc z:CardPsgPtrHi
psg_main_cmd_return_at0:
    sxy
    jmp psg_main_skip_byte
; @card 02:C7A5 psg_main_cmd_transpose
; WHAT IT DOES: Command $F2: Sets the semitones added to the channel's notes.
; HOW: The operand doubled to CardPsgMainTranspose; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_transpose:
    lda (<CardPsgPtr)
    asl a
    sta a:CardPsgMainTranspose,y
    jmp psg_main_skip_byte
; @card 02:C7AE psg_main_cmd_transpose_add
; WHAT IT DOES: Command $F3: Adds semitones to the channel's transpose.
; HOW: The operand doubled, in CardPsgWork, added to CardPsgMainTranspose; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_transpose_add:
    lda (<CardPsgPtr)
    asl a
    sta z:CardPsgWork
    lda a:CardPsgMainTranspose,y
    clc
    adc z:CardPsgWork
    sta a:CardPsgMainTranspose,y
    bra psg_main_skip_byte
; @card 02:C7BE psg_main_cmd_transpose_all
; WHAT IT DOES: Command $F4: Sets the semitones added to the notes of every channel of the track that is playing.
; HOW: Y kept on the stack; the operand doubled to CardPsgMainTranspose of each channel, 5 down to 0, whose CardPsgMainState is not 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_transpose_all:
    phy
    lda (<CardPsgPtr)
    asl a
    tay
    ldx #$05
psg_main_cmd_transpose_all_at0:
    lda a:CardPsgMainState,x
    beq psg_main_cmd_transpose_all_at1
    tya
    sta a:CardPsgMainTranspose,x
psg_main_cmd_transpose_all_at1:
    dex
    bpl psg_main_cmd_transpose_all_at0
    ply
    bra psg_main_skip_byte
; @card 02:C7D4 psg_main_cmd_volume_slide
; WHAT IT DOES: Command $F5: Starts a slide of the channel's volume: the signed operand its step.
; HOW: The operand to CardPsgMainVolumeSlide, CardPsgMainVolumeFraction 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_volume_slide:
    lda (<CardPsgPtr)
    sta a:CardPsgMainVolumeSlide,y
    cla
    sta a:CardPsgMainVolumeFraction,y
    bra psg_main_skip_byte
; @card 02:C7DF psg_main_cmd_right_slide
; WHAT IT DOES: Command $F6: Starts a slide of the channel's right volume: the signed operand its step.
; HOW: The operand to CardPsgMainRightSlide, CardPsgMainRightFraction 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_right_slide:
    lda (<CardPsgPtr)
    sta a:CardPsgMainRightSlide,y
    cla
    sta a:CardPsgMainRightFraction,y
    bra psg_main_skip_byte
; @card 02:C7EA psg_main_cmd_left_slide
; WHAT IT DOES: Command $F7: Starts a slide of the channel's left volume: the signed operand its step.
; HOW: The operand to CardPsgMainLeftSlide, CardPsgMainLeftFraction 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_left_slide:
    lda (<CardPsgPtr)
    sta a:CardPsgMainLeftSlide,y
    cla
    sta a:CardPsgMainLeftFraction,y
    bra psg_main_skip_byte
; @card 02:C7F5 psg_main_cmd_kind
; WHAT IT DOES: Command $F8: Sets the channel's kind: 0 tones, 1 percussion (which has no release).
; HOW: The operand in CardPsgMainKind's high nibble, its depth kept; for 1, CardPsgMainReleaseLo and Hi 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_kind:
    lda (<CardPsgPtr)
    asl a
    asl a
    asl a
    asl a
    sta z:CardPsgWork
    lda a:CardPsgMainKind,y
    and #$0F
    ora z:CardPsgWork
    sta a:CardPsgMainKind,y
    lda (<CardPsgPtr)
    cmp #$01
    bne psg_main_skip_byte
    cla
    sta a:CardPsgMainReleaseLo,y
    sta a:CardPsgMainReleaseHi,y
    bra psg_main_skip_byte
; @card 02:C816 psg_main_cmd_fade
; WHAT IT DOES: Command $FE: Fades the main track out: the operand's size its step, the fade from nothing. 0 or $80 leaves the fade as it is.
; HOW: BIT #$7F; the step to CardPsgMainFadeStep, CardPsgMainFadePhase and FadeTicks 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_main_cmd_fade:
    lda (<CardPsgPtr)
    bit #$7F
    beq psg_main_skip_byte
    cmp #$00
    bpl psg_main_cmd_fade_at0
    eor #$FF
    inc a
psg_main_cmd_fade_at0:
    sta a:CardPsgMainFadeStep
    stz a:CardPsgMainFadePhase
    stz a:CardPsgMainFadeTicks
    bra psg_main_skip_byte
; @card 02:C82E psg_main_cmd_end
; WHAT IT DOES: Command $FF: Ends the channel's part of the track: it is stopped at the track's next write to the PSG.
; HOW: CardPsgMainState 2; RTS.
; WAITS: no.
; Entry: A the command, Y the channel. Exit: A 2, N and Z from it; the rest as they were.
psg_main_cmd_end:
    lda #$02
    sta a:CardPsgMainState,y
    rts
; @card 02:C834 psg_main_skip_byte
; WHAT IT DOES: The end of most of the main track's commands: the read stepped past the command's operand byte and taken on.
; HOW: INC CardPsgPtr (and its high byte when it wraps); a jump back to the read.
; WAITS: no.
; Entry: Y the channel, CardPsgPtr at the operand. Exit: as the read it goes back to leaves.
psg_main_skip_byte:
    inc z:CardPsgPtr
    bne psg_main_skip_byte_at0
    inc z:CardPsgPtrHi
psg_main_skip_byte_at0:
    jmp psg_main_read_next
; @card 02:C83D psg_main_stack_top
; WHAT IT DOES: Finds the top of a channel's call stack in the main track: the stack's address and the depth in it.
; HOW: PsgMainStackLo and Hi (CardPsgMainStack plus 12 a channel) to CardPsgWork; CardPsgMainKind's low nibble to Y.
; WAITS: no.
; Entry: X the channel. Exit: A and Y the depth, N and Z from it; X kept.
psg_main_stack_top:
    lda a:PsgMainStackLo,x
    sta z:CardPsgWork
    lda a:PsgMainStackHi,x
    sta z:CardPsgWorkHi
    lda a:CardPsgMainKind,x
    and #$0F
    tay
    rts

; @card 02:CD12 psg_sub_step
; WHAT IT DOES: Steps the sub track once: starts a song asked for, and unless the track is idle reads, slides, sounds and shapes each playing channel, fades it and writes the PSG; answers which channels play.
; HOW: psg_sub_start_song; TST #$40 of CardPsgStatus (idle); for CardPsgChannel 5 down to 0 with CardPsgSubState not 0: psg_sub_read_track, psg_sub_slide_channel, psg_sub_percussion, psg_sub_volume_envelope, psg_sub_pitch_effects; psg_sub_fade_tick, psg_sub_write_channels; a tail jump to psg_sstat.
; WAITS: no.
; Entry: nothing. Exit: as psg_sstat leaves, over the calls': A the mask of playing channels, which run_bank2_tasks tests for 0.
psg_sub_step:
    jsr psg_sub_start_song
    tst #$40,a:CardPsgStatus
    bne psg_sub_step_at2
    lda #$05
    sta a:CardPsgChannel
psg_sub_step_at0:
    ldx a:CardPsgChannel
    lda a:CardPsgSubState,x
    beq psg_sub_step_at1
    jsr psg_sub_read_track
    jsr psg_sub_slide_channel
    jsr psg_sub_percussion
    jsr psg_sub_volume_envelope
    jsr psg_sub_pitch_effects
psg_sub_step_at1:
    dec a:CardPsgChannel
    bpl psg_sub_step_at0
    jsr psg_sub_fade_tick
    jsr psg_sub_write_channels
psg_sub_step_at2:
    jmp psg_sstat

; @card 02:CDF6 psg_sub_read_track
; WHAT IT DOES: A channel's step of the sub track's reader: counts its note down, and at the note's end reads the track on from the channel's place: its commands, until a note or the track's end.
; HOW: DEC CardPsgSubLengthLeft; at 0, SXY and CardPsgSubTrackLo and Hi to CardPsgPtr; then each byte read and stepped past (sub_read_next): pushed; below $D0 psg_sub_note; else pulled and a JMP through PsgSubCommands by the command less $D0, doubled (a word to the read itself is a command of nothing).
; WAITS: no.
; Entry: X the channel. Exit: counting, N and Z from the count, the rest as they were; else as the note or the track's end leaves.
psg_sub_read_track:
    dec a:CardPsgSubLengthLeft,x
    beq psg_sub_read_track_at0
    rts
psg_sub_read_track_at0:
    sxy
    lda a:CardPsgSubTrackLo,y
    sta z:CardPsgPtr
    lda a:CardPsgSubTrackHi,y
    sta z:CardPsgPtrHi
psg_sub_read_next:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_sub_read_track_at1
    inc z:CardPsgPtrHi
psg_sub_read_track_at1:
    pha
    cmp #$D0
    bcc psg_sub_note
    sec
    sbc #$D0
    asl a
    tax
    pla
    jmp (PsgSubCommands,x)

; @card 02:CE7D psg_sub_note
; WHAT IT DOES: A note of the sub track: its length and gate, then a rest, a percussion sound, a noise or a tone, and the channel's place kept for its next read.
; HOW: Length: the low nibble plus one times CardPsgSubLengthUnit (by adds), or with no unit the next byte, to CardPsgSubLengthLeft. Gate: the length, less (a byte at the place not $DA, the tie) CardPsgSubQuantize times an eighth of it, to CardPsgSubGateLeft. The note's byte pulled: high nibble 0 a rest (state 0); else the note less 1 doubled, and by CardPsgSubKind's high nibble: 0 a tone (psg_sub_note_tone); 1 its percussion stream's address, from CardPsgPcTable's word, to CardPsgSubDrumLo and Hi; other kinds on channels 4 and 5 the note plus CardPsgSubTranspose halved, the noise; on 0 to 3 a tone. A tied note (state 3) held (1); any other given state 2 with its effects' places and delays reset. The place to CardPsgSubTrackLo and Hi.
; WAITS: no.
; Entry: A the note's byte, which is also on the stack; Y the channel; CardPsgPtr past the byte. Exit: A {T}TrackHi, N and Z from it, Y the channel; X and C as the path left them (the note state's compare, or for a rest the gate's last); V as the last add or subtract left it.
psg_sub_note:
    ldx a:CardPsgSubLengthUnit,y
    beq psg_sub_note_at2
    and #$0F
    inc a
    cmp a:CardPsgSubLengthUnit,y
    bcs psg_sub_note_at0
    sax
psg_sub_note_at0:
    sta z:CardPsgWork
    clc
psg_sub_note_at1:
    dex
    beq psg_sub_note_at3
    adc z:CardPsgWork
    bra psg_sub_note_at1
psg_sub_note_at2:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_sub_note_at3
    inc z:CardPsgPtrHi
psg_sub_note_at3:
    sta a:CardPsgSubLengthLeft,y
    tax
    lda (<CardPsgPtr)
    sax
    cpx #$DA
    beq psg_sub_note_at5
    lsr a
    lsr a
    lsr a
    sta z:CardPsgWork
    sec
    lda a:CardPsgSubLengthLeft,y
    ldx a:CardPsgSubQuantize,y
psg_sub_note_at4:
    beq psg_sub_note_at5
    sbc z:CardPsgWork
    dex
    bra psg_sub_note_at4
psg_sub_note_at5:
    sta a:CardPsgSubGateLeft,y
    pla
    and #$F0
    bne psg_sub_note_at6
    cla
    jmp psg_sub_note_state
psg_sub_note_at6:
    sec
    sbc #$10
    lsr a
    lsr a
    lsr a
    tax
    lda a:CardPsgSubKind,y
    and #$F0
    sax
    beq psg_sub_note_tone
    cpx #$10
    bne psg_sub_note_at8
    clc
    adc a:CardPsgPcTable
    sta z:CardPsgWork
    cla
    adc a:CardPsgPcTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork)
    sta a:CardPsgSubDrumLo,y
    inc z:CardPsgWork
    bne psg_sub_note_at7
    inc z:CardPsgWorkHi
psg_sub_note_at7:
    lda (<CardPsgWork)
    sta a:CardPsgSubDrumHi,y
    bra psg_sub_note_start
psg_sub_note_at8:
    cpy #$04
    bcc psg_sub_note_tone
    clc
    adc a:CardPsgSubTranspose,y
    lsr a
    sta a:CardPsgSubNoise-4,y
    bra psg_sub_note_start

; @card 02:CF0E psg_sub_note_tone
; WHAT IT DOES: A tone of the sub track: its frequency from its octave, the note and the transpose, then the note started or held.
; HOW: PsgSubOctaves-1 by CardPsgSubOctave plus the note plus CardPsgSubTranspose indexes PsgNoteFreqs: the word to CardPsgSubNoteFreqLo and Hi; channels 4 and 5 set to tones (CardPsgSubNoise $80); then as psg_sub_note: the state and the place.
; WAITS: no.
; Entry: A the note less 1, doubled; Y the channel. Exit: as psg_sub_note's, X the frequency's index.
psg_sub_note_tone:
    ldx a:CardPsgSubOctave,y
    clc
    adc a:PsgSubOctaves-1,x
    adc a:CardPsgSubTranspose,y
    tax
    lda a:PsgNoteFreqs,x
    sta a:CardPsgSubNoteFreqLo,y
    lda a:PsgNoteFreqs+1,x
    sta a:CardPsgSubNoteFreqHi,y
    cpy #$04
    bcc psg_sub_note_start
    lda #$80
    sta a:CardPsgSubNoise-4,y
psg_sub_note_start:
    lda a:CardPsgSubNoteState,y
    cmp #$03
    bne psg_sub_note_tone_at0
    lda #$01
    bra psg_sub_note_state
psg_sub_note_tone_at0:
    cla
    sta a:CardPsgSubFmAt,y
    sta a:CardPsgSubPeAt,y
    sta a:CardPsgSubSweepLo,y
    sta a:CardPsgSubSweepHi,y
    lda a:CardPsgSubFmDelay,y
    sta a:CardPsgSubFmCount,y
    lda a:CardPsgSubPeDelay,y
    sta a:CardPsgSubPeCount,y
    lda a:CardPsgSubSweepTime,y
    sta a:CardPsgSubSweepCount,y
    lda #$02
psg_sub_note_state:
    sta a:CardPsgSubNoteState,y
    lda z:CardPsgPtr
    sta a:CardPsgSubTrackLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgSubTrackHi,y
    rts
; @card 02:CF68 psg_sub_cmd_length_unit
; WHAT IT DOES: Command $D0: Sets the channel's length unit: each note's length is its low nibble plus one, times the unit; 0 takes the length from the byte after the note.
; HOW: The operand's low nibble to CardPsgSubLengthUnit; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_length_unit:
    lda (<CardPsgPtr)
    and #$0F
    sta a:CardPsgSubLengthUnit,y
    jmp psg_sub_skip_byte
; @card 02:CF72 psg_sub_cmd_octave
; WHAT IT DOES: Command $D1-$D7: Sets the channel's octave from the command itself.
; HOW: The command's low three bits to CardPsgSubOctave; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_octave:
    and #$07
    sta a:CardPsgSubOctave,y
    jmp psg_sub_read_next
; @card 02:CF7A psg_sub_cmd_octave_up
; WHAT IT DOES: Command $D8: Moves the channel's octave up one.
; HOW: INC CardPsgSubOctave of CardPsgChannel's channel; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_octave_up:
    ldx a:CardPsgChannel
    inc a:CardPsgSubOctave,x
    jmp psg_sub_read_next
; @card 02:CF83 psg_sub_cmd_octave_down
; WHAT IT DOES: Command $D9: Moves the channel's octave down one.
; HOW: DEC CardPsgSubOctave of CardPsgChannel's channel; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_octave_down:
    ldx a:CardPsgChannel
    dec a:CardPsgSubOctave,x
    jmp psg_sub_read_next
; @card 02:CF8C psg_sub_cmd_tie
; WHAT IT DOES: Command $DA: Ties the next note to this one: it is held, not started again.
; HOW: CardPsgSubNoteState 3; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_tie:
    lda #$03
    sta a:CardPsgSubNoteState,y
    jmp psg_sub_read_next
; @card 02:CF94 psg_sub_cmd_volume
; WHAT IT DOES: Command $DC: Sets the channel's volume: the operand's low five bits, 0 down to $1F less, and stops its volume slide.
; HOW: The bits less $1F to CardPsgSubVolume, CardPsgSubVolumeSlide 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_volume:
    lda (<CardPsgPtr)
    and #$1F
    sec
    sbc #$1F
    sta a:CardPsgSubVolume,y
    cla
    sta a:CardPsgSubVolumeSlide,y
    jmp psg_sub_skip_byte
; @card 02:CFA5 psg_sub_cmd_balance
; WHAT IT DOES: Command $DD: Sets the channel's balance and stops both its balance slides.
; HOW: The operand to CardPsgSubBalance, CardPsgSubRightSlide and LeftSlide 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_balance:
    lda (<CardPsgPtr)
    sta a:CardPsgSubBalance,y
    cla
    sta a:CardPsgSubRightSlide,y
    sta a:CardPsgSubLeftSlide,y
    jmp psg_sub_skip_byte
; @card 02:CFB4 psg_sub_cmd_quantize
; WHAT IT DOES: Command $DE: Sets how much of each note is held before its release: an operand of 1 to 8 eighths.
; HOW: 8 less the operand's count (the operand less 1 in three bits, less 8, inverted) to CardPsgSubQuantize; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_quantize:
    lda (<CardPsgPtr)
    dec a
    and #$07
    sec
    sbc #$08
    eor #$FF
    sta a:CardPsgSubQuantize,y
    jmp psg_sub_skip_byte
; @card 02:CFC4 psg_sub_cmd_volume_add
; WHAT IT DOES: Command $DF: Adds the signed operand to the channel's volume, kept between $E1 (-31) and 0.
; HOW: CardPsgSubVolume plus the operand: not negative made 0, below $E1 made $E1; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_volume_add:
    lda a:CardPsgSubVolume,y
    clc
    adc (<CardPsgPtr)
    bmi psg_sub_cmd_volume_add_at0
    cla
    bra psg_sub_cmd_volume_add_at1
psg_sub_cmd_volume_add_at0:
    cmp #$E1
    bcs psg_sub_cmd_volume_add_at1
    lda #$E1
psg_sub_cmd_volume_add_at1:
    sta a:CardPsgSubVolume,y
    jmp psg_sub_skip_byte
; @card 02:CFDB psg_sub_cmd_loop
; WHAT IT DOES: Command $E1: Sends the track back to its loop point: its start, or where command $E2 marked.
; HOW: CardPsgSubLoopLo and Hi to CardPsgPtr; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_loop:
    lda a:CardPsgSubLoopLo,y
    sta z:CardPsgPtr
    lda a:CardPsgSubLoopHi,y
    sta z:CardPsgPtrHi
    jmp psg_sub_read_next
; @card 02:CFE8 psg_sub_cmd_loop_mark
; WHAT IT DOES: Command $E2: Marks the track's loop point here.
; HOW: CardPsgPtr to CardPsgSubLoopLo and Hi; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_loop_mark:
    lda z:CardPsgPtr
    sta a:CardPsgSubLoopLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgSubLoopHi,y
    jmp psg_sub_read_next
; @card 02:CFF5 psg_sub_cmd_repeat
; WHAT IT DOES: Command $E3: Starts a repeat of what follows, the operand's count of times (0 taken as 2).
; HOW: The place after the operand and the count pushed on the channel's call stack (psg_sub_stack_top), its depth in CardPsgSubKind's low nibble 3 more; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_repeat:
    sxy
    lda (<CardPsgPtr)
    bne psg_sub_cmd_repeat_at0
    lda #$02
psg_sub_cmd_repeat_at0:
    pha
    inc z:CardPsgPtr
    bne psg_sub_cmd_repeat_at1
    inc z:CardPsgPtrHi
psg_sub_cmd_repeat_at1:
    jsr psg_sub_stack_top
    lda z:CardPsgPtr
    sta (<CardPsgWork),y
    iny
    lda z:CardPsgPtrHi
    sta (<CardPsgWork),y
    iny
    pla
    sta (<CardPsgWork),y
    iny
    sty z:CardPsgWork
    lda a:CardPsgSubKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgSubKind,x
    sxy
    jmp psg_sub_read_next
; @card 02:D024 psg_sub_cmd_repeat_end
; WHAT IT DOES: Command $E4: Ends a repeat: while its count lasts the track goes back to the repeat's start; at its end the repeat is dropped.
; HOW: The count on the channel's call stack less 1: not 0, kept, and CardPsgPtr from the stack; 0, the depth in CardPsgSubKind 3 less; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_repeat_end:
    sxy
    jsr psg_sub_stack_top
    dey
    lda (<CardPsgWork),y
    dec a
    beq psg_sub_cmd_repeat_end_at0
    sta (<CardPsgWork),y
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtrHi
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtr
    sxy
    jmp psg_sub_read_next
psg_sub_cmd_repeat_end_at0:
    dey
    dey
    sty z:CardPsgWork
    lda a:CardPsgSubKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgSubKind,x
    sxy
    jmp psg_sub_read_next
; @card 02:D050 psg_sub_cmd_wave
; WHAT IT DOES: Command $E5: Sets the channel's waveform, written to the PSG at its next step (bit 7 clear).
; HOW: The operand to CardPsgSubWave; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_wave:
    lda (<CardPsgPtr)
    sta a:CardPsgSubWave,y
    jmp psg_sub_skip_byte
; @card 02:D058 psg_sub_cmd_envelope
; WHAT IT DOES: Command $E6: Sets the channel's volume envelope: below $10 one of bank 2's, else from CardPsgEnvelopeTable's list; a list that starts $FB gives the release's rate first.
; HOW: The list's address (PsgEnvelopeList, or the table's word for the operand less $10) to CardPsgWork; CardPsgSubReleaseLo and Hi 0, or the two bytes after a $FB, which the list then starts past; the list to CardPsgSubEnvelopeLo and Hi, SegmentLeft, LevelHi, RateLo and Hi 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_envelope:
    sxy
    lda (<CardPsgPtr)
    cmp #$10
    bcs psg_sub_cmd_envelope_at0
    asl a
    tay
    lda a:PsgEnvelopeList,y
    sta z:CardPsgWork
    lda a:PsgEnvelopeList+1,y
    sta z:CardPsgWorkHi
    bra psg_sub_cmd_envelope_at2
psg_sub_cmd_envelope_at0:
    sec
    sbc #$10
    asl a
    clc
    adc a:CardPsgEnvelopeTable
    sta z:CardPsgWork
    cla
    adc a:CardPsgEnvelopeTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork)
    tay
    inc z:CardPsgWork
    bne psg_sub_cmd_envelope_at1
    inc z:CardPsgWorkHi
psg_sub_cmd_envelope_at1:
    lda (<CardPsgWork)
    sta z:CardPsgWorkHi
    sty z:CardPsgWork
psg_sub_cmd_envelope_at2:
    stz a:CardPsgSubReleaseLo,x
    stz a:CardPsgSubReleaseHi,x
    lda (<CardPsgWork)
    cmp #$FB
    bne psg_sub_cmd_envelope_at3
    ldy #$01
    lda (<CardPsgWork),y
    sta a:CardPsgSubReleaseLo,x
    iny
    lda (<CardPsgWork),y
    sta a:CardPsgSubReleaseHi,x
    lda #$03
    clc
    adc z:CardPsgWork
    sta z:CardPsgWork
    cla
    adc z:CardPsgWorkHi
    sta z:CardPsgWorkHi
psg_sub_cmd_envelope_at3:
    lda z:CardPsgWork
    sta a:CardPsgSubEnvelopeLo,x
    lda z:CardPsgWorkHi
    sta a:CardPsgSubEnvelopeHi,x
    stz a:CardPsgSubSegmentLeft,x
    stz a:CardPsgSubLevelHi,x
    stz a:CardPsgSubRateLo,x
    stz a:CardPsgSubRateHi,x
    sxy
    jmp psg_sub_skip_byte
; @card 02:D0CB psg_sub_cmd_fm
; WHAT IT DOES: Command $E7: Sets the channel's frequency modulation list from CardPsgFmTable, from its start.
; HOW: The table's word for the operand to CardPsgSubFmLo and Hi, CardPsgSubFmAt 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_fm:
    sxy
    lda (<CardPsgPtr)
    asl a
    tay
    lda a:CardPsgFmTable
    sta z:CardPsgWork
    lda a:CardPsgFmTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork),y
    sta a:CardPsgSubFmLo,x
    iny
    lda (<CardPsgWork),y
    sta a:CardPsgSubFmHi,x
    stz a:CardPsgSubFmAt,x
    sxy
    jmp psg_sub_skip_byte
; @card 02:D0EC psg_sub_cmd_fm_delay
; WHAT IT DOES: Command $E8: Sets the frames from a note's start before its modulation.
; HOW: The operand to CardPsgSubFmDelay; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_fm_delay:
    lda (<CardPsgPtr)
    sta a:CardPsgSubFmDelay,y
    jmp psg_sub_skip_byte
; @card 02:D0F4 psg_sub_cmd_effect_octave
; WHAT IT DOES: Command $E9: Sets the octave the channel's effects' amounts are written for.
; HOW: The operand's low three bits to CardPsgSubEffectOctave; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_effect_octave:
    lda (<CardPsgPtr)
    and #$07
    sta a:CardPsgSubEffectOctave,y
    jmp psg_sub_skip_byte
; @card 02:D0FE psg_sub_cmd_pe
; WHAT IT DOES: Command $EA: Sets the channel's pitch envelope list from CardPsgPeTable, from its start.
; HOW: The table's word for the operand to CardPsgSubPeLo and Hi, CardPsgSubPeAt 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_pe:
    sxy
    lda (<CardPsgPtr)
    asl a
    tay
    lda a:CardPsgPeTable
    sta z:CardPsgWork
    lda a:CardPsgPeTableHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork),y
    sta a:CardPsgSubPeLo,x
    iny
    lda (<CardPsgWork),y
    sta a:CardPsgSubPeHi,x
    stz a:CardPsgSubPeAt,x
    sxy
    jmp psg_sub_skip_byte
; @card 02:D11F psg_sub_cmd_pe_delay
; WHAT IT DOES: Command $EB: Sets the frames from a note's start before its pitch envelope.
; HOW: The operand to CardPsgSubPeDelay; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_pe_delay:
    lda (<CardPsgPtr)
    sta a:CardPsgSubPeDelay,y
    jmp psg_sub_skip_byte
; @card 02:D127 psg_sub_cmd_detune
; WHAT IT DOES: Command $EC: Sets an amount added to the channel's every frequency.
; HOW: The operand to CardPsgSubDetune; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_detune:
    lda (<CardPsgPtr)
    sta a:CardPsgSubDetune,y
    jmp psg_sub_skip_byte
; @card 02:D12F psg_sub_cmd_sweep_step
; WHAT IT DOES: Command $ED: Sets the channel's pitch sweep's step.
; HOW: The operand to CardPsgSubSweepStep; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_sweep_step:
    lda (<CardPsgPtr)
    sta a:CardPsgSubSweepStep,y
    jmp psg_sub_skip_byte
; @card 02:D137 psg_sub_cmd_sweep_time
; WHAT IT DOES: Command $EE: Sets the frames the channel's pitch sweep moves before it holds.
; HOW: The operand to CardPsgSubSweepTime; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_sweep_time:
    lda (<CardPsgPtr)
    sta a:CardPsgSubSweepTime,y
    jmp psg_sub_skip_byte
; @card 02:D13F psg_sub_cmd_jump
; WHAT IT DOES: Command $EF: Sends the track to the address in its two operand bytes.
; HOW: The word, low byte first, to CardPsgPtr; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_jump:
    lda (<CardPsgPtr)
    tax
    inc z:CardPsgPtr
    bne psg_sub_cmd_jump_at0
    inc z:CardPsgPtrHi
psg_sub_cmd_jump_at0:
    lda (<CardPsgPtr)
    sta z:CardPsgPtrHi
    stx z:CardPsgPtr
    jmp psg_sub_read_next
; @card 02:D151 psg_sub_cmd_call
; WHAT IT DOES: Command $F0: Calls a part of the track at the address in its two operand bytes: the place of the address is pushed, to come back to.
; HOW: CardPsgPtr pushed on the channel's call stack (psg_sub_stack_top), its depth in CardPsgSubKind 2 more, the word to CardPsgPtr; then back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_call:
    sxy
    jsr psg_sub_stack_top
    lda z:CardPsgPtr
    sta (<CardPsgWork),y
    iny
    lda z:CardPsgPtrHi
    sta (<CardPsgWork),y
    iny
    sty z:CardPsgWork
    lda a:CardPsgSubKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgSubKind,x
    lda (<CardPsgPtr)
    tay
    inc z:CardPsgPtr
    bne psg_sub_cmd_call_at0
    inc z:CardPsgPtrHi
psg_sub_cmd_call_at0:
    lda (<CardPsgPtr)
    sta z:CardPsgPtrHi
    sty z:CardPsgPtr
    sxy
    jmp psg_sub_read_next
; @card 02:D17E psg_sub_cmd_return
; WHAT IT DOES: Command $F1: Returns from a call to the place after the call's address.
; HOW: CardPsgPtr pulled from the channel's call stack, its depth in CardPsgSubKind 2 less, stepped past the address's first byte; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_return:
    sxy
    jsr psg_sub_stack_top
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtrHi
    dey
    lda (<CardPsgWork),y
    sta z:CardPsgPtr
    sty z:CardPsgWork
    lda a:CardPsgSubKind,x
    and #$F0
    ora z:CardPsgWork
    sta a:CardPsgSubKind,x
    inc z:CardPsgPtr
    bne psg_sub_cmd_return_at0
    inc z:CardPsgPtrHi
psg_sub_cmd_return_at0:
    sxy
    jmp psg_sub_skip_byte
; @card 02:D1A2 psg_sub_cmd_transpose
; WHAT IT DOES: Command $F2: Sets the semitones added to the channel's notes.
; HOW: The operand doubled to CardPsgSubTranspose; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_transpose:
    lda (<CardPsgPtr)
    asl a
    sta a:CardPsgSubTranspose,y
    jmp psg_sub_skip_byte
; @card 02:D1AB psg_sub_cmd_transpose_add
; WHAT IT DOES: Command $F3: Adds semitones to the channel's transpose.
; HOW: The operand doubled, in CardPsgWork, added to CardPsgSubTranspose; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_transpose_add:
    lda (<CardPsgPtr)
    asl a
    sta z:CardPsgWork
    lda a:CardPsgSubTranspose,y
    clc
    adc z:CardPsgWork
    sta a:CardPsgSubTranspose,y
    bra psg_sub_skip_byte
; @card 02:D1BB psg_sub_cmd_transpose_all
; WHAT IT DOES: Command $F4: Sets the semitones added to the notes of every channel of the track that is playing.
; HOW: Y kept on the stack; the operand doubled to CardPsgSubTranspose of each channel, 5 down to 0, whose CardPsgSubState is not 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_transpose_all:
    phy
    lda (<CardPsgPtr)
    asl a
    tay
    ldx #$05
psg_sub_cmd_transpose_all_at0:
    lda a:CardPsgSubState,x
    beq psg_sub_cmd_transpose_all_at1
    tya
    sta a:CardPsgSubTranspose,x
psg_sub_cmd_transpose_all_at1:
    dex
    bpl psg_sub_cmd_transpose_all_at0
    ply
    bra psg_sub_skip_byte
; @card 02:D1D1 psg_sub_cmd_volume_slide
; WHAT IT DOES: Command $F5: Starts a slide of the channel's volume: the signed operand its step.
; HOW: The operand to CardPsgSubVolumeSlide, CardPsgSubVolumeFraction 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_volume_slide:
    lda (<CardPsgPtr)
    sta a:CardPsgSubVolumeSlide,y
    cla
    sta a:CardPsgSubVolumeFraction,y
    bra psg_sub_skip_byte
; @card 02:D1DC psg_sub_cmd_right_slide
; WHAT IT DOES: Command $F6: Starts a slide of the channel's right volume: the signed operand its step.
; HOW: The operand to CardPsgSubRightSlide, CardPsgSubRightFraction 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_right_slide:
    lda (<CardPsgPtr)
    sta a:CardPsgSubRightSlide,y
    cla
    sta a:CardPsgSubRightFraction,y
    bra psg_sub_skip_byte
; @card 02:D1E7 psg_sub_cmd_left_slide
; WHAT IT DOES: Command $F7: Starts a slide of the channel's left volume: the signed operand its step.
; HOW: The operand to CardPsgSubLeftSlide, CardPsgSubLeftFraction 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_left_slide:
    lda (<CardPsgPtr)
    sta a:CardPsgSubLeftSlide,y
    cla
    sta a:CardPsgSubLeftFraction,y
    bra psg_sub_skip_byte
; @card 02:D1F2 psg_sub_cmd_kind
; WHAT IT DOES: Command $F8: Sets the channel's kind: 0 tones, 1 percussion (which has no release).
; HOW: The operand in CardPsgSubKind's high nibble, its depth kept; for 1, CardPsgSubReleaseLo and Hi 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_kind:
    lda (<CardPsgPtr)
    asl a
    asl a
    asl a
    asl a
    sta z:CardPsgWork
    lda a:CardPsgSubKind,y
    and #$0F
    ora z:CardPsgWork
    sta a:CardPsgSubKind,y
    lda (<CardPsgPtr)
    cmp #$01
    bne psg_sub_skip_byte
    cla
    sta a:CardPsgSubReleaseLo,y
    sta a:CardPsgSubReleaseHi,y
    bra psg_sub_skip_byte
; @card 02:D213 psg_sub_cmd_fade
; WHAT IT DOES: Command $FE: Fades the sub track out: the operand's size its step, the fade from nothing. 0 or $80 leaves the fade as it is.
; HOW: BIT #$7F; the step to CardPsgSubFadeStep, CardPsgSubFadePhase and FadeTicks 0; then past its operand byte, back to the read
; WAITS: no.
; Entry: A the command, Y the channel, CardPsgPtr at its operand. Exit: as the read it goes back to leaves: a note's or the track's end.
psg_sub_cmd_fade:
    lda (<CardPsgPtr)
    bit #$7F
    beq psg_sub_skip_byte
    cmp #$00
    bpl psg_sub_cmd_fade_at0
    eor #$FF
    inc a
psg_sub_cmd_fade_at0:
    sta a:CardPsgSubFadeStep
    stz a:CardPsgSubFadePhase
    stz a:CardPsgSubFadeTicks
    bra psg_sub_skip_byte
; @card 02:D22B psg_sub_cmd_end
; WHAT IT DOES: Command $FF: Ends the channel's part of the track: it is stopped at the track's next write to the PSG.
; HOW: CardPsgSubState 2; RTS.
; WAITS: no.
; Entry: A the command, Y the channel. Exit: A 2, N and Z from it; the rest as they were.
psg_sub_cmd_end:
    lda #$02
    sta a:CardPsgSubState,y
    rts
; @card 02:D231 psg_sub_skip_byte
; WHAT IT DOES: The end of most of the sub track's commands: the read stepped past the command's operand byte and taken on.
; HOW: INC CardPsgPtr (and its high byte when it wraps); a jump back to the read.
; WAITS: no.
; Entry: Y the channel, CardPsgPtr at the operand. Exit: as the read it goes back to leaves.
psg_sub_skip_byte:
    inc z:CardPsgPtr
    bne psg_sub_skip_byte_at0
    inc z:CardPsgPtrHi
psg_sub_skip_byte_at0:
    jmp psg_sub_read_next
; @card 02:D23A psg_sub_stack_top
; WHAT IT DOES: Finds the top of a channel's call stack in the sub track: the stack's address and the depth in it.
; HOW: PsgSubStackLo and Hi (CardPsgSubStack plus 9 a channel) to CardPsgWork; CardPsgSubKind's low nibble to Y.
; WAITS: no.
; Entry: X the channel. Exit: A and Y the depth, N and Z from it; X kept.
psg_sub_stack_top:
    lda a:PsgSubStackLo,x
    sta z:CardPsgWork
    lda a:PsgSubStackHi,x
    sta z:CardPsgWorkHi
    lda a:CardPsgSubKind,x
    and #$0F
    tay
    rts

