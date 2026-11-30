/* Generated from cards/super-3.0-j/config/symbols.csv by cards/tools/ramnames.py. */
#ifndef CARD_RAM_H
#define CARD_RAM_H

#define CardVdcReg 0x20F7 /* the VDC register last selected */
#define CardAl 0x20F8 /* BIOS argument _AL */
#define CardBl 0x20FA /* BIOS argument _BL */
#define CardBh 0x20FB /* BIOS argument _BH */
#define CardCl 0x20FC /* BIOS argument _CL */
#define CardCh 0x20FD /* BIOS argument _CH */
#define CardDl 0x20FE /* BIOS argument _DL */
#define CardIrqVectors 0x2200 /* interrupt handlers: a word each */
#define CardVdcMwr 0x2242 /* the copy of the VDC's memory width register */
#define CardCdCommand 0x224C /* the CD command being built */
#define CardCdResult 0x2256 /* what the drive last answered */
#define CardSavedArgs 0x2260 /* _AX to _DX kept across a command */
#define CardVramPending 0x2272 /* set when _BX was written to the VDC's data port */
#define CardCdBaseIndex 0x2273 /* which disc base a request adds */
#define CardCdBases 0x2274 /* disc addresses added to a request: three bytes each */
#define CardSubcodeByte 0x227E /* the subcode byte last read */
#define CardSoftResetLo 0x2284 /* the soft reset's handler */
#define CardSoftResetHi 0x2285 /* the soft reset's handler */
#define CardAdpcmStep 0x229D /* the sectors ad_cplay moves at a time */
#define CardAdpcmSectorsLeft 0x229E /* the sectors ad_cplay has still to play: three bytes low first */
#define CardAdpcmActive 0x22A5 /* ADPCM play state */
#define CardSavedMpr6 0x22BB /* MPR6 while the math bank is mapped */
#define VdcAddress 0x0000 /* the VDC's address port */
#define VdcDataLo 0x0002 /* the VDC's data port */
#define VdcDataHi 0x0003 /* the VDC's data port */
#define CdBusStatus 0x1800 /* the CD bus's phase and handshake bits */
#define CdData 0x1801 /* the CD bus's data port */
#define CardAh 0x20F9 /* BIOS argument _AH */
#define CdIrqControl 0x1802 /* the CD unit's interrupt enables and the bus acknowledge */
#define CdDataAuto 0x1808 /* the CD data port with its handshake done for each read */
#define CardCdNotReady 0x2247 /* set when the drive's sense code said not ready */
#define CardDiscFirstTrack 0x226A /* the first and last tracks from the table of contents */
#define CardDiscLength 0x226C /* the disc's length from the table of contents */
#define CardDh 0x20FF /* BIOS argument _DH */
#define CardDiscEnd 0x226F /* the disc's end as a play takes it: minutes then seconds then frames */
#define CardCdPlayMode 0x229C /* the mode of the last play */
#define CardCdSectors 0x2280 /* the sectors a read asks for */
#define CardCdWhole 0x2281 /* 1 when a byte count is a whole number of sectors */
#define CardSavedMprBank 0x2268 /* the bank a mapped read replaced */
#define CardMprStub 0x228E /* a stub built in RAM: TMA or TAM with a mask */
#define CardMprStubMask 0x228F /* the stub's MPR mask */
#define CardMprStubReturn 0x2290 /* the stub's return */
#define AdpcmAddressLo 0x1808 /* the ADPCM unit's address: the same port as CdDataAuto */
#define AdpcmAddressHi 0x1809 /* the ADPCM unit's address */
#define CardVdcCrLo 0x20F3 /* the copy of the VDC's control register */
#define CardCopyLo 0x20EE /* the second pointer the card keeps for itself */
#define CardCopyHi 0x20EF /* the second pointer the card keeps for itself */
#define CardFileLo 0x20F0 /* the backup file the card is at */
#define CardFileHi 0x20F1 /* the backup file the card is at */
#define CardByteCount 0x22B3 /* bytes left of a backup copy or sum */
#define CardByteCountHi 0x22B4 /* the high byte of the count of bytes left of a backup copy or sum */
#define CardPointerLo 0x20EC /* a pointer the card keeps for itself */
#define CardPointerHi 0x20ED /* a pointer the card keeps for itself */
#define BackupUnlock 0x1807 /* opens the backup memory: the same port as CdSubcode */
#define CardSavedMprs 0x22B5 /* the eight MPRs while backup memory is open */
#define BackupHeader 0x8000 /* the backup memory's header */
#define BackupEnd 0x8004 /* where the backup memory ends */
#define BackupEndHi 0x8005 /* the high byte of where the backup memory ends */
#define BackupNextFree 0x8006 /* where its next free byte is */
#define BackupNextFreeHi 0x8007 /* the high byte of where its next free byte is */
#define BackupFirstFile 0x8010 /* its first file */
#define BackupFirstFileHi 0x8011 /* the high byte of its first file's place */
#define BackupSignature 0xF8A9 /* HUBM: what a formatted header starts with */
#define BackupFormatPassword 0xF8AD /* what bm_format must be handed */
#define AdpcmData 0x180A /* the ADPCM unit's data port */
#define AdpcmDma 0x180B /* the ADPCM unit's transfer from the CD */
#define CardCdSenseKey 0x227D /* the sense data's key byte */
#define CardCdFailedCommand 0x2291 /* the command that last failed */
#define CardFrameTick 0x2241 /* counted by the card's frame interrupt */
#define CardCdNoWait 0x2248 /* set: a command returns without waiting on the drive */
#define CardRndSeed 0x2249 /* ex_rnd's three bytes of state */
#define CardBusPhase 0x227A /* the bus phase last read */
#define CardCdStatus 0x227B /* the status byte the drive last gave */
#define CardCdSense 0x227C /* the drive's sense code */
#define CardCdTimedOut 0x229B /* set: the drive did not answer a command in time */
#define CardCdBusy 0x22A4 /* set while an interrupt-driven transfer runs */
#define CdResetPort 0x1804 /* the CD unit's reset line */
#define CdIrqStatus 0x1803 /* the CD unit's interrupt status */
#define CdPcmLatch 0x1805 /* CD audio sample latch and low byte */
#define CdPcmHigh 0x1806 /* CD audio sample high byte */
#define CdSubcode 0x1807 /* subcode byte */
#define AdpcmStatus 0x180C /* ADPCM status */
#define AdpcmControl 0x180D /* ADPCM control */
#define CdFade 0x180F /* CD and ADPCM volume fade */
#define SuperRamSigA 0x18C1 /* signature of the Super System Card's RAM */
#define SuperRamSigB 0x18C2 /* signature of the Super System Card's RAM */
#define SuperRamBank 0x18C3 /* the Super System Card RAM's bank */
#define ArcadeRamSigA 0x18C5 /* signature of the extra RAM read first */
#define ArcadeRamSigB 0x18C6 /* signature of the extra RAM read first */
#define ArcadeRamBank 0x18C7 /* that RAM's bank */
#define CardVersionByte 0xFFF4 /* the byte of the card ex_memopen returns */
#define VceControl 0x0400 /* the VCE's control register: dot clock and colour burst */
#define CardScreenMode 0x2244 /* the mode ex_scrmod was given: bit 0 wide and bit 2 the dot clock */
#define CardScreenColumns 0x2245 /* the columns of tiles ex_scrmod was given */
#define CardScreenRows 0x2246 /* the rows of tiles ex_scrmod was given */
#define CardSatAddress 0x2214 /* where the sprite table is in VRAM */
#define CardSatAddressHi 0x2215 /* where the sprite table is in VRAM: high byte */
#define CardSatFlag 0x2216 /* the sprites ex_sprput has put: 0 to 64; cleared by ex_satclr */
#define CardSprite 0x2217 /* the sprite ex_sprput puts next: its four words in eight bytes */
#define CardVersionMajor 0xFEC2 /* the card's version: 3 */
#define CardVersionMinor 0xFEC3 /* the card's version after the point: 0 */
#define AdpcmRate 0x180E /* the ADPCM unit's playback rate */
#define CardAdpcmLength 0x22A6 /* the length ad_play last latched */
#define CardAdpcmAddress 0x22A8 /* the address ad_play last latched */
#define CardAdpcmRate 0x22AA /* the rate ad_play last set */
#define CardVdcCrHi 0x20F4 /* the copy of the VDC's control register's high byte */
#define CardIrqFlags 0x20F5 /* bit 1 set: ex_vsync returns without waiting */
#define CardVdcDcr 0x2243 /* the copy of the VDC's DMA control register */
#define CardBootRamBank 0xFFF5 /* the first of the five CD RAM banks the boot maps at $4000: $80 */
#define CardSoundBusy 0x20E6 /* set while the timer interrupt runs the sound tasks ($E6B3): a timer interrupt that finds it set returns at once */
#define CardPsgState 0x20E7 /* the sound driver's state: bit 7 set stopped (boot, soft reset, psg_off, psg_init); bit 0 psg_on's mode, 1 stepped by the vertical sync, 0 by the timer */
#define Mpr4Window 0x8000 /* what MPR4 maps at $8000; also the backup memory when it is open */
#define CardFontSavedMprs 0x22B8 /* the two MPRs ex_getfnt replaced: MPR3-4 at $22B8 or MPR5-6 at $22BA */
#define CardFontShift 0x22BD /* the bits of a 12-dot glyph's row being shifted into place */
#define FontRowStarts 0xF27E /* the index of each JIS row's first glyph in the font: a word each */
#define CardColorCommand 0x221F /* set for ex_colorcmd: bit 0 reads the palettes back; cleared once done */
#define CardColorBackground 0x2220 /* the background colours' address and their count in 16-colour sets */
#define CardColorSprites 0x2223 /* the sprite colours' address and their count in 16-colour sets */
#define CardBlockStub 0x2286 /* a block move ex_colorcmd writes in RAM and calls: opcode then source then destination then length then RTS */
#define VceAddressLo 0x0402 /* the VCE's colour address */
#define VceAddressHi 0x0403 /* the VCE's colour address */
#define VceDataLo 0x0404 /* the VCE's colour data port */
#define VceDataHi 0x0405 /* the VCE's colour data port */
#define ColorReadStub 0xE5D7 /* the first three bytes of the stub that reads the palettes: TAI from the colour data port */
#define CardAdpcmNextSector 0x22A1 /* the next sector ad_cplay reads: three bytes high first */
#define CardAdTransSent 0x22C1 /* the command bytes ad_trans_step has sent */
#define CardAdTransStep 0x22C2 /* ad_trans_step's state: 0 none; 1 select; 2 command; 3 start the transfer; 4 status */
#define CardAdTransAddress 0x22C3 /* the ADPCM address ad_trans_step's transfer writes to: low first */
#define CardPadPressed 0x222D /* the buttons each of the five pads has newly pressed, as ex_joysns finds them (five bytes): bit 2 select, bit 3 run */
#define SuperRamKey 0x18C0 /* written $AA then $55 at boot when the Super System Card's RAM is found; its effect is not traced */
#define CardPadPort 0x1000 /* the joypad port: the pad's buttons by the scan phase */
#define CardPadAsked 0x2227 /* the mask of the pads asked for */
#define CardPadNow 0x2228 /* the current buttons of the five pads */
#define CardPadBefore 0x2232 /* the buttons of the five pads on the scan before: five bytes */
#define CardAdpcmLengthHi 0x22A7 /* the high byte of the length ad_play last latched */
#define CardAdpcmAddressHi 0x22A9 /* the high byte of the address ad_play last latched */
#define CardPadBitTable 0xE504 /* the bit of each of the five pads: 01 02 04 08 10 */
#define PsgSelect 0x0800 /* the PSG's channel select: the channel ports 2 to 7 reach */
#define PsgMainBalance 0x0801 /* the PSG's main balance: left in the high nibble, right in the low, for every channel */
#define PsgFreqLo 0x0802 /* the selected channel's frequency: its low eight bits */
#define PsgFreqHi 0x0803 /* the selected channel's frequency: its high four bits */
#define PsgControl 0x0804 /* the selected channel's control: bit 7 on, bit 6 direct data (both set: the waveform's index reset), the volume in bits 0-4 */
#define PsgBalance 0x0805 /* the selected channel's balance: left in the high nibble, right in the low */
#define PsgWave 0x0806 /* the selected channel's waveform: 32 samples of five bits, written in turn */
#define PsgNoise 0x0807 /* channels 4 and 5: bit 7 noise on, the noise's frequency in bits 0-4 */
#define PsgLfoFreq 0x0808 /* the PSG's low frequency oscillator: its frequency */
#define PsgLfoControl 0x0809 /* the PSG's low frequency oscillator: its control */
#define TimerCounter 0x0C00 /* the timer's reload value */
#define TimerControl 0x0C01 /* bit 0 runs the timer */
#define IrqDisable 0x1402 /* the interrupt controller's disable bits: bit 0 IRQ2, bit 1 IRQ1, bit 2 the timer */
#define IrqStatus 0x1403 /* the interrupt controller's status; a write acknowledges the timer */
#define ZeroPage 0x2000 /* the zero page, as an address: for a block move, or a zero page byte as ZeroPage plus its name */
#define CardRamStart 0x2200 /* the first byte of the card's RAM: the boot clears from here to $3FFF */
#define BootProgramEntry 0x2B26 /* where the boot sectors' program starts, read to $2800: check_boot_disc calls it */
#define CardCdIrqOwed 0x20F2 /* the CD unit's interrupts raised and not yet answered: bits 2 to 6, as CdIrqStatus gives them */
#define CardVdcStatus 0x20F6 /* the VDC's status as card_irq1 read it (Hudson's vdc_sr) */
#define CardPsgPtr 0x20E8 /* the sound driver's pointer: a track, a list or a waveform being read */
#define CardPsgPtrHi 0x20E9 /* the sound driver's pointer: high byte */
#define CardPsgWork 0x20EA /* the sound driver's second pointer, and its signed amount for a frequency */
#define CardPsgWorkHi 0x20EB /* the sound driver's second pointer and amount: high byte */
#define CardScrollX 0x220C /* the background's X scroll written at the vertical blank (Hudson's bgx1) */
#define CardScrollXHi 0x220D /* the X scroll's high byte */
#define CardRasterScrollX 0x220E /* the X scroll written at the raster interrupt (Hudson's bgx2) */
#define CardRasterScrollXHi 0x220F /* the raster X scroll's high byte */
#define CardScrollY 0x2210 /* the background's Y scroll written at the vertical blank (Hudson's bgy1) */
#define CardScrollYHi 0x2211 /* the Y scroll's high byte */
#define CardRasterScrollY 0x2212 /* the Y scroll written at the raster interrupt (Hudson's bgy2) */
#define CardRasterScrollYHi 0x2213 /* the raster Y scroll's high byte */
#define CardUnusedByte 0x2226 /* cleared by init_card_hardware; no code of the card reads or writes it otherwise */
#define CardDataTrack 0x2269 /* the number of the data track check_boot_disc boots from */
#define CardPsgSongList 0x22D0 /* psg_track: where the song headers' list is */
#define CardPsgSongListHi 0x22D1 /* psg_track's list: high byte */
#define CardPsgWaveTable 0x22D2 /* psg_wave: the program's waveforms, 32 bytes each, numbered from $2D */
#define CardPsgWaveTableHi 0x22D3 /* psg_wave's table: high byte */
#define CardPsgTempo 0x22D4 /* psg_tempo: the timer's reload from the table at $D7A1; bit 7 set once run_bank2_tasks has written it */
#define CardPsgEnvelopeTable 0x22D5 /* psg_env: the program's volume envelopes, numbered from $10 */
#define CardPsgEnvelopeTableHi 0x22D6 /* psg_env's table: high byte */
#define CardPsgFmTable 0x22D7 /* psg_fm: the frequency modulation lists */
#define CardPsgFmTableHi 0x22D8 /* psg_fm's table: high byte */
#define CardPsgPeTable 0x22D9 /* psg_pe: the pitch envelope lists */
#define CardPsgPeTableHi 0x22DA /* psg_pe's table: high byte */
#define CardPsgPcTable 0x22DB /* psg_pc: the percussion sounds */
#define CardPsgPcTableHi 0x22DC /* psg_pc's table: high byte */
#define CardPsgDivider 0x22DD /* psg_dcnt: the main track steps once in this many ticks plus one */
#define CardPsgStatus 0x22DE /* bit 7 the main track idle, bit 6 the sub track idle; bits 0-3 the ticks since the main track's last step */
#define CardPsgMode 0x22DF /* psg_init's mode: 0 the main track only, 1 the sub track only, 2 both (the sub track's channels over the main's) */
#define CardPsgChannel 0x22E0 /* the channel a track's step is working on: 5 down to 0 */
#define CardPsgSong 0x22E1 /* psg_play's song; bit 7 set once a track has started it */
#define CardPsgSongWave 0x22E2 /* psg_play's _AH: the waveform a song's channels start with, where its header's bit 6 asks */
#define CardPsgBanks 0x22EB /* psg_bank: the banks run_bank2_tasks maps at MPR4 and MPR5 */
#define CardPsgSelect 0x22ED /* the PSG channel last selected: put back in PsgSelect after the sound tasks */
#define CardPsgSubTrackLo 0x248B /* the channel's place in its track, low byte: where its next command is read (the sub track) */
#define CardPsgSubTrackHi 0x2491 /* the channel's place in its track, high byte (the sub track) */
#define CardPsgSubOctave 0x2497 /* the octave, 0 to 7: commands $D1-$D7 set it, $D8 and $D9 step it; a note's frequency is read from it (the sub track) */
#define CardPsgSubNoteFreqLo 0x249D /* the note's frequency from the table at $D71A, low byte: the frequency each frame's effects start from (the sub track) */
#define CardPsgSubNoteFreqHi 0x24A3 /* the note's frequency, high byte (the sub track) */
#define CardPsgSubLengthLeft 0x24A9 /* frames left of the note: counted down each step; at 0 the next command is read (the sub track) */
#define CardPsgSubVolume 0x24AF /* the channel's volume, 0 down to $E1 (-31): command $DC sets it, $DF adds to it, the volume slide moves it; added to the envelope's level (the sub track) */
#define CardPsgSubQuantize 0x24B5 /* command $DE: how many eighths of a note are held before the release, as 8 less the count (the sub track) */
#define CardPsgSubGateLeft 0x24BB /* frames left before the note's release: set from the length and the quantize, counted down by the envelope (the sub track) */
#define CardPsgSubLoopLo 0x24C1 /* the place command $E1 goes back to, low byte: the track's start, or where $E2 marked (the sub track) */
#define CardPsgSubLoopHi 0x24C7 /* the place command $E1 goes back to, high byte (the sub track) */
#define CardPsgSubTranspose 0x24CD /* semitones added to each note, doubled: commands $F2, $F3 and $F4 (the sub track) */
#define CardPsgSubLengthUnit 0x24D3 /* command $D0's multiplier for each note's length (the sub track) */
#define CardPsgSubEnvelopeLo 0x24D9 /* the volume envelope's list, low byte: command $E6 picks it, built in or from the table psg_env gave (the sub track) */
#define CardPsgSubEnvelopeHi 0x24DF /* the volume envelope's list, high byte (the sub track) */
#define CardPsgSubEnvelopeAt 0x24E5 /* the offset in the envelope's list of its next segment (the sub track) */
#define CardPsgSubLevelLo 0x24EB /* the envelope's level, fraction (the sub track) */
#define CardPsgSubLevelHi 0x24F1 /* the envelope's level, 0 to $7C (the sub track) */
#define CardPsgSubRateLo 0x24F7 /* the segment's rate, added to the level each frame: fraction (the sub track) */
#define CardPsgSubRateHi 0x24FD /* the segment's rate, whole part (the sub track) */
#define CardPsgSubReleaseLo 0x2503 /* the release's rate, added to the level each frame once released: fraction (the sub track) */
#define CardPsgSubReleaseHi 0x2509 /* the release's rate, whole part (the sub track) */
#define CardPsgSubSegmentLeft 0x250F /* frames left of the envelope's segment: 0 reads the next, $FF holds (the sub track) */
#define CardPsgSubFmLo 0x2515 /* the frequency modulation list, low byte: command $E7 picks it from the table psg_fm gave (the sub track) */
#define CardPsgSubFmHi 0x251B /* the frequency modulation list, high byte (the sub track) */
#define CardPsgSubFmAt 0x2521 /* the offset of the modulation list's next byte; $80 in the list sends it back to 0 (the sub track) */
#define CardPsgSubFmDelay 0x2527 /* command $E8: frames from a note's start before its modulation; 0 none (the sub track) */
#define CardPsgSubFmCount 0x252D /* the modulation's delay counted down (the sub track) */
#define CardPsgSubEffectOctave 0x2533 /* command $E9: the octave the effects' amounts are written for; each amount is shifted by it less the octave; 0 none (the sub track) */
#define CardPsgSubPeLo 0x2539 /* the pitch envelope's list, low byte: command $EA picks it from the table psg_pe gave (the sub track) */
#define CardPsgSubPeHi 0x253F /* the pitch envelope's list, high byte (the sub track) */
#define CardPsgSubPeAt 0x2545 /* the offset of the pitch envelope's next byte; $80 in the list holds its last (the sub track) */
#define CardPsgSubPeDelay 0x254B /* command $EB: frames from a note's start before its pitch envelope; 0 none (the sub track) */
#define CardPsgSubPeCount 0x2551 /* the pitch envelope's delay counted down (the sub track) */
#define CardPsgSubDetune 0x2557 /* command $EC: an amount added to every frame's frequency (the sub track) */
#define CardPsgSubVolumeSlide 0x255D /* command $F5: the volume slide's signed step (the sub track) */
#define CardPsgSubVolumeFraction 0x2563 /* the volume slide's fraction, seven bits (the sub track) */
#define CardPsgSubRightSlide 0x2569 /* command $F6: the right volume's slide, a signed step (the balance's low nibble) (the sub track) */
#define CardPsgSubRightFraction 0x256F /* the right volume slide's fraction, seven bits (the sub track) */
#define CardPsgSubLeftSlide 0x2575 /* command $F7: the left volume's slide, a signed step (the balance's high nibble) (the sub track) */
#define CardPsgSubLeftFraction 0x257B /* the left volume slide's fraction, seven bits (the sub track) */
#define CardPsgSubSweepStep 0x2581 /* command $ED: the pitch sweep's step, added to the sweep each frame; 0 none (the sub track) */
#define CardPsgSubSweepLo 0x2587 /* the sweep so far, added to the frequency each frame: low byte (the sub track) */
#define CardPsgSubSweepHi 0x258D /* the sweep so far, high byte (the sub track) */
#define CardPsgSubSweepTime 0x2593 /* command $EE: frames the sweep moves before it holds; 0 for ever (the sub track) */
#define CardPsgSubSweepCount 0x2599 /* the sweep's time counted down (the sub track) */
#define CardPsgSubDrumLo 0x259F /* a percussion channel's sound, low byte: its stream from the table psg_pc gave (the sub track) */
#define CardPsgSubDrumHi 0x25A5 /* a percussion channel's sound, high byte (the sub track) */
#define CardPsgSubStack 0x25AB /* call and loop stacks, 9 bytes a channel: commands $E3, $E4, $F0 and $F1 (the sub track) */
#define CardPsgSubKind 0x25E1 /* high nibble the channel's kind (0 tones, 1 percussion: command $F8), low nibble the depth of its call stack (the sub track) */
#define CardPsgSubFreqLo 0x25E7 /* the frequency written to the PSG, low byte: the note's with the frame's effects added (the sub track) */
#define CardPsgSubFreqHi 0x25ED /* the frequency written to the PSG, high byte (the sub track) */
#define CardPsgSubVolumeOut 0x25F3 /* the volume written to the PSG: the envelope's level over 4 plus the channel's volume (the sub track) */
#define CardPsgSubBalance 0x25F9 /* the balance written to the PSG: high nibble left, low nibble right (the sub track) */
#define CardPsgSubWave 0x25FF /* the waveform's number, built in below $2D; bit 7 set once it is in the PSG (the sub track) */
#define CardPsgSubNoise 0x2605 /* channels 4 and 5 only, read as Noise-4 plus the channel: the noise frequency, bit 7 set when the channel plays tones (the sub track) */
#define CardPsgSubState 0x2607 /* 0 free, 1 playing, 2 to stop, $FF paused (the sub track) */
#define CardPsgSubNoteState 0x260D /* 0 silent; 2 a new note; 3 tied; 1 holding; bit 7 the release (the sub track) */
#define CardPsgSubFadeStep 0x2613 /* psg_fdout's step: added to the phase each tick; 0 no fade (the sub track) */
#define CardPsgSubFadePhase 0x2614 /* the fade's phase, seven bits (the sub track) */
#define CardPsgSubFadeTicks 0x2615 /* the fade so far, taken from every volume; at $1E every channel is stopped (the sub track) */
#define CardPsgMainTrackLo 0x22EE /* the channel's place in its track, low byte: where its next command is read (the main track) */
#define CardPsgMainTrackHi 0x22F4 /* the channel's place in its track, high byte (the main track) */
#define CardPsgMainOctave 0x22FA /* the octave, 0 to 7: commands $D1-$D7 set it, $D8 and $D9 step it; a note's frequency is read from it (the main track) */
#define CardPsgMainNoteFreqLo 0x2300 /* the note's frequency from the table at $D71A, low byte: the frequency each frame's effects start from (the main track) */
#define CardPsgMainNoteFreqHi 0x2306 /* the note's frequency, high byte (the main track) */
#define CardPsgMainLengthLeft 0x230C /* frames left of the note: counted down each step; at 0 the next command is read (the main track) */
#define CardPsgMainVolume 0x2312 /* the channel's volume, 0 down to $E1 (-31): command $DC sets it, $DF adds to it, the volume slide moves it; added to the envelope's level (the main track) */
#define CardPsgMainQuantize 0x2318 /* command $DE: how many eighths of a note are held before the release, as 8 less the count (the main track) */
#define CardPsgMainGateLeft 0x231E /* frames left before the note's release: set from the length and the quantize, counted down by the envelope (the main track) */
#define CardPsgMainLoopLo 0x2324 /* the place command $E1 goes back to, low byte: the track's start, or where $E2 marked (the main track) */
#define CardPsgMainLoopHi 0x232A /* the place command $E1 goes back to, high byte (the main track) */
#define CardPsgMainTranspose 0x2330 /* semitones added to each note, doubled: commands $F2, $F3 and $F4 (the main track) */
#define CardPsgMainLengthUnit 0x2336 /* command $D0's multiplier for each note's length (the main track) */
#define CardPsgMainEnvelopeLo 0x233C /* the volume envelope's list, low byte: command $E6 picks it, built in or from the table psg_env gave (the main track) */
#define CardPsgMainEnvelopeHi 0x2342 /* the volume envelope's list, high byte (the main track) */
#define CardPsgMainEnvelopeAt 0x2348 /* the offset in the envelope's list of its next segment (the main track) */
#define CardPsgMainLevelLo 0x234E /* the envelope's level, fraction (the main track) */
#define CardPsgMainLevelHi 0x2354 /* the envelope's level, 0 to $7C (the main track) */
#define CardPsgMainRateLo 0x235A /* the segment's rate, added to the level each frame: fraction (the main track) */
#define CardPsgMainRateHi 0x2360 /* the segment's rate, whole part (the main track) */
#define CardPsgMainReleaseLo 0x2366 /* the release's rate, added to the level each frame once released: fraction (the main track) */
#define CardPsgMainReleaseHi 0x236C /* the release's rate, whole part (the main track) */
#define CardPsgMainSegmentLeft 0x2372 /* frames left of the envelope's segment: 0 reads the next, $FF holds (the main track) */
#define CardPsgMainFmLo 0x2378 /* the frequency modulation list, low byte: command $E7 picks it from the table psg_fm gave (the main track) */
#define CardPsgMainFmHi 0x237E /* the frequency modulation list, high byte (the main track) */
#define CardPsgMainFmAt 0x2384 /* the offset of the modulation list's next byte; $80 in the list sends it back to 0 (the main track) */
#define CardPsgMainFmDelay 0x238A /* command $E8: frames from a note's start before its modulation; 0 none (the main track) */
#define CardPsgMainFmCount 0x2390 /* the modulation's delay counted down (the main track) */
#define CardPsgMainEffectOctave 0x2396 /* command $E9: the octave the effects' amounts are written for; each amount is shifted by it less the octave; 0 none (the main track) */
#define CardPsgMainPeLo 0x239C /* the pitch envelope's list, low byte: command $EA picks it from the table psg_pe gave (the main track) */
#define CardPsgMainPeHi 0x23A2 /* the pitch envelope's list, high byte (the main track) */
#define CardPsgMainPeAt 0x23A8 /* the offset of the pitch envelope's next byte; $80 in the list holds its last (the main track) */
#define CardPsgMainPeDelay 0x23AE /* command $EB: frames from a note's start before its pitch envelope; 0 none (the main track) */
#define CardPsgMainPeCount 0x23B4 /* the pitch envelope's delay counted down (the main track) */
#define CardPsgMainDetune 0x23BA /* command $EC: an amount added to every frame's frequency (the main track) */
#define CardPsgMainVolumeSlide 0x23C0 /* command $F5: the volume slide's signed step (the main track) */
#define CardPsgMainVolumeFraction 0x23C6 /* the volume slide's fraction, seven bits (the main track) */
#define CardPsgMainRightSlide 0x23CC /* command $F6: the right volume's slide, a signed step (the balance's low nibble) (the main track) */
#define CardPsgMainRightFraction 0x23D2 /* the right volume slide's fraction, seven bits (the main track) */
#define CardPsgMainLeftSlide 0x23D8 /* command $F7: the left volume's slide, a signed step (the balance's high nibble) (the main track) */
#define CardPsgMainLeftFraction 0x23DE /* the left volume slide's fraction, seven bits (the main track) */
#define CardPsgMainSweepStep 0x23E4 /* command $ED: the pitch sweep's step, added to the sweep each frame; 0 none (the main track) */
#define CardPsgMainSweepLo 0x23EA /* the sweep so far, added to the frequency each frame: low byte (the main track) */
#define CardPsgMainSweepHi 0x23F0 /* the sweep so far, high byte (the main track) */
#define CardPsgMainSweepTime 0x23F6 /* command $EE: frames the sweep moves before it holds; 0 for ever (the main track) */
#define CardPsgMainSweepCount 0x23FC /* the sweep's time counted down (the main track) */
#define CardPsgMainDrumLo 0x2402 /* a percussion channel's sound, low byte: its stream from the table psg_pc gave (the main track) */
#define CardPsgMainDrumHi 0x2408 /* a percussion channel's sound, high byte (the main track) */
#define CardPsgMainStack 0x240E /* call and loop stacks, 12 bytes a channel: commands $E3, $E4, $F0 and $F1 (the main track) */
#define CardPsgMainKind 0x2456 /* high nibble the channel's kind (0 tones, 1 percussion: command $F8), low nibble the depth of its call stack (the main track) */
#define CardPsgMainFreqLo 0x245C /* the frequency written to the PSG, low byte: the note's with the frame's effects added (the main track) */
#define CardPsgMainFreqHi 0x2462 /* the frequency written to the PSG, high byte (the main track) */
#define CardPsgMainVolumeOut 0x2468 /* the volume written to the PSG: the envelope's level over 4 plus the channel's volume (the main track) */
#define CardPsgMainBalance 0x246E /* the balance written to the PSG: high nibble left, low nibble right (the main track) */
#define CardPsgMainWave 0x2474 /* the waveform's number, built in below $2D; bit 7 set once it is in the PSG (the main track) */
#define CardPsgMainNoise 0x247A /* channels 4 and 5 only, read as Noise-4 plus the channel: the noise frequency, bit 7 set when the channel plays tones (the main track) */
#define CardPsgMainState 0x247C /* 0 free, 1 playing, 2 to stop, $FF paused (the main track) */
#define CardPsgMainNoteState 0x2482 /* 0 silent; 2 a new note; 3 tied; 1 holding; bit 7 the release (the main track) */
#define CardPsgMainFadeStep 0x2488 /* psg_fdout's step: added to the phase each tick; 0 no fade (the main track) */
#define CardPsgMainFadePhase 0x2489 /* the fade's phase, seven bits (the main track) */
#define CardPsgMainFadeTicks 0x248A /* the fade so far, taken from every volume; at $1E every channel is stopped (the main track) */
#define PsgEnvelopeList 0xD8A1 /* bank 2's built-in volume envelopes: 16 pointers, low byte first */
#define PsgWaves 0xD9A6 /* bank 2's built-in waveforms: $2D of 32 samples */
#define CardPsgWaveStub 0x22E3 /* psg_init's copy of a TIN to PsgWave and an RTS (8 bytes): a program sets its source and calls it to write a waveform */
#define PsgWaveStubCode 0xC0C7 /* bank 2's TIN $0000,PsgWave,$20 and RTS that psg_init copies to CardPsgWaveStub; its zero source word is what psg_init's TAI clears with */
#define PsgModeDividers 0xC0CF /* psg_init: the main track's divider for each mode 0 to 5 */
#define PsgModeTempos 0xC0D5 /* psg_init: the tempo number psg_tempo is given for each mode 0 to 5 */
#define PsgMainCommands 0xC40E /* the main track's command handlers: a word for each command $D0 to $FF */
#define PsgMainOctaves 0xC4F7 /* the main track's octave offsets into PsgNoteFreqs, octaves 1 to 8 ($18 a step); read as PsgMainOctaves-1 plus the octave */
#define PsgMainStackLo 0xC84E /* the main track's call stack of each channel: low byte (CardPsgMainStack plus 12 a channel) */
#define PsgMainStackHi 0xC854 /* the main track's call stack of each channel: high byte */
#define PsgSubCommands 0xCE1D /* the sub track's command handlers: a word for each command $D0 to $FF */
#define PsgSubOctaves 0xCF06 /* the sub track's octave offsets into PsgNoteFreqs, octaves 1 to 8 ($18 a step); read as PsgSubOctaves-1 plus the octave */
#define PsgSubStackLo 0xD24B /* the sub track's call stack of each channel: low byte (CardPsgSubStack plus 9 a channel) */
#define PsgSubStackHi 0xD251 /* the sub track's call stack of each channel: high byte */
#define PsgNoteFreqs 0xD71A /* bank 2's note frequencies: 85 words, low byte first, a semitone each from $D5D down to $1B */
#define PsgTempos 0xD7C4 /* bank 2's timer reloads for the tempo numbers $23 to $FF; read as PsgTempos-$23 plus the number */
#define PsgBiosEntries 0xFE2D /* the entry at $FE0C: a word for each of the PSG BIOS's 21 functions, numbered by _DH */
#define MathSinTable 0xCEDD /* bank 3: the sines of 0 to 89 degrees in 256ths */
#define MathAtanTable 0xCF37 /* bank 3: the arctangents, in degrees, of 0 to 64 64ths */
#define CardPlayerPlaying 0x2002 /* the CD player's: bit 0 set while a play is on */
#define CardPlayerPaused 0x2003 /* the player's: bit 0 set while paused */
#define CardPlayerTimeMode 0x2009 /* the player's time display, 0 to 3: bit 0 clear measures the track, set the disc or the program */
#define CardPlayerProgramMode 0x200B /* the player's: not 0 while the program list is in use */
#define CardPlayerProgramShown 0x200D /* the player's: bit 0 set while a flag of the program display is on */
#define CardPlayerTrack 0x2011 /* the player's current track in packed decimal */
#define CardPlayerProgramAt 0x2012 /* the player's place in the program list */
#define CardPlayerProgramLast 0x2014 /* the last used place in the program list */
#define CardPlayerSeconds 0x201B /* seconds counted up by the player's timer handler */
#define CardPlayerSubqIndex 0x204C /* cd_subq's answer to the player: the index */
#define CardPlayerSubqTrackTime 0x204D /* cd_subq's answer: the time within the track, minutes seconds frames */
#define CardPlayerSubqDiscTime 0x2050 /* cd_subq's answer: the time on the disc, minutes seconds frames */
#define CardPlayerTimeResult 0x2043 /* a time the player works on: minutes seconds frames, the amount taken away and where the difference is left */
#define CardPlayerTimeFrom 0x2046 /* the time player_msf_subtract takes from */
#define CardPlayerNextStart 0x2053 /* where the track after the current one starts */
#define CardPlayerTrackStart 0x2056 /* where the current track starts */
#define CardPlayerDigits 0x205C /* the track number typed on the digit buttons */
#define CardPlayerTimeSum 0x2062 /* the sum of times: minutes seconds frames */
#define CardPlayerRepeatFrom 0x2065 /* the first track of the repeated span */
#define CardPlayerRepeatTo 0x2066 /* the last track of the repeated span */
#define CardPlayerTimeSaved 0x206D /* the sum kept while another is made */
#define CardPlayerTocFromAt 0x2075 /* the offset player_toc_entry reads at */
#define CardPlayerTocToAt 0x2076 /* the offset player_toc_entry writes at */
#define CardPlayerTocPointer 0x2077 /* where player_toc_entry reads: low then high */
#define CardPlayerTocPointerHi 0x2078 /* where player_toc_entry reads: high byte */
#define CardPlayerTocTarget 0x2079 /* where player_toc_entry writes: low then high */
#define CardPlayerTocTargetHi 0x207A /* where player_toc_entry writes: high byte */
#define CardPlayerProgram 0x3DBC /* the player's program list: a track number each, $FF where none */
#define CardPlayerToc 0x3E20 /* where each track starts, four bytes a track, and the disc's end after the last */
#define CardVecCdDinfo 0xE021 /* the jump table's entry for cd_dinfo */
#define CardVecExBcdbin 0xE0B7 /* the jump table's entry for ex_bcdbin */
#define CardPlayerProgramCount 0x2013 /* how many tracks are in the program list */
#define CardPlayerVramBusy 0x200C /* bit 0 set while the player's main code writes the VDC */
#define CardPlayerDigitPattern 0x2010 /* added to a digit's sprite pattern */
#define CardPlayerColonShown 0x2016 /* bit 0 set to show the clock's colon */
#define CardPlayerPalette 0x2017 /* which of the seven colour sets the screen uses */
#define CardPlayerBlink 0x201A /* counted up twice a second: bit 0 is the blink phase */
#define CardPlayerTicks 0x201C /* timer interrupts counted within the second */
#define CardPlayerDigitTime 0x201E /* seconds left for a track number being typed */
#define CardPlayerNumberPad 0x2020 /* bit 0 set while the number buttons are shown */
#define CardPlayerPadReturn 0x2021 /* the button the cursor goes back to when the number buttons are put away */
#define CardPlayerBlinkWidget 0x2022 /* the widget that blinks, 0 for none */
#define CardPlayerDirection 0x2024 /* the pad's directions, then which one: 0 left 1 down 2 right 3 up */
#define CardPlayerCursor 0x2025 /* the button the cursor is on */
#define CardPlayerStyleAt 0x2026 /* where the widget's style starts in the style table */
#define CardPlayerWidgetColumn 0x2027 /* the widget's column of the screen */
#define CardPlayerWidgetRow 0x2028 /* the widget's row of the screen */
#define CardPlayerWidgetWidth 0x2029 /* the widget's width in cells */
#define CardPlayerWidgetHeight 0x202A /* the widget's height in cells */
#define CardPlayerWidgetCursorX 0x202B /* the column the cursor stands at within the widget */
#define CardPlayerWidgetCursorY 0x202C /* the row the cursor stands at within the widget */
#define CardPlayerWidgetPlain 0x202D /* the palette of the widget drawn plain */
#define CardPlayerWidgetLit 0x202E /* the palette of the widget lit */
#define CardPlayerWidgetMarked 0x202F /* the palette of the widget marked */
#define CardPlayerPaintPalette 0x2030 /* the palette the widget is being painted with */
#define CardPlayerCursorSprite 0x2031 /* the cursor's sprite: y x pattern attribute */
#define CardPlayerPadOff 0x2039 /* bit 0 set while the pad is not to be acted on */
#define CardPlayerTickOwed 0x203A /* bit 0 set until the timer handler's work is done */
#define CardPlayerPaintAt 0x203C /* the VRAM address being painted: low then high */
#define CardPlayerPaintAtHi 0x203D /* the VRAM address being painted: low then high: high byte */
#define CardPlayerPaintCells 0x203E /* cells left in the row being painted */
#define CardPlayerPaintRows 0x203F /* rows left to paint */
#define CardPlayerPaintWords 0x2040 /* words left to move to or from VRAM */
#define CardPlayerMeterSide 0x2041 /* the channel whose level is wanted */
#define CardPlayerPcmSide 0x2042 /* the channel the PCM port answered for */
#define CardPlayerBlinkFields 0x205A /* bits 0 to 3: the track index minutes and seconds blink */
#define CardPlayerBlinkThis 0x205B /* not 0 when the number being drawn blinks */
#define CardPlayerShownTrack 0x205D /* the track number shown */
#define CardPlayerShownIndex 0x205E /* the index or program count shown */
#define CardPlayerShownMinutes 0x205F /* the minutes shown */
#define CardPlayerShownSeconds 0x2060 /* the seconds shown */
#define CardPlayerDiscInfo 0x2070 /* a copy of the disc's first and last tracks and length */
#define CardPlayerCells 0x207F /* the words of a widget's row, from VRAM */
#define CardPlayerScratch 0x208F /* a byte the player's routines keep for a moment */
#define CardPlayerScratchB 0x2090 /* a second such byte */
#define CardPlayerMeterLevel 0x2093 /* the sample's size, then the cells of the level left to draw */
#define CardPlayerMeterLevelHi 0x2094 /* the sample's size  then the cells of the level left to draw: high byte */
#define CardPlayerMeterPeak 0x2095 /* the level's cells left to draw */
#define CardPlayerMeterEdge 0x2096 /* which pair of edge tiles: 0 or 2 */
#define CardPlayerMeterCells 0x2097 /* cells of the meter's row left */
#define CardPlayerMeterAt 0x2098 /* the VRAM address of the meter's next cell: low then high */
#define CardPlayerMeterAtHi 0x2099 /* the VRAM address of the meter's next cell: low then high: high byte */
#define CardPlayerMeterLeft 0x209A /* the pixels of the edge tile's first part */
#define CardPlayerMeterRight 0x209B /* the pixels of the edge tile's second part */
#define CardPlayerMeterPlane0 0x209C /* the low byte of the edge tile's row */
#define CardPlayerMeterPlane1 0x209D /* the high byte of the edge tile's row */
#define CardPlayerCopyStub 0x3FB0 /* a block move and RTS the player builds and calls */
#define CardPlayerSkipTrack 0x3FB8 /* the track before a skip back */
#define CardPlayerSkipPlace 0x3FB9 /* the program place before a skip back */
#define CardPlayerFadeSeconds 0x3FBA /* seconds counted since a fade began */
#define CardPlayerPadKeys 0x3FBB /* the pads' buttons with repeat */
#define CardPlayerPadWait 0x3FC0 /* interrupts left before a held button repeats */
#define CardPlayerPressed 0x3FC5 /* set when the player's confirm button is pressed */
#define CardPlayerCommands 0x40E2 /* by the command 0 to $11, the word of the routine that runs it */
#define CardPlayerMarkSprite 0x4FB6 /* the sprite that marks a track */
#define CardPlayerColonSprite 0x51C2 /* the clock's colon sprite */
#define CardPlayerNumberPadSprites 0x527F /* the sprites of the number buttons */
#define CardPlayerPanelSprite 0x54A9 /* the first of the sprites put across the screen */
#define CardPlayerCursorSpriteFirst 0x54C8 /* the cursor's sprite as it starts */
#define CardPlayerMeterEdgeTiles 0x569F /* the meter's edge tile numbers */
#define CardPlayerMeterMasks 0x5726 /* a row of 0 to 8 pixels */
#define CardPlayerMeterPlanes 0x572F /* which planes of an edge tile take which pixels */
#define CardPlayerCursorMoves 0x5781 /* the button each direction leads to: four a button */
#define CardPlayerWidgets 0x57F1 /* two bytes a widget: style and column then row */
#define CardPlayerStyles 0x586D /* eight bytes a style: seven used */
#define CardPlayerStyleFirst 0x5885 /* a style's six bytes the player starts with */
#define CardPlayerBackgroundTiles 0x58AD /* the VRAM the screen is built from: from $2000 */
#define CardPlayerRowData 0x884D /* rows of the screen: a VRAM address and 64 words each */
#define CardPlayerSpriteTiles 0xA43B /* the sprite patterns */
#define CardPlayerLevelSteps 0xAAFB /* the sample size each meter level starts at: a word each */
#define CardUserTimerVector 0x2204 /* the program's timer handler */
#define CardUserVsyncVector 0x2208 /* the program's vertical sync handler */
#define CardSpriteYHi 0x2218 /* the sprite ex_sprput puts next: y high byte */
#define CardSpriteX 0x2219 /* the sprite ex_sprput puts next: x low byte */
#define CardSpriteXHi 0x221A /* the sprite ex_sprput puts next: x high byte */
#define CardSpritePattern 0x221B /* the sprite ex_sprput puts next: pattern low byte */
#define CardSpritePatternHi 0x221C /* the sprite ex_sprput puts next: pattern high byte */
#define CardSpriteAttribute 0x221D /* the sprite ex_sprput puts next: attribute low byte */
#define CardSpriteAttributeHi 0x221E /* the sprite ex_sprput puts next: attribute high byte */
#define CardColorBackgroundHi 0x2221 /* the background colours' address: high byte */
#define CardColorBackgroundSets 0x2222 /* the background colours' count of sets */
#define CardColorSpritesHi 0x2224 /* the sprite colours' address: high byte */
#define CardColorSpritesSets 0x2225 /* the sprite colours' count of sets */
#define CardRndStir 0x224B /* the byte after the random seed: counted up each tick */
#define CardVecCdBoot 0xE000 /* the jump table's entry for cd_boot */
#define CardVecCdSubq 0xE01E /* the jump table's entry for cd_subq */
#define CardVecCdPcmRead 0xE02A /* the jump table's entry for cd_pcmrd */
#define CardVecExVsync 0xE07B /* the jump table's entry for ex_vsync */
#define CardVecExDspOn 0xE096 /* the jump table's entry for ex_dspon */
#define CardVecExDspOff 0xE099 /* the jump table's entry for ex_dspoff */
#define CardVecExDmaMod 0xE09C /* the jump table's entry for ex_dmamod */
#define CardVecExSprPut 0xE0A5 /* the jump table's entry for ex_sprput */
#define CardVecExBinBcd 0xE0B4 /* the jump table's entry for ex_binbcd */
#define CardVecExRnd 0xE0BA /* the jump table's entry for ex_rnd */
#define CardPlayerCommand 0x2000 /* the player's: the command waiting to be run: $FF none */
#define CardPlayerCommandRun 0x2001 /* the player's: the command being run */
#define CardPlayerFading 0x2004 /* the player's: bit 0 set while the sound fades out */
#define CardPlayerShuffle 0x2005 /* the player's: the play order: 0 in turn or 1 or 2 at random */
#define CardPlayerRepeat 0x2006 /* the player's: bit 0 set to repeat */
#define CardPlayerSpan 0x2007 /* the player's: the repeated span: 0 none 1 its first track given 2 both */
#define CardPlayerIntroScan 0x2008 /* the player's: bit 0 set to play only the start of each track */
#define CardPlayerAutoPause 0x200A /* the player's: bit 0 set to pause at each track's end */
#define CardMgrLine 0x2800 /* the backup memory manager's row of map entries, built here and written to VRAM */
#define CardMgrFile 0x2820 /* the manager's file entry as bm_files gives it, name then size; also a number's digits, ones first */
#define CardMgrFiles 0x282E /* the files the manager counted; $FF none */
#define CardMgrScreen 0x282F /* the manager's screen: 0 menu; 1 format asked; 2 list; 3 delete asked; 4 formatted; 5 deleted; $FF leave */
#define CardMgrCursorOn 0x2830 /* the manager's two cursors: whether each is drawn */
#define CardMgrCursorKind 0x2832 /* which place list and sprite each of the manager's cursors takes: 2 is the file list's */
#define CardMgrListTop 0x2834 /* the first file of the manager's list page */
#define CardMgrUnused35 0x2835 /* set from the manager's initial state; no code reads it otherwise */
#define CardMgrCursor 0x2836 /* where each of the manager's cursors is; also the VRAM address while its glyphs are loaded */
#define CardMgrPadRepeat 0x2838 /* each pad's buttons as the manager acts on them: pressed, then repeated while held */
#define CardMgrPadTimer 0x283D /* frames until each pad's held buttons count again */
#define CardMgrColumns 0xD06C /* the file list's two columns on the screen */
#define CardMgrRows 0xD06E /* the screen row of a file by the last digit of its place */
#define CardMgrTextPointers 0xD0C2 /* the manager's sixteen screen texts: a word each */
#define CardMgrTiles 0xD3D9 /* the manager's cursor tiles: 256 bytes */
#define CardMgrGlyphCodes 0xD4D9 /* Shift-JIS codes of the glyphs the manager loads, low byte first, ended by $FF */
#define CardMgrGlyphQuarters 0xD586 /* where the four quarters of a glyph start in its buffer: a word each */
#define CardMgrInitialState 0xD5BE /* the eight bytes the manager's cursors and list start with */
#define CardMgrMenuTexts 0xD5DB /* the menu screen's texts, ended by $FF */
#define CardMgrFormatTexts 0xD5F5 /* the format screen's texts, ended by $FF */
#define CardMgrListTexts 0xD62A /* the list screen's texts, ended by $FF */
#define CardMgrFills 0xD681 /* the fills of VRAM by number: a word pointing at value, count and address */
#define CardMgrMoveTable 0xD6D1 /* by screen, the routine that moves its cursor */
#define CardMgrCursorAttributes 0xD86C /* the cursor sprites' attributes: the narrow one and the list's */
#define CardMgrCursorCounts 0xD86E /* the sprites in each cursor less one */
#define CardMgrCursorPlaces 0xD870 /* by cursor kind, a word pointing at its places: an x and a y each */
#define CardMgrActTable 0xD8B6 /* by screen, the routine that reads its buttons */
#define CardMgrMenuTable 0xD8D2 /* by menu line, the routine it runs */
#define CardMgrResultTexts 0xD95A /* the text a format's result shows */
#define CardPlayerIntroSeconds 0x2018 /* how far into a track the intro scan plays: packed decimal seconds */
#define CardPlayerSeekSeconds 0x2019 /* the seconds one step of rewind or fast forward moves */
#define CardPlayerTimeModeOff 0x201F /* bit 0 set while the time mode's lamp is out */
#define CardPlayerDriveFlags 0x203B /* bit 0 set when the disc is gone or changed, bit 1 when the drive is to be reset */
#define CardPlayerSubqStatus 0x2049 /* cd_subq's answer: its first byte */
#define CardPlayerSubqTrack 0x204B /* cd_subq's answer: the track */
#define CardPlayerSpanFrom 0x2067 /* where the span being repeated starts on the disc: minutes, seconds, frames */
#define CardPlayerSpanTo 0x206A /* where the span being repeated ends on the disc: minutes, seconds, frames */
#define CardPlayerShuffleDrawing 0x200F /* bit 0 set while a shuffle's next track is being drawn */
#define CardPlayerShuffleWhilePaused 0x200E /* bit 0 set: the shuffle's drawing goes on while paused, running the buttons other than back, forward, rewind and fast forward; clear: it runs until two seconds have gone */
#define CardPlayerPausedSeconds 0x201D /* the count of seconds kept while paused */
#define CardPlayerDigit 0x2023 /* the value of the digit button just pressed */
#define CardPlayerSecondDigit 0x2059 /* bit 0 set once the first of the intro scan's two digits is typed */
#define CardGrpMask 0x20DC /* the graphics routines: the dots of a word a draw changes */
#define CardGrpMaskInverse 0x20DD /* the graphics routines: the inverse of CardGrpMask */
#define CardGrpDotColumn 0x20DE /* the tile column, in dots, of the word CardGrpPlanes holds, $FF none; scratch while a character is drawn */
#define CardGrpDotRow 0x20DF /* the row of the word CardGrpPlanes holds, $FF none; scratch while a character is drawn */
#define CardGrpPlanes 0x20E0 /* the four plane bytes last written for a dot; scratch while a character is drawn */
#define CardGrpStack 0x20E4 /* where a flood fill keeps its stack of seeds, as grp_set_base was given it */
#define CardGrpStackHi 0x20E5 /* the fill stack's address: high byte */
#define CardGrpBase 0x2616 /* where the bitmap starts in VRAM */
#define CardGrpBaseHi 0x2617 /* the bitmap's VRAM address: high byte */
#define CardGrpMode 0x2618 /* the character mode: bits 0-1 a 12 dot font, bit 2 glyphs from the caller */
#define CardGrpGlyph 0x2619 /* a character's 32 glyph bytes; in a border fill, by colour, whether it is a border */
#define CardGrpBit 0x2639 /* the last dot's column within its tile */
#define CardGrpSeedColor 0x263A /* the colour a flood fill replaces */
#define CardGrpSeedRow 0x263B /* the row of the fill's seed being worked */
#define CardGrpLineCount 0x263C /* a sloped line's dots drawn */
#define CardGrpError 0x263D /* a sloped line's error */
#define CardGrpErrorHi 0x263E /* a sloped line's error: high byte */
#define CardGrpMajor 0x2641 /* a sloped line's longer distance */
#define CardGrpMinor 0x2642 /* a sloped line's shorter distance */
#define CardGrpSteep 0x2643 /* not 0 when a sloped line is longer down than across */
#define CardGrpSpan 0x2644 /* the whole tiles a horizontal line crosses */
#define CardGrpStackTop 0x2645 /* the bytes on a flood fill's stack */
#define CardGrpRowBitsLo 0x2641 /* grp_char_dots: the glyph row being drawn, low byte */
#define CardGrpRowBitsHi 0x2642 /* grp_char_dots: the glyph row being drawn, high byte */
#define CardGrpDotColor 0x2643 /* grp_char_dots: the colour of the glyph's set dots */
#define CardGrpTextColumn 0x22BD /* grp_show_text: the column of the next character */
#define CardGrpTextRow 0x22BE /* grp_show_text: the row of the text's line */
#define CardGrpBits 0xC000 /* bank 3: a column's bit, 0 to 7 */
#define CardGrpRowHigh 0xC008 /* bank 3: the high byte of each tile row's place in the bitmap */
#define CardGrpMapSteps 0xC028 /* bank 3: the map row step by width setting */
#define CardGrpFromMasks 0xC02C /* bank 3: the dots from a column to the right edge of its tile */
#define CardGrpToMasks 0xC034 /* bank 3: the dots from a tile's left edge to a column */
#define CardGrpEntries 0xFE70 /* the graphics entry's 17 functions, by _DH */
#define CardGrpAcross 0x263F /* the graphics routines' working byte: a line's step across, a font dot's width less one, the map's row step, a character's column */
#define CardGrpDown 0x2640 /* the graphics routines' working byte: a line's step down, a font dot's height less one, the map's width setting, a character's row */
#define CardExecLo 0x2282 /* where cd_exec goes after its read: low byte */
#define CardExecHi 0x2283 /* where cd_exec goes after its read: high byte */
#define CardProgramEntry 0x4000 /* where the CD player (banks 4-8) and the bank $17 program start, once mapped at $4000 */
#define CardCdgTaking 0x2000 /* bank 17: 1 while the CD interrupt keeps the subcode bytes it reads (cdg_subcode_start), 0 while it drops them */
#define CardCdgGroupAt 0x2001 /* bank 17: the place in CardCdgGroupIn the next subcode byte kept goes to */
#define CardCdgInGroup 0x2002 /* bank 17: set once a subcode byte with bit 7 (a sync) is read, so the 96 bytes after it are kept; cleared once they are */
#define CardCdgPackOfGroup 0x2003 /* bank 17: which of the newest group's four packs cdg_next_pack deinterleaves next, 0 to 3 */
#define CardCdgRingIn 0x2004 /* bank 17: the slot of CardCdgRing the next group read is stored in, 0 to 63 */
#define CardCdgRingOut 0x2005 /* bank 17: the slot of CardCdgRing of the next group to decode, 0 to 63; equal to CardCdgRingIn, the ring is empty */
#define CardCdgRingInAt 0x2006 /* bank 17: where in CardCdgRing the group being stored goes */
#define CardCdgRingInAtHi 0x2007 /* bank 17: where in CardCdgRing the group being stored goes: high byte */
#define CardCdgRingOutAt 0x2008 /* bank 17: where in CardCdgRing the group being taken out lies */
#define CardCdgRingOutAtHi 0x2009 /* bank 17: where in CardCdgRing the group being taken out lies: high byte */
#define CardCdgCrc 0x200A /* bank 17: the Q subchannel's CRC being worked out, high byte */
#define CardCdgCrcLo 0x200B /* bank 17: the Q subchannel's CRC being worked out, low byte */
#define CardCdgRingWasEmpty 0x200C /* bank 17: 1 when cdg_next_pack last found the ring empty, so that the window is not moved on again */
#define CardCdgPackTo 0x200E /* bank 17: where cdg_next_pack puts the pack it deinterleaves */
#define CardCdgPackToHi 0x200F /* bank 17: where cdg_next_pack puts the pack it deinterleaves: high byte */
#define CardCdgVdcList 0x200E /* bank 17: the next byte of CardCdgVdcSetup cdg_setup reads */
#define CardCdgTileNumber 0x200E /* bank 17: the next word cdg_make_map writes to the background map, a tile number counting up from $3E0 */
#define CardCdgVdcListHi 0x200F /* bank 17: the next byte of CardCdgVdcSetup cdg_setup reads: high byte */
#define CardCdgTileNumberHi 0x200F /* bank 17: the next word cdg_make_map writes to the background map: high byte */
#define CardCdgQAt 0x2012 /* bank 17: the byte of the newest group cdg_take_q takes the Q bit of next */
#define CardCdgQAtHi 0x2013 /* bank 17: the byte of the newest group cdg_take_q takes the Q bit of next: high byte */
#define CardCdgOffsetX 0x2019 /* bank 17: added to CardScrollX for the VDC's BXR at the vertical blank; 0 after cdg_scroll_home */
#define CardCdgOffsetY 0x201A /* bank 17: added, with 256, to CardScrollY for the VDC's BYR at the vertical blank; 0 after cdg_scroll_home */
#define CardCdgColumnShift 0x201B /* bank 17: how far, in columns of the picture, the scroll routines (not in the code map) have moved the map; cleared by a memory preset */
#define CardCdgRowShift 0x201C /* bank 17: how far, in rows of the picture, the scroll routines (not in the code map) have moved the map; cleared by a memory preset */
#define CardCdgHandler 0x201D /* bank 17: the routine of the pack's instruction from CardCdgInstructions; jumped through */
#define CardCdgHandlerHi 0x201E /* bank 17: the routine of the pack's instruction: high byte */
#define CardCdgColor0 0x2023 /* bank 17: the colour cdg_fill_screen fills tiles with (its low four bits) */
#define CardCdgColor1 0x2024 /* bank 17: the second colour cdg_color_planes makes plane bytes of */
#define CardCdgColor0Planes 0x202C /* bank 17: CardCdgColor0's four plane bytes from CardCdgColorPlanes, planes 0 to 3 */
#define CardCdgColor1Planes 0x2030 /* bank 17: CardCdgColor1's four plane bytes from CardCdgColorPlanes, planes 0 to 3 */
#define CardCdgScrolledX 0x2046 /* bank 17: stepped by 3 by the scroll routines (not in the code map); cleared by a memory preset */
#define CardCdgScrolledY 0x2047 /* bank 17: stepped by 3 by the scroll routines (not in the code map); cleared by a memory preset */
#define CardCdgPack 0x2049 /* bank 17: the pack being decoded, 24 six-bit symbols: command, instruction, two of Q parity, 16 of data, four of P parity */
#define CardCdgSyndromes 0x2091 /* bank 17: the pack's four P syndromes: the sum of its symbols, and the sums weighted by the powers of alpha, alpha squared and alpha cubed */
#define CardCdgSyndromeLogs 0x2095 /* bank 17: the logs of the four syndromes (CardCdgLog) */
#define CardCdgErrorTerms 0x2099 /* bank 17: for two errors: S1 S1 + S0 S2, S1 S2 + S0 S3 and S2 S2 + S1 S3 */
#define CardCdgErrorTermLogs 0x209C /* bank 17: the logs of the three error terms */
#define CardCdgRatio 0x209F /* bank 17: the second error term over the first, the locator's linear coefficient */
#define CardCdgRatioLog 0x20A0 /* bank 17: the log of CardCdgRatio */
#define CardCdgFirstErrorLog 0x20A1 /* bank 17: the log of the first error's locator; 23 less it is the symbol's place */
#define CardCdgSecondErrorLog 0x20A2 /* bank 17: the log of the second error's locator; 23 less it is the symbol's place */
#define CardCdgFirstError 0x20A3 /* bank 17: the value the first wrong symbol is put right with */
#define CardCdgSecondError 0x20A4 /* bank 17: the value the second wrong symbol is put right with */
#define CardCdgQSum 0x20A5 /* bank 17: the sum of the pack's first four symbols, the Q check's plain syndrome */
#define CardCdgQWeighted 0x20A6 /* bank 17: the first four symbols summed weighted by the powers of alpha, the Q check's second syndrome */
#define CardCdgQSumLog 0x20A7 /* bank 17: the log of CardCdgQSum */
#define CardCdgQWeightedLog 0x20A8 /* bank 17: the log of CardCdgQWeighted */
#define CardCdgProduct 0x20A9 /* bank 17: a product kept while another is worked out */
#define CardCdgColorsOwed 0x20AA /* bank 17: set when CardCdgPalette and the border colour are to go to the VCE at the next vertical blank */
#define CardCdgBorderColor 0x20AB /* bank 17: the colour of CardCdgPalette the border (the VCE's colour $100) is given */
#define CardCdgFrame 0x20AC /* bank 17: set by each vertical blank; cdg_frame clears it */
#define CardCdgPalette 0x20AD /* bank 17: the picture's 16 colours, as the VCE takes them, low byte first */
#define CardCdgPlaying 0x20CD /* bank 17: bit 0 set while the disc plays or is paused */
#define CardCdgPaused 0x20CE /* bank 17: bit 0 set while paused */
#define CardCdgRepeat 0x20CF /* bank 17: bit 0 set: the disc starts again from the first track at its end, and forward goes from the last track to the first */
#define CardCdgChannel 0x20D0 /* bank 17: the channel shown, 1 to 15, times 4 */
#define CardCdgTimeShown 0x20D1 /* bank 17: the time the numbers show: 0 none, 3 the track's, 7 the disc's (an offset into CardCdgSubq); bit 0 set when shown */
#define CardCdgTimeChoice 0x20D2 /* bank 17: the time chosen with the menu, 0, 3 or 7 as CardCdgTimeShown; kept there while the menu shows */
#define CardCdgDirection 0x20D3 /* bank 17: the direction pressed: 0 up, 1 right, 2 down, 3 left; first the buttons it is taken from */
#define CardCdgSameFrames 0x20D4 /* bank 17: frames the subcode byte has stayed the same; at 128 the player starts again */
#define CardCdgSubcodeLast 0x20D5 /* bank 17: the subcode byte the CD interrupt read last */
#define CardCdgSubcodeBefore 0x20D6 /* bank 17: the subcode byte cdg_frame saw before */
#define CardCdgGroupIn 0x2350 /* bank 17: the 96 subcode bytes of a group as they are read, before they go to CardCdgRing */
#define CardCdgWindow 0x23B0 /* bank 17: the last three groups, oldest first, the packs are deinterleaved from: the newest at CardCdgWindow+192 */
#define CardCdgRing 0x24D0 /* bank 17: 64 groups of 96 subcode bytes, a ring between the CD interrupt and the decoding */
#define CardCdgQ 0x3CD0 /* bank 17: the Q subchannel of the newest group, bit 6 of each of its 96 bytes: ten bytes and the CRC, high byte first, inverted */
#define CardCdgSubq 0x3CDC /* bank 17: the last Q subchannel whose CRC held and that gave the place: control and address, track, index, the track's minutes, seconds and frames, 0, the disc's minutes, seconds and frames */
#define CardCdgDiscLast 0x3CE7 /* bank 17: the disc's last frame: its length less one frame, minutes, seconds and frames */
#define CardCdgTrack 0x3CEA /* bank 17: the track chosen and shown */
#define CardCdgPlayAfterSeek 0x3CEB /* bank 17: 1: cdg_seek_track plays once at the track; 0: it pauses there */
#define CardCdgMenuShown 0x3CEC /* bank 17: 1 while the menu shows */
#define CardCdgCursorY 0x3CED /* bank 17: the menu cursor's sprite Y */
#define CardCdgCursorYHi 0x3CEE /* bank 17: the menu cursor's sprite Y: high byte */
#define CardCdgCursorX 0x3CEF /* bank 17: the menu cursor's sprite X */
#define CardCdgCursorXHi 0x3CF0 /* bank 17: the menu cursor's sprite X: high byte */
#define CardCdgMenuItem 0x3CF1 /* bank 17: the menu item the cursor is on, 0 to 10 */
#define CardCdgNumberSprites 0x3CF2 /* bank 17: 11 sprites, eight bytes each, written to the sprite table's first entries */
#define CardCdgMenuSprites 0x3D4A /* bank 17: the menu's 13 sprites, eight bytes each, written to the sprite table from entry 11: the cursor's first */
#define CardCdgTrackInfo 0x3DB2 /* bank 17: what cd_dinfo gives of a track: its start, minutes, seconds and frames, and its type (bit 2 a data track) */
#define CardCdgVdcSetup 0x40A0 /* bank 17: the VCE's control byte, then VDC registers to set: the register, its low and high bytes; $FF ends */
#define CardCdgSpriteColors 0x4182 /* bank 17: the sprites' first four palettes, 64 colours */
#define CardCdgInstructions 0x4E8D /* bank 17: the CD+G instructions run: each its number and its routine's word; $FF ends */
#define CardCdgColorPlanes 0x4EA6 /* bank 17: by colour 0 to 15, the four plane bytes of a row of it: $00 or $FF each */
#define CardCdgTimesAlpha 0x52FB /* bank 17: a six-bit symbol times alpha, in the field the CD+G parity is worked in */
#define CardCdgTimesAlpha2 0x533B /* bank 17: a six-bit symbol times alpha squared */
#define CardCdgTimesAlpha3 0x537B /* bank 17: a six-bit symbol times alpha cubed */
#define CardCdgLog 0x53BB /* bank 17: by a symbol, its log to the base alpha, 0 to 62; $7F for 0 */
#define CardCdgExp 0x53FB /* bank 17: alpha to the power, from 0 to 125 (twice over), then two zeros */
#define CardCdgRootLogs 0x547B /* bank 17: by the log of c, the log of a root of y y + y = c; $FF where there is none */
#define CardCdgPackStarts 0x5669 /* bank 17: where each of a group's four packs starts in the deinterleave: 0, 24, 48, 72 */
#define CardCdgMenuItems 0x5AB9 /* bank 17: by the menu item, 0 to 10, the word of its routine */
#define CardCdgMenuMoves 0x5D2B /* bank 17: by the menu item, four bytes: the item up, right, down and left of it; $FF none */
#define CardCdgCursorPlaces 0x5D57 /* bank 17: by the menu item, where the cursor goes: its X, then its Y, as words */
#define CardCdgNumberSpritesStart 0x5D83 /* bank 17: CardCdgNumberSprites as they start */
#define CardCdgMenuSpritesStart 0x5DDB /* bank 17: CardCdgMenuSprites as they start */
#define CardCdgSpriteTiles 0xABFB /* bank 7 at $A000 as bank 17 maps it: the sprites' patterns for VRAM $1000, $1400 bytes */
#define CardCdgVramTo 0x200E /* bank 17: the VRAM address a scroll writes the map or a column's tiles to (MAWR) */
#define CardCdgVramToHi 0x200F /* bank 17: the VRAM address a scroll writes to: high byte */
#define CardCdgPixelsAt 0x2010 /* bank 17: the next byte of a tile block's twelve rows of pixels, read through */
#define CardCdgPixelsAtHi 0x2011 /* bank 17: the next byte of a tile block's pixels: high byte */
#define CardCdgVramFrom 0x2010 /* bank 17: the VRAM address a scroll reads the map or a column's tiles from (MARR) */
#define CardCdgVramFromHi 0x2011 /* bank 17: the VRAM address a scroll reads from: high byte */
#define CardCdgColorFirst 0x2014 /* bank 17: a colour's first byte (four bits of red, two of green), shifted as the VCE's word is built */
#define CardCdgWordsFrom 0x2014 /* bank 17: the words cdg_shift_column reads from CardCdgVramFrom and writes back: 16 or 32 */
#define CardCdgColorLow 0x2015 /* bank 17: the low byte of the VCE's word being built from a colour */
#define CardCdgWordsTo 0x2015 /* bank 17: the words cdg_shift_column reads from CardCdgVramTo: 16 or 32 */
#define CardCdgColorSecond 0x2016 /* bank 17: a colour's second byte (two bits of green, four of blue) */
#define CardCdgShiftIn 0x2016 /* bank 17: the byte the four bits shifted from the next tile pass through in cdg_shift_word */
#define CardCdgShiftOut 0x2017 /* bank 17: a row's bits shifted for the tile on the left in cdg_shift_word */
#define CardCdgChannelHigh 0x2018 /* bank 17: bits 4 and 5 of a tile block's first colour, the channel's high bits */
#define CardCdgColumn 0x201F /* bank 17: the column of the picture a tile block or a scroll works on, 0 to 51, after CardCdgColumnShift */
#define CardCdgShiftKind 0x2020 /* bank 17: how a column's six dots sit in the 8-dot tiles, from CardCdgShiftKinds: 0 two left, 1 as they are, 2 two right, 3 four right */
#define CardCdgRow 0x2021 /* bank 17: the row of the picture a tile block or a scroll works on, 0 to 17, after CardCdgRowShift */
#define CardCdgRowHalf 0x2022 /* bank 17: bit 0 of CardCdgRow: an odd row starts four dots down a tile */
#define CardCdgXor 0x2025 /* bank 17: 1 when the tile block's dots are XORed onto the picture (instruction $26); 0 drawn over it */
#define CardCdgTileAt 0x2026 /* bank 17: the VRAM address of the tile the block or the row starts in */
#define CardCdgTileAtHi 0x2027 /* bank 17: the VRAM address of the tile: high byte */
#define CardCdgMask 0x2028 /* bank 17: the dots of the left tile's row the column covers, from CardCdgMasks */
#define CardCdgMaskRight 0x2029 /* bank 17: the dots of the right tile's row the column covers; 0 when the column lies in one tile */
#define CardCdgMaskKept 0x202A /* bank 17: CardCdgMask kept while cdg_copy_column works out the next column's */
#define CardCdgMaskRightKept 0x202B /* bank 17: CardCdgMaskRight kept while cdg_copy_column works out the next column's */
#define CardCdgRowAt 0x2034 /* bank 17: the next row of the tile block in the buffer, an index into CardCdgRowOffsets */
#define CardCdgRowsLeft 0x2035 /* bank 17: the tile block's rows still to draw, from 12 */
#define CardCdgRowBits 0x2036 /* bank 17: a row of the tile block's six dots, placed for the left tile */
#define CardCdgRowBitsRight 0x2037 /* bank 17: the dots of the row shifted out into the right tile */
#define CardCdgLeftPlanes 0x2038 /* bank 17: a row's four plane bytes for the left tile, colours 0 and 1 by the dots */
#define CardCdgRightPlanes 0x203C /* bank 17: a row's four plane bytes for the right tile */
#define CardCdgNewScrollX 0x2040 /* bank 17: CardScrollX as a scroll moves it */
#define CardCdgNewScrollXHi 0x2041 /* bank 17: CardScrollX as a scroll moves it: high byte */
#define CardCdgNewScrollY 0x2042 /* bank 17: CardScrollY as a scroll moves it */
#define CardCdgNewScrollYHi 0x2043 /* bank 17: CardScrollY as a scroll moves it: high byte */
#define CardCdgNewOffsetX 0x2044 /* bank 17: the scroll's dots across, 0 to 7, for CardCdgOffsetX */
#define CardCdgNewOffsetY 0x2045 /* bank 17: the scroll's dots down, 0 to 15, for CardCdgOffsetY */
#define CardCdgScrollCopy 0x2048 /* bank 17: 1 for a scroll copy (instruction $18): what leaves the screen comes back on the other side; 0 a preset, filled with the colour */
#define CardCdgTileBuffer 0x22D0 /* bank 17: the tiles a tile block or a scroll works on, read from VRAM: two tiles of a tile row, then two of the row below */
#define CardCdgMasks 0x4EE6 /* bank 17: by CardCdgShiftKind, the dots of the left and the right tile a column covers */
#define CardCdgRowOffsets 0x4EEE /* bank 17: by the row of a tile block (and four on for an odd row), its offset in CardCdgTileBuffer */
#define CardCdgShiftKinds 0x4EFE /* bank 17: by a column's low two bits, its CardCdgShiftKind */
#define CardCdgColumnsAt 0x4F02 /* bank 17: by the column, 0 to 51, the offset of its first tile in VRAM, as words */
#define CardCdgRowsAt 0x4F6A /* bank 17: by the row, 0 to 17, the VRAM address of its first tile, as words */

#endif
