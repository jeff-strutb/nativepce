; @card 02:D706 psg_wave_offset
; WHAT IT DOES: Makes a waveform's number into its offset in the table: the number times 32, in _EX and _EY zero page.
; HOW: Three shifts through zero page $E8.
; WAITS: no.
; Entry: A the number. Exit: $E8 the low byte and $E9 the high; A the high byte, C the last bit shifted out. N, Z from the last ROR; X, Y kept.
psg_wave_offset:
    stz z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    sta z:CardPsgPtrHi
    rts

; @card 02:D623 psg_tempo_tick
; WHAT IT DOES: Counts the sound's fade-out time: while the fade is on, adds the step to a phase and counts its overflows,
; and when the count reaches $1E asks every channel that is playing to stop.
; HOW: $2613 the fade's step (zero: off), added to $2614 in seven bits; a carry into bit 7 is one tick of $2615; at $1E ticks every
; channel whose state ($2607 plus the channel) is not zero is set to 2.
; WAITS: no.
; Entry: nothing. Exit: A, X and the flags as the last step left them: off, A 0, Z; below the limit, A the ticks, C 0; else X $FF,
; N, C 1.
psg_tempo_tick:
    lda a:CardPsgSubFadeStep
    beq psg_tempo_tick_at3
    clc
    adc a:CardPsgSubFadePhase
    bpl psg_tempo_tick_at0
    inc a:CardPsgSubFadeTicks
    and #$7F
psg_tempo_tick_at0:
    sta a:CardPsgSubFadePhase
    lda a:CardPsgSubFadeTicks
    cmp #$1E
    bcc psg_tempo_tick_at3
    ldx #$05
psg_tempo_tick_at1:
    lda a:CardPsgSubState,x
    beq psg_tempo_tick_at2
    lda #$02
    sta a:CardPsgSubState,x
psg_tempo_tick_at2:
    dex
    bpl psg_tempo_tick_at1
psg_tempo_tick_at3:
    rts

; @card 02:D64D psg_write_channels
; WHAT IT DOES: Writes the six channels' state to the PSG, from channel 5 down to 0: a channel asked to stop is silenced and forgotten; a
; new one gets its waveform, noise or frequency, balance and volume.
; HOW: Each channel's state at $2607: below 1 skipped; 2 and up: key off, state cleared, and the channel's busy bit cleared in $2474
; unless the player's mode is 1 or the channel is not used; 1: a new note: the waveform ($25FF bit 7 not yet set) copied as 32 bytes
; from the built-in table at $D9A6 or the user's at $22D2, then noise (channels 4 and 5, if bit 7 of $2601 is clear) or frequency,
; the balance, and the volume less the fade ($2615), written with the key on, or the key off if none is left.
; WAITS: no.
; Entry: nothing. Exit: X $FF, N from it; A and the other flags as the last channel left them.
; The PSG's registers at $0800 to $0807 and the arrays are by address; psg_wave_offset's frames are at $D68E and $D6A3.
psg_write_channels:
    ldx #$05
psg_write_channels_at0:
    lda a:CardPsgSubState,x
    cmp #$01
    bpl psg_write_channels_at1
    jmp psg_write_channels_at18
psg_write_channels_at1:
    stx a:PsgSelect
    beq psg_write_channels_at4
    stz a:PsgControl
    stz a:CardPsgSubState,x
    lda a:CardPsgMode
    cmp #$01
    beq psg_write_channels_at2
    lda a:CardPsgMainState,x
    beq psg_write_channels_at2
    lda a:CardPsgMainWave,x
    and #$7F
    sta a:CardPsgMainWave,x
psg_write_channels_at2:
    jmp psg_write_channels_at18
psg_write_channels_at4:
    lda a:CardPsgSubWave,x
    bmi psg_write_channels_at9
    ora #$80
    sta a:CardPsgSubWave,x
    and #$7F
    cmp #$2D
    bcs psg_write_channels_at5
    jsr psg_wave_offset
    lda #$A6
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda #$D9
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
    bra psg_write_channels_at6
psg_write_channels_at5:
    sec
    sbc #$2D
    jsr psg_wave_offset
    lda a:CardPsgWaveTable
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda a:CardPsgWaveTableHi
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
psg_write_channels_at6:
    lda #$40
    sta a:PsgControl
    stz a:PsgControl
    cly
psg_write_channels_at7:
    lda (<CardPsgPtr),y
    sta a:PsgWave
    iny
    cpy #$20
    bcc psg_write_channels_at7
psg_write_channels_at9:
    cpx #$04
    bcc psg_write_channels_at10
    lda a:CardPsgSubNoise-4,x
    bmi psg_write_channels_at10
    ora #$80
    sta a:PsgNoise
    bra psg_write_channels_at11
psg_write_channels_at10:
    stz a:PsgNoise
    lda a:CardPsgSubFreqLo,x
    sta a:PsgFreqLo
    lda a:CardPsgSubFreqHi,x
    sta a:PsgFreqHi
psg_write_channels_at11:
    lda a:CardPsgSubBalance,x
    sta a:PsgBalance
    lda a:CardPsgSubVolumeOut,x
    sec
    sbc a:CardPsgSubFadeTicks
    beq psg_write_channels_at12
    bpl psg_write_channels_at13
psg_write_channels_at12:
    stz a:PsgControl
    bra psg_write_channels_at18
psg_write_channels_at13:
    ora #$80
    sta a:PsgControl
psg_write_channels_at18:
    dex
    bmi psg_write_channels_at19
    jmp psg_write_channels_at0
psg_write_channels_at19:
    rts

; @card 02:D257 psg_slide_channel
; WHAT IT DOES: Moves the current channel's pitch, left volume and right volume one step towards where its slides are taking them.
; HOW: Each slide has a signed step ($255D, $2569, $2575 plus the channel) and a fraction ($2563, $256F, $257B): the step added to
; the fraction in seven bits, the carry out of bit 6 into bit 7 added to (or taken from) the whole part ($24AF, the nibbles of $25F9),
; clipped at its limit, where the slide ends by clearing its step.
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, X and the flags as the last step left them.
psg_slide_channel:
    ldx a:CardPsgChannel
    lda a:CardPsgSubVolumeSlide,x
    beq psg_slide_channel_at5
    bmi psg_slide_channel_at2
    clc
    adc a:CardPsgSubVolumeFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    clc
    adc a:CardPsgSubVolume,x
    beq psg_slide_channel_at4
    bmi psg_slide_channel_at4
    cla
    stz a:CardPsgSubVolumeSlide,x
    bra psg_slide_channel_at4
psg_slide_channel_at2:
    eor #$FF
    inc a
    clc
    adc a:CardPsgSubVolumeFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    sta z:CardPsgWorkHi
    lda a:CardPsgSubVolume,x
    sec
    sbc z:CardPsgWorkHi
    beq psg_slide_channel_at4
    cmp #$E1
    bcs psg_slide_channel_at4
    lda #$E1
    stz a:CardPsgSubVolumeSlide,x
psg_slide_channel_at4:
    sta a:CardPsgSubVolume,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgSubVolumeFraction,x
psg_slide_channel_at5:
    lda a:CardPsgSubRightSlide,x
    beq psg_slide_channel_at12
    bmi psg_slide_channel_at7
    clc
    adc a:CardPsgSubRightFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$0F
    clc
    adc z:CardPsgWorkHi
    cmp #$10
    bcc psg_slide_channel_at9
    lda #$0F
    stz a:CardPsgSubRightSlide,x
    bra psg_slide_channel_at9
psg_slide_channel_at7:
    eor #$FF
    inc a
    clc
    adc a:CardPsgSubRightFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$0F
    sec
    sbc z:CardPsgWorkHi
    bne psg_slide_channel_at9
    cla
    stz a:CardPsgSubRightSlide,x
psg_slide_channel_at9:
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$F0
    ora z:CardPsgWorkHi
    sta a:CardPsgSubBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgSubRightFraction,x
psg_slide_channel_at12:
    lda a:CardPsgSubLeftSlide,x
    beq psg_slide_channel_at19
    bmi psg_slide_channel_at14
    clc
    adc a:CardPsgSubLeftFraction,x
    sta z:CardPsgWork
    and #$80
    lsr a
    lsr a
    lsr a
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$F0
    clc
    adc z:CardPsgWorkHi
    bcc psg_slide_channel_at17
    lda #$F0
    stz a:CardPsgSubLeftSlide,x
    bra psg_slide_channel_at17
psg_slide_channel_at14:
    eor #$FF
    inc a
    clc
    adc a:CardPsgSubLeftFraction,x
    sta z:CardPsgWork
    and #$80
    lsr a
    lsr a
    lsr a
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$F0
    sec
    sbc z:CardPsgWorkHi
    bne psg_slide_channel_at17
    cla
    stz a:CardPsgSubLeftSlide,x
psg_slide_channel_at17:
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$0F
    ora z:CardPsgWorkHi
    sta a:CardPsgSubBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgSubLeftFraction,x
psg_slide_channel_at19:
    rts

; @card 02:D350 psg_read_notes
; WHAT IT DOES: Reads the current channel's note stream when the channel is in the state that wants it: a note's pitch, the sound's
; shape (its waveform pair), the volume or the channel flags, until a note or the stream's end.
; HOW: Only for a channel whose kind ($25E1, high nibble) is 1 and whose state ($260D) is not zero. Each byte of the stream at the
; pointer kept in $259F and $25A5: below $B0 a noise value (channels 4 and 5); $B0 to $BF the high pitch and the next byte the low, and
; the note is read; $C0 a shape number, built-in or the user's, $D0 the balance, $E0 the flags; anything else ends the stream. A
; shape, balance or flags byte goes on to the next byte.
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, X, Y and the flags as the last step left them.
psg_read_notes:
    ldy a:CardPsgChannel
    lda a:CardPsgSubKind,y
    and #$F0
    cmp #$10
    beq psg_read_notes_at0
psg_read_notes_at22:
    rts
psg_read_notes_at0:
    lda a:CardPsgSubNoteState,y
    beq psg_read_notes_at22
    lda a:CardPsgSubDrumLo,y
    sta z:CardPsgPtr
    lda a:CardPsgSubDrumHi,y
    sta z:CardPsgPtrHi
psg_read_notes_at1:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_read_notes_at2
    inc z:CardPsgPtrHi
psg_read_notes_at2:
    tax
    cmp #$B0
    bcc psg_read_notes_at7
    and #$F0
    cmp #$B0
    beq psg_read_notes_at9
    cmp #$C0
    beq psg_read_notes_at12
    cmp #$D0
    beq psg_read_notes_at17
    cmp #$E0
    beq psg_read_notes_at18
    jmp psg_read_notes_at19
psg_read_notes_at7:
    cpy #$04
    bcc psg_read_notes_at11
    and #$1F
    sta a:CardPsgSubNoise-4,y
    bra psg_read_notes_at11
psg_read_notes_at9:
    txa
    sec
    sbc #$B0
    sta a:CardPsgSubFreqHi,y
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_read_notes_at10
    inc z:CardPsgPtrHi
psg_read_notes_at10:
    sta a:CardPsgSubFreqLo,y
    cpy #$04
    bcc psg_read_notes_at11
    lda #$80
    sta a:CardPsgSubNoise-4,y
psg_read_notes_at11:
    lda z:CardPsgPtr
    sta a:CardPsgSubDrumLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgSubDrumHi,y
    rts
psg_read_notes_at12:
    lda (<CardPsgPtr)
    cmp #$10
    bcs psg_read_notes_at13
    asl a
    tax
    lda a:PsgEnvelopeList,x
    sta a:CardPsgSubEnvelopeLo,y
    lda a:PsgEnvelopeList+1,x
    sta a:CardPsgSubEnvelopeHi,y
    bra psg_read_notes_at20
psg_read_notes_at13:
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
    sta a:CardPsgSubEnvelopeLo,y
    inc z:CardPsgWork
    bne psg_read_notes_at14
    inc z:CardPsgWorkHi
psg_read_notes_at14:
    lda (<CardPsgWork)
    sta a:CardPsgSubEnvelopeHi,y
    bra psg_read_notes_at20
psg_read_notes_at17:
    lda (<CardPsgPtr)
    sta a:CardPsgSubBalance,y
    bra psg_read_notes_at20
psg_read_notes_at18:
    lda (<CardPsgPtr)
    sta a:CardPsgSubWave,y
    bra psg_read_notes_at20
psg_read_notes_at19:
    cla
    sta a:CardPsgSubNoteState,y
    lda z:CardPsgPtr
    sec
    sbc #$01
    sta a:CardPsgSubDrumLo,y
    lda z:CardPsgPtrHi
    sbc #$00
    sta a:CardPsgSubDrumHi,y
    rts
psg_read_notes_at20:
    inc z:CardPsgPtr
    bne psg_read_notes_at21
    inc z:CardPsgPtrHi
psg_read_notes_at21:
    jmp psg_read_notes_at1

; @card 02:D510 psg_pitch_effects
; WHAT IT DOES: Works the current channel's pitch effects for the frame: the base pitch put back, then its vibrato, its detune, its pitch
; slide through a list and its portamento through another.
; HOW: Only for a channel of kind 0 ($25E1, high nibble). The frequency set from its base ($249D, $24A3), then: vibrato ($2581 step, $2593 on):
; counted down in $2599, then the accumulated amount ($2587, $258D) added, else the step scaled, accumulated and added; detune ($2557):
; scaled and added; slide ($254B on): each time $2551 reaches 0 the next byte of the list at ($2539, $253F) from $2545, $80 ends it
; (stepping back one byte); portamento ($2527 on): the same with the list at ($2515, $251B) from $2521, $80 sending it back to its start.
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, Y and the flags as the last step left them; X the channel.
psg_pitch_effects:
    ldx a:CardPsgChannel
    lda a:CardPsgSubKind,x
    and #$F0
    beq psg_pitch_effects_at0
    rts
psg_pitch_effects_at0:
    lda a:CardPsgSubNoteFreqLo,x
    sta a:CardPsgSubFreqLo,x
    lda a:CardPsgSubNoteFreqHi,x
    sta a:CardPsgSubFreqHi,x
    lda a:CardPsgSubSweepStep,x
    tay
    beq psg_pitch_effects_at4
    lda a:CardPsgSubSweepTime,x
    beq psg_pitch_effects_at2
    dec a:CardPsgSubSweepCount,x
    bne psg_pitch_effects_at2
    inc a:CardPsgSubSweepCount,x
    lda a:CardPsgSubSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgSubSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_add_pitch
    bra psg_pitch_effects_at4
psg_pitch_effects_at2:
    sty z:CardPsgWork
    jsr psg_scale_amount
    lda a:CardPsgSubSweepLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgSubSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgSubSweepHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgSubSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_add_pitch
psg_pitch_effects_at4:
    lda a:CardPsgSubDetune,x
    beq psg_pitch_effects_at5
    sta z:CardPsgWork
    jsr psg_scale_amount
    jsr psg_add_pitch
psg_pitch_effects_at5:
    lda a:CardPsgSubPeDelay,x
    beq psg_pitch_effects_at11
    dec a:CardPsgSubPeCount,x
    bne psg_pitch_effects_at11
    inc a:CardPsgSubPeCount,x
    lda a:CardPsgSubPeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgSubPeHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgSubPeAt,x
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_pitch_effects_at7
    cpy #$00
    beq psg_pitch_effects_at11
    dey
    lda (<CardPsgPtr),y
psg_pitch_effects_at7:
    sta z:CardPsgWork
    phy
    jsr psg_scale_amount
    jsr psg_add_pitch
    ply
    iny
    bne psg_pitch_effects_at8
    dey
psg_pitch_effects_at8:
    tya
    sta a:CardPsgSubPeAt,x
psg_pitch_effects_at11:
    lda a:CardPsgSubFmDelay,x
    beq psg_pitch_effects_at15
    dec a:CardPsgSubFmCount,x
    bne psg_pitch_effects_at15
    inc a:CardPsgSubFmCount,x
    lda a:CardPsgSubFmLo,x
    sta z:CardPsgPtr
    lda a:CardPsgSubFmHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgSubFmAt,x
psg_pitch_effects_at12:
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_pitch_effects_at14
    cpy #$00
    beq psg_pitch_effects_at15
    stz a:CardPsgSubFmAt,x
    cly
    bra psg_pitch_effects_at12
psg_pitch_effects_at14:
    sta z:CardPsgWork
    jsr psg_scale_amount
    jsr psg_add_pitch
    inc a:CardPsgSubFmAt,x
psg_pitch_effects_at15:
    rts

; @card 02:D5E2 psg_scale_amount
; WHAT IT DOES: Makes the byte in $EA a signed 16-bit amount in $EA and $EB, scaled by the channel's scale less its base.
; HOW: $EB the sign of $EA; the channel's scale ($2533) less its base ($2497) as a shift count: left for plus, right for minus; a
; right shift that leaves something in the high byte makes it $FF.
; WAITS: no.
; Entry: X the channel, $EA the byte. Exit: $EA and $EB the amount; A, Y and the flags as the last step left them. X kept.
psg_scale_amount:
    stz z:CardPsgWorkHi
    lda z:CardPsgWork
    bpl psg_scale_amount_at0
    dec z:CardPsgWorkHi
psg_scale_amount_at0:
    lda a:CardPsgSubEffectOctave,x
    beq psg_scale_amount_at6
    sec
    sbc a:CardPsgSubOctave,x
    tay
    bmi psg_scale_amount_at3
psg_scale_amount_at1:
    beq psg_scale_amount_at6
    asl z:CardPsgWork
    rol z:CardPsgWorkHi
    dey
    bra psg_scale_amount_at1
psg_scale_amount_at3:
    beq psg_scale_amount_at4
    lsr z:CardPsgWorkHi
    ror z:CardPsgWork
    iny
    bra psg_scale_amount_at3
psg_scale_amount_at4:
    lda z:CardPsgWorkHi
    beq psg_scale_amount_at6
    lda #$FF
    sta z:CardPsgWorkHi
psg_scale_amount_at6:
    rts

; @card 02:D611 psg_add_pitch
; WHAT IT DOES: Adds the amount in $EA and $EB to the current channel's frequency.
; HOW: A 16-bit add to $25E7 and $25ED, plus the channel.
; WAITS: no.
; Entry: X the channel, $EA and $EB the amount. Exit: A the high byte, C and V from its add, N and Z from it. X, Y kept.
psg_add_pitch:
    lda a:CardPsgSubFreqLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgSubFreqLo,x
    lda a:CardPsgSubFreqHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgSubFreqHi,x
    rts

; @card 02:D422 psg_volume_envelope
; WHAT IT DOES: Works the current channel's volume envelope for the frame: the held part moves the level by its rates until its length is
; used up, the release moves it down by the release rates, and the next segment is read from the shape's list when the held part ends.
; HOW: State $260D: 0 off (volume 0); bit 7 the release; 2 ending (state counted down, position cleared, next segment); else the held part:
; $24BB counted down and the release bit set at 0, $250F the length left (0 reads the next segment), the level ($24EB, $24F1) moved by
; the rates ($24F7, $24FD). The list at ($24D9, $24DF) from $24E5: $FB skips three bytes, $FC sets the level then reads a segment (length, two
; rates), a length below $FB is a segment ($FF if 0), anything else holds. The volume is the level over 4 plus the channel's base ($24AF).
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, Y and the flags as the last step left them; X the channel.
psg_volume_envelope:
    ldx a:CardPsgChannel
    lda a:CardPsgSubNoteState,x
    bne psg_volume_envelope_at0
    jmp psg_volume_envelope_at13
psg_volume_envelope_at0:
    bmi psg_volume_envelope_at8
    cmp #$02
    beq psg_volume_envelope_at12
    dec a:CardPsgSubGateLeft,x
    bne psg_volume_envelope_at1
    ora #$80
    sta a:CardPsgSubNoteState,x
psg_volume_envelope_at1:
    lda a:CardPsgSubSegmentLeft,x
    bne psg_volume_envelope_at2
    bra psg_volume_envelope_at18
psg_volume_envelope_at2:
    lda a:CardPsgSubLevelLo,x
    clc
    adc a:CardPsgSubRateLo,x
    sta a:CardPsgSubLevelLo,x
    lda a:CardPsgSubLevelHi,x
    adc a:CardPsgSubRateHi,x
    bpl psg_volume_envelope_at4
    cla
    sta a:CardPsgSubLevelLo,x
    ldy a:CardPsgSubRateHi,x
    bmi psg_volume_envelope_at4
    lda #$7C
psg_volume_envelope_at4:
    sta a:CardPsgSubLevelHi,x
    lda a:CardPsgSubSegmentLeft,x
    cmp #$FF
    beq psg_volume_envelope_at16
    dec a:CardPsgSubSegmentLeft,x
    bra psg_volume_envelope_at16
psg_volume_envelope_at8:
    lda a:CardPsgSubLevelLo,x
    clc
    adc a:CardPsgSubReleaseLo,x
    sta a:CardPsgSubLevelLo,x
    lda a:CardPsgSubLevelHi,x
    adc a:CardPsgSubReleaseHi,x
    bpl psg_volume_envelope_at10
    cla
    sta a:CardPsgSubLevelLo,x
    ldy a:CardPsgSubReleaseHi,x
    bmi psg_volume_envelope_at10
    lda #$7C
psg_volume_envelope_at10:
    sta a:CardPsgSubLevelHi,x
    bra psg_volume_envelope_at16
psg_volume_envelope_at12:
    dec a:CardPsgSubNoteState,x
    stz a:CardPsgSubEnvelopeAt,x
    bra psg_volume_envelope_at18
psg_volume_envelope_at13:
    stz a:CardPsgSubVolumeOut,x
    bra psg_volume_envelope_at17
psg_volume_envelope_at15:
    tya
    sta a:CardPsgSubEnvelopeAt,x
psg_volume_envelope_at16:
    lda a:CardPsgSubLevelHi,x
    lsr a
    lsr a
    clc
    adc a:CardPsgSubVolume,x
    bpl psg_volume_envelope_at17a
    cla
psg_volume_envelope_at17a:
    sta a:CardPsgSubVolumeOut,x
psg_volume_envelope_at17:
    rts
psg_volume_envelope_at18:
    ldy a:CardPsgSubEnvelopeAt,x
    lda a:CardPsgSubEnvelopeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgSubEnvelopeHi,x
    sta z:CardPsgPtrHi
psg_volume_envelope_at19:
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_volume_envelope_at21
    beq psg_volume_envelope_at24
    cmp #$FC
    beq psg_volume_envelope_at25
    bra psg_volume_envelope_at28
psg_volume_envelope_at21:
    cmp #$00
    bne psg_volume_envelope_at22
    dec a
psg_volume_envelope_at22:
    sta a:CardPsgSubSegmentLeft,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubRateLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubRateHi,x
    iny
    bra psg_volume_envelope_at15
psg_volume_envelope_at24:
    iny
    iny
    iny
    bra psg_volume_envelope_at19
psg_volume_envelope_at25:
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubLevelLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubLevelHi,x
    iny
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_volume_envelope_at21
    stz a:CardPsgSubSegmentLeft,x
    bra psg_volume_envelope_at15
psg_volume_envelope_at28:
    lda #$FF
    sta a:CardPsgSubSegmentLeft,x
    stz a:CardPsgSubRateLo,x
    stz a:CardPsgSubRateHi,x
    jmp psg_volume_envelope_at16

; @card 02:CD45 psg_start_song
; WHAT IT DOES: Starts the song that was asked for, if one was: sets up each channel the song's header names.
; HOW: $22E1 the song asked for (bit 7 set: none, or already started); the song's header found through the pointer at $22D0 and the list
; of headers, its first byte a mask of channels (bit 7 set: it is a song); for each channel in the mask the state, counts and effects
; arrays cleared, the default shape, balance and scale set, the channel's start pointer taken from the header, the flags set from
; $22E2 if the header's bit 6 says so; then the fade cleared, the song marked started and the player's done flag cleared.
; WAITS: no.
; Entry: nothing. Exit: A $40, X 6, Y the bytes of the header read, C 1, N and V from the done flags' old byte, Z from A and it.
psg_start_song:
    lda a:CardPsgSong
    bpl psg_start_song_at0
psg_start_song_at12:
    rts
psg_start_song_at0:
    asl a
    tay
    lda a:CardPsgSongList
    sta z:CardPsgWork
    lda a:CardPsgSongListHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork),y
    sta z:CardPsgPtr
    iny
    lda (<CardPsgWork),y
    sta z:CardPsgPtrHi
    lda (<CardPsgPtr)
    bpl psg_start_song_at12
    sta z:CardPsgWork
    sta z:CardPsgWorkHi
    cly
    clx
psg_start_song_at3:
    lsr z:CardPsgWork
    bcc psg_start_song_at10
    lda #$01
    sta a:CardPsgSubState,x
    sta a:CardPsgSubLengthLeft,x
    stz a:CardPsgSubNoteState,x
    stz a:CardPsgSubQuantize,x
    stz a:CardPsgSubVolume,x
    stz a:CardPsgSubFmDelay,x
    stz a:CardPsgSubPeDelay,x
    stz a:CardPsgSubEffectOctave,x
    stz a:CardPsgSubDetune,x
    stz a:CardPsgSubSweepStep,x
    stz a:CardPsgSubSweepTime,x
    stz a:CardPsgSubKind,x
    stz a:CardPsgSubTranspose,x
    stz a:CardPsgSubVolumeSlide,x
    stz a:CardPsgSubRightSlide,x
    stz a:CardPsgSubLeftSlide,x
    stz a:CardPsgSubLengthUnit,x
    lda a:PsgEnvelopeList
    sta a:CardPsgSubEnvelopeLo,x
    lda a:PsgEnvelopeList+1
    sta a:CardPsgSubEnvelopeHi,x
    lda #$84
    sta a:CardPsgSubReleaseHi,x
    lda #$04
    sta a:CardPsgSubOctave,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubTrackLo,x
    sta a:CardPsgSubLoopLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubTrackHi,x
    sta a:CardPsgSubLoopHi,x
    lda #$80
    cpx #$04
    bcc psg_start_song_at8
    sta a:CardPsgSubNoise-4,x
psg_start_song_at8:
    sta a:CardPsgSubWave,x
    bbr6 CardPsgWorkHi,psg_start_song_at10
    lda a:CardPsgSongWave
    sta a:CardPsgSubWave,x
psg_start_song_at10:
    inx
    cpx #$06
    bcc psg_start_song_at3
    stz a:CardPsgSubFadeStep
    stz a:CardPsgSubFadeTicks
    lda #$80
    tsb a:CardPsgSong
    lda #$40
    trb a:CardPsgStatus
    rts

; @card 02:CC26 psg_tempo_tick_alt
; WHAT IT DOES: The second player's psg_tempo_tick (mode 0): counts the sound's fade-out time: while the fade is on, adds the step to a phase and counts its overflows,
; and when the count reaches $1E asks every channel that is playing to stop.
; HOW: $2613 the fade's step (zero: off), added to $2614 in seven bits; a carry into bit 7 is one tick of $2615; at $1E ticks every
; channel whose state ($2607 plus the channel) is not zero is set to 2.
; WAITS: no.
; Entry: nothing. Exit: A, X and the flags as the last step left them: off, A 0, Z; below the limit, A the ticks, C 0; else X $FF,
; N, C 1.
psg_tempo_tick_alt:
    lda a:CardPsgMainFadeStep
    beq psg_tempo_tick_alt_at3
    clc
    adc a:CardPsgMainFadePhase
    bpl psg_tempo_tick_alt_at0
    inc a:CardPsgMainFadeTicks
    and #$7F
psg_tempo_tick_alt_at0:
    sta a:CardPsgMainFadePhase
    lda a:CardPsgMainFadeTicks
    cmp #$1E
    bcc psg_tempo_tick_alt_at3
    ldx #$05
psg_tempo_tick_alt_at1:
    lda a:CardPsgMainState,x
    beq psg_tempo_tick_alt_at2
    lda #$02
    sta a:CardPsgMainState,x
psg_tempo_tick_alt_at2:
    dex
    bpl psg_tempo_tick_alt_at1
psg_tempo_tick_alt_at3:
    rts

; @card 02:CD04 psg_wave_offset_alt
; WHAT IT DOES: The second player's psg_wave_offset: Makes a waveform's number into its offset in the table: the number times 32, in _EX and _EY zero page.
; HOW: Three shifts through zero page $E8.
; WAITS: no.
; Entry: A the number. Exit: $E8 the low byte and $E9 the high; A the high byte, C the last bit shifted out. N, Z from the last ROR; X, Y kept.
psg_wave_offset_alt:
    stz z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    sta z:CardPsgPtrHi
    rts

; @card 02:CC50 psg_write_channels_alt
; WHAT IT DOES: The second player's psg_write_channels (mode 0): Writes the six channels' state to the PSG, from channel 5 down to 0: a channel asked to stop is silenced and forgotten; a
; new one gets its waveform, noise or frequency, balance and volume.
; HOW: Each channel's state at $247C: below 1 skipped; 2 and up: key off, state cleared, and the channel's busy bit cleared in $2474
; unless the player's mode is 1 or the channel is not used; 1: a new note: the waveform ($2474 bit 7 not yet set) copied as 32 bytes
; from the built-in table at $D9A6 or the user's at $22D2, then noise (channels 4 and 5, if bit 7 of $2476 is clear) or frequency,
; the balance, and the volume less the fade ($2615), written with the key on, or the key off if none is left.
; WAITS: no.
; Entry: nothing. Exit: X $FF, N from it; A and the other flags as the last channel left them.
; The PSG's registers at $0800 to $0807 and the arrays are by address; psg_wave_offset's frames are at $D68E and $D6A3.
psg_write_channels_alt:
    ldx #$05
psg_write_channels_alt_at0:
    lda a:CardPsgMainState,x
    cmp #$01
    bpl psg_write_channels_alt_at1
    jmp psg_write_channels_alt_at18
psg_write_channels_alt_at1:
    stx a:PsgSelect
    beq psg_write_channels_alt_at3
    stz a:PsgControl
    stz a:CardPsgMainState,x
    jmp psg_write_channels_alt_at18
psg_write_channels_alt_at3:
    lda a:CardPsgMode
    beq psg_write_channels_alt_at4
    lda a:CardPsgSubState,x
    cmp #$01
    bne psg_write_channels_alt_at4
    jmp psg_write_channels_alt_at18
psg_write_channels_alt_at4:
    lda a:CardPsgMainWave,x
    bmi psg_write_channels_alt_at9
    ora #$80
    sta a:CardPsgMainWave,x
    and #$7F
    cmp #$2D
    bcs psg_write_channels_alt_at5
    jsr psg_wave_offset_alt
    lda #$A6
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda #$D9
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
    bra psg_write_channels_alt_at6
psg_write_channels_alt_at5:
    sec
    sbc #$2D
    jsr psg_wave_offset_alt
    lda a:CardPsgWaveTable
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda a:CardPsgWaveTableHi
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
psg_write_channels_alt_at6:
    lda #$40
    sta a:PsgControl
    stz a:PsgControl
    cly
psg_write_channels_alt_at7:
    lda (<CardPsgPtr),y
    sta a:PsgWave
    iny
    cpy #$20
    bcc psg_write_channels_alt_at7
psg_write_channels_alt_at9:
    cpx #$04
    bcc psg_write_channels_alt_at10
    lda a:CardPsgMainNoise-4,x
    bmi psg_write_channels_alt_at10
    ora #$80
    sta a:PsgNoise
    bra psg_write_channels_alt_at11
psg_write_channels_alt_at10:
    stz a:PsgNoise
    lda a:CardPsgMainFreqLo,x
    sta a:PsgFreqLo
    lda a:CardPsgMainFreqHi,x
    sta a:PsgFreqHi
psg_write_channels_alt_at11:
    lda a:CardPsgMainBalance,x
    sta a:PsgBalance
    lda a:CardPsgMainVolumeOut,x
    sec
    sbc a:CardPsgMainFadeTicks
    beq psg_write_channels_alt_at12
    bpl psg_write_channels_alt_at13
psg_write_channels_alt_at12:
    stz a:PsgControl
    bra psg_write_channels_alt_at18
psg_write_channels_alt_at13:
    ora #$80
    sta a:PsgControl
psg_write_channels_alt_at18:
    dex
    bmi psg_write_channels_alt_at19
    jmp psg_write_channels_alt_at0
psg_write_channels_alt_at19:
    rts

; @card 02:C85A psg_slide_channel_alt
; WHAT IT DOES: The second player's psg_slide_channel (mode 0): Moves the current channel's pitch, left volume and right volume one step towards where its slides are taking them.
; HOW: Each slide has a signed step ($255D, $2569, $2575 plus the channel) and a fraction ($2563, $256F, $257B): the step added to
; the fraction in seven bits, the carry out of bit 6 into bit 7 added to (or taken from) the whole part ($24AF, the nibbles of $25F9),
; clipped at its limit, where the slide ends by clearing its step.
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, X and the flags as the last step left them.
psg_slide_channel_alt:
    ldx a:CardPsgChannel
    lda a:CardPsgMainVolumeSlide,x
    beq psg_slide_channel_alt_at5
    bmi psg_slide_channel_alt_at2
    clc
    adc a:CardPsgMainVolumeFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    clc
    adc a:CardPsgMainVolume,x
    beq psg_slide_channel_alt_at4
    bmi psg_slide_channel_alt_at4
    cla
    stz a:CardPsgMainVolumeSlide,x
    bra psg_slide_channel_alt_at4
psg_slide_channel_alt_at2:
    eor #$FF
    inc a
    clc
    adc a:CardPsgMainVolumeFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    sta z:CardPsgWorkHi
    lda a:CardPsgMainVolume,x
    sec
    sbc z:CardPsgWorkHi
    beq psg_slide_channel_alt_at4
    cmp #$E1
    bcs psg_slide_channel_alt_at4
    lda #$E1
    stz a:CardPsgMainVolumeSlide,x
psg_slide_channel_alt_at4:
    sta a:CardPsgMainVolume,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgMainVolumeFraction,x
psg_slide_channel_alt_at5:
    lda a:CardPsgMainRightSlide,x
    beq psg_slide_channel_alt_at12
    bmi psg_slide_channel_alt_at7
    clc
    adc a:CardPsgMainRightFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$0F
    clc
    adc z:CardPsgWorkHi
    cmp #$10
    bcc psg_slide_channel_alt_at9
    lda #$0F
    stz a:CardPsgMainRightSlide,x
    bra psg_slide_channel_alt_at9
psg_slide_channel_alt_at7:
    eor #$FF
    inc a
    clc
    adc a:CardPsgMainRightFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$0F
    sec
    sbc z:CardPsgWorkHi
    bne psg_slide_channel_alt_at9
    cla
    stz a:CardPsgMainRightSlide,x
psg_slide_channel_alt_at9:
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$F0
    ora z:CardPsgWorkHi
    sta a:CardPsgMainBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgMainRightFraction,x
psg_slide_channel_alt_at12:
    lda a:CardPsgMainLeftSlide,x
    beq psg_slide_channel_alt_at19
    bmi psg_slide_channel_alt_at14
    clc
    adc a:CardPsgMainLeftFraction,x
    sta z:CardPsgWork
    and #$80
    lsr a
    lsr a
    lsr a
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$F0
    clc
    adc z:CardPsgWorkHi
    bcc psg_slide_channel_alt_at17
    lda #$F0
    stz a:CardPsgMainLeftSlide,x
    bra psg_slide_channel_alt_at17
psg_slide_channel_alt_at14:
    eor #$FF
    inc a
    clc
    adc a:CardPsgMainLeftFraction,x
    sta z:CardPsgWork
    and #$80
    lsr a
    lsr a
    lsr a
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$F0
    sec
    sbc z:CardPsgWorkHi
    bne psg_slide_channel_alt_at17
    cla
    stz a:CardPsgMainLeftSlide,x
psg_slide_channel_alt_at17:
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$0F
    ora z:CardPsgWorkHi
    sta a:CardPsgMainBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgMainLeftFraction,x
psg_slide_channel_alt_at19:
    rts

; @card 02:C953 psg_read_notes_alt
; WHAT IT DOES: The second player's psg_read_notes (mode 0): Reads the current channel's note stream when the channel is in the state that wants it: a note's pitch, the sound's
; shape (its waveform pair), the volume or the channel flags, until a note or the stream's end.
; HOW: Only for a channel whose kind ($25E1, high nibble) is 1 and whose state ($260D) is not zero. Each byte of the stream at the
; pointer kept in $259F and $25A5: below $B0 a noise value (channels 4 and 5); $B0 to $BF the high pitch and the next byte the low, and
; the note is read; $C0 a shape number, built-in or the user's, $D0 the balance, $E0 the flags; anything else ends the stream. A
; shape, balance or flags byte goes on to the next byte.
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, X, Y and the flags as the last step left them.
psg_read_notes_alt:
    ldy a:CardPsgChannel
    lda a:CardPsgMainKind,y
    and #$F0
    cmp #$10
    beq psg_read_notes_alt_at0
psg_read_notes_alt_at22:
    rts
psg_read_notes_alt_at0:
    lda a:CardPsgMainNoteState,y
    beq psg_read_notes_alt_at22
    lda a:CardPsgMainDrumLo,y
    sta z:CardPsgPtr
    lda a:CardPsgMainDrumHi,y
    sta z:CardPsgPtrHi
psg_read_notes_alt_at1:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_read_notes_alt_at2
    inc z:CardPsgPtrHi
psg_read_notes_alt_at2:
    tax
    cmp #$B0
    bcc psg_read_notes_alt_at7
    and #$F0
    cmp #$B0
    beq psg_read_notes_alt_at9
    cmp #$C0
    beq psg_read_notes_alt_at12
    cmp #$D0
    beq psg_read_notes_alt_at17
    cmp #$E0
    beq psg_read_notes_alt_at18
    jmp psg_read_notes_alt_at19
psg_read_notes_alt_at7:
    cpy #$04
    bcc psg_read_notes_alt_at11
    and #$1F
    sta a:CardPsgMainNoise-4,y
    bra psg_read_notes_alt_at11
psg_read_notes_alt_at9:
    txa
    sec
    sbc #$B0
    sta a:CardPsgMainFreqHi,y
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_read_notes_alt_at10
    inc z:CardPsgPtrHi
psg_read_notes_alt_at10:
    sta a:CardPsgMainFreqLo,y
    cpy #$04
    bcc psg_read_notes_alt_at11
    lda #$80
    sta a:CardPsgMainNoise-4,y
psg_read_notes_alt_at11:
    lda z:CardPsgPtr
    sta a:CardPsgMainDrumLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgMainDrumHi,y
    rts
psg_read_notes_alt_at12:
    lda (<CardPsgPtr)
    cmp #$10
    bcs psg_read_notes_alt_at13
    asl a
    tax
    lda a:PsgEnvelopeList,x
    sta a:CardPsgMainEnvelopeLo,y
    lda a:PsgEnvelopeList+1,x
    sta a:CardPsgMainEnvelopeHi,y
    bra psg_read_notes_alt_at20
psg_read_notes_alt_at13:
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
    sta a:CardPsgMainEnvelopeLo,y
    inc z:CardPsgWork
    bne psg_read_notes_alt_at14
    inc z:CardPsgWorkHi
psg_read_notes_alt_at14:
    lda (<CardPsgWork)
    sta a:CardPsgMainEnvelopeHi,y
    bra psg_read_notes_alt_at20
psg_read_notes_alt_at17:
    lda (<CardPsgPtr)
    sta a:CardPsgMainBalance,y
    bra psg_read_notes_alt_at20
psg_read_notes_alt_at18:
    lda (<CardPsgPtr)
    sta a:CardPsgMainWave,y
    bra psg_read_notes_alt_at20
psg_read_notes_alt_at19:
    cla
    sta a:CardPsgMainNoteState,y
    lda z:CardPsgPtr
    sec
    sbc #$01
    sta a:CardPsgMainDrumLo,y
    lda z:CardPsgPtrHi
    sbc #$00
    sta a:CardPsgMainDrumHi,y
    rts
psg_read_notes_alt_at20:
    inc z:CardPsgPtr
    bne psg_read_notes_alt_at21
    inc z:CardPsgPtrHi
psg_read_notes_alt_at21:
    jmp psg_read_notes_alt_at1

; @card 02:CB13 psg_pitch_effects_alt
; WHAT IT DOES: The second player's psg_pitch_effects (mode 0): Works the current channel's pitch effects for the frame: the base pitch put back, then its vibrato, its detune, its pitch
; slide through a list and its portamento through another.
; HOW: Only for a channel of kind 0 ($25E1, high nibble). The frequency set from its base ($249D, $24A3), then: vibrato ($2581 step, $2593 on):
; counted down in $2599, then the accumulated amount ($2587, $258D) added, else the step scaled, accumulated and added; detune ($2557):
; scaled and added; slide ($254B on): each time $2551 reaches 0 the next byte of the list at ($2539, $253F) from $2545, $80 ends it
; (stepping back one byte); portamento ($2527 on): the same with the list at ($2515, $251B) from $2521, $80 sending it back to its start.
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, Y and the flags as the last step left them; X the channel.
psg_pitch_effects_alt:
    ldx a:CardPsgChannel
    lda a:CardPsgMainKind,x
    and #$F0
    beq psg_pitch_effects_alt_at0
    rts
psg_pitch_effects_alt_at0:
    lda a:CardPsgMainNoteFreqLo,x
    sta a:CardPsgMainFreqLo,x
    lda a:CardPsgMainNoteFreqHi,x
    sta a:CardPsgMainFreqHi,x
    lda a:CardPsgMainSweepStep,x
    tay
    beq psg_pitch_effects_alt_at4
    lda a:CardPsgMainSweepTime,x
    beq psg_pitch_effects_alt_at2
    dec a:CardPsgMainSweepCount,x
    bne psg_pitch_effects_alt_at2
    inc a:CardPsgMainSweepCount,x
    lda a:CardPsgMainSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgMainSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_add_pitch_alt
    bra psg_pitch_effects_alt_at4
psg_pitch_effects_alt_at2:
    sty z:CardPsgWork
    jsr psg_scale_amount_alt
    lda a:CardPsgMainSweepLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgMainSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgMainSweepHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgMainSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_add_pitch_alt
psg_pitch_effects_alt_at4:
    lda a:CardPsgMainDetune,x
    beq psg_pitch_effects_alt_at5
    sta z:CardPsgWork
    jsr psg_scale_amount_alt
    jsr psg_add_pitch_alt
psg_pitch_effects_alt_at5:
    lda a:CardPsgMainPeDelay,x
    beq psg_pitch_effects_alt_at11
    dec a:CardPsgMainPeCount,x
    bne psg_pitch_effects_alt_at11
    inc a:CardPsgMainPeCount,x
    lda a:CardPsgMainPeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgMainPeHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgMainPeAt,x
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_pitch_effects_alt_at7
    cpy #$00
    beq psg_pitch_effects_alt_at11
    dey
    lda (<CardPsgPtr),y
psg_pitch_effects_alt_at7:
    sta z:CardPsgWork
    phy
    jsr psg_scale_amount_alt
    jsr psg_add_pitch_alt
    ply
    iny
    bne psg_pitch_effects_alt_at8
    dey
psg_pitch_effects_alt_at8:
    tya
    sta a:CardPsgMainPeAt,x
psg_pitch_effects_alt_at11:
    lda a:CardPsgMainFmDelay,x
    beq psg_pitch_effects_alt_at15
    dec a:CardPsgMainFmCount,x
    bne psg_pitch_effects_alt_at15
    inc a:CardPsgMainFmCount,x
    lda a:CardPsgMainFmLo,x
    sta z:CardPsgPtr
    lda a:CardPsgMainFmHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgMainFmAt,x
psg_pitch_effects_alt_at12:
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_pitch_effects_alt_at14
    cpy #$00
    beq psg_pitch_effects_alt_at15
    stz a:CardPsgMainFmAt,x
    cly
    bra psg_pitch_effects_alt_at12
psg_pitch_effects_alt_at14:
    sta z:CardPsgWork
    jsr psg_scale_amount_alt
    jsr psg_add_pitch_alt
    inc a:CardPsgMainFmAt,x
psg_pitch_effects_alt_at15:
    rts

; @card 02:CBE5 psg_scale_amount_alt
; WHAT IT DOES: The second player's psg_scale_amount (mode 0): Makes the byte in $EA a signed 16-bit amount in $EA and $EB, scaled by the channel's scale less its base.
; HOW: $EB the sign of $EA; the channel's scale ($2533) less its base ($2497) as a shift count: left for plus, right for minus; a
; right shift that leaves something in the high byte makes it $FF.
; WAITS: no.
; Entry: X the channel, $EA the byte. Exit: $EA and $EB the amount; A, Y and the flags as the last step left them. X kept.
psg_scale_amount_alt:
    stz z:CardPsgWorkHi
    lda z:CardPsgWork
    bpl psg_scale_amount_alt_at0
    dec z:CardPsgWorkHi
psg_scale_amount_alt_at0:
    lda a:CardPsgMainEffectOctave,x
    beq psg_scale_amount_alt_at6
    sec
    sbc a:CardPsgMainOctave,x
    tay
    bmi psg_scale_amount_alt_at3
psg_scale_amount_alt_at1:
    beq psg_scale_amount_alt_at6
    asl z:CardPsgWork
    rol z:CardPsgWorkHi
    dey
    bra psg_scale_amount_alt_at1
psg_scale_amount_alt_at3:
    beq psg_scale_amount_alt_at4
    lsr z:CardPsgWorkHi
    ror z:CardPsgWork
    iny
    bra psg_scale_amount_alt_at3
psg_scale_amount_alt_at4:
    lda z:CardPsgWorkHi
    beq psg_scale_amount_alt_at6
    lda #$FF
    sta z:CardPsgWorkHi
psg_scale_amount_alt_at6:
    rts

; @card 02:CC14 psg_add_pitch_alt
; WHAT IT DOES: The second player's psg_add_pitch (mode 0): Adds the amount in $EA and $EB to the current channel's frequency.
; HOW: A 16-bit add to $25E7 and $25ED, plus the channel.
; WAITS: no.
; Entry: X the channel, $EA and $EB the amount. Exit: A the high byte, C and V from its add, N and Z from it. X, Y kept.
psg_add_pitch_alt:
    lda a:CardPsgMainFreqLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgMainFreqLo,x
    lda a:CardPsgMainFreqHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgMainFreqHi,x
    rts

; @card 02:CA25 psg_volume_envelope_alt
; WHAT IT DOES: The second player's psg_volume_envelope (mode 0): Works the current channel's volume envelope for the frame: the held part moves the level by its rates until its length is
; used up, the release moves it down by the release rates, and the next segment is read from the shape's list when the held part ends.
; HOW: State $260D: 0 off (volume 0); bit 7 the release; 2 ending (state counted down, position cleared, next segment); else the held part:
; $24BB counted down and the release bit set at 0, $250F the length left (0 reads the next segment), the level ($24EB, $24F1) moved by
; the rates ($24F7, $24FD). The list at ($24D9, $24DF) from $24E5: $FB skips three bytes, $FC sets the level then reads a segment (length, two
; rates), a length below $FB is a segment ($FF if 0), anything else holds. The volume is the level over 4 plus the channel's base ($24AF).
; WAITS: no.
; Entry: CardPlayChannel ($22E0) the channel. Exit: A, Y and the flags as the last step left them; X the channel.
psg_volume_envelope_alt:
    ldx a:CardPsgChannel
    lda a:CardPsgMainNoteState,x
    bne psg_volume_envelope_alt_at0
    jmp psg_volume_envelope_alt_at13
psg_volume_envelope_alt_at0:
    bmi psg_volume_envelope_alt_at8
    cmp #$02
    beq psg_volume_envelope_alt_at12
    dec a:CardPsgMainGateLeft,x
    bne psg_volume_envelope_alt_at1
    ora #$80
    sta a:CardPsgMainNoteState,x
psg_volume_envelope_alt_at1:
    lda a:CardPsgMainSegmentLeft,x
    bne psg_volume_envelope_alt_at2
    bra psg_volume_envelope_alt_at18
psg_volume_envelope_alt_at2:
    lda a:CardPsgMainLevelLo,x
    clc
    adc a:CardPsgMainRateLo,x
    sta a:CardPsgMainLevelLo,x
    lda a:CardPsgMainLevelHi,x
    adc a:CardPsgMainRateHi,x
    bpl psg_volume_envelope_alt_at4
    cla
    sta a:CardPsgMainLevelLo,x
    ldy a:CardPsgMainRateHi,x
    bmi psg_volume_envelope_alt_at4
    lda #$7C
psg_volume_envelope_alt_at4:
    sta a:CardPsgMainLevelHi,x
    lda a:CardPsgMainSegmentLeft,x
    cmp #$FF
    beq psg_volume_envelope_alt_at16
    dec a:CardPsgMainSegmentLeft,x
    bra psg_volume_envelope_alt_at16
psg_volume_envelope_alt_at8:
    lda a:CardPsgMainLevelLo,x
    clc
    adc a:CardPsgMainReleaseLo,x
    sta a:CardPsgMainLevelLo,x
    lda a:CardPsgMainLevelHi,x
    adc a:CardPsgMainReleaseHi,x
    bpl psg_volume_envelope_alt_at10
    cla
    sta a:CardPsgMainLevelLo,x
    ldy a:CardPsgMainReleaseHi,x
    bmi psg_volume_envelope_alt_at10
    lda #$7C
psg_volume_envelope_alt_at10:
    sta a:CardPsgMainLevelHi,x
    bra psg_volume_envelope_alt_at16
psg_volume_envelope_alt_at12:
    dec a:CardPsgMainNoteState,x
    stz a:CardPsgMainEnvelopeAt,x
    bra psg_volume_envelope_alt_at18
psg_volume_envelope_alt_at13:
    stz a:CardPsgMainVolumeOut,x
    bra psg_volume_envelope_alt_at17
psg_volume_envelope_alt_at15:
    tya
    sta a:CardPsgMainEnvelopeAt,x
psg_volume_envelope_alt_at16:
    lda a:CardPsgMainLevelHi,x
    lsr a
    lsr a
    clc
    adc a:CardPsgMainVolume,x
    bpl psg_volume_envelope_alt_at17a
    cla
psg_volume_envelope_alt_at17a:
    sta a:CardPsgMainVolumeOut,x
psg_volume_envelope_alt_at17:
    rts
psg_volume_envelope_alt_at18:
    ldy a:CardPsgMainEnvelopeAt,x
    lda a:CardPsgMainEnvelopeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgMainEnvelopeHi,x
    sta z:CardPsgPtrHi
psg_volume_envelope_alt_at19:
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_volume_envelope_alt_at21
    beq psg_volume_envelope_alt_at24
    cmp #$FC
    beq psg_volume_envelope_alt_at25
    bra psg_volume_envelope_alt_at28
psg_volume_envelope_alt_at21:
    cmp #$00
    bne psg_volume_envelope_alt_at22
    dec a
psg_volume_envelope_alt_at22:
    sta a:CardPsgMainSegmentLeft,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainRateLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainRateHi,x
    iny
    bra psg_volume_envelope_alt_at15
psg_volume_envelope_alt_at24:
    iny
    iny
    iny
    bra psg_volume_envelope_alt_at19
psg_volume_envelope_alt_at25:
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainLevelLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainLevelHi,x
    iny
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_volume_envelope_alt_at21
    stz a:CardPsgMainSegmentLeft,x
    bra psg_volume_envelope_alt_at15
psg_volume_envelope_alt_at28:
    lda #$FF
    sta a:CardPsgMainSegmentLeft,x
    stz a:CardPsgMainRateLo,x
    stz a:CardPsgMainRateHi,x
    jmp psg_volume_envelope_alt_at16

; @card 02:C330 psg_start_song_alt
; WHAT IT DOES: The second player's psg_start_song (mode 0): Starts the song that was asked for, if one was: sets up each channel the song's header names.
; HOW: $22E1 the song asked for (bit 7 set: none, or already started); the song's header found through the pointer at $22D0 and the list
; of headers, its first byte a mask of channels (bit 7 set: it is a song); for each channel in the mask the state, counts and effects
; arrays cleared, the default shape, balance and scale set, the channel's start pointer taken from the header, the flags set from
; $22E2 if the header's bit 6 says so; then the fade cleared, the song marked started and the player's done flag cleared.
; WAITS: no.
; Entry: nothing. Exit: A $40, X 6, Y the bytes of the header read, C 1, N and V from the done flags' old byte, Z from A and it.
psg_start_song_alt:
    lda a:CardPsgSong
    bpl psg_start_song_alt_at0
psg_start_song_alt_at12:
    rts
psg_start_song_alt_at0:
    asl a
    tay
    lda a:CardPsgSongList
    sta z:CardPsgWork
    lda a:CardPsgSongListHi
    sta z:CardPsgWorkHi
    lda (<CardPsgWork),y
    sta z:CardPsgPtr
    iny
    lda (<CardPsgWork),y
    sta z:CardPsgPtrHi
    lda (<CardPsgPtr)
    bmi psg_start_song_alt_at12
    sta z:CardPsgWork
    sta z:CardPsgWorkHi
    cly
    clx
psg_start_song_alt_at3:
    lsr z:CardPsgWork
    bcc psg_start_song_alt_at10
    lda #$01
    sta a:CardPsgMainState,x
    sta a:CardPsgMainLengthLeft,x
    stz a:CardPsgMainNoteState,x
    stz a:CardPsgMainQuantize,x
    stz a:CardPsgMainVolume,x
    stz a:CardPsgMainFmDelay,x
    stz a:CardPsgMainPeDelay,x
    stz a:CardPsgMainEffectOctave,x
    stz a:CardPsgMainDetune,x
    stz a:CardPsgMainSweepStep,x
    stz a:CardPsgMainSweepTime,x
    stz a:CardPsgMainKind,x
    stz a:CardPsgMainTranspose,x
    stz a:CardPsgMainVolumeSlide,x
    stz a:CardPsgMainRightSlide,x
    stz a:CardPsgMainLeftSlide,x
    stz a:CardPsgMainLengthUnit,x
    lda a:PsgEnvelopeList
    sta a:CardPsgMainEnvelopeLo,x
    lda a:PsgEnvelopeList+1
    sta a:CardPsgMainEnvelopeHi,x
    lda #$84
    sta a:CardPsgMainReleaseHi,x
    lda #$04
    sta a:CardPsgMainOctave,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainTrackLo,x
    sta a:CardPsgMainLoopLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainTrackHi,x
    sta a:CardPsgMainLoopHi,x
    lda #$80
    cpx #$04
    bcc psg_start_song_alt_at8
    sta a:CardPsgMainNoise-4,x
psg_start_song_alt_at8:
    sta a:CardPsgMainWave,x
    bbr6 CardPsgWorkHi,psg_start_song_alt_at10
    lda a:CardPsgSongWave
    sta a:CardPsgMainWave,x
psg_start_song_alt_at10:
    inx
    cpx #$06
    bcc psg_start_song_alt_at3
    stz a:CardPsgMainFadeStep
    stz a:CardPsgMainFadeTicks
    lda #$80
    tsb a:CardPsgSong
    lda a:CardPsgStatus
    and #$70
    ora a:CardPsgDivider
    sta a:CardPsgStatus
    rts
