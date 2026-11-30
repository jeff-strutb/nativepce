; pcetest.s: the code of every scene's HuCard test ROM (tests/scenes/scenes.py). Written for this project
; from docs/hardware-rules.md and the register layout the System Card 3.0 record uses
; (cards/super-3.0-j/asm/include/ram.inc); no BIOS, card image or game code is in it.
;
; The ROM: bank 0 holds this code at $E000 (the bank the console maps there at reset, where the card's own
; reset vector is: cards/super-3.0-j/asm/vectors.s) and the scene's step table; banks 1 onward hold the
; scene's data (data.bin). After reset it runs the steps in order, then waits for ever with the picture on.
; Interrupts stay masked throughout: nothing runs but the steps.
;
; Steps (steps.inc, made by scenes.py), each an op byte and its arguments:
;   00                          end: wait for ever
;   01 r lo hi                  the VDC's register r := hi:lo
;   02 bank offlo offhi nlo nhi t
;                               n words from the data at ROM bank `bank`, offset `off` in it (going on into the
;                               banks after), to the VDC's data port (t 0: its write register, 2, is selected
;                               first) or the VCE's colour data (t 1), low byte then high
;   03 nlo nhi lo hi t          n words of hi:lo to the same (t as above)
;   04 alo ahi v                the byte v to the logical address a (the I/O page is at $0000)
;   05 n                        wait for the start of n vertical blanks (n 1-255), by the VDC's status
;                               (its vertical blank bit is raised only with CR bit 3 set; scenes.py sets it)
;   06 alo ahi rlo rhi          the byte at logical address a copied to logical address r (a status or a
;                               read-back into RAM, which the oracle's --ram gives)
;   07                          start the changes by line: the VDC's interrupt (IRQ1) unmasked and interrupts
;                               taken, so that the line table (lines.inc) runs from the next picture on
;   08 c                        the video controller ops 01 to 03 talk to from here on: c $00 the first, $10 the
;                               SuperGrafx's second (its ports at $0010-$0013, [MAC-SGX] memory map; on a PC Engine
;                               $0010 is the first's again, mirrored every 4 bytes). Reset selects the first
;   09 n clo chi v0 .. v(c-1)   direct mode from the timer: the c values that follow (in the steps) written one at
;                               each timer interrupt to the PSG's wave data register ($0806) of the voice selected,
;                               the timer's value n (its interrupt about 6,991 / (n + 1) times a second, T-1,
;                               UNSOURCED); after the last the timer stops. Only the timer's interrupt is taken from
;                               here (IRQ1 and IRQ2 masked): a scene using it has no changes by line
;
; The PSG (P-1 to P-9) is written by op 04 at its registers, $0800 the voice select to $0809 the modulation's control
; ([HU-PSG] 2.1).
; The SuperGrafx's priority controller (S-2 to S-5) is set by op 04 at its ports: $0008 the regions "window 2 only"
; (bits 7-4) and "both" (3-0), $0009 "neither" (7-4) and "window 1 only" (3-0), each bit 0 the first controller
; shown, bit 1 the second, bits 2-3 the order; $000A-$000B window 1's width, $000C-$000D window 2's, 10 bits, low
; byte first ([MAC-SGX] "Priority Control", "Windows"). Its second controller's 64 KB and the 32 KB of work RAM are
; the SuperGrafx's own; these ROMs use only the first 8 KB of work RAM, at $F8, as on a PC Engine.
;
; Changes by line (lines.inc, made by scenes.py), the console's raster compare and its handler (V-23): the VDC
; interrupts at the line its raster compare register (RCR, 64 at the display's first line) names, and at the
; vertical blank, when CR bits 2 and 3 ask for them. The table is entries of writes, each ended by $FF and followed
; by the RCR value of the next entry's line (0 for none, a value the count never reaches). The first entry is run at
; each vertical blank (it puts back the values the picture starts with) and the next at each raster interrupt:
;   01 r lo hi                  the VDC's register r := hi:lo
;   04 alo ahi v                the byte v to the logical address a (the colour encoder's control, $0400)
;   07 elo ehi clo chi          the colour encoder's entry e := c
;   02 r lo hi                  the SuperGrafx's second VDC's register r := hi:lo (its port at $0010)
;   FF rlo rhi                  the entry's end, and the RCR value for the next
.setcpu "huc6280"

VdcPort      = $0000            ; write: register select; read: status
VdcDataLo    = $0002
VdcDataHi    = $0003
Vdc2Port     = $0010            ; the SuperGrafx's second video controller ([MAC-SGX] memory map)
Vdc2DataLo   = $0012
Vdc2DataHi   = $0013
VceAddrLo    = $0402
VceAddrHi    = $0403
VceDataLo    = $0404
VceDataHi    = $0405
TimerReload  = $0C00
TimerControl = $0C01
IrqDisable   = $1402
IrqStatus    = $1403            ; write: the timer's interrupt acknowledged
PsgData      = $0806            ; the selected voice's wave data, its direct value in direct mode

stp  = $00                      ; the step pointer (zero page is $2000 with RAM at $2000)
dp   = $02                      ; the data pointer, $4000-$5FFF (bank in MPR2)
cnt  = $04
tgt  = $06
bank = $07
vlo  = $08
vhi  = $09
tmp  = $0A
hp   = $10                      ; the line table's pointer (the handler's own)
st   = $12                      ; the VDC's status as the handler read it
pa   = $13                      ; a poke's address (the handler's own)
vdc  = $15                      ; the video controller ops 01 to 03 talk to: $00 the first, $10 the second
done = $16                      ; $A5 once every step has run (scenes.py reads it back with the oracle's --ram)
tp   = $17                      ; op 09's next value (the timer handler's own)
tcnt = $19                      ; and how many are left

.segment "CODE"
reset:
    sei
    cld
    csh
    lda #$FF
    tam #$01                    ; MPR0: the I/O page at $0000
    lda #$F8
    tam #$02                    ; MPR1: RAM at $2000
    ldx #$FF
    txs
    ; the mode's mark: $5A at the start of RAM bank $F9. The SuperGrafx has its own RAM there (the core: 32 KB at $F8
    ; to $FB, pce.cpp); a PC Engine's 8 KB is mirrored there, so the byte lands on zero page's first, set again below.
    ; The oracle's --sgx reads it back (tests/oracle/oracle.c); nothing else uses it
    lda #$F9
    tam #$08                    ; MPR3: bank $F9 at $6000
    lda #$5A
    sta a:$6000
    lda #$07
    sta a:IrqDisable            ; IRQ2, IRQ1 (the VDC) and the timer masked
    stz a:TimerControl
    stz z:vdc
    stz z:done
    stz z:tcnt
    stz z:tcnt+1
    lda #<steps
    sta z:stp
    lda #>steps
    sta z:stp+1
next:
    jsr getb
    asl a
    tax
    jmp (ops,x)

ops:
    .word op_end, op_vdcreg, op_stream, op_fill, op_poke, op_wait, op_copy, op_lines, op_chip, op_timer

getb:
    lda (stp)
    inc z:stp
    bne :+
    inc z:stp+1
:   rts

op_end:
    lda #$A5
    sta z:done
@wait:
    bra @wait

op_vdcreg:
    ldx z:vdc
    jsr getb
    sta a:VdcPort,x
    jsr getb
    sta a:VdcDataLo,x
    jsr getb
    sta a:VdcDataHi,x
    jmp next

op_chip:
    jsr getb
    sta z:vdc
    jmp next

; select the VDC's write register when the target is the VDC
target:
    jsr getb
    sta z:tgt
    cmp #$00                    ; getb's flags are its pointer's, not the byte's
    bne :+
    ldx z:vdc
    lda #$02
    sta a:VdcPort,x
:   rts

; the next data byte, moving into the next bank at $6000
datab:
    lda (dp)
    pha
    inc z:dp
    bne :+
    inc z:dp+1
    lda z:dp+1
    cmp #$60
    bne :+
    lda #$40
    sta z:dp+1
    inc z:bank
    lda z:bank
    tam #$04
:   pla
    rts

; one word: vlo, vhi to the target
putw:
    lda z:tgt
    bne :+
    ldx z:vdc
    lda z:vlo
    sta a:VdcDataLo,x
    lda z:vhi
    sta a:VdcDataHi,x
    rts
:   lda z:vlo
    sta a:VceDataLo
    lda z:vhi
    sta a:VceDataHi
    rts

; cnt less one; Z when it is 0 after
countdown:
    lda z:cnt
    bne :+
    dec z:cnt+1
:   dec z:cnt
    lda z:cnt
    ora z:cnt+1
    rts

op_stream:
    jsr getb
    sta z:bank
    tam #$04                    ; MPR2: the data's bank at $4000
    jsr getb
    sta z:dp
    jsr getb
    clc
    adc #$40
    sta z:dp+1
    jsr getb
    sta z:cnt
    jsr getb
    sta z:cnt+1
    jsr target
    lda z:cnt
    ora z:cnt+1
    beq @done
@loop:
    jsr datab
    sta z:vlo
    jsr datab
    sta z:vhi
    jsr putw
    jsr countdown
    bne @loop
@done:
    jmp next

op_fill:
    jsr getb
    sta z:cnt
    jsr getb
    sta z:cnt+1
    jsr getb
    sta z:vlo
    jsr getb
    sta z:vhi
    jsr target
    lda z:cnt
    ora z:cnt+1
    beq @done
@loop:
    jsr putw
    jsr countdown
    bne @loop
@done:
    jmp next

op_poke:
    jsr getb
    sta z:tmp
    jsr getb
    sta z:tmp+1
    jsr getb
    sta (tmp)
    jmp next

op_wait:
    jsr getb
    tax
@frame:
    lda a:VdcPort               ; a read clears the status
@poll:
    lda a:VdcPort
    and #$20                    ; the vertical blank bit
    beq @poll
    dex
    bne @frame
    jmp next

op_copy:
    jsr getb
    sta z:tmp
    jsr getb
    sta z:tmp+1
    jsr getb
    sta z:dp
    jsr getb
    sta z:dp+1
    lda (tmp)
    sta (dp)
    jmp next

op_lines:
    lda a:VdcPort               ; a status raised before now, cleared
    lda #$05
    sta a:IrqDisable            ; IRQ1 (the VDC) taken; IRQ2 and the timer masked
    cli
    jmp next

op_timer:
    jsr getb
    sta a:TimerReload
    jsr getb
    sta z:tcnt
    jsr getb
    sta z:tcnt+1
    lda z:stp                   ; the values are the steps that follow
    sta z:tp
    lda z:stp+1
    sta z:tp+1
    clc                         ; the steps go on after them
    lda z:stp
    adc z:tcnt
    sta z:stp
    lda z:stp+1
    adc z:tcnt+1
    sta z:stp+1
    sta a:IrqStatus             ; a timer interrupt pending from before, acknowledged
    lda #$01
    sta a:TimerControl          ; the timer counting from its value
    lda #$03
    sta a:IrqDisable            ; the timer's interrupt taken; IRQ1 and IRQ2 masked
    cli
    jmp next

; ---- direct mode from the timer ----
irq_timer:
    pha
    sta a:IrqStatus             ; acknowledged
    lda z:tcnt
    ora z:tcnt+1
    beq @stop
    lda (tp)
    sta a:PsgData
    inc z:tp
    bne :+
    inc z:tp+1
:   lda z:tcnt
    bne :+
    dec z:tcnt+1
:   dec z:tcnt
    pla
    rti
@stop:
    stz a:TimerControl
    pla
    rti

; ---- changes by line: the VDC's interrupt ----
irq_vdc:
    pha
    phx
    phy
    lda a:VdcPort               ; the status, which the read clears
    sta z:st
    and #$20                    ; the vertical blank: the first entry, from the table's start
    beq @raster
    lda #<lines
    sta z:hp
    lda #>lines
    sta z:hp+1
    jsr entry
    bra @done
@raster:
    lda z:st
    and #$04                    ; the raster compare: the next entry
    beq @done
    jsr entry
@done:
    ply
    plx
    pla
    rti

; the next byte of the table
hpb:
    lda (hp)
    inc z:hp
    bne :+
    inc z:hp+1
:   rts

; one entry's writes, then the RCR value for the next
entry:
    jsr hpb
    cmp #$FF
    beq @rcr
    cmp #$01
    beq @vdc
    cmp #$04
    beq @poke
    cmp #$02
    beq @vdc2
    jsr hpb                     ; 07: a colour
    sta a:VceAddrLo
    jsr hpb
    sta a:VceAddrHi
    jsr hpb
    sta a:VceDataLo
    jsr hpb
    sta a:VceDataHi
    bra entry
@vdc:
    jsr hpb
    sta a:VdcPort
    jsr hpb
    sta a:VdcDataLo
    jsr hpb
    sta a:VdcDataHi
    bra entry
@vdc2:
    jsr hpb
    sta a:Vdc2Port
    jsr hpb
    sta a:Vdc2DataLo
    jsr hpb
    sta a:Vdc2DataHi
    bra entry
@poke:
    jsr hpb
    sta z:pa
    jsr hpb
    sta z:pa+1
    jsr hpb
    sta (pa)
    bra entry
@rcr:
    lda #$06
    sta a:VdcPort
    jsr hpb
    sta a:VdcDataLo
    jsr hpb
    sta a:VdcDataHi
    rts

irq_stub:
    rti

steps:
    .include "steps.inc"

lines:
    .include "lines.inc"

.segment "VECTORS"
    .word irq_stub              ; $FFF6 IRQ2 and BRK
    .word irq_vdc               ; $FFF8 IRQ1 (the VDC)
    .word irq_timer             ; $FFFA the timer
    .word irq_stub              ; $FFFC NMI
    .word reset                 ; $FFFE reset

.segment "DATA"
    .incbin "data.bin"
