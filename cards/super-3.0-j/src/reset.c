/*
 * The card's reset, and cd_exec, which goes to it when its read fails.
 *
 * The reset ends in a program: the backup memory manager (bank 3), which comes back to the reset when it is left; the CD
 * player (bank 4, player_main); the program in bank $17, which has no C yet; or the disc's boot program, run by
 * check_boot_disc.
 */
#include "card.h"
#include "card_access.h"
#include "syscard.h"

enum {
    IO_MPR_BIT = 0x01, RAM_MPR_BIT = 0x02, IO_BANK = 0xFF, RAM_BANK = 0xF8, BOOT_BANK = 1, MANAGER_BANK = 3,
    PLAYER_BANKS = 0x04, PROGRAM17_BANKS = 0x17, PROGRAM_ENTRY = 0x4000, BOOT_A = 1, STACK_TOP = 0xFF
};

/* SEI, CLD and TXS from $FF: the CPU's state as the card starts. */
static void start_cpu_shim(void)
{
    sei();
    abi_flag(P_D, false);
    cpu.s = STACK_TOP;
}

/*
 * @card 00:E0F3 card_reset
 * WHAT IT DOES: The card's reset. Starts the card up and shows the start screen. Select: the backup memory manager. Run:
 * the disc's boot program, or with no data track the CD player; a load that fails says so and shows the screen again.
 * HOW: SEI, CSH, CLD, the stack from $FF, I/O at MPR0 and work RAM at MPR1, the CD RAM at MPR2-6, bank 1 at MPR6 and
 * card_boot_init. start_screen's A picks: 1 bank 3 and the manager (which comes back through $E000); 0 cd_contnts,
 * check_boot_disc; C 0 from it card_start_player, which it runs into.
 * WAITS: yes, on the user and the drive.
 * Entry: Y (only pushed, by card_boot_init's block moves, below the stack pointer: not carried when the manager comes
 * back). Exit: does not return.
 */
void card_reset(uint8_t y)
{
    for (;;) {
        bool left = false;

        start_cpu_shim();
        csh();
        tam(IO_MPR_BIT, IO_BANK);
        tam(RAM_MPR_BIT, RAM_BANK);
        jsr_push(0xE102);
        (void)map_boot_ram();
        jsr_pop();
        tam(MPR6, BOOT_BANK);
        jsr_push(0xE109);
        (void)card_boot_init(BOOT_A, STACK_TOP, y);
        jsr_pop();
        while (!left) {
            CardExit screen;
            CardExit disc;
            CardExit boot;
            uint8_t screen_y;

            jsr_push(0xE10C);
            screen = start_screen();
            jsr_pop();
            if (screen.a != 0) {
                /* select: the manager, until it is left; its JMP to $E000 starts the card again */
                jsr_push(0xE111);
                (void)map_boot_ram();
                jsr_pop();
                tam(MPR6, MANAGER_BANK);
                bm_manager(screen.a);
                left = true;
                continue;
            }
            screen_y = screen.y;
            jsr_push(0xE11B);
            disc = cd_contnts(0, 0);
            jsr_pop();
            jsr_push(0xE11D);
            boot = check_boot_disc(disc.a, disc.set_x ? disc.x : 0, disc.set_y ? disc.y : screen_y);
            jsr_pop();
            if (!boot.c) {
                /* no data track: the CD player */
                card_start_player();
                return;
            }
            tam(MPR6, BOOT_BANK);
            jsr_push(0xE126);
            (void)print_load_error();
            jsr_pop();
            jsr_push(0xE129);
            (void)reset_cd_unit();
            jsr_pop();
        }
    }
}

void abi_card_reset(void)
{
    card_reset(cpu.y);
}

/*
 * @card 00:E12C card_start_player
 * WHAT IT DOES: Starts the CD player in banks 4-8.
 * HOW: map_five_banks 4 and a JMP to $4000, player_main.
 * WAITS: as player_main.
 * Entry: nothing (card_reset runs into it when the disc has no data track; the CD+G player in bank $17 jumps here
 * to go back to the CD player). Exit: does not return.
 */
void card_start_player(void)
{
    jsr_push(0xE130);
    (void)map_five_banks(PLAYER_BANKS);
    jsr_pop();
    player_main();  /* the JMP to $4000 */
}

void abi_card_start_player(void)
{
    card_start_player();
}

/*
 * @card 00:E133 card_start_program17
 * WHAT IT DOES: Starts the program in banks $17-$1B, which the CD player goes to.
 * HOW: map_five_banks $17 and a JMP to $4000, which has no C yet.
 * WAITS: no.
 * Entry: nothing. Exit: does not return.
 */
void card_start_program17(void)
{
    jsr_push(0xE137);
    (void)map_five_banks(PROGRAM17_BANKS);
    jsr_pop();
    call_original_at(0xE137, PROGRAM_ENTRY);
}

void abi_card_start_program17(void)
{
    card_start_program17();
}

/* LDX #$FF, TXS: the stack emptied before the program's code is entered, with A 0 from the read's result. */
static void enter_loaded_shim(void)
{
    cpu.a = 0;
    cpu.x = STACK_TOP;
    cpu.s = STACK_TOP;
    abi_flag(P_C, true);    /* from the CMP #0 that found the read good */
    abi_nz(STACK_TOP);
}

/*
 * @card 00:EBEC cd_exec
 * WHAT IT DOES: Reads as cd_read and runs what it read at _BX; a read that fails resets the card.
 * HOW: _BX kept in CardExec, cd_read; on a result other than 0 a JMP to the reset; else the stack emptied and a JMP to
 * CardExec's address.
 * WAITS: as cd_read.
 * Entry: cd_read's arguments, X; Y for the reset's. Exit: does not return.
 */
void cd_exec(uint8_t x, uint8_t y)
{
    uint8_t value;
    uint8_t low;
    uint8_t high;
    CdRead read;

    value = RD8(CZP->b.lo);
    WR8(CRAM->exec_address.lo, value);
    value = RD8(CZP->b.hi);
    WR8(CRAM->exec_address.hi, value);
    jsr_push(0xEBF8);
    read = cd_read(value, x);
    jsr_pop();
    if (cd_read_result(read) != 0) {
        card_reset(y);
        return;
    }
    enter_loaded_shim();
    low = RD8(CRAM->exec_address.lo);
    high = RD8(CRAM->exec_address.hi);
    call_original_at(0xEC02, (uint16_t)(low | (high << 8)));
}

void abi_cd_exec(void)
{
    cd_exec(cpu.x, cpu.y);
}
