; @card 02:C000 psg_on
; WHAT IT DOES: Turns the sound driver on: stops it first if it was running, then sets its mode from _AL's bit 0 (1 stepped by
; the vertical sync, 0 by the timer) and starts the timer for the timer's mode. The driver stays marked stopped until psg_play.
; HOW: psg_off when bit 7 of CardPsgState is clear; CardPsgState $80 or bit 0 of _AL; TimerControl 1 when that bit is 0.
; WAITS: no.
; Entry: _AL the mode. Exit: A 1, N and Z from it; X, Y, C and V as psg_off left them when it ran, else the caller's.
psg_on:
    lda z:CardPsgState
    bmi psg_on_at0
    jsr psg_off
psg_on_at0:
    lda z:CardAl
    and #$01
    ora #$80
    sta z:CardPsgState
    and #$01
    bne psg_on_at1
    lda #$01
    sta a:TimerControl
psg_on_at1:
    rts
; @card 02:C019 psg_off
; WHAT IT DOES: Turns the sound driver off: every channel stopped and keyed off (psg_astop) if it was running, and the timer
; stopped in the timer's mode.
; HOW: psg_astop when bit 7 of CardPsgState is clear; TimerControl 0 when CardPsgState's bit 0 is 0.
; WAITS: no.
; Entry: nothing. Exit: A CardPsgState's bit 0, N and Z from it; X, Y and C as psg_astop left them when it ran, else the
; caller's; V the caller's.
psg_off:
    lda z:CardPsgState
    bmi psg_off_at0
    jsr psg_astop
psg_off_at0:
    lda z:CardPsgState
    and #$01
    bne psg_off_at1
    stz a:TimerControl
psg_off_at1:
    rts

; @card 02:C043 psg_init
; WHAT IT DOES: Sets the sound driver up for a mode (0 the main track only, 1 the sub track only, 2 both; 6 and up taken as 2):
; every channel given the first built-in waveform and keyed off, the PSG's main balance full and its LFO off, the driver's
; settings and the tracks the mode has cleared, the waveform stub copied to CardPsgWaveStub, the driver marked stopped with no
; song, both tracks idle, and the mode's divider and tempo set.
; HOW: Bank 2 mapped at MPR6 while it runs. For channel 5 down to 0: CardPsgSelect and PsgSelect, PsgControl $40 then 0, and a
; TIN of 32 bytes from PsgWaves. PsgMainBalance $FF, PsgLfoFreq 1, PsgLfoControl 0. A TAI of zeros (the stub's source word) over
; the $1E bytes from CardPsgSongList, a TII of the 8-byte stub, CardPsgMode, a TAI over CardPsgMain unless the mode is 1 and
; over CardPsgSub unless it is 0. CardPsgPtr, CardPsgWork and CardSoundBusy zero; CardPsgState's bit 7 set; CardPsgSong $80;
; CardPsgStatus $C0; CardPsgDivider from PsgModeDividers; psg_tempo with PsgModeTempos's number.
; WAITS: no.
; Entry: A the mode. Exit: A the MPR6 bank it found, N and Z from it; X and C as psg_tempo left them; Y the mode; V the caller's.
psg_init:
    cmp #$06
    bcc psg_init_at0
    lda #$02
psg_init_at0:
    tay
    tma #$40
    pha
    lda #$02
    tam #$40
    lda #$40
    ldx #$05
psg_init_at1:
    stx a:CardPsgSelect
    stx a:PsgSelect
    sta a:PsgControl
    stz a:PsgControl
    tin PsgWaves,PsgWave,$0020
    dex
    bpl psg_init_at1
    lda #$FF
    sta a:PsgMainBalance
    lda #$01
    sta a:PsgLfoFreq
    stz a:PsgLfoControl
    tai PsgWaveStubCode+1,CardPsgSongList,$001E
    tii PsgWaveStubCode,CardPsgWaveStub,$0008
    sty a:CardPsgMode
    cpy #$01
    beq psg_init_at2
    tai PsgWaveStubCode+1,CardPsgMainTrackLo,$019D
    bcc psg_init_at3
psg_init_at2:
    tai PsgWaveStubCode+1,CardPsgSubTrackLo,$018B
psg_init_at3:
    stz z:CardPsgPtr
    stz z:CardPsgPtrHi
    stz z:CardPsgWork
    stz z:CardPsgWorkHi
    stz z:CardSoundBusy
    lda z:CardPsgState
    ora #$80
    sta z:CardPsgState
    lda #$80
    sta a:CardPsgSong
    lda #$C0
    sta a:CardPsgStatus
    lda a:PsgModeDividers,y
    sta a:CardPsgDivider
    lda a:PsgModeTempos,y
    jsr psg_tempo
    pla
    tam #$40
    rts

; @card 02:C0DB psg_bank
; WHAT IT DOES: Gives the driver the two banks its program's tracks and tables lie in: mapped at MPR4 and MPR5 while it steps.
; HOW: _AL to CardPsgBanks, _AH to the next byte.
; WAITS: no.
; Entry: _AL, _AH the banks. Exit: A _AH, N and Z from it.
psg_bank:
    lda z:CardAl
    sta a:CardPsgBanks
    lda z:CardAh
    sta a:CardPsgBanks+1
    rts
; @card 02:C0E6 psg_track
; WHAT IT DOES: Gives the driver its list of song headers.
; HOW: _AL and _AH to CardPsgSongList.
; WAITS: no.
; Entry: _AX the list. Exit: A _AH, N and Z from it.
psg_track:
    lda z:CardAl
    sta a:CardPsgSongList
    lda z:CardAh
    sta a:CardPsgSongListHi
    rts
; @card 02:C0F1 psg_wave
; WHAT IT DOES: Gives the driver the program's waveforms, numbered from $2D.
; HOW: _AL and _AH to CardPsgWaveTable.
; WAITS: no.
; Entry: _AX the table. Exit: A _AH, N and Z from it.
psg_wave:
    lda z:CardAl
    sta a:CardPsgWaveTable
    lda z:CardAh
    sta a:CardPsgWaveTableHi
    rts
; @card 02:C0FC psg_env
; WHAT IT DOES: Gives the driver the program's volume envelopes, numbered from $10.
; HOW: _AL and _AH to CardPsgEnvelopeTable.
; WAITS: no.
; Entry: _AX the table. Exit: A _AH, N and Z from it.
psg_env:
    lda z:CardAl
    sta a:CardPsgEnvelopeTable
    lda z:CardAh
    sta a:CardPsgEnvelopeTableHi
    rts
; @card 02:C107 psg_fm
; WHAT IT DOES: Gives the driver the program's frequency modulation lists.
; HOW: _AL and _AH to CardPsgFmTable.
; WAITS: no.
; Entry: _AX the table. Exit: A _AH, N and Z from it.
psg_fm:
    lda z:CardAl
    sta a:CardPsgFmTable
    lda z:CardAh
    sta a:CardPsgFmTableHi
    rts
; @card 02:C112 psg_pe
; WHAT IT DOES: Gives the driver the program's pitch envelope lists.
; HOW: _AL and _AH to CardPsgPeTable.
; WAITS: no.
; Entry: _AX the table. Exit: A _AH, N and Z from it.
psg_pe:
    lda z:CardAl
    sta a:CardPsgPeTable
    lda z:CardAh
    sta a:CardPsgPeTableHi
    rts
; @card 02:C11D psg_pc
; WHAT IT DOES: Gives the driver the program's percussion sounds.
; HOW: _AL and _AH to CardPsgPcTable.
; WAITS: no.
; Entry: _AX the table. Exit: A _AH, N and Z from it.
psg_pc:
    lda z:CardAl
    sta a:CardPsgPcTable
    lda z:CardAh
    sta a:CardPsgPcTableHi
    rts
; @card 02:C128 psg_tempo
; WHAT IT DOES: Sets the tempo: the timer's reload for a tempo number, $23 and up (a smaller number is taken as $23), written to
; the timer by run_bank2_tasks at its next tick.
; HOW: Bank 2 mapped at MPR6 while it reads PsgTempos; the reload to CardPsgTempo with bit 7 clear.
; WAITS: no.
; Entry: A the number. Exit: A the MPR6 bank it found, N and Z from it; X the number used; C 1 unless the number was below $23;
; Y and V the caller's.
psg_tempo:
    tax
    tma #$40
    pha
    lda #$02
    tam #$40
    txa
    cmp #$23
    bcs psg_tempo_at0
    lda #$23
psg_tempo_at0:
    tax
    lda a:PsgTempos-$23,x
    sta a:CardPsgTempo
    pla
    tam #$40
    rts
; @card 02:C142 psg_play
; WHAT IT DOES: Plays a song: the track its header names starts it at the driver's next step. The driver is marked running.
; HOW: A to CardPsgSong, _AH (the waveform the header's bit 6 asks for) to CardPsgSongWave, CardPsgState's bit 7 cleared.
; WAITS: no.
; Entry: A the song, _AH the waveform. Exit: A the new CardPsgState, N and Z from it.
psg_play:
    sta a:CardPsgSong
    lda z:CardAh
    sta a:CardPsgSongWave
    lda z:CardPsgState
    and #$7F
    sta z:CardPsgState
    rts
; @card 02:C151 psg_mstat
; WHAT IT DOES: Says which of the main track's channels are playing: bit n set for channel n; $80 when the mode has no main track.
; Also the tail of psg_main_step, whose answer run_bank2_tasks reads.
; HOW: CardPsgMode 1: A $80. Else for channel 5 down to 0, a carry of CardPsgMainState not zero rolled into A.
; WAITS: no.
; Entry: nothing. Exit: mode 1: A $80, X 1, Z and C 1. Else A the mask, X $FF, N 1 and Z 0 from it, Y channel 0's state, C 0.
; V the caller's.
psg_mstat:
    lda #$80
    ldx a:CardPsgMode
    cpx #$01
    beq psg_mstat_at3
    ldx #$05
    cla
psg_mstat_at0:
    ldy a:CardPsgMainState,x
    bne psg_mstat_at1
    clc
    rol a
    bra psg_mstat_at2
psg_mstat_at1:
    sec
    rol a
psg_mstat_at2:
    dex
    bpl psg_mstat_at0
psg_mstat_at3:
    rts
; @card 02:C16C psg_sstat
; WHAT IT DOES: Says which of the sub track's channels are playing: bit n set for channel n; $80 when the mode has no sub track.
; Also the tail of psg_sub_step, whose answer run_bank2_tasks reads.
; HOW: CardPsgMode 0: A $80. Else for channel 5 down to 0, a carry of CardPsgSubState not zero rolled into A.
; WAITS: no.
; Entry: nothing. Exit: mode 0: A $80, X 0, Z 1, N 0, C the caller's. Else A the mask, X $FF, N 1 and Z 0 from it, Y channel 0's
; state, C 0. V the caller's.
psg_sstat:
    lda #$80
    ldx a:CardPsgMode
    beq psg_sstat_at3
    ldx #$05
    cla
psg_sstat_at0:
    ldy a:CardPsgSubState,x
    bne psg_sstat_at1
    clc
    rol a
    bra psg_sstat_at2
psg_sstat_at1:
    sec
    rol a
psg_sstat_at2:
    dex
    bpl psg_sstat_at0
psg_sstat_at3:
    rts
; @card 02:C185 psg_mstop
; WHAT IT DOES: Stops main track channels: bit n of A for channel n, or bit 7 for every channel and the whole track. Each
; playing channel asked for is freed (not with bit 7: the whole track is made idle instead) and keyed off, unless the sub track
; plays over it there.
; HOW: Nothing in mode 1. Bit 7: CardPsgStatus's bit 7 (the main track idle) set. For channel 0 to 5 with CardPsgMainState not
; zero: without bit 7, the mask's low bit (shifted out each channel) picks it, and its state is zeroed; then, unless CardPsgMode
; is not 0 and CardPsgSubState is 1, CardPsgSelect and PsgSelect made the channel and PsgControl zero.
; WAITS: no.
; Entry: A the mask. Exit: mode 1: A the mask, X 1, Z and C 1. Else A and Y the mask shifted six times (bit 7 kept), X 6, N 0,
; Z, C and V 1.
psg_mstop:
    ldx a:CardPsgMode
    cpx #$01
    beq psg_mstop_at6
    tay
    bpl psg_mstop_at0
    lda a:CardPsgStatus
    ora #$80
    sta a:CardPsgStatus
psg_mstop_at0:
    clx
psg_mstop_at1:
    lda a:CardPsgMainState,x
    beq psg_mstop_at4
    tya
    bmi psg_mstop_at2
    lsr a
    bcc psg_mstop_at4
    stz a:CardPsgMainState,x
psg_mstop_at2:
    lda a:CardPsgMode
    beq psg_mstop_at3
    lda a:CardPsgSubState,x
    cmp #$01
    beq psg_mstop_at4
psg_mstop_at3:
    stx a:CardPsgSelect
    stx a:PsgSelect
    stz a:PsgControl
psg_mstop_at4:
    tya
    lsr a
    bit #$40
    beq psg_mstop_at5
    ora #$80
psg_mstop_at5:
    tay
    inx
    cpx #$06
    bcc psg_mstop_at1
psg_mstop_at6:
    rts
; @card 02:C1CA psg_sstop
; WHAT IT DOES: Stops sub track channels: bit n of A for channel n, or bit 7 for every channel and the whole track. Each playing
; channel asked for is freed (with bit 7: marked paused, $FF, and the whole track made idle) and keyed off; where the main track
; plays under it, the main track's waveform is written again, and unless the main track is idle the channel is left to it.
; HOW: Nothing in mode 0. Bit 7: CardPsgStatus's bit 6 (the sub track idle) set. For channel 0 to 5 with CardPsgSubState not
; zero: with bit 7 its state $FF; else the mask's low bit (shifted out each channel) picks it, and its state is zeroed. Then,
; unless CardPsgMode is 1 or CardPsgMainState is 0, bit 7 of CardPsgMainWave cleared, and the channel kept for the main track
; when CardPsgStatus's bit 7 is clear; otherwise CardPsgSelect and PsgSelect made the channel and PsgControl zero.
; WAITS: no.
; Entry: A the mask. Exit: mode 0: A the mask, X 0, Z 1, N 0, C the caller's. Else A and Y the mask shifted six times (bit 7
; kept), X 6, N 0, Z, C and V 1.
psg_sstop:
    ldx a:CardPsgMode
    beq psg_sstop_at7
    tay
    bpl psg_sstop_at0
    lda a:CardPsgStatus
    ora #$40
    sta a:CardPsgStatus
psg_sstop_at0:
    clx
psg_sstop_at1:
    lda a:CardPsgSubState,x
    beq psg_sstop_at5
    tya
    bpl psg_sstop_at2
    lda #$FF
    sta a:CardPsgSubState,x
    bra psg_sstop_at3
psg_sstop_at2:
    lsr a
    bcc psg_sstop_at5
    stz a:CardPsgSubState,x
psg_sstop_at3:
    lda a:CardPsgMode
    cmp #$01
    beq psg_sstop_at4
    lda a:CardPsgMainState,x
    beq psg_sstop_at4
    lda a:CardPsgMainWave,x
    and #$7F
    sta a:CardPsgMainWave,x
    lda a:CardPsgStatus
    bpl psg_sstop_at5
psg_sstop_at4:
    stx a:CardPsgSelect
    stx a:PsgSelect
    stz a:PsgControl
psg_sstop_at5:
    tya
    lsr a
    bit #$40
    beq psg_sstop_at6
    ora #$80
psg_sstop_at6:
    tay
    inx
    cpx #$06
    bcc psg_sstop_at1
psg_sstop_at7:
    rts
; @card 02:C221 psg_astop
; WHAT IT DOES: Stops everything: the driver marked stopped, both tracks idle, every channel of the mode's tracks freed and every
; channel keyed off.
; HOW: CardPsgState's bit 7 set, CardPsgStatus $C0; for channel 5 down to 0: CardPsgMainState zero unless CardPsgMode is 1,
; CardPsgSubState zero unless it is 0; CardPsgSelect and PsgSelect the channel, PsgControl zero.
; WAITS: no.
; Entry: nothing. Exit: A $C0, X $FF, N 1 and Z 0, Y the mode, C 1 unless the mode is 0. V the caller's.
psg_astop:
    lda z:CardPsgState
    ora #$80
    sta z:CardPsgState
    lda #$C0
    sta a:CardPsgStatus
    ldy a:CardPsgMode
    ldx #$05
psg_astop_at0:
    cpy #$01
    beq psg_astop_at1
    stz a:CardPsgMainState,x
    bcc psg_astop_at2
psg_astop_at1:
    stz a:CardPsgSubState,x
psg_astop_at2:
    stx a:CardPsgSelect
    stx a:PsgSelect
    stz a:PsgControl
    dex
    bpl psg_astop_at0
    rts
; @card 02:C24A psg_mvoff
; WHAT IT DOES: Pauses main track channels: bit n of A for channel n. Each playing channel asked for is marked paused ($FF) and
; keyed off, unless the sub track plays over it there.
; HOW: Nothing in mode 1. For channel 0 to 5, the mask shifted right each time: a carry and CardPsgMainState not zero make its
; state $FF; then unless CardPsgMode is not 0 and CardPsgSubState is 1, CardPsgSelect and PsgSelect the channel and PsgControl
; zero.
; WAITS: no.
; Entry: A the mask. Exit: mode 1: A the mask, X 1, Z and C 1. Else A the mask shifted six times, X 6, N 0, Z and C 1, Y the last
; byte it loaded (the caller's if none). V the caller's.
psg_mvoff:
    ldx a:CardPsgMode
    cpx #$01
    beq psg_mvoff_at3
    clx
psg_mvoff_at0:
    lsr a
    bcc psg_mvoff_at2
    ldy a:CardPsgMainState,x
    beq psg_mvoff_at2
    ldy #$FF
    say
    sta a:CardPsgMainState,x
    say
    ldy a:CardPsgMode
    beq psg_mvoff_at1
    ldy a:CardPsgSubState,x
    cpy #$01
    beq psg_mvoff_at2
psg_mvoff_at1:
    stx a:CardPsgSelect
    stx a:PsgSelect
    stz a:PsgControl
psg_mvoff_at2:
    inx
    cpx #$06
    bcc psg_mvoff_at0
psg_mvoff_at3:
    rts
; @card 02:C27C psg_cont
; WHAT IT DOES: Lets paused tracks play on: with A 0 the main track, 1 the sub track, 2 and up both (as the mode has them). Each
; of the track's channels that is not free is set playing, the sub track's waveforms written again, the track made not idle,
; and the driver marked running.
; HOW: Unless CardPsgMode or A is 1: CardPsgMainState not zero made 1, channel 5 down to 0, and CardPsgStatus's bit 7 cleared.
; Unless CardPsgMode or A is 0: CardPsgSubState not zero made 1 with bit 7 of CardPsgSubWave cleared, and CardPsgStatus's bit 6
; cleared. Then CardPsgState's bit 7 cleared.
; WAITS: no.
; Entry: A which tracks. Exit: A the new CardPsgState, N and Z from it; Y the A given; X $FF when a track's channels were set, else
; the caller's; C from the last compare made (CardPsgMode with 1, else A with 1); V the caller's.
psg_cont:
    tay
    lda a:CardPsgMode
    cmp #$01
    beq psg_cont_at2
    cpy #$01
    beq psg_cont_at2
    ldx #$05
psg_cont_at0:
    lda a:CardPsgMainState,x
    beq psg_cont_at1
    lda #$01
    sta a:CardPsgMainState,x
psg_cont_at1:
    dex
    bpl psg_cont_at0
    lda a:CardPsgStatus
    and #$7F
    sta a:CardPsgStatus
psg_cont_at2:
    lda a:CardPsgMode
    beq psg_cont_at5
    tya
    beq psg_cont_at5
    ldx #$05
psg_cont_at3:
    lda a:CardPsgSubState,x
    beq psg_cont_at4
    lda #$01
    sta a:CardPsgSubState,x
    lda a:CardPsgSubWave,x
    and #$7F
    sta a:CardPsgSubWave,x
psg_cont_at4:
    dex
    bpl psg_cont_at3
    lda a:CardPsgStatus
    and #$BF
    sta a:CardPsgStatus
psg_cont_at5:
    lda z:CardPsgState
    and #$7F
    sta z:CardPsgState
    rts
; @card 02:C2CD psg_fdout
; WHAT IT DOES: Fades the main track out: A's size, its low seven bits not zero, is the fade's step (a negative A is taken by its
; size), and the fade starts from nothing. A of 0 or $80 leaves the fade as it is.
; HOW: Nothing in mode 1. BIT #$7F; CardPsgMainFadePhase and FadeTicks zero; the step to CardPsgMainFadeStep.
; WAITS: no.
; Entry: A the step. Exit: mode 1: A the step, X 1, Z and C 1. Low bits 0: A the step, X the mode, N 0, Z 1, V 1, C 1 unless the
; mode is 0. Else A the step stored, N and Z from it, X the mode, C and V 1.
psg_fdout:
    ldx a:CardPsgMode
    cpx #$01
    beq psg_fdout_at1
    bit #$7F
    beq psg_fdout_at1
    stz a:CardPsgMainFadePhase
    stz a:CardPsgMainFadeTicks
    cmp #$00
    bpl psg_fdout_at0
    eor #$FF
    inc a
psg_fdout_at0:
    sta a:CardPsgMainFadeStep
psg_fdout_at1:
    rts
; @card 02:C2E9 psg_dcnt
; WHAT IT DOES: Sets the main track's divider: it steps once in this many ticks plus one, 0 to 7.
; HOW: A's low three bits to CardPsgDivider.
; WAITS: no.
; Entry: A the divider. Exit: A its low three bits, N and Z from it.
psg_dcnt:
    and #$07
    sta a:CardPsgDivider
    rts


; @card 00:FE0C psg_bios
; WHAT IT DOES: The PSG BIOS's one entry: runs the function _DH names (0 psg_on to 20 psg_dcnt) with A the caller's _AL; a
; number of 21 or more runs nothing.
; HOW: X and Y pushed, MPR6 kept on the stack and set to bank 2; below 21 the number doubled indexes PsgBiosEntries, through a
; JMP (table,X) that is called with a JSR; the function's A carried through Y while MPR6 is pulled back; Y and X pulled.
; WAITS: no.
; Entry: _DH the function, _AL its A; X, Y (kept). Exit: A as the function left it, or _AL when it did not set it; for a number
; of 21 or more A the number. X and Y the caller's, N and Z from X. C and V as the function left them: C 0 when it did not set
; it, 1 for a number of 21 or more; V the caller's when not set.
psg_bios:
    phx
    phy
    tma #$40
    pha
    lda #$02
    tam #$40
    lda z:CardDh
    cmp #$15
    bcs psg_bios_at0
    asl a
    tax
    lda z:CardAl
    jsr psg_bios_call
psg_bios_at0:
    tay
    pla
    tam #$40
    tya
    ply
    plx
    rts
psg_bios_call:
    jmp (PsgBiosEntries,x)
