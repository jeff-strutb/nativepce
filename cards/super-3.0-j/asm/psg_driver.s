; @card 02:D706 psg_sub_wave_offset
; WHAT IT DOES: Makes a waveform's number into its offset in a table of waveforms: the number times 32, in CardPsgPtr.
; HOW: Three shifts of A into CardPsgPtr, the high byte stored last. The same bytes as psg_main_wave_offset.
; WAITS: no.
; Entry: A the number. Exit: CardPsgPtr the offset; A the high byte, C the last bit shifted out, N and Z from the last ROR. X, Y kept.
psg_sub_wave_offset:
    stz z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    sta z:CardPsgPtrHi
    rts

; @card 02:D623 psg_sub_fade_tick
; WHAT IT DOES: Steps the sub track's fade (psg_fdout, or the sub track's command $FE): while it is on, adds the step to a phase and counts its overflows, and when
; the count reaches $1E asks every playing channel to stop.
; HOW: CardPsgSubFadeStep (0: off) added to CardPsgSubFadePhase in seven bits; a carry into bit 7 is one tick of CardPsgSubFadeTicks; at $1E ticks
; every channel whose CardPsgSubState is not zero is set to 2.
; WAITS: no.
; Entry: nothing. Exit: off, A 0 and Z; below $1E, A the ticks and C 0; else X $FF, N, C 1, A the last state.
psg_sub_fade_tick:
    lda a:CardPsgSubFadeStep
    beq psg_sub_fade_tick_at3
    clc
    adc a:CardPsgSubFadePhase
    bpl psg_sub_fade_tick_at0
    inc a:CardPsgSubFadeTicks
    and #$7F
psg_sub_fade_tick_at0:
    sta a:CardPsgSubFadePhase
    lda a:CardPsgSubFadeTicks
    cmp #$1E
    bcc psg_sub_fade_tick_at3
    ldx #$05
psg_sub_fade_tick_at1:
    lda a:CardPsgSubState,x
    beq psg_sub_fade_tick_at2
    lda #$02
    sta a:CardPsgSubState,x
psg_sub_fade_tick_at2:
    dex
    bpl psg_sub_fade_tick_at1
psg_sub_fade_tick_at3:
    rts

; @card 02:D64D psg_sub_write_channels
; WHAT IT DOES: Writes the sub track's six channels to the PSG, from channel 5 down to 0: a channel asked to stop is keyed off and
; freed; a playing one gets its waveform if it is not yet there, its noise or frequency, its balance and its volume.
; HOW: CardPsgSubState below 1 skipped; 2 and up: keyed off and freed, and unless CardPsgMode is 1, a main track channel that was playing there has bit 7 of CardPsgMainWave cleared, so its waveform is written again; 1: the waveform when bit 7 of
; CardPsgSubWave is clear (32 bytes from PsgWaves, or from CardPsgWaveTable for $2D and up), then the noise (channels 4 and 5, bit 7
; of the noise byte clear) or CardPsgSubFreqLo and Hi, CardPsgSubBalance, and CardPsgSubVolumeOut less CardPsgSubFadeTicks, keyed on, or off if none is left.
; WAITS: no.
; Entry: nothing. Exit: X $FF, N from it; A and the other flags as the last channel left them.
psg_sub_write_channels:
    ldx #$05
psg_sub_write_channels_at0:
    lda a:CardPsgSubState,x
    cmp #$01
    bpl psg_sub_write_channels_at1
    jmp psg_sub_write_channels_at18
psg_sub_write_channels_at1:
    stx a:PsgSelect
    beq psg_sub_write_channels_at4
    stz a:PsgControl
    stz a:CardPsgSubState,x
    lda a:CardPsgMode
    cmp #$01
    beq psg_sub_write_channels_at2
    lda a:CardPsgMainState,x
    beq psg_sub_write_channels_at2
    lda a:CardPsgMainWave,x
    and #$7F
    sta a:CardPsgMainWave,x
psg_sub_write_channels_at2:
    jmp psg_sub_write_channels_at18
psg_sub_write_channels_at4:
    lda a:CardPsgSubWave,x
    bmi psg_sub_write_channels_at9
    ora #$80
    sta a:CardPsgSubWave,x
    and #$7F
    cmp #$2D
    bcs psg_sub_write_channels_at5
    jsr psg_sub_wave_offset
    lda #$A6
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda #$D9
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
    bra psg_sub_write_channels_at6
psg_sub_write_channels_at5:
    sec
    sbc #$2D
    jsr psg_sub_wave_offset
    lda a:CardPsgWaveTable
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda a:CardPsgWaveTableHi
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
psg_sub_write_channels_at6:
    lda #$40
    sta a:PsgControl
    stz a:PsgControl
    cly
psg_sub_write_channels_at7:
    lda (<CardPsgPtr),y
    sta a:PsgWave
    iny
    cpy #$20
    bcc psg_sub_write_channels_at7
psg_sub_write_channels_at9:
    cpx #$04
    bcc psg_sub_write_channels_at10
    lda a:CardPsgSubNoise-4,x
    bmi psg_sub_write_channels_at10
    ora #$80
    sta a:PsgNoise
    bra psg_sub_write_channels_at11
psg_sub_write_channels_at10:
    stz a:PsgNoise
    lda a:CardPsgSubFreqLo,x
    sta a:PsgFreqLo
    lda a:CardPsgSubFreqHi,x
    sta a:PsgFreqHi
psg_sub_write_channels_at11:
    lda a:CardPsgSubBalance,x
    sta a:PsgBalance
    lda a:CardPsgSubVolumeOut,x
    sec
    sbc a:CardPsgSubFadeTicks
    beq psg_sub_write_channels_at12
    bpl psg_sub_write_channels_at13
psg_sub_write_channels_at12:
    stz a:PsgControl
    bra psg_sub_write_channels_at18
psg_sub_write_channels_at13:
    ora #$80
    sta a:PsgControl
psg_sub_write_channels_at18:
    dex
    bmi psg_sub_write_channels_at19
    jmp psg_sub_write_channels_at0
psg_sub_write_channels_at19:
    rts

; @card 02:D257 psg_sub_slide_channel
; WHAT IT DOES: Moves the current channel's volume, right volume and left volume one step along their slides (commands $F5, $F6, $F7).
; HOW: Each slide is a signed step (CardPsgSubVolumeSlide, RightSlide, LeftSlide) added to a seven-bit fraction (VolumeFraction,
; RightFraction, LeftFraction); the carry into bit 7 moves the whole part (CardPsgSubVolume, 0 down to $E1; the low and the high nibble
; of CardPsgSubBalance) by one, clipped at its limit, where the slide ends by clearing its step.
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: X the channel; A and the flags as the last slide left them.
psg_sub_slide_channel:
    ldx a:CardPsgChannel
    lda a:CardPsgSubVolumeSlide,x
    beq psg_sub_slide_channel_at5
    bmi psg_sub_slide_channel_at2
    clc
    adc a:CardPsgSubVolumeFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    clc
    adc a:CardPsgSubVolume,x
    beq psg_sub_slide_channel_at4
    bmi psg_sub_slide_channel_at4
    cla
    stz a:CardPsgSubVolumeSlide,x
    bra psg_sub_slide_channel_at4
psg_sub_slide_channel_at2:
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
    beq psg_sub_slide_channel_at4
    cmp #$E1
    bcs psg_sub_slide_channel_at4
    lda #$E1
    stz a:CardPsgSubVolumeSlide,x
psg_sub_slide_channel_at4:
    sta a:CardPsgSubVolume,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgSubVolumeFraction,x
psg_sub_slide_channel_at5:
    lda a:CardPsgSubRightSlide,x
    beq psg_sub_slide_channel_at12
    bmi psg_sub_slide_channel_at7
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
    bcc psg_sub_slide_channel_at9
    lda #$0F
    stz a:CardPsgSubRightSlide,x
    bra psg_sub_slide_channel_at9
psg_sub_slide_channel_at7:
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
    bne psg_sub_slide_channel_at9
    cla
    stz a:CardPsgSubRightSlide,x
psg_sub_slide_channel_at9:
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$F0
    ora z:CardPsgWorkHi
    sta a:CardPsgSubBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgSubRightFraction,x
psg_sub_slide_channel_at12:
    lda a:CardPsgSubLeftSlide,x
    beq psg_sub_slide_channel_at19
    bmi psg_sub_slide_channel_at14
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
    bcc psg_sub_slide_channel_at17
    lda #$F0
    stz a:CardPsgSubLeftSlide,x
    bra psg_sub_slide_channel_at17
psg_sub_slide_channel_at14:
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
    bne psg_sub_slide_channel_at17
    cla
    stz a:CardPsgSubLeftSlide,x
psg_sub_slide_channel_at17:
    sta z:CardPsgWorkHi
    lda a:CardPsgSubBalance,x
    and #$0F
    ora z:CardPsgWorkHi
    sta a:CardPsgSubBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgSubLeftFraction,x
psg_sub_slide_channel_at19:
    rts

; @card 02:D350 psg_sub_percussion
; WHAT IT DOES: Plays the current channel's percussion stream when it is a percussion channel with a note: its noise or pitch,
; taking any envelope, balance or waveform bytes on the way, until a sound or the stream's end.
; HOW: Only when CardPsgSubKind's high nibble is 1 and CardPsgSubNoteState is not zero. Each byte at CardPsgSubDrumLo and Hi: below $B0 the noise
; (channels 4 and 5); $Bx the pitch's high nibble and the next byte its low; $C0 an envelope number (below $10 built in, PsgEnvelopeList;
; else from CardPsgEnvelopeTable), $D0 the balance, $E0 the waveform, each followed by its byte; anything else ends the stream
; (NoteState 0, the pointer left on the byte). A sound keeps the pointer and returns.
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: Y the channel; A, X and the flags as the last step left them.
psg_sub_percussion:
    ldy a:CardPsgChannel
    lda a:CardPsgSubKind,y
    and #$F0
    cmp #$10
    beq psg_sub_percussion_at0
psg_sub_percussion_at22:
    rts
psg_sub_percussion_at0:
    lda a:CardPsgSubNoteState,y
    beq psg_sub_percussion_at22
    lda a:CardPsgSubDrumLo,y
    sta z:CardPsgPtr
    lda a:CardPsgSubDrumHi,y
    sta z:CardPsgPtrHi
psg_sub_percussion_at1:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_sub_percussion_at2
    inc z:CardPsgPtrHi
psg_sub_percussion_at2:
    tax
    cmp #$B0
    bcc psg_sub_percussion_at7
    and #$F0
    cmp #$B0
    beq psg_sub_percussion_at9
    cmp #$C0
    beq psg_sub_percussion_at12
    cmp #$D0
    beq psg_sub_percussion_at17
    cmp #$E0
    beq psg_sub_percussion_at18
    jmp psg_sub_percussion_at19
psg_sub_percussion_at7:
    cpy #$04
    bcc psg_sub_percussion_at11
    and #$1F
    sta a:CardPsgSubNoise-4,y
    bra psg_sub_percussion_at11
psg_sub_percussion_at9:
    txa
    sec
    sbc #$B0
    sta a:CardPsgSubFreqHi,y
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_sub_percussion_at10
    inc z:CardPsgPtrHi
psg_sub_percussion_at10:
    sta a:CardPsgSubFreqLo,y
    cpy #$04
    bcc psg_sub_percussion_at11
    lda #$80
    sta a:CardPsgSubNoise-4,y
psg_sub_percussion_at11:
    lda z:CardPsgPtr
    sta a:CardPsgSubDrumLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgSubDrumHi,y
    rts
psg_sub_percussion_at12:
    lda (<CardPsgPtr)
    cmp #$10
    bcs psg_sub_percussion_at13
    asl a
    tax
    lda a:PsgEnvelopeList,x
    sta a:CardPsgSubEnvelopeLo,y
    lda a:PsgEnvelopeList+1,x
    sta a:CardPsgSubEnvelopeHi,y
    bra psg_sub_percussion_at20
psg_sub_percussion_at13:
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
    bne psg_sub_percussion_at14
    inc z:CardPsgWorkHi
psg_sub_percussion_at14:
    lda (<CardPsgWork)
    sta a:CardPsgSubEnvelopeHi,y
    bra psg_sub_percussion_at20
psg_sub_percussion_at17:
    lda (<CardPsgPtr)
    sta a:CardPsgSubBalance,y
    bra psg_sub_percussion_at20
psg_sub_percussion_at18:
    lda (<CardPsgPtr)
    sta a:CardPsgSubWave,y
    bra psg_sub_percussion_at20
psg_sub_percussion_at19:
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
psg_sub_percussion_at20:
    inc z:CardPsgPtr
    bne psg_sub_percussion_at21
    inc z:CardPsgPtrHi
psg_sub_percussion_at21:
    jmp psg_sub_percussion_at1

; @card 02:D510 psg_sub_pitch_effects
; WHAT IT DOES: Works a tone channel's pitch effects for the frame: the note's frequency put back, then its sweep, its detune, its
; pitch envelope and its frequency modulation added.
; HOW: Only when CardPsgSubKind's high nibble is 0. CardPsgSubFreqLo and Hi from NoteFreqLo and Hi; the sweep (SweepStep, command $ED):
; the step scaled and added to SweepLo and Hi and those added, or, once SweepCount (from SweepTime, $EE) runs out, SweepLo and Hi
; added as they are; the detune ($EC) scaled and added; the pitch envelope (PeDelay, $EB), once PeCount runs out each frame the next
; byte of the list at PeLo and Hi from PeAt scaled and added, $80 holding the last; the modulation (FmDelay, $E8) the same with the
; list at FmLo and Hi from FmAt, $80 sending it back to its start.
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
psg_sub_pitch_effects:
    ldx a:CardPsgChannel
    lda a:CardPsgSubKind,x
    and #$F0
    beq psg_sub_pitch_effects_at0
    rts
psg_sub_pitch_effects_at0:
    lda a:CardPsgSubNoteFreqLo,x
    sta a:CardPsgSubFreqLo,x
    lda a:CardPsgSubNoteFreqHi,x
    sta a:CardPsgSubFreqHi,x
    lda a:CardPsgSubSweepStep,x
    tay
    beq psg_sub_pitch_effects_at4
    lda a:CardPsgSubSweepTime,x
    beq psg_sub_pitch_effects_at2
    dec a:CardPsgSubSweepCount,x
    bne psg_sub_pitch_effects_at2
    inc a:CardPsgSubSweepCount,x
    lda a:CardPsgSubSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgSubSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_sub_add_pitch
    bra psg_sub_pitch_effects_at4
psg_sub_pitch_effects_at2:
    sty z:CardPsgWork
    jsr psg_sub_scale_amount
    lda a:CardPsgSubSweepLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgSubSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgSubSweepHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgSubSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_sub_add_pitch
psg_sub_pitch_effects_at4:
    lda a:CardPsgSubDetune,x
    beq psg_sub_pitch_effects_at5
    sta z:CardPsgWork
    jsr psg_sub_scale_amount
    jsr psg_sub_add_pitch
psg_sub_pitch_effects_at5:
    lda a:CardPsgSubPeDelay,x
    beq psg_sub_pitch_effects_at11
    dec a:CardPsgSubPeCount,x
    bne psg_sub_pitch_effects_at11
    inc a:CardPsgSubPeCount,x
    lda a:CardPsgSubPeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgSubPeHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgSubPeAt,x
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_sub_pitch_effects_at7
    cpy #$00
    beq psg_sub_pitch_effects_at11
    dey
    lda (<CardPsgPtr),y
psg_sub_pitch_effects_at7:
    sta z:CardPsgWork
    phy
    jsr psg_sub_scale_amount
    jsr psg_sub_add_pitch
    ply
    iny
    bne psg_sub_pitch_effects_at8
    dey
psg_sub_pitch_effects_at8:
    tya
    sta a:CardPsgSubPeAt,x
psg_sub_pitch_effects_at11:
    lda a:CardPsgSubFmDelay,x
    beq psg_sub_pitch_effects_at15
    dec a:CardPsgSubFmCount,x
    bne psg_sub_pitch_effects_at15
    inc a:CardPsgSubFmCount,x
    lda a:CardPsgSubFmLo,x
    sta z:CardPsgPtr
    lda a:CardPsgSubFmHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgSubFmAt,x
psg_sub_pitch_effects_at12:
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_sub_pitch_effects_at14
    cpy #$00
    beq psg_sub_pitch_effects_at15
    stz a:CardPsgSubFmAt,x
    cly
    bra psg_sub_pitch_effects_at12
psg_sub_pitch_effects_at14:
    sta z:CardPsgWork
    jsr psg_sub_scale_amount
    jsr psg_sub_add_pitch
    inc a:CardPsgSubFmAt,x
psg_sub_pitch_effects_at15:
    rts

; @card 02:D5E2 psg_sub_scale_amount
; WHAT IT DOES: Makes the byte in CardPsgWork a signed 16-bit amount in CardPsgWork and CardPsgWorkHi, shifted by the channel's
; effect octave less its octave.
; HOW: CardPsgWorkHi the sign of CardPsgWork; with CardPsgSubEffectOctave not zero, less CardPsgSubOctave, a shift count: left for plus, right
; for minus; a right shift that leaves anything in the high byte makes it $FF.
; WAITS: no.
; Entry: X the channel, CardPsgWork the byte. Exit: CardPsgWork and CardPsgWorkHi the amount; A, Y and the flags as the last step left
; them. X kept.
psg_sub_scale_amount:
    stz z:CardPsgWorkHi
    lda z:CardPsgWork
    bpl psg_sub_scale_amount_at0
    dec z:CardPsgWorkHi
psg_sub_scale_amount_at0:
    lda a:CardPsgSubEffectOctave,x
    beq psg_sub_scale_amount_at6
    sec
    sbc a:CardPsgSubOctave,x
    tay
    bmi psg_sub_scale_amount_at3
psg_sub_scale_amount_at1:
    beq psg_sub_scale_amount_at6
    asl z:CardPsgWork
    rol z:CardPsgWorkHi
    dey
    bra psg_sub_scale_amount_at1
psg_sub_scale_amount_at3:
    beq psg_sub_scale_amount_at4
    lsr z:CardPsgWorkHi
    ror z:CardPsgWork
    iny
    bra psg_sub_scale_amount_at3
psg_sub_scale_amount_at4:
    lda z:CardPsgWorkHi
    beq psg_sub_scale_amount_at6
    lda #$FF
    sta z:CardPsgWorkHi
psg_sub_scale_amount_at6:
    rts

; @card 02:D611 psg_sub_add_pitch
; WHAT IT DOES: Adds the amount in CardPsgWork and CardPsgWorkHi to the channel's frequency.
; HOW: A 16-bit add to CardPsgSubFreqLo and CardPsgSubFreqHi.
; WAITS: no.
; Entry: X the channel, CardPsgWork the amount. Exit: A the high byte, C and V from its add, N and Z from it. X, Y kept.
psg_sub_add_pitch:
    lda a:CardPsgSubFreqLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgSubFreqLo,x
    lda a:CardPsgSubFreqHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgSubFreqHi,x
    rts

; @card 02:D422 psg_sub_volume_envelope
; WHAT IT DOES: Works the current channel's volume envelope for the frame: a new note starts the envelope's list, a held note moves
; the level by the segment's rate until the gate closes, a released one by the release rate; the volume is the level over 4 plus the
; channel's volume.
; HOW: CardPsgSubNoteState 0: VolumeOut 0. Bit 7 (released): LevelLo and Hi moved by ReleaseLo and Hi. 2 (a new note): made 1, EnvelopeAt
; cleared, the next segment read. Else: GateLeft counted down, at 0 the state's bit 7 set; with SegmentLeft 0 the next segment read,
; else the level moved by RateLo and Hi and SegmentLeft counted down unless it is $FF. A level below 0 is 0, or $7C for a rising
; rate. The list at EnvelopeLo and Hi from EnvelopeAt: below $FB a segment (its length, 0 for $FF, and its two rate bytes); $FB skips
; three bytes; $FC sets the level, then a segment follows or the segment is 0; anything else holds (SegmentLeft $FF, rate 0).
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
psg_sub_volume_envelope:
    ldx a:CardPsgChannel
    lda a:CardPsgSubNoteState,x
    bne psg_sub_volume_envelope_at0
    jmp psg_sub_volume_envelope_at13
psg_sub_volume_envelope_at0:
    bmi psg_sub_volume_envelope_at8
    cmp #$02
    beq psg_sub_volume_envelope_at12
    dec a:CardPsgSubGateLeft,x
    bne psg_sub_volume_envelope_at1
    ora #$80
    sta a:CardPsgSubNoteState,x
psg_sub_volume_envelope_at1:
    lda a:CardPsgSubSegmentLeft,x
    bne psg_sub_volume_envelope_at2
    bra psg_sub_volume_envelope_at18
psg_sub_volume_envelope_at2:
    lda a:CardPsgSubLevelLo,x
    clc
    adc a:CardPsgSubRateLo,x
    sta a:CardPsgSubLevelLo,x
    lda a:CardPsgSubLevelHi,x
    adc a:CardPsgSubRateHi,x
    bpl psg_sub_volume_envelope_at4
    cla
    sta a:CardPsgSubLevelLo,x
    ldy a:CardPsgSubRateHi,x
    bmi psg_sub_volume_envelope_at4
    lda #$7C
psg_sub_volume_envelope_at4:
    sta a:CardPsgSubLevelHi,x
    lda a:CardPsgSubSegmentLeft,x
    cmp #$FF
    beq psg_sub_volume_envelope_at16
    dec a:CardPsgSubSegmentLeft,x
    bra psg_sub_volume_envelope_at16
psg_sub_volume_envelope_at8:
    lda a:CardPsgSubLevelLo,x
    clc
    adc a:CardPsgSubReleaseLo,x
    sta a:CardPsgSubLevelLo,x
    lda a:CardPsgSubLevelHi,x
    adc a:CardPsgSubReleaseHi,x
    bpl psg_sub_volume_envelope_at10
    cla
    sta a:CardPsgSubLevelLo,x
    ldy a:CardPsgSubReleaseHi,x
    bmi psg_sub_volume_envelope_at10
    lda #$7C
psg_sub_volume_envelope_at10:
    sta a:CardPsgSubLevelHi,x
    bra psg_sub_volume_envelope_at16
psg_sub_volume_envelope_at12:
    dec a:CardPsgSubNoteState,x
    stz a:CardPsgSubEnvelopeAt,x
    bra psg_sub_volume_envelope_at18
psg_sub_volume_envelope_at13:
    stz a:CardPsgSubVolumeOut,x
    bra psg_sub_volume_envelope_at17
psg_sub_volume_envelope_at15:
    tya
    sta a:CardPsgSubEnvelopeAt,x
psg_sub_volume_envelope_at16:
    lda a:CardPsgSubLevelHi,x
    lsr a
    lsr a
    clc
    adc a:CardPsgSubVolume,x
    bpl psg_sub_volume_envelope_at17a
    cla
psg_sub_volume_envelope_at17a:
    sta a:CardPsgSubVolumeOut,x
psg_sub_volume_envelope_at17:
    rts
psg_sub_volume_envelope_at18:
    ldy a:CardPsgSubEnvelopeAt,x
    lda a:CardPsgSubEnvelopeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgSubEnvelopeHi,x
    sta z:CardPsgPtrHi
psg_sub_volume_envelope_at19:
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_sub_volume_envelope_at21
    beq psg_sub_volume_envelope_at24
    cmp #$FC
    beq psg_sub_volume_envelope_at25
    bra psg_sub_volume_envelope_at28
psg_sub_volume_envelope_at21:
    cmp #$00
    bne psg_sub_volume_envelope_at22
    dec a
psg_sub_volume_envelope_at22:
    sta a:CardPsgSubSegmentLeft,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubRateLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubRateHi,x
    iny
    bra psg_sub_volume_envelope_at15
psg_sub_volume_envelope_at24:
    iny
    iny
    iny
    bra psg_sub_volume_envelope_at19
psg_sub_volume_envelope_at25:
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubLevelLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgSubLevelHi,x
    iny
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_sub_volume_envelope_at21
    stz a:CardPsgSubSegmentLeft,x
    bra psg_sub_volume_envelope_at15
psg_sub_volume_envelope_at28:
    lda #$FF
    sta a:CardPsgSubSegmentLeft,x
    stz a:CardPsgSubRateLo,x
    stz a:CardPsgSubRateHi,x
    jmp psg_sub_volume_envelope_at16

; @card 02:CD45 psg_sub_start_song
; WHAT IT DOES: Starts CardPsgSong on the sub track, if one is asked for and it is the sub track's: sets up each channel its
; header names.
; HOW: CardPsgSong (bit 7 set: none, or started) indexes the list at CardPsgSongList; the header's first byte has bit 7 set
; for the sub track, and its bits 0 to 5 the channels. For each: CardPsgSubState and LengthLeft 1, the note state, effects and slides
; cleared, the first built-in envelope, ReleaseHi $84, Octave 4, TrackLo and Hi and LoopLo and Hi from the header, the noise byte $80 (tones),
; the waveform byte $80 (nothing to write), or CardPsgSongWave when the header's bit 6 is set; then CardPsgSubFadeStep and FadeTicks cleared, CardPsgSong marked
; started, and the sub track's idle bit (bit 6 of CardPsgStatus) cleared.
; WAITS: no.
; Entry: nothing. Exit: A $40, X 6, Y the header bytes read, C 1; N, V and Z from the TRB: CardPsgStatus's old bits 7 and 6, and its bit 6 clear.
psg_sub_start_song:
    lda a:CardPsgSong
    bpl psg_sub_start_song_at0
psg_sub_start_song_at12:
    rts
psg_sub_start_song_at0:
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
    bpl psg_sub_start_song_at12
    sta z:CardPsgWork
    sta z:CardPsgWorkHi
    cly
    clx
psg_sub_start_song_at3:
    lsr z:CardPsgWork
    bcc psg_sub_start_song_at10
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
    bcc psg_sub_start_song_at8
    sta a:CardPsgSubNoise-4,x
psg_sub_start_song_at8:
    sta a:CardPsgSubWave,x
    bbr6 CardPsgWorkHi,psg_sub_start_song_at10
    lda a:CardPsgSongWave
    sta a:CardPsgSubWave,x
psg_sub_start_song_at10:
    inx
    cpx #$06
    bcc psg_sub_start_song_at3
    stz a:CardPsgSubFadeStep
    stz a:CardPsgSubFadeTicks
    lda #$80
    tsb a:CardPsgSong
    lda #$40
    trb a:CardPsgStatus
    rts

; @card 02:CC26 psg_main_fade_tick
; WHAT IT DOES: Steps the main track's fade (psg_fdout): while it is on, adds the step to a phase and counts its overflows, and when
; the count reaches $1E asks every playing channel to stop.
; HOW: CardPsgMainFadeStep (0: off) added to CardPsgMainFadePhase in seven bits; a carry into bit 7 is one tick of CardPsgMainFadeTicks; at $1E ticks
; every channel whose CardPsgMainState is not zero is set to 2.
; WAITS: no.
; Entry: nothing. Exit: off, A 0 and Z; below $1E, A the ticks and C 0; else X $FF, N, C 1, A the last state.
psg_main_fade_tick:
    lda a:CardPsgMainFadeStep
    beq psg_main_fade_tick_at3
    clc
    adc a:CardPsgMainFadePhase
    bpl psg_main_fade_tick_at0
    inc a:CardPsgMainFadeTicks
    and #$7F
psg_main_fade_tick_at0:
    sta a:CardPsgMainFadePhase
    lda a:CardPsgMainFadeTicks
    cmp #$1E
    bcc psg_main_fade_tick_at3
    ldx #$05
psg_main_fade_tick_at1:
    lda a:CardPsgMainState,x
    beq psg_main_fade_tick_at2
    lda #$02
    sta a:CardPsgMainState,x
psg_main_fade_tick_at2:
    dex
    bpl psg_main_fade_tick_at1
psg_main_fade_tick_at3:
    rts

; @card 02:CD04 psg_main_wave_offset
; WHAT IT DOES: Makes a waveform's number into its offset in a table of waveforms: the number times 32, in CardPsgPtr.
; HOW: Three shifts of A into CardPsgPtr, the high byte stored last. The same bytes as psg_sub_wave_offset.
; WAITS: no.
; Entry: A the number. Exit: CardPsgPtr the offset; A the high byte, C the last bit shifted out, N and Z from the last ROR. X, Y kept.
psg_main_wave_offset:
    stz z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    lsr a
    ror z:CardPsgPtr
    sta z:CardPsgPtrHi
    rts

; @card 02:CC50 psg_main_write_channels
; WHAT IT DOES: Writes the main track's six channels to the PSG, from channel 5 down to 0: a channel asked to stop is keyed off and
; freed; a playing one gets its waveform if it is not yet there, its noise or frequency, its balance and its volume.
; HOW: CardPsgMainState below 1 skipped; 2 and up: keyed off and freed; 1: skipped when CardPsgMode is not 0 and the sub track's channel is playing (CardPsgSubState 1); else the waveform when bit 7 of
; CardPsgMainWave is clear (32 bytes from PsgWaves, or from CardPsgWaveTable for $2D and up), then the noise (channels 4 and 5, bit 7
; of the noise byte clear) or CardPsgMainFreqLo and Hi, CardPsgMainBalance, and CardPsgMainVolumeOut less CardPsgMainFadeTicks, keyed on, or off if none is left.
; WAITS: no.
; Entry: nothing. Exit: X $FF, N from it; A and the other flags as the last channel left them.
psg_main_write_channels:
    ldx #$05
psg_main_write_channels_at0:
    lda a:CardPsgMainState,x
    cmp #$01
    bpl psg_main_write_channels_at1
    jmp psg_main_write_channels_at18
psg_main_write_channels_at1:
    stx a:PsgSelect
    beq psg_main_write_channels_at3
    stz a:PsgControl
    stz a:CardPsgMainState,x
    jmp psg_main_write_channels_at18
psg_main_write_channels_at3:
    lda a:CardPsgMode
    beq psg_main_write_channels_at4
    lda a:CardPsgSubState,x
    cmp #$01
    bne psg_main_write_channels_at4
    jmp psg_main_write_channels_at18
psg_main_write_channels_at4:
    lda a:CardPsgMainWave,x
    bmi psg_main_write_channels_at9
    ora #$80
    sta a:CardPsgMainWave,x
    and #$7F
    cmp #$2D
    bcs psg_main_write_channels_at5
    jsr psg_main_wave_offset
    lda #$A6
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda #$D9
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
    bra psg_main_write_channels_at6
psg_main_write_channels_at5:
    sec
    sbc #$2D
    jsr psg_main_wave_offset
    lda a:CardPsgWaveTable
    clc
    adc z:CardPsgPtr
    sta z:CardPsgPtr
    lda a:CardPsgWaveTableHi
    adc z:CardPsgPtrHi
    sta z:CardPsgPtrHi
psg_main_write_channels_at6:
    lda #$40
    sta a:PsgControl
    stz a:PsgControl
    cly
psg_main_write_channels_at7:
    lda (<CardPsgPtr),y
    sta a:PsgWave
    iny
    cpy #$20
    bcc psg_main_write_channels_at7
psg_main_write_channels_at9:
    cpx #$04
    bcc psg_main_write_channels_at10
    lda a:CardPsgMainNoise-4,x
    bmi psg_main_write_channels_at10
    ora #$80
    sta a:PsgNoise
    bra psg_main_write_channels_at11
psg_main_write_channels_at10:
    stz a:PsgNoise
    lda a:CardPsgMainFreqLo,x
    sta a:PsgFreqLo
    lda a:CardPsgMainFreqHi,x
    sta a:PsgFreqHi
psg_main_write_channels_at11:
    lda a:CardPsgMainBalance,x
    sta a:PsgBalance
    lda a:CardPsgMainVolumeOut,x
    sec
    sbc a:CardPsgMainFadeTicks
    beq psg_main_write_channels_at12
    bpl psg_main_write_channels_at13
psg_main_write_channels_at12:
    stz a:PsgControl
    bra psg_main_write_channels_at18
psg_main_write_channels_at13:
    ora #$80
    sta a:PsgControl
psg_main_write_channels_at18:
    dex
    bmi psg_main_write_channels_at19
    jmp psg_main_write_channels_at0
psg_main_write_channels_at19:
    rts

; @card 02:C85A psg_main_slide_channel
; WHAT IT DOES: Moves the current channel's volume, right volume and left volume one step along their slides (commands $F5, $F6, $F7).
; HOW: Each slide is a signed step (CardPsgMainVolumeSlide, RightSlide, LeftSlide) added to a seven-bit fraction (VolumeFraction,
; RightFraction, LeftFraction); the carry into bit 7 moves the whole part (CardPsgMainVolume, 0 down to $E1; the low and the high nibble
; of CardPsgMainBalance) by one, clipped at its limit, where the slide ends by clearing its step.
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: X the channel; A and the flags as the last slide left them.
psg_main_slide_channel:
    ldx a:CardPsgChannel
    lda a:CardPsgMainVolumeSlide,x
    beq psg_main_slide_channel_at5
    bmi psg_main_slide_channel_at2
    clc
    adc a:CardPsgMainVolumeFraction,x
    sta z:CardPsgWork
    rol a
    rol a
    and #$01
    clc
    adc a:CardPsgMainVolume,x
    beq psg_main_slide_channel_at4
    bmi psg_main_slide_channel_at4
    cla
    stz a:CardPsgMainVolumeSlide,x
    bra psg_main_slide_channel_at4
psg_main_slide_channel_at2:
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
    beq psg_main_slide_channel_at4
    cmp #$E1
    bcs psg_main_slide_channel_at4
    lda #$E1
    stz a:CardPsgMainVolumeSlide,x
psg_main_slide_channel_at4:
    sta a:CardPsgMainVolume,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgMainVolumeFraction,x
psg_main_slide_channel_at5:
    lda a:CardPsgMainRightSlide,x
    beq psg_main_slide_channel_at12
    bmi psg_main_slide_channel_at7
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
    bcc psg_main_slide_channel_at9
    lda #$0F
    stz a:CardPsgMainRightSlide,x
    bra psg_main_slide_channel_at9
psg_main_slide_channel_at7:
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
    bne psg_main_slide_channel_at9
    cla
    stz a:CardPsgMainRightSlide,x
psg_main_slide_channel_at9:
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$F0
    ora z:CardPsgWorkHi
    sta a:CardPsgMainBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgMainRightFraction,x
psg_main_slide_channel_at12:
    lda a:CardPsgMainLeftSlide,x
    beq psg_main_slide_channel_at19
    bmi psg_main_slide_channel_at14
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
    bcc psg_main_slide_channel_at17
    lda #$F0
    stz a:CardPsgMainLeftSlide,x
    bra psg_main_slide_channel_at17
psg_main_slide_channel_at14:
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
    bne psg_main_slide_channel_at17
    cla
    stz a:CardPsgMainLeftSlide,x
psg_main_slide_channel_at17:
    sta z:CardPsgWorkHi
    lda a:CardPsgMainBalance,x
    and #$0F
    ora z:CardPsgWorkHi
    sta a:CardPsgMainBalance,x
    lda z:CardPsgWork
    and #$7F
    sta a:CardPsgMainLeftFraction,x
psg_main_slide_channel_at19:
    rts

; @card 02:C953 psg_main_percussion
; WHAT IT DOES: Plays the current channel's percussion stream when it is a percussion channel with a note: its noise or pitch,
; taking any envelope, balance or waveform bytes on the way, until a sound or the stream's end.
; HOW: Only when CardPsgMainKind's high nibble is 1 and CardPsgMainNoteState is not zero. Each byte at CardPsgMainDrumLo and Hi: below $B0 the noise
; (channels 4 and 5); $Bx the pitch's high nibble and the next byte its low; $C0 an envelope number (below $10 built in, PsgEnvelopeList;
; else from CardPsgEnvelopeTable), $D0 the balance, $E0 the waveform, each followed by its byte; anything else ends the stream
; (NoteState 0, the pointer left on the byte). A sound keeps the pointer and returns.
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: Y the channel; A, X and the flags as the last step left them.
psg_main_percussion:
    ldy a:CardPsgChannel
    lda a:CardPsgMainKind,y
    and #$F0
    cmp #$10
    beq psg_main_percussion_at0
psg_main_percussion_at22:
    rts
psg_main_percussion_at0:
    lda a:CardPsgMainNoteState,y
    beq psg_main_percussion_at22
    lda a:CardPsgMainDrumLo,y
    sta z:CardPsgPtr
    lda a:CardPsgMainDrumHi,y
    sta z:CardPsgPtrHi
psg_main_percussion_at1:
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_main_percussion_at2
    inc z:CardPsgPtrHi
psg_main_percussion_at2:
    tax
    cmp #$B0
    bcc psg_main_percussion_at7
    and #$F0
    cmp #$B0
    beq psg_main_percussion_at9
    cmp #$C0
    beq psg_main_percussion_at12
    cmp #$D0
    beq psg_main_percussion_at17
    cmp #$E0
    beq psg_main_percussion_at18
    jmp psg_main_percussion_at19
psg_main_percussion_at7:
    cpy #$04
    bcc psg_main_percussion_at11
    and #$1F
    sta a:CardPsgMainNoise-4,y
    bra psg_main_percussion_at11
psg_main_percussion_at9:
    txa
    sec
    sbc #$B0
    sta a:CardPsgMainFreqHi,y
    lda (<CardPsgPtr)
    inc z:CardPsgPtr
    bne psg_main_percussion_at10
    inc z:CardPsgPtrHi
psg_main_percussion_at10:
    sta a:CardPsgMainFreqLo,y
    cpy #$04
    bcc psg_main_percussion_at11
    lda #$80
    sta a:CardPsgMainNoise-4,y
psg_main_percussion_at11:
    lda z:CardPsgPtr
    sta a:CardPsgMainDrumLo,y
    lda z:CardPsgPtrHi
    sta a:CardPsgMainDrumHi,y
    rts
psg_main_percussion_at12:
    lda (<CardPsgPtr)
    cmp #$10
    bcs psg_main_percussion_at13
    asl a
    tax
    lda a:PsgEnvelopeList,x
    sta a:CardPsgMainEnvelopeLo,y
    lda a:PsgEnvelopeList+1,x
    sta a:CardPsgMainEnvelopeHi,y
    bra psg_main_percussion_at20
psg_main_percussion_at13:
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
    bne psg_main_percussion_at14
    inc z:CardPsgWorkHi
psg_main_percussion_at14:
    lda (<CardPsgWork)
    sta a:CardPsgMainEnvelopeHi,y
    bra psg_main_percussion_at20
psg_main_percussion_at17:
    lda (<CardPsgPtr)
    sta a:CardPsgMainBalance,y
    bra psg_main_percussion_at20
psg_main_percussion_at18:
    lda (<CardPsgPtr)
    sta a:CardPsgMainWave,y
    bra psg_main_percussion_at20
psg_main_percussion_at19:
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
psg_main_percussion_at20:
    inc z:CardPsgPtr
    bne psg_main_percussion_at21
    inc z:CardPsgPtrHi
psg_main_percussion_at21:
    jmp psg_main_percussion_at1

; @card 02:CB13 psg_main_pitch_effects
; WHAT IT DOES: Works a tone channel's pitch effects for the frame: the note's frequency put back, then its sweep, its detune, its
; pitch envelope and its frequency modulation added.
; HOW: Only when CardPsgMainKind's high nibble is 0. CardPsgMainFreqLo and Hi from NoteFreqLo and Hi; the sweep (SweepStep, command $ED):
; the step scaled and added to SweepLo and Hi and those added, or, once SweepCount (from SweepTime, $EE) runs out, SweepLo and Hi
; added as they are; the detune ($EC) scaled and added; the pitch envelope (PeDelay, $EB), once PeCount runs out each frame the next
; byte of the list at PeLo and Hi from PeAt scaled and added, $80 holding the last; the modulation (FmDelay, $E8) the same with the
; list at FmLo and Hi from FmAt, $80 sending it back to its start.
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
psg_main_pitch_effects:
    ldx a:CardPsgChannel
    lda a:CardPsgMainKind,x
    and #$F0
    beq psg_main_pitch_effects_at0
    rts
psg_main_pitch_effects_at0:
    lda a:CardPsgMainNoteFreqLo,x
    sta a:CardPsgMainFreqLo,x
    lda a:CardPsgMainNoteFreqHi,x
    sta a:CardPsgMainFreqHi,x
    lda a:CardPsgMainSweepStep,x
    tay
    beq psg_main_pitch_effects_at4
    lda a:CardPsgMainSweepTime,x
    beq psg_main_pitch_effects_at2
    dec a:CardPsgMainSweepCount,x
    bne psg_main_pitch_effects_at2
    inc a:CardPsgMainSweepCount,x
    lda a:CardPsgMainSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgMainSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_main_add_pitch
    bra psg_main_pitch_effects_at4
psg_main_pitch_effects_at2:
    sty z:CardPsgWork
    jsr psg_main_scale_amount
    lda a:CardPsgMainSweepLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgMainSweepLo,x
    sta z:CardPsgWork
    lda a:CardPsgMainSweepHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgMainSweepHi,x
    sta z:CardPsgWorkHi
    jsr psg_main_add_pitch
psg_main_pitch_effects_at4:
    lda a:CardPsgMainDetune,x
    beq psg_main_pitch_effects_at5
    sta z:CardPsgWork
    jsr psg_main_scale_amount
    jsr psg_main_add_pitch
psg_main_pitch_effects_at5:
    lda a:CardPsgMainPeDelay,x
    beq psg_main_pitch_effects_at11
    dec a:CardPsgMainPeCount,x
    bne psg_main_pitch_effects_at11
    inc a:CardPsgMainPeCount,x
    lda a:CardPsgMainPeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgMainPeHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgMainPeAt,x
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_main_pitch_effects_at7
    cpy #$00
    beq psg_main_pitch_effects_at11
    dey
    lda (<CardPsgPtr),y
psg_main_pitch_effects_at7:
    sta z:CardPsgWork
    phy
    jsr psg_main_scale_amount
    jsr psg_main_add_pitch
    ply
    iny
    bne psg_main_pitch_effects_at8
    dey
psg_main_pitch_effects_at8:
    tya
    sta a:CardPsgMainPeAt,x
psg_main_pitch_effects_at11:
    lda a:CardPsgMainFmDelay,x
    beq psg_main_pitch_effects_at15
    dec a:CardPsgMainFmCount,x
    bne psg_main_pitch_effects_at15
    inc a:CardPsgMainFmCount,x
    lda a:CardPsgMainFmLo,x
    sta z:CardPsgPtr
    lda a:CardPsgMainFmHi,x
    sta z:CardPsgPtrHi
    ldy a:CardPsgMainFmAt,x
psg_main_pitch_effects_at12:
    lda (<CardPsgPtr),y
    cmp #$80
    bne psg_main_pitch_effects_at14
    cpy #$00
    beq psg_main_pitch_effects_at15
    stz a:CardPsgMainFmAt,x
    cly
    bra psg_main_pitch_effects_at12
psg_main_pitch_effects_at14:
    sta z:CardPsgWork
    jsr psg_main_scale_amount
    jsr psg_main_add_pitch
    inc a:CardPsgMainFmAt,x
psg_main_pitch_effects_at15:
    rts

; @card 02:CBE5 psg_main_scale_amount
; WHAT IT DOES: Makes the byte in CardPsgWork a signed 16-bit amount in CardPsgWork and CardPsgWorkHi, shifted by the channel's
; effect octave less its octave.
; HOW: CardPsgWorkHi the sign of CardPsgWork; with CardPsgMainEffectOctave not zero, less CardPsgMainOctave, a shift count: left for plus, right
; for minus; a right shift that leaves anything in the high byte makes it $FF.
; WAITS: no.
; Entry: X the channel, CardPsgWork the byte. Exit: CardPsgWork and CardPsgWorkHi the amount; A, Y and the flags as the last step left
; them. X kept.
psg_main_scale_amount:
    stz z:CardPsgWorkHi
    lda z:CardPsgWork
    bpl psg_main_scale_amount_at0
    dec z:CardPsgWorkHi
psg_main_scale_amount_at0:
    lda a:CardPsgMainEffectOctave,x
    beq psg_main_scale_amount_at6
    sec
    sbc a:CardPsgMainOctave,x
    tay
    bmi psg_main_scale_amount_at3
psg_main_scale_amount_at1:
    beq psg_main_scale_amount_at6
    asl z:CardPsgWork
    rol z:CardPsgWorkHi
    dey
    bra psg_main_scale_amount_at1
psg_main_scale_amount_at3:
    beq psg_main_scale_amount_at4
    lsr z:CardPsgWorkHi
    ror z:CardPsgWork
    iny
    bra psg_main_scale_amount_at3
psg_main_scale_amount_at4:
    lda z:CardPsgWorkHi
    beq psg_main_scale_amount_at6
    lda #$FF
    sta z:CardPsgWorkHi
psg_main_scale_amount_at6:
    rts

; @card 02:CC14 psg_main_add_pitch
; WHAT IT DOES: Adds the amount in CardPsgWork and CardPsgWorkHi to the channel's frequency.
; HOW: A 16-bit add to CardPsgMainFreqLo and CardPsgMainFreqHi.
; WAITS: no.
; Entry: X the channel, CardPsgWork the amount. Exit: A the high byte, C and V from its add, N and Z from it. X, Y kept.
psg_main_add_pitch:
    lda a:CardPsgMainFreqLo,x
    clc
    adc z:CardPsgWork
    sta a:CardPsgMainFreqLo,x
    lda a:CardPsgMainFreqHi,x
    adc z:CardPsgWorkHi
    sta a:CardPsgMainFreqHi,x
    rts

; @card 02:CA25 psg_main_volume_envelope
; WHAT IT DOES: Works the current channel's volume envelope for the frame: a new note starts the envelope's list, a held note moves
; the level by the segment's rate until the gate closes, a released one by the release rate; the volume is the level over 4 plus the
; channel's volume.
; HOW: CardPsgMainNoteState 0: VolumeOut 0. Bit 7 (released): LevelLo and Hi moved by ReleaseLo and Hi. 2 (a new note): made 1, EnvelopeAt
; cleared, the next segment read. Else: GateLeft counted down, at 0 the state's bit 7 set; with SegmentLeft 0 the next segment read,
; else the level moved by RateLo and Hi and SegmentLeft counted down unless it is $FF. A level below 0 is 0, or $7C for a rising
; rate. The list at EnvelopeLo and Hi from EnvelopeAt: below $FB a segment (its length, 0 for $FF, and its two rate bytes); $FB skips
; three bytes; $FC sets the level, then a segment follows or the segment is 0; anything else holds (SegmentLeft $FF, rate 0).
; WAITS: no.
; Entry: CardPsgChannel the channel. Exit: X the channel; A, Y and the flags as the last step left them.
psg_main_volume_envelope:
    ldx a:CardPsgChannel
    lda a:CardPsgMainNoteState,x
    bne psg_main_volume_envelope_at0
    jmp psg_main_volume_envelope_at13
psg_main_volume_envelope_at0:
    bmi psg_main_volume_envelope_at8
    cmp #$02
    beq psg_main_volume_envelope_at12
    dec a:CardPsgMainGateLeft,x
    bne psg_main_volume_envelope_at1
    ora #$80
    sta a:CardPsgMainNoteState,x
psg_main_volume_envelope_at1:
    lda a:CardPsgMainSegmentLeft,x
    bne psg_main_volume_envelope_at2
    bra psg_main_volume_envelope_at18
psg_main_volume_envelope_at2:
    lda a:CardPsgMainLevelLo,x
    clc
    adc a:CardPsgMainRateLo,x
    sta a:CardPsgMainLevelLo,x
    lda a:CardPsgMainLevelHi,x
    adc a:CardPsgMainRateHi,x
    bpl psg_main_volume_envelope_at4
    cla
    sta a:CardPsgMainLevelLo,x
    ldy a:CardPsgMainRateHi,x
    bmi psg_main_volume_envelope_at4
    lda #$7C
psg_main_volume_envelope_at4:
    sta a:CardPsgMainLevelHi,x
    lda a:CardPsgMainSegmentLeft,x
    cmp #$FF
    beq psg_main_volume_envelope_at16
    dec a:CardPsgMainSegmentLeft,x
    bra psg_main_volume_envelope_at16
psg_main_volume_envelope_at8:
    lda a:CardPsgMainLevelLo,x
    clc
    adc a:CardPsgMainReleaseLo,x
    sta a:CardPsgMainLevelLo,x
    lda a:CardPsgMainLevelHi,x
    adc a:CardPsgMainReleaseHi,x
    bpl psg_main_volume_envelope_at10
    cla
    sta a:CardPsgMainLevelLo,x
    ldy a:CardPsgMainReleaseHi,x
    bmi psg_main_volume_envelope_at10
    lda #$7C
psg_main_volume_envelope_at10:
    sta a:CardPsgMainLevelHi,x
    bra psg_main_volume_envelope_at16
psg_main_volume_envelope_at12:
    dec a:CardPsgMainNoteState,x
    stz a:CardPsgMainEnvelopeAt,x
    bra psg_main_volume_envelope_at18
psg_main_volume_envelope_at13:
    stz a:CardPsgMainVolumeOut,x
    bra psg_main_volume_envelope_at17
psg_main_volume_envelope_at15:
    tya
    sta a:CardPsgMainEnvelopeAt,x
psg_main_volume_envelope_at16:
    lda a:CardPsgMainLevelHi,x
    lsr a
    lsr a
    clc
    adc a:CardPsgMainVolume,x
    bpl psg_main_volume_envelope_at17a
    cla
psg_main_volume_envelope_at17a:
    sta a:CardPsgMainVolumeOut,x
psg_main_volume_envelope_at17:
    rts
psg_main_volume_envelope_at18:
    ldy a:CardPsgMainEnvelopeAt,x
    lda a:CardPsgMainEnvelopeLo,x
    sta z:CardPsgPtr
    lda a:CardPsgMainEnvelopeHi,x
    sta z:CardPsgPtrHi
psg_main_volume_envelope_at19:
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_main_volume_envelope_at21
    beq psg_main_volume_envelope_at24
    cmp #$FC
    beq psg_main_volume_envelope_at25
    bra psg_main_volume_envelope_at28
psg_main_volume_envelope_at21:
    cmp #$00
    bne psg_main_volume_envelope_at22
    dec a
psg_main_volume_envelope_at22:
    sta a:CardPsgMainSegmentLeft,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainRateLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainRateHi,x
    iny
    bra psg_main_volume_envelope_at15
psg_main_volume_envelope_at24:
    iny
    iny
    iny
    bra psg_main_volume_envelope_at19
psg_main_volume_envelope_at25:
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainLevelLo,x
    iny
    lda (<CardPsgPtr),y
    sta a:CardPsgMainLevelHi,x
    iny
    lda (<CardPsgPtr),y
    cmp #$FB
    bcc psg_main_volume_envelope_at21
    stz a:CardPsgMainSegmentLeft,x
    bra psg_main_volume_envelope_at15
psg_main_volume_envelope_at28:
    lda #$FF
    sta a:CardPsgMainSegmentLeft,x
    stz a:CardPsgMainRateLo,x
    stz a:CardPsgMainRateHi,x
    jmp psg_main_volume_envelope_at16

; @card 02:C330 psg_main_start_song
; WHAT IT DOES: Starts CardPsgSong on the main track, if one is asked for and it is the main track's: sets up each channel its
; header names.
; HOW: CardPsgSong (bit 7 set: none, or started) indexes the list at CardPsgSongList; the header's first byte has bit 7 clear
; for the main track, and its bits 0 to 5 the channels. For each: CardPsgMainState and LengthLeft 1, the note state, effects and slides
; cleared, the first built-in envelope, ReleaseHi $84, Octave 4, TrackLo and Hi and LoopLo and Hi from the header, the noise byte $80 (tones),
; the waveform byte $80 (nothing to write), or CardPsgSongWave when the header's bit 6 is set; then CardPsgMainFadeStep and FadeTicks cleared, CardPsgSong marked
; started, and CardPsgStatus's main track bits set: bit 7 (idle) cleared, the tick count made CardPsgDivider so it steps at once.
; WAITS: no.
; Entry: nothing. Exit: A the new CardPsgStatus, N and Z from it, X 6, Y the header bytes read, C 1, V bit 6 of CardPsgSong's old byte (the TSB).
psg_main_start_song:
    lda a:CardPsgSong
    bpl psg_main_start_song_at0
psg_main_start_song_at12:
    rts
psg_main_start_song_at0:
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
    bmi psg_main_start_song_at12
    sta z:CardPsgWork
    sta z:CardPsgWorkHi
    cly
    clx
psg_main_start_song_at3:
    lsr z:CardPsgWork
    bcc psg_main_start_song_at10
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
    bcc psg_main_start_song_at8
    sta a:CardPsgMainNoise-4,x
psg_main_start_song_at8:
    sta a:CardPsgMainWave,x
    bbr6 CardPsgWorkHi,psg_main_start_song_at10
    lda a:CardPsgSongWave
    sta a:CardPsgMainWave,x
psg_main_start_song_at10:
    inx
    cpx #$06
    bcc psg_main_start_song_at3
    stz a:CardPsgMainFadeStep
    stz a:CardPsgMainFadeTicks
    lda #$80
    tsb a:CardPsgSong
    lda a:CardPsgStatus
    and #$70
    ora a:CardPsgDivider
    sta a:CardPsgStatus
    rts
