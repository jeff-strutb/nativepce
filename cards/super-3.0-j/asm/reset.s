; @card 00:E0F3 card_reset
; WHAT IT DOES: The card's reset. Starts the card up and shows the start screen. Select: the backup memory manager. Run:
; the disc's boot program, or with no data track the CD player; a load that fails says so and shows the screen again.
; HOW: SEI, CSH, CLD, the stack from $FF, I/O at MPR0 and work RAM at MPR1, the CD RAM at MPR2-6, bank 1 at MPR6 and
; card_boot_init. start_screen's A picks: 1 bank 3 and the manager (which comes back through $E000); 0 cd_contnts,
; check_boot_disc; C 0 from it card_start_player, which it runs into.
; WAITS: yes, on the user and the drive.
; Entry: Y (only pushed, by card_boot_init's block moves, below the stack pointer: not carried when the manager comes
; back). Exit: does not return.
card_reset:
    sei
    csh
    cld
    ldx #$FF
    txs
    txa
    tam #$01
    lda #$F8
    tam #$02
    bsr map_boot_ram
    lda #$01
    tam #$40
    jsr card_boot_init
card_reset_at0:
    jsr start_screen
    tax
    beq card_reset_at1
    bsr map_boot_ram
    lda #$03
    tam #$40
    jmp bm_manager
card_reset_at1:
    jsr cd_contnts
    bsr check_boot_disc
    bcc card_start_player
    lda #$01
    tam #$40
    jsr print_load_error
    jsr reset_cd_unit
    jmp card_reset_at0

; @card 00:E12C card_start_player
; WHAT IT DOES: Starts the CD player in banks 4-8.
; HOW: map_five_banks 4 and a JMP to $4000, player_main.
; WAITS: as player_main.
; Entry: nothing (card_reset runs into it when the disc has no data track; the CD+G player in bank $17 jumps here
; to go back to the CD player). Exit: does not return.
card_start_player:
    lda #$04
    bsr map_five_banks
    jmp CardProgramEntry

; @card 00:E133 card_start_program17
; WHAT IT DOES: Starts the program in banks $17-$1B, the CD+G player, which the CD player goes to.
; HOW: map_five_banks $17 and a JMP to cdg_start ($4000).
; WAITS: as cdg_start.
; Entry: nothing. Exit: does not return.
card_start_program17:
    lda #$17
    bsr map_five_banks
    jmp cdg_start

; @card 00:EBEC cd_exec
; WHAT IT DOES: Reads as cd_read and runs what it read at _BX; a read that fails resets the card.
; HOW: _BX kept in CardExec, cd_read; on a result other than 0 a JMP to the reset; else the stack emptied and a JMP to
; CardExec's address.
; WAITS: as cd_read.
; Entry: cd_read's arguments, X; Y for the reset's. Exit: does not return.
cd_exec:
    lda z:CardBl
    sta a:CardExecLo
    lda z:CardBh
    sta a:CardExecHi
    bsr cd_read
    cmp #$00
    beq cd_exec_at0
    jmp card_reset
cd_exec_at0:
    ldx #$FF
    txs
    jmp (CardExecLo)

; @card 03:CF78 bm_manager
; WHAT IT DOES: The backup memory manager: sets its screen up and runs it until the menu's exit.
; HOW: bm_screen_init, then each frame ex_vsync, bm_pad_repeat, bm_move_cursor, bm_act, ex_satclr, bm_draw_cursors and
; ex_sprdma, until CardMgrScreen is $FF; then a JMP to $E000, which the C leaves to the reset by returning.
; WAITS: yes, on the user, through ex_vsync.
; Entry: bank 3 at MPR6, X (pushed by a block move). Exit: to the reset.
bm_manager:
    jsr bm_screen_init
bm_manager_at0:
    jsr vec_ex_vsync
    jsr bm_pad_repeat
    jsr bm_move_cursor
    jsr bm_act
    jsr vec_ex_satclr
    jsr bm_draw_cursors
    jsr vec_ex_sprdma
    lda a:CardMgrScreen
    cmp #$FF
    bne bm_manager_at0
    jmp vec_cd_boot
