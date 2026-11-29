; @card 04:4BE6 player_shuffle_draw
; WHAT IT DOES: Draws a track of the disc at random that the shuffle has not yet played, and adds it to the
; program list; or says that every track has been drawn.
; HOW: The first and last tracks turned to binary (first at CardPlayerScratch). The last equal to
; CardPlayerProgramAt: all drawn, C set. Else the last at CardPlayerScratchB, and ex_rnd until a number from the
; first to the last comes; turned to packed decimal at CardPlayerScratch, it is looked for in the program list
; from place 0 to CardPlayerProgramAt. Found: the draw starts again from the first track. Not found: stored at
; place CardPlayerProgramAt, which goes up one, C clear.
; ex_rnd is called with the flags clear: I and D are 0 at the call, and its own N, Z and C replace the caller's
; in the byte it pushes, but V is as ex_bcdbin, ex_binbcd and the ex_rnd before leave it (clear unless a track
; number's high digit is not decimal, then the caller's). That V reaches only the flags byte ex_rnd pushes
; below the stack pointer, which nothing reads: not game state (Jeff, 2026-11-28), so it is not carried.
; WAITS: no.
; Entry: X (kept; pushed by ex_bcdbin and ex_binbcd). Exit: drawn: A the track, Y the place it went to, C 0.
; All drawn: A the last track in binary, C 1. X kept.
player_shuffle_draw:
    lda a:CardDiscFirstTrack
    jsr vec_ex_bcdbin
    sta z:CardPlayerScratch
    lda a:CardDiscFirstTrack+1
    jsr vec_ex_bcdbin
    cmp z:CardPlayerProgramAt
    beq player_shuffle_draw_at4
    sta z:CardPlayerScratchB
player_shuffle_draw_at0:
    jsr vec_ex_rnd
    cmp z:CardPlayerScratch
    bcc player_shuffle_draw_at0
    cmp z:CardPlayerScratchB
    beq player_shuffle_draw_at1
    bcs player_shuffle_draw_at0
player_shuffle_draw_at1:
    jsr vec_ex_binbcd
    sta z:CardPlayerScratch
    cly
player_shuffle_draw_at2:
    lda a:CardPlayerProgram,y
    cmp z:CardPlayerScratch
    beq player_shuffle_draw
    cpy z:CardPlayerProgramAt
    beq player_shuffle_draw_at3
    iny
    bra player_shuffle_draw_at2
player_shuffle_draw_at3:
    lda z:CardPlayerScratch
    sta a:CardPlayerProgram,y
    inc z:CardPlayerProgramAt
    clc
    rts
player_shuffle_draw_at4:
    sec
    rts
