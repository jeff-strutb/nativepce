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
.setcpu "huc6280"

VdcPort      = $0000            ; write: register select; read: status
VdcDataLo    = $0002
VdcDataHi    = $0003
VceDataLo    = $0404
VceDataHi    = $0405
TimerControl = $0C01
IrqDisable   = $1402

stp  = $00                      ; the step pointer (zero page is $2000 with RAM at $2000)
dp   = $02                      ; the data pointer, $4000-$5FFF (bank in MPR2)
cnt  = $04
tgt  = $06
bank = $07
vlo  = $08
vhi  = $09
tmp  = $0A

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
    lda #$07
    sta a:IrqDisable            ; IRQ2, IRQ1 (the VDC) and the timer masked
    stz a:TimerControl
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
    .word op_end, op_vdcreg, op_stream, op_fill, op_poke, op_wait, op_copy

getb:
    lda (stp)
    inc z:stp
    bne :+
    inc z:stp+1
:   rts

op_end:
    bra op_end

op_vdcreg:
    jsr getb
    sta a:VdcPort
    jsr getb
    sta a:VdcDataLo
    jsr getb
    sta a:VdcDataHi
    jmp next

; select the VDC's write register when the target is the VDC
target:
    jsr getb
    sta z:tgt
    cmp #$00                    ; getb's flags are its pointer's, not the byte's
    bne :+
    lda #$02
    sta a:VdcPort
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
    lda z:vlo
    sta a:VdcDataLo
    lda z:vhi
    sta a:VdcDataHi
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

irq_stub:
    rti

steps:
    .include "steps.inc"

.segment "VECTORS"
    .word irq_stub              ; $FFF6 IRQ2 and BRK
    .word irq_stub              ; $FFF8 IRQ1 (the VDC)
    .word irq_stub              ; $FFFA the timer
    .word irq_stub              ; $FFFC NMI
    .word reset                 ; $FFFE reset

.segment "DATA"
    .incbin "data.bin"
