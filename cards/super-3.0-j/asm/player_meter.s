; @card 04:50EF player_level_meter
; WHAT IT DOES: Samples both channels of the CD's sound and draws their level meters.
; HOW: For channel 0 then 1: cd_pcmrd until it answers for the channel wanted; the sample's size (a negative
; one negated) looked up in CardPlayerLevelSteps, the cells at most 80 (the peak the unlimited count);
; player_meter_row draws row 5 or 7.
; WAITS: until the PCM port has latched the channel wanted.
; Entry: A (the first latch). Exit: A 0, N 0, Z 1; X, Y, C, V as the last row leaves them.
player_level_meter:
    stz z:CardPlayerMeterSide
player_level_meter_at0:
    jsr CardVecCdPcmRead
    cmp z:CardPlayerMeterSide
    bne player_level_meter_at0
    sta z:CardPlayerPcmSide
    stx z:CardPlayerMeterLevel
    sty z:CardPlayerMeterLevelHi
    tya
    cmp #$80
    bcc player_level_meter_at1
    eor #$FF
    sta z:CardPlayerMeterLevelHi
    txa
    eor #$FF
    clc
    adc #$01
    sta z:CardPlayerMeterLevel
    cla
    adc z:CardPlayerMeterLevelHi
    sta z:CardPlayerMeterLevelHi
player_level_meter_at1:
    cly
    clx
player_level_meter_at2:
    lda a:CardPlayerLevelSteps,y
    iny
    sec
    sbc z:CardPlayerMeterLevel
    lda a:CardPlayerLevelSteps,y
    sbc z:CardPlayerMeterLevelHi
    bcs player_level_meter_at3
    iny
    inx
    cpx #$80
    bne player_level_meter_at2
player_level_meter_at3:
    stx z:CardPlayerMeterPeak
    stx z:CardPlayerMeterLevel
    cpx #$50
    bcc player_level_meter_at4
    lda #$50
    sta z:CardPlayerMeterLevel
player_level_meter_at4:
    ldx #$04
    lda z:CardPlayerPcmSide
    eor #$01
    asl a
    clc
    adc #$05
    tay
    lda z:CardPlayerPcmSide
    jsr player_meter_row
    lda z:CardPlayerMeterSide
    eor #$01
    beq player_level_meter_at5
    sta z:CardPlayerMeterSide
    bra player_level_meter_at0
player_level_meter_at5:
    rts

; @card 04:5615 player_meter_row
; WHAT IT DOES: Draws one meter's row of 16 cells.
; HOW: Whole level tiles for each 8 of the level, then the edge tile for the rest of the level joined to the
; peak's pixels; then whole peak tiles and an edge tile for the rest of the peak; empty tiles to the row's end.
; player_meter_step takes 8 pixels off both counts for each tile.
; WAITS: no.
; Entry: A the side, X the column, Y the row; the level and peak. Exit: A 0 and Z 1 when the row's count is
; done, X the edge pair; Y 0 or as left on the way.
player_meter_row:
    asl a
    sta z:CardPlayerMeterEdge
    jsr player_meter_address
    lda #$10
    sta z:CardPlayerMeterCells
    lda z:CardPlayerMeterLevel
    beq player_meter_row_at3
    lsr a
    lsr a
    lsr a
    tay
    beq player_meter_row_at1
player_meter_row_at0:
    lda #$63
    jsr player_meter_cell
    jsr player_meter_step
    dey
    bne player_meter_row_at0
player_meter_row_at1:
    lda z:CardPlayerMeterLevel
    beq player_meter_row_at3
    sta z:CardPlayerMeterLeft
    lda z:CardPlayerMeterPeak
    cmp #$08
    bcc player_meter_row_at2
    lda #$08
player_meter_row_at2:
    sta z:CardPlayerMeterRight
    ldx z:CardPlayerMeterEdge
    lda a:CardPlayerMeterEdgeTiles,x
    jsr player_meter_edge_tile
    jsr player_meter_cell
    stz z:CardPlayerMeterLevel
    jsr player_meter_step
player_meter_row_at3:
    lda z:CardPlayerMeterPeak
    beq player_meter_row_at6
    lsr a
    lsr a
    lsr a
    tay
    beq player_meter_row_at5
player_meter_row_at4:
    lda #$64
    jsr player_meter_cell
    jsr player_meter_step
    dey
    bne player_meter_row_at4
player_meter_row_at5:
    lda z:CardPlayerMeterPeak
    beq player_meter_row_at6
    sta z:CardPlayerMeterRight
    stz z:CardPlayerMeterLeft
    ldx z:CardPlayerMeterEdge
    lda a:CardPlayerMeterEdgeTiles+1,x
    jsr player_meter_edge_tile
    jsr player_meter_cell
player_meter_row_at6:
    lda z:CardPlayerMeterCells
    beq player_meter_row_at7
    ldx z:CardPlayerMeterEdge
    lda #$65
    jsr player_meter_cell
    bra player_meter_row_at6
player_meter_row_at7:
    rts

; @card 04:568A player_meter_step
; WHAT IT DOES: Takes a tile's 8 pixels off the level and the peak.
; HOW: The level, when not 0, less 8; the peak less 8, 0 when that is negative.
; WAITS: no.
; Entry: nothing. Exit: A the peak's result before the floor, N and Z from it, C no borrow, V from it.
player_meter_step:
    lda z:CardPlayerMeterLevel
    beq player_meter_step_at0
    sec
    sbc #$08
    sta z:CardPlayerMeterLevel
player_meter_step_at0:
    lda z:CardPlayerMeterPeak
    sec
    sbc #$08
    sta z:CardPlayerMeterPeak
    bpl player_meter_step_at1
    stz z:CardPlayerMeterPeak
player_meter_step_at1:
    rts

; @card 04:56A3 player_meter_edge_tile
; WHAT IT DOES: Builds the pattern of an edge tile from the pixel counts.
; HOW: MAWR at $3000 plus the tile times 16, then player_meter_edge_rows writes its words.
; WAITS: no.
; Entry: A the tile, CardPlayerMeterLeft and Right the pixel counts. Exit: A the tile and N and Z from it;
; X 0, Y 4, C 1.
player_meter_edge_tile:
    pha
    stz z:CardPlayerMeterPlane0
    asl a
    rol z:CardPlayerMeterPlane0
    asl a
    rol z:CardPlayerMeterPlane0
    asl a
    rol z:CardPlayerMeterPlane0
    asl a
    rol z:CardPlayerMeterPlane0
    pha
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    pla
    clc
    adc #$00
    sta a:VdcDataLo
    lda z:CardPlayerMeterPlane0
    adc #$30
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    jsr player_meter_edge_rows
    pla
    rts

; @card 04:56D4 player_meter_edge_rows
; WHAT IT DOES: Writes an edge tile's 16 words: two planes pairs of eight equal rows.
; HOW: Each pixel count becomes a row mask by CardPlayerMeterMasks, the second without the first's pixels;
; for each pair of planes CardPlayerMeterPlanes picks which masks each plane takes, and the word is written
; eight times.
; WAITS: no.
; Entry: the counts. Exit: A the last high byte, X 0, Y 4, C 1, N 0, Z 1.
player_meter_edge_rows:
    ldx z:CardPlayerMeterRight
    lda a:CardPlayerMeterMasks,x
    sta z:CardPlayerMeterRight
    ldx z:CardPlayerMeterLeft
    lda a:CardPlayerMeterMasks,x
    sta z:CardPlayerMeterLeft
    eor z:CardPlayerMeterRight
    sta z:CardPlayerMeterRight
    ldy #$00
player_meter_edge_rows_at0:
    stz z:CardPlayerMeterPlane0
    stz z:CardPlayerMeterPlane1
    lda a:CardPlayerMeterPlanes,y
    beq player_meter_edge_rows_at1
    lda z:CardPlayerMeterLeft
    sta z:CardPlayerMeterPlane0
player_meter_edge_rows_at1:
    lda a:CardPlayerMeterPlanes+1,y
    beq player_meter_edge_rows_at2
    lda z:CardPlayerMeterLeft
    sta z:CardPlayerMeterPlane1
player_meter_edge_rows_at2:
    lda a:CardPlayerMeterPlanes+4,y
    beq player_meter_edge_rows_at3
    lda z:CardPlayerMeterRight
    tsb z:CardPlayerMeterPlane0
player_meter_edge_rows_at3:
    lda a:CardPlayerMeterPlanes+5,y
    beq player_meter_edge_rows_at4
    lda z:CardPlayerMeterRight
    tsb z:CardPlayerMeterPlane1
player_meter_edge_rows_at4:
    ldx #$08
player_meter_edge_rows_at5:
    lda z:CardPlayerMeterPlane0
    sta a:VdcDataLo
    lda z:CardPlayerMeterPlane1
    sta a:VdcDataHi
    dex
    bne player_meter_edge_rows_at5
    iny
    iny
    cpy #$04
    bne player_meter_edge_rows_at0
    rts

; @card 04:5737 player_meter_cell
; WHAT IT DOES: Writes the next cell of a meter's row.
; HOW: The background word of tile $300 plus A in palette 2 at CardPlayerMeterAt, which goes on one; one off
; CardPlayerMeterCells.
; WAITS: no.
; Entry: A the tile. Exit: A the word's high byte, N and Z from the count left, C and V from the addition.
player_meter_cell:
    pha
    lda #$00
    sta z:CardVdcReg
    sta a:VdcAddress
    lda z:CardPlayerMeterAt
    sta a:VdcDataLo
    lda z:CardPlayerMeterAtHi
    sta a:VdcDataHi
    lda #$02
    sta z:CardVdcReg
    sta a:VdcAddress
    pla
    clc
    adc #$00
    sta a:VdcDataLo
    lda #$03
    adc #$00
    and #$0F
    ora #$20
    sta a:VdcDataHi
    inc z:CardPlayerMeterAt
    bne player_meter_cell_at0
    inc z:CardPlayerMeterAtHi
player_meter_cell_at0:
    dec z:CardPlayerMeterCells
    rts

; @card 04:576B player_meter_address
; WHAT IT DOES: Makes the VRAM address of column X, row Y.
; HOW: Y shifted down into a pair (times 32), the column's six bits set in the low byte.
; WAITS: no.
; Entry: X, Y. Exit: the address at CardPlayerMeterAt; A the column's bits; C from the last shift; N and V from
; the low byte before the bits were set, Z from its AND with them.
player_meter_address:
    stz z:CardPlayerMeterAt
    sty z:CardPlayerMeterAtHi
    lsr z:CardPlayerMeterAtHi
    ror z:CardPlayerMeterAt
    lsr z:CardPlayerMeterAtHi
    ror z:CardPlayerMeterAt
    lsr z:CardPlayerMeterAtHi
    ror z:CardPlayerMeterAt
    txa
    and #$3F
    tsb z:CardPlayerMeterAt
    rts
