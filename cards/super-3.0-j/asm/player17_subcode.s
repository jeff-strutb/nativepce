; @card 17:54BB cdg_subcode_stop
; WHAT IT DOES: Stops the CD unit's interrupts and empties the ring.
; HOW: The subcode port read (a byte waiting is taken), the unit's interrupt control 0; then cdg_ring_reset, which
; it runs into.
; WAITS: no.
; Entry: nothing. Exit: as cdg_ring_reset; A the byte read.
cdg_subcode_stop:
    lda a:CdSubcode
    stz a:CdIrqControl

; @card 17:54C1 cdg_ring_reset
; WHAT IT DOES: Empties the ring and stops keeping subcode bytes.
; HOW: CardCdgRingIn, CardCdgRingOut, CardCdgInGroup, CardCdgGroupAt, CardCdgTaking and CardCdgPackOfGroup cleared.
; WAITS: no.
; Entry: nothing. Exit: every register and flag kept (cdg_item_stop stores the A it was called with).
cdg_ring_reset:
    stz z:CardCdgRingIn
    stz z:CardCdgRingOut
    stz z:CardCdgInGroup
    stz z:CardCdgGroupAt
    stz z:CardCdgTaking
    stz z:CardCdgPackOfGroup
    rts

; @card 17:54CE cdg_subcode_start
; WHAT IT DOES: Starts keeping subcode bytes.
; HOW: CardCdgTaking 1 and the CD unit's subcode interrupt on.
; WAITS: no.
; Entry: nothing. Exit: A $10.
cdg_subcode_start:
    lda #$01
    sta z:CardCdgTaking
    lda #$10
    sta a:CdIrqControl
    rts

; @card 17:54D8 cdg_cd_irq
; WHAT IT DOES: The program's CD interrupt handler.
; HOW: A, X and Y pushed, cdg_take_subcode, the registers pulled, RTI.
; WAITS: no.
; Entry: interrupt, through $2200. Exit: RTI, every register as it was.
cdg_cd_irq:
    pha
    phx
    phy
    jsr cdg_take_subcode
    ply
    plx
    pla
    rti

; @card 17:54E2 cdg_take_subcode
; WHAT IT DOES: Takes a subcode byte from the CD unit, and keeps it in the group being read.
; HOW: Only when the unit's interrupt status says a subcode byte is ready: it is read (which acknowledges it) into
; CardCdgSubcodeLast. Only while CardCdgTaking: in a group, it is stored at CardCdgGroupAt in CardCdgGroupIn, and
; after the 96th the group ends and cdg_store_group puts it in the ring; out of one, a byte with bit 7 set (a sync)
; starts one.
; WAITS: no.
; Entry: nothing. Exit: as the path leaves them.
cdg_take_subcode:
    lda a:CdIrqStatus
    and #$10
    beq cdg_take_subcode_at1
    ldx a:CdSubcode
    stx z:CardCdgSubcodeLast
    lda z:CardCdgTaking
    beq cdg_take_subcode_at1
    lda z:CardCdgInGroup
    beq cdg_take_subcode_at0
    ldy z:CardCdgGroupAt
    txa
    sta a:CardCdgGroupIn,y
    inc z:CardCdgGroupAt
    cpy #$5F
    bne cdg_take_subcode_at1
    stz z:CardCdgInGroup
    jsr cdg_store_group
    bra cdg_take_subcode_at1
cdg_take_subcode_at0:
    txa
    and #$80
    beq cdg_take_subcode_at1
    stz z:CardCdgGroupAt
    inc z:CardCdgInGroup
cdg_take_subcode_at1:
    rts

; @card 17:5513 cdg_store_group
; WHAT IT DOES: Stores the group just read in the ring, in the slot CardCdgRingIn, and moves on to the next slot.
; HOW: The slot times 3 (read twice), shifted into CardCdgRingInAt by three LSR and ROR: the slot times 96; plus
; CardCdgRing. The 96 bytes copied; CardCdgRingIn one on, in 0 to 63, and compared with CardCdgRingOut (a full ring
; is not checked for: the compare is not acted on). The SEC and RTS after it, at $554A, are cdg_ring_take's way out.
; WAITS: no.
; Entry: nothing. Exit: A the next slot, Y 96; N, Z and C from the compare.
cdg_store_group:
    lda z:CardCdgRingIn
    asl a
    clc
    adc z:CardCdgRingIn
    stz z:CardCdgRingInAt
    lsr a
    ror z:CardCdgRingInAt
    lsr a
    ror z:CardCdgRingInAt
    lsr a
    ror z:CardCdgRingInAt
    sta z:CardCdgRingInAtHi
    lda z:CardCdgRingInAt
    clc
    adc #$D0
    sta z:CardCdgRingInAt
    lda z:CardCdgRingInAtHi
    adc #$24
    sta z:CardCdgRingInAtHi
    cly
cdg_store_group_at0:
    lda a:CardCdgGroupIn,y
    sta (CardCdgRingInAt),y
    iny
    cpy #$60
    bne cdg_store_group_at0
    lda z:CardCdgRingIn
    inc a
    and #$3F
    sta z:CardCdgRingIn
    cmp z:CardCdgRingOut
    bne cdg_store_group_at1
cdg_store_group_at1:
    rts
cdg_ring_take_at0:
    sec
    rts

; @card 17:554C cdg_ring_take
; WHAT IT DOES: Takes the next group out of the ring into the window's newest place, or says the ring is empty.
; HOW: CardCdgRingIn equal to CardCdgRingOut: empty, C set (the SEC and RTS at $554A). Else the slot CardCdgRingOut
; (read twice) times 96 into CardCdgRingOutAt, as cdg_store_group works it out; its 96 bytes copied to
; CardCdgWindow+192; CardCdgRingOut one on, in 0 to 63; C clear.
; WAITS: no.
; Entry: nothing. Exit: C 1 empty (A the slot, Z 1); C 0 taken (A the next slot, Y 96).
cdg_ring_take:
    lda z:CardCdgRingIn
    cmp z:CardCdgRingOut
    beq cdg_ring_take_at0
    lda z:CardCdgRingOut
    asl a
    clc
    adc z:CardCdgRingOut
    stz z:CardCdgRingOutAt
    lsr a
    ror z:CardCdgRingOutAt
    lsr a
    ror z:CardCdgRingOutAt
    lsr a
    ror z:CardCdgRingOutAt
    sta z:CardCdgRingOutAtHi
    lda z:CardCdgRingOutAt
    clc
    adc #$D0
    sta z:CardCdgRingOutAt
    lda z:CardCdgRingOutAtHi
    adc #$24
    sta z:CardCdgRingOutAtHi
    cly
cdg_ring_take_at1:
    lda (CardCdgRingOutAt),y
    sta a:CardCdgWindow+192,y
    iny
    cpy #$60
    bne cdg_ring_take_at1
    lda z:CardCdgRingOut
    inc a
    and #$3F
    sta z:CardCdgRingOut
    clc
    rts

; @card 17:5586 cdg_take_q
; WHAT IT DOES: Takes the Q subchannel out of the newest group, and keeps it if its CRC holds and it gives the place.
; HOW: Through CardCdgQAt over the group at CardCdgWindow+192: each byte's bit 6 rotated into CardCdgQ, eight to a
; byte, and the byte left with its six bits R to W. The CRC (x^16 + x^12 + x^5 + 1) of the first ten bytes, in
; CardCdgCrc; when it is the inverse of the last two and the address bits (bit 1 of the first byte) do not say a
; catalogue or ISRC number, the ten bytes are copied to CardCdgSubq.
; WAITS: no.
; Entry: nothing. Exit: as the path's last step.
cdg_take_q:
    lda #$70
    sta z:CardCdgQAt
    lda #$24
    sta z:CardCdgQAtHi
    clx
cdg_take_q_at0:
    ldy #$08
cdg_take_q_at1:
    lda (CardCdgQAt)
    asl a
    asl a
    rol a:CardCdgQ,x
    lda (CardCdgQAt)
    and #$3F
    sta (CardCdgQAt)
    inc z:CardCdgQAt
    bne cdg_take_q_at2
    inc z:CardCdgQAtHi
cdg_take_q_at2:
    dey
    bne cdg_take_q_at1
    inx
    cpx #$0C
    bne cdg_take_q_at0
    clx
    stz z:CardCdgCrc
    stz z:CardCdgCrcLo
cdg_take_q_at3:
    lda a:CardCdgQ,x
    eor z:CardCdgCrc
    sta z:CardCdgCrc
    ldy #$08
cdg_take_q_at4:
    asl z:CardCdgCrcLo
    rol z:CardCdgCrc
    bcc cdg_take_q_at5
    lda z:CardCdgCrc
    eor #$10
    sta z:CardCdgCrc
    lda z:CardCdgCrcLo
    eor #$21
    sta z:CardCdgCrcLo
cdg_take_q_at5:
    dey
    bne cdg_take_q_at4
    inx
    cpx #$0A
    bne cdg_take_q_at3
    lda z:CardCdgCrc
    eor a:CardCdgQ+10
    eor #$FF
    bne cdg_take_q_at7
    lda z:CardCdgCrcLo
    eor a:CardCdgQ+11
    eor #$FF
    bne cdg_take_q_at7
    lda a:CardCdgQ
    and #$02
    bne cdg_take_q_at7
    clx
cdg_take_q_at6:
    lda a:CardCdgQ,x
    sta a:CardCdgSubq,x
    inx
    cpx #$0A
    bne cdg_take_q_at6
cdg_take_q_at7:
    rts

; @card 17:55FA cdg_next_pack
; WHAT IT DOES: Deinterleaves the next pack of the subcode to where CardCdgPackTo points; or says there is none.
; HOW: CardCdgPackOfGroup kept in 0 to 3. At pack 0 a new group is wanted: unless the ring was last found empty,
; the window is moved on a group (its newest two groups copied over the oldest two); cdg_ring_take (empty:
; CardCdgRingWasEmpty 1, C set) and cdg_take_q. Then CardCdgRingWasEmpty 0, and the pack's 24 symbols, eight at a
; time, each from a group of the window 24 bytes on from the one before, from the pack's start in
; CardCdgPackStarts plus the symbol's place; CardCdgPackOfGroup one on, C clear.
; WAITS: no.
; Entry: CardCdgPackTo. Exit: C 1 none, C 0 deinterleaved (Y 24).
cdg_next_pack:
    lda z:CardCdgPackOfGroup
    and #$03
    sta z:CardCdgPackOfGroup
    bne cdg_next_pack_at3
    lda z:CardCdgRingWasEmpty
    bne cdg_next_pack_at1
    clx
cdg_next_pack_at0:
    lda a:CardCdgWindow+96,x
    sta a:CardCdgWindow,x
    inx
    cpx #$C0
    bcc cdg_next_pack_at0
cdg_next_pack_at1:
    jsr cdg_ring_take
    bcc cdg_next_pack_at2
    lda #$01
    sta z:CardCdgRingWasEmpty
    sec
    rts
cdg_next_pack_at2:
    jsr cdg_take_q
cdg_next_pack_at3:
    stz z:CardCdgRingWasEmpty
    ldx z:CardCdgPackOfGroup
    lda a:CardCdgPackStarts,x
    tax
    cly
cdg_next_pack_at4:
    lda a:CardCdgWindow+24,x
    sta (CardCdgPackTo),y
    inx
    iny
    lda a:CardCdgWindow+48,x
    sta (CardCdgPackTo),y
    inx
    iny
    lda a:CardCdgWindow+72,x
    sta (CardCdgPackTo),y
    inx
    iny
    lda a:CardCdgWindow+96,x
    sta (CardCdgPackTo),y
    inx
    iny
    lda a:CardCdgWindow+120,x
    sta (CardCdgPackTo),y
    inx
    iny
    lda a:CardCdgWindow+144,x
    sta (CardCdgPackTo),y
    inx
    iny
    lda a:CardCdgWindow+168,x
    sta (CardCdgPackTo),y
    inx
    iny
    lda a:CardCdgWindow+192,x
    sta (CardCdgPackTo),y
    inx
    iny
    cpy #$18
    bcc cdg_next_pack_at4
    inc z:CardCdgPackOfGroup
    clc
    rts
