/*
 * The backup memory manager's screen, in bank 3 at $C000: what the reset goes to ($CF78) when the start screen ends with
 * select. A menu (the files, format, exit), a list of the files with their sizes, twenty to a page, and the questions before
 * a format and a delete. CardMgrScreen says which of the six screens is up; two cursors are drawn as sprites.
 */
#include "card.h"
#include "card_access.h"
#include "syscard.h"

enum {
    SCREEN_MENU = 0, SCREEN_FORMAT_ASK = 1, SCREEN_LIST = 2, SCREEN_DELETE_ASK = 3, SCREEN_FORMATTED = 4, SCREEN_DELETED = 5,
    SCREEN_EXIT = 0xFF, NO_FILES = 0xFF, PADS = 5, REPEAT_FIRST = 0x1C, REPEAT_NEXT = 4,
    PAD_I = 0x01, PAD_II = 0x02, PAD_RUN = 0x08, PAD_UP = 0x10, PAD_RIGHT = 0x20, PAD_DOWN = 0x40, PAD_LEFT = 0x80,
    PAGE_FILES = 0x14, COLUMN_FILES = 0x0A, MENU_LAST = 2,
    VDC_REG_MAWR = 0x00, VDC_REG_VWR = 0x02, TEXT_END = 0xFF, LINE_ADDRESS = 0x2800, FILE_ADDRESS = 0x2820,
    BLANK_TILE = 0x20, TEXT_ATTRIBUTE = 0x02, ERROR_TILE = 0x7F, NAME_FIRST = 2, NAME_LINE_AT = 8, NAME_BYTES = 10, ROW_WORDS = 0x0E,
    HUNDRED = 100, TEN = 10, DIGIT_ZERO = 0x30, DIGITS = 3,
    TILES_VRAM = 0x3000, TILES_BYTES = 0x100, GLYPHS_VRAM = 0x3080, GLYPH_VRAM_STEP = 0x40, GLYPH_BUFFER = 0x4000,
    GLYPH_QUARTERS = 4, GLYPH_HALF_ROWS = 0x10, COLORS = 0xD689, SPRITE_COLOR_SETS = 2, COLOR_WRITE = 2,
    STATE_BYTES = 8, LINE_BYTES = 0x20, FILES_COUNT_ALL = 0xFF, PASSWORD = 0xD94F,
    TEXT_DELETE_ASK = 0x0A, TEXT_DELETE_NO = 0x09, TEXT_DELETED = 0x0D, TEXT_DELETE_FAILED = 0x0E, TEXT_NO_FILES = 0x0F,
    CURSOR_SPRITE_X = 0x20, CURSOR_SPRITE_Y = 0x40, CURSOR_PATTERN = 0x80, CURSOR_PATTERN_WIDE = 0x82, CURSOR_WIDE = 2,
    CURSOR_PATTERN_HIGH = 1, CURSOR_STEP = 0x10,
    /* the arguments the backup calls find in A, which they only keep */
    A_FILES = 0x28, A_READ = 0x01, A_FORMAT = 0xD9
};

static void select_vdc_register(uint8_t reg)
{
    WR8(CZP->vdc_reg, reg);
    WR8(CVDC->addr, reg);
}

/* _AL and _AH, or _BL and _BH: the low byte written first, as the assembly does. */
static void set_a_args(uint16_t value)
{
    WR8(CZP->a.lo, (uint8_t)value);
    WR8(CZP->a.hi, (uint8_t)(value >> 8));
}

static void set_b_args(uint16_t value)
{
    WR8(CZP->b.lo, (uint8_t)value);
    WR8(CZP->b.hi, (uint8_t)(value >> 8));
}

/* The word of a table of code addresses at an index, low byte then high, as JMP (table,X) reads it. */
static uint16_t table_word(uint16_t table, uint8_t index)
{
    uint8_t low = RD8_IDX(table, index);
    uint8_t high = RD8_IDX((uint16_t)(table + 1), index);

    return (uint16_t)(low | (high << 8));
}

/*
 * @card 03:CF78 bm_manager
 * WHAT IT DOES: The backup memory manager: sets its screen up and runs it until the menu's exit.
 * HOW: bm_screen_init, then each frame ex_vsync, bm_pad_repeat, bm_move_cursor, bm_act, ex_satclr, bm_draw_cursors and
 * ex_sprdma, until CardMgrScreen is $FF; then a JMP to $E000, which the C leaves to the reset by returning.
 * WAITS: yes, on the user, through ex_vsync.
 * Entry: bank 3 at MPR6, X (pushed by a block move). Exit: to the reset.
 */
void bm_manager(uint8_t x)
{
    jsr_push(0xCF7B);
    bm_screen_init(x);
    jsr_pop();
    do {
        jsr_push(0xCF7E);
        (void)vec_ex_vsync();
        jsr_pop();
        jsr_push(0xCF81);
        bm_pad_repeat();
        jsr_pop();
        jsr_push(0xCF84);
        bm_move_cursor();
        jsr_pop();
        jsr_push(0xCF87);
        bm_act();
        jsr_pop();
        jsr_push(0xCF8A);
        (void)vec_ex_satclr();
        jsr_pop();
        jsr_push(0xCF8D);
        bm_draw_cursors();
        jsr_pop();
        jsr_push(0xCF90);
        (void)vec_ex_sprdma();
        jsr_pop();
    } while (RD8(CMGR->screen) != SCREEN_EXIT);
}

void abi_bm_manager(void)
{
    bm_manager(cpu.x);
}

/*
 * @card 03:CF9A bm_pad_repeat
 * WHAT IT DOES: Makes the manager's own button repeat: a pad's buttons count when first held, again 28 frames later,
 * then every 4 frames.
 * HOW: For the five pads, CardPadNow to CardMgrPadRepeat; the pad's timer starts at $1C or is counted down, and the
 * buttons are cleared unless it just started or ran out (then 4). No buttons held clears the timer.
 * WAITS: no.
 * Entry: CardPadNow. Exit: nothing a caller reads.
 */
void bm_pad_repeat(void)
{
    for (uint8_t pad = 0; pad < PADS; pad++) {
        uint8_t held = RD8(CRAM->pad_now[pad]);
        bool counts = false;

        WR8(CMGR->pad[pad], held);
        if (held == 0) {
            WR8(CMGR->pad_timer[pad], 0);
        } else if (RD8(CMGR->pad_timer[pad]) == 0) {
            WR8(CMGR->pad_timer[pad], REPEAT_FIRST);
            counts = true;
        } else if (DEC8(CMGR->pad_timer[pad]) == 0) {
            WR8(CMGR->pad_timer[pad], REPEAT_NEXT);
            counts = true;
        }
        if (!counts) {
            WR8(CMGR->pad[pad], 0);
        }
    }
}

void abi_bm_pad_repeat(void)
{
    bm_pad_repeat();
}

/*
 * @card 03:CFC9 bm_draw_file_row
 * WHAT IT DOES: Draws one row of the file list: the file's number, name and place, or a blank row past the last file.
 * HOW: The line cleared. Past the count (or none) only the row's number is used to place it. Else bm_files gets file A+1;
 * its _BX moves to _AX and bm_read takes the file's first byte into CardPointerLo, marking the row with tile $7F if it
 * fails; the ten name bytes go in the line, then the number in three digits.
 * WAITS: as bm_files and bm_read.
 * Entry: A the file from 0, X (pushed by the block move). Exit: nothing a caller reads.
 */
void bm_draw_file_row(uint8_t row, uint8_t x)
{
    uint8_t count;
    uint8_t number;

    WR8(CZP->a.lo, row);
    jsr_push(0xCFCE);
    bm_clear_line();
    jsr_pop();
    count = RD8(CMGR->files);
    if (count != NO_FILES && count > RD8(CZP->a.lo)) {
        BackupAccess files;
        BackupAccess read;
        uint8_t y = LINE_BYTES;

        number = RD8(CZP->a.lo);
        push8(number);
        WR8(CZP->a.lo, (uint8_t)(number + 1));
        set_b_args(FILE_ADDRESS);
        jsr_push(0xCFF1);
        files = vec_bm_files(A_FILES);
        jsr_pop();
        if (files.exit.set_x) {
            x = files.exit.x;
        }
        if (files.exit.set_y) {
            y = files.exit.y;
        }
        /* TII $20FA,$20F8,2: _BX to _AX, with Y, A (bm_files' result) and X on the stack around it */
        push8(y);
        push8(files.result);
        push8(x);
        for (unsigned i = 0; i < 2; i++) {
            uint8_t byte = rd8((uint16_t)(ADDR_OF(CZP->b.lo) + i));

            wr8((uint16_t)(ADDR_OF(CZP->a.lo) + i), byte);
        }
        (void)pull8();
        (void)pull8();
        (void)pull8();
        set_b_args(ADDR_OF(CZP->pointer.lo));
        WR8(CZP->c.lo, 1);
        WR8(CZP->c.hi, 0);
        WR8(CZP->d.lo, 0);
        WR8(CZP->d.hi, 0);
        jsr_push(0xD00D);
        read = vec_bm_read(A_READ);
        jsr_pop();
        if (read.result != 0) {
            WR8(CMGR->line[6], ERROR_TILE);
            WR8(CMGR->line[7], TEXT_ATTRIBUTE);
        }
        for (uint8_t i = 0; i < NAME_BYTES; i++) {
            uint8_t from = (uint8_t)(NAME_FIRST + i);
            uint8_t to = (uint8_t)(NAME_LINE_AT + 2 * i);
            uint8_t byte = RD8(CMGR->file[from]);

            WR8(CMGR->line[to], byte);
        }
        number = pull8();
        WR8(CZP->a.lo, number);
        jsr_push(0xD031);
        bm_decimal((uint8_t)(number + 1));
        jsr_pop();
        for (unsigned i = 0; i < DIGITS; i++) {
            uint8_t digit = (uint8_t)(DIGITS - 1 - i);
            uint8_t to = (uint8_t)(2 * i);
            uint8_t value = RD8(CMGR->file[digit]);

            WR8(CMGR->line[to], (uint8_t)(value + DIGIT_ZERO));
        }
    }
    number = RD8(CZP->a.lo);
    bm_draw_row_number(number);
}

void abi_bm_draw_file_row(void)
{
    bm_draw_file_row(cpu.a, cpu.x);
}

/*
 * @card 03:D047 bm_draw_row_number
 * WHAT IT DOES: Writes the line built in CardMgrLine at the screen place of file A: two columns of ten rows.
 * HOW: bm_decimal; the tens digit's low bit picks the column, the ones digit the row; 14 words from CardMgrLine.
 * WAITS: no.
 * Entry: A the file. Exit: nothing a caller reads.
 */
void bm_draw_row_number(uint8_t row)
{
    uint8_t digit;
    uint8_t value;

    jsr_push(0xD04A);
    bm_decimal(row);
    jsr_pop();
    digit = (uint8_t)(RD8(CMGR->file[1]) & 1);
    value = RD8_IDX(COL(CMGRT->columns), digit);
    WR8(CZP->a.lo, value);
    digit = RD8(CMGR->file[0]);
    value = RD8_IDX(COL(CMGRT->rows), digit);
    WR8(CZP->a.hi, value);
    set_b_args(LINE_ADDRESS);
    WR8(CZP->c.lo, ROW_WORDS);
    bm_write_words();
}

void abi_bm_draw_row_number(void)
{
    bm_draw_row_number(cpu.a);
}

/*
 * @card 03:D078 bm_draw_texts
 * WHAT IT DOES: Draws screen text A of the manager.
 * HOW: The text is records of column, row, length, attribute and that many tile codes, ended by $FF. Each record's codes
 * go into CardMgrLine with the attribute after each, then bm_write_words writes them.
 * WAITS: no.
 * Entry: A the text. Exit: nothing a caller reads.
 */
void bm_draw_texts(uint8_t number)
{
    uint8_t at = (uint8_t)(number << 1);
    uint8_t value;
    uint8_t y = 0;

    value = RD8_IDX(COL(CMGRT->text_pointers), at);
    WR8(CZP->d.lo, value);
    value = RD8_IDX((uint16_t)(COL(CMGRT->text_pointers) + 1), at);
    WR8(CZP->d.hi, value);
    for (;;) {
        uint8_t x = 0;

        value = RD8_PTR_Y(CZP->d.lo, y);
        if (value == TEXT_END) {
            break;
        }
        WR8(CZP->a.lo, value);
        y++;
        value = RD8_PTR_Y(CZP->d.lo, y);
        WR8(CZP->a.hi, value);
        y++;
        value = RD8_PTR_Y(CZP->d.lo, y);
        WR8(CZP->c.lo, (uint8_t)(value << 1));
        y++;
        value = RD8_PTR_Y(CZP->d.lo, y);
        WR8(CZP->c.hi, value);
        y++;
        do {
            value = RD8_PTR_Y(CZP->d.lo, y);
            WR8_IDX(COL(CMGR->line), x, value);
            y++;
            x++;
            value = RD8(CZP->c.hi);
            WR8_IDX(COL(CMGR->line), x, value);
            x++;
        } while (x < RD8(CZP->c.lo));
        value = RD8(CZP->c.lo);
        WR8(CZP->c.lo, (uint8_t)(value >> 1));
        set_b_args(LINE_ADDRESS);
        push8(y);
        jsr_push(0xD0BE);
        bm_write_words();
        jsr_pop();
        y = pull8();
    }
}

void abi_bm_draw_texts(void)
{
    bm_draw_texts(cpu.a);
}

/*
 * @card 03:D2E7 bm_write_words
 * WHAT IT DOES: Writes _CL words (0 is 256) from _BX to VRAM at column _AL, row _AH of a 32 wide map.
 * HOW: _AX becomes the row times 32 plus the column; the VDC's write address, then the words.
 * WAITS: no.
 * Entry: _AX, _BX, _CL. Exit: nothing a caller reads.
 */
void bm_write_words(void)
{
    uint8_t column = 0;
    uint8_t value;
    uint8_t y = 0;
    Sum low;

    /* the row's high byte and a column byte shifted right three times: the row times 32 */
    for (unsigned i = 0; i < 3; i++) {
        value = RD8(CZP->a.hi);
        WR8(CZP->a.hi, (uint8_t)(value >> 1));
        column = (uint8_t)((column >> 1) | (uint8_t)(value << 7));
    }
    value = RD8(CZP->a.lo);
    low = add8(column, value, false);
    WR8(CZP->a.lo, low.value);
    value = RD8(CZP->a.hi);
    WR8(CZP->a.hi, (uint8_t)(value + (low.carry ? 1 : 0)));
    select_vdc_register(VDC_REG_MAWR);
    value = RD8(CZP->a.lo);
    WR8(CVDC->data_lo, value);
    value = RD8(CZP->a.hi);
    WR8(CVDC->data_hi, value);
    select_vdc_register(VDC_REG_VWR);
    do {
        value = RD8_PTR_Y(CZP->b.lo, y);
        WR8(CVDC->data_lo, value);
        y++;
        value = RD8_PTR_Y(CZP->b.lo, y);
        WR8(CVDC->data_hi, value);
        y++;
    } while (DEC8(CZP->c.lo) != 0);
}

void abi_bm_write_words(void)
{
    bm_write_words();
}

/*
 * @card 03:D326 bm_decimal
 * WHAT IT DOES: Splits A into three decimal digits, ones first, at CardMgrFile.
 * HOW: Subtracts 100, then 10, counting in the digits' bytes.
 * WAITS: no.
 * Entry: A. Exit: nothing a caller reads.
 */
void bm_decimal(uint8_t value)
{
    WR8(CMGR->file[0], 0);
    WR8(CMGR->file[1], 0);
    WR8(CMGR->file[2], 0);
    while (value >= HUNDRED) {
        value = (uint8_t)(value - HUNDRED);
        (void)INC8(CMGR->file[2]);
    }
    while (value >= TEN) {
        value = (uint8_t)(value - TEN);
        (void)INC8(CMGR->file[1]);
    }
    WR8(CMGR->file[0], value);
}

void abi_bm_decimal(void)
{
    bm_decimal(cpu.a);
}

/*
 * @card 03:D349 bm_clear_line
 * WHAT IT DOES: Blanks CardMgrLine: sixteen entries of tile $20, attribute $02.
 * HOW: A loop over the 32 bytes.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_clear_line(void)
{
    for (uint8_t y = 0; y < LINE_BYTES; y += 2) {
        uint8_t attribute = (uint8_t)(y + 1);

        WR8_IDX(COL(CMGR->line), y, BLANK_TILE);
        WR8_IDX(COL(CMGR->line), attribute, TEXT_ATTRIBUTE);
    }
}

void abi_bm_clear_line(void)
{
    bm_clear_line();
}

/*
 * @card 03:D35B bm_screen_init
 * WHAT IT DOES: Sets the manager's screen up: display off, its sprite colours asked for, a 32 wide map, its tiles and
 * glyphs, the cursors' state, the files counted and the menu drawn, display on.
 * HOW: ex_dspoff, ex_vsync, CardColorSprites $D689 (two sets), no background sets, command 2, ex_vsync, ex_scrsiz 0,
 * bm_load_graphics, bm_init_screen_state, bm_count_files, bm_draw_menu_screen, then a jump to ex_dspon.
 * WAITS: yes, two frames through ex_vsync, and as bm_files.
 * Entry: X (pushed by a block move). Exit: nothing a caller reads.
 */
void bm_screen_init(uint8_t x)
{
    CardExit size;

    jsr_push(0xD35E);
    vec_ex_dspoff();
    jsr_pop();
    jsr_push(0xD361);
    (void)vec_ex_vsync();
    jsr_pop();
    WR8(CRAM->color_sprites, (uint8_t)COLORS);
    WR8(CRAM->color_sprites_hi, (uint8_t)(COLORS >> 8));
    WR8(CRAM->color_background_sets, 0);
    WR8(CRAM->color_sprites_sets, SPRITE_COLOR_SETS);
    WR8(CRAM->color_command, COLOR_WRITE);
    jsr_push(0xD379);
    (void)vec_ex_vsync();
    jsr_pop();
    jsr_push(0xD37D);
    size = vec_ex_scrsiz(0);
    jsr_pop();
    jsr_push(0xD380);
    bm_load_graphics(x, size.y);
    jsr_pop();
    jsr_push(0xD383);
    bm_init_screen_state();
    jsr_pop();
    jsr_push(0xD386);
    bm_count_files();
    jsr_pop();
    jsr_push(0xD389);
    bm_draw_menu_screen();
    jsr_pop();
    vec_ex_dspon();
}

void abi_bm_screen_init(void)
{
    bm_screen_init(cpu.x);
}

/*
 * @card 03:D38C bm_load_graphics
 * WHAT IT DOES: Loads the manager's cursor tiles at VRAM $3000 and its glyphs from $3080 as sprite patterns.
 * HOW: A TIA of 256 bytes from CardMgrTiles; CardMgrCursor holds the glyph address. Each Shift-JIS code of
 * CardMgrGlyphCodes is fetched by ex_getfnt to $4000 and uploaded by bm_upload_glyph, until $FF.
 * WAITS: no.
 * Entry: X, Y (pushed by the block move). Exit: nothing a caller reads.
 */
void bm_load_graphics(uint8_t x, uint8_t y)
{
    uint8_t value;
    uint8_t at = 0;

    select_vdc_register(VDC_REG_MAWR);
    WR8(CVDC->data_lo, (uint8_t)TILES_VRAM);
    WR8(CVDC->data_hi, (uint8_t)(TILES_VRAM >> 8));
    select_vdc_register(VDC_REG_VWR);
    /* TIA $D3D9,$0002,$0100, with Y, A (the register number) and X on the stack around it */
    push8(y);
    push8(VDC_REG_VWR);
    push8(x);
    for (unsigned i = 0; i < TILES_BYTES; i++) {
        value = RD8_IDX(COL(CMGRT->tiles), i);
        wr8((uint16_t)(ADDR_OF8(CVDC->data_lo) + (i & 1)), value);
    }
    (void)pull8();
    (void)pull8();
    (void)pull8();
    WR8(CMGR->cursor[0], (uint8_t)GLYPHS_VRAM);
    WR8(CMGR->cursor[1], (uint8_t)(GLYPHS_VRAM >> 8));
    for (;;) {
        value = RD8_IDX(COL(CMGRT->glyph_codes), at);
        if (value == TEXT_END) {
            break;
        }
        WR8(CZP->a.lo, value);
        at++;
        value = RD8_IDX(COL(CMGRT->glyph_codes), at);
        WR8(CZP->a.hi, value);
        at++;
        WR8(CZP->d.hi, 0);
        set_b_args(GLYPH_BUFFER);
        push8(at);
        jsr_push(0xD3D2);
        (void)vec_ex_getfnt();
        jsr_pop();
        jsr_push(0xD3D5);
        bm_upload_glyph();
        jsr_pop();
        at = pull8();
    }
}

void abi_bm_load_graphics(void)
{
    bm_load_graphics(cpu.x, cpu.y);
}

/*
 * @card 03:D536 bm_upload_glyph
 * WHAT IT DOES: Writes the glyph in the buffer at $4000 as a 16 by 16 sprite pattern's two planes, at the glyph address.
 * HOW: The write address from CardMgrCursor, which moves on by $40. For each of the four quarters: eight bytes, every
 * second byte of the buffer, each written to both halves of a word, and the eight rows again.
 * WAITS: no.
 * Entry: CardMgrCursor the VRAM address. Exit: nothing a caller reads.
 */
void bm_upload_glyph(void)
{
    uint8_t value;
    Sum low;

    select_vdc_register(VDC_REG_MAWR);
    value = RD8(CMGR->cursor[0]);
    WR8(CVDC->data_lo, value);
    low = add8(value, GLYPH_VRAM_STEP, false);
    WR8(CMGR->cursor[0], low.value);
    value = RD8(CMGR->cursor[1]);
    WR8(CVDC->data_hi, value);
    WR8(CMGR->cursor[1], (uint8_t)(value + (low.carry ? 1 : 0)));
    select_vdc_register(VDC_REG_VWR);
    for (uint8_t quarter = 0; quarter < GLYPH_QUARTERS; quarter++) {
        uint8_t at = (uint8_t)(quarter << 1);

        value = RD8_IDX(COL(CMGRT->glyph_rows), at);
        WR8(CZP->a.lo, value);
        value = RD8_IDX((uint16_t)(COL(CMGRT->glyph_rows) + 1), at);
        WR8(CZP->a.hi, value);
        WR8(CZP->b.lo, 1);
        do {
            for (uint8_t y = 0; y < GLYPH_HALF_ROWS; y += 2) {
                value = RD8_PTR_Y(CZP->a.lo, y);
                WR8(CVDC->data_lo, value);
                WR8(CVDC->data_hi, value);
            }
        } while (!(DEC8(CZP->b.lo) & 0x80));
    }
}

void abi_bm_upload_glyph(void)
{
    bm_upload_glyph();
}

/*
 * @card 03:D58E bm_count_files
 * WHAT IT DOES: Counts the backup memory's files into CardMgrFiles; $FF when there are none or it cannot tell.
 * HOW: bm_files with file $FF: when it answers 1 (no such file) _AL holds the count.
 * WAITS: as bm_files.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_count_files(void)
{
    BackupAccess files;

    WR8(CZP->a.lo, FILES_COUNT_ALL);
    set_b_args(FILE_ADDRESS);
    jsr_push(0xD59D);
    files = vec_bm_files(A_FILES);
    jsr_pop();
    if (files.result == 1) {
        uint8_t count = RD8(CZP->a.lo);

        if (count != 0) {
            WR8(CMGR->files, count);
            return;
        }
    }
    WR8(CMGR->files, NO_FILES);
}

void abi_bm_count_files(void)
{
    bm_count_files();
}

/*
 * @card 03:D5AF bm_init_screen_state
 * WHAT IT DOES: Starts the manager on its menu, the first cursor on.
 * HOW: CardMgrScreen 0 and eight bytes of CardMgrInitialState to CardMgrCursorOn onward.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_init_screen_state(void)
{
    uint8_t x = STATE_BYTES - 1;

    WR8(CMGR->screen, SCREEN_MENU);
    do {
        uint8_t value = RD8_IDX(COL(CMGRT->state_init), x);

        WR8_IDX(COL(CMGR->cursor_on), x, value);
        x--;
    } while (!(x & 0x80));
}

void abi_bm_init_screen_state(void)
{
    bm_init_screen_state();
}

/* The loop the screens' drawers share: each text of a list ended by $FF, X pushed around bm_draw_texts. */
static void draw_text_list(uint16_t list, uint16_t ret)
{
    uint8_t x = 0;

    for (;;) {
        uint8_t number = RD8_IDX(list, x);

        if (number == TEXT_END) {
            return;
        }
        push8(x);
        jsr_push(ret);
        bm_draw_texts(number);
        jsr_pop();
        x = pull8();
        x++;
    }
}

/*
 * @card 03:D5C6 bm_draw_menu_screen
 * WHAT IT DOES: Clears the screen and draws the menu.
 * HOW: bm_fill_vram 0, then bm_draw_texts for each of CardMgrMenuTexts.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_draw_menu_screen(void)
{
    jsr_push(0xD5CA);
    bm_fill_vram(0);
    jsr_pop();
    draw_text_list(COL(CMGRT->menu_texts), 0xD5D6);
}

void abi_bm_draw_menu_screen(void)
{
    bm_draw_menu_screen();
}

/*
 * @card 03:D5E0 bm_draw_format_screen
 * WHAT IT DOES: Clears the screen and draws the format question.
 * HOW: bm_fill_vram 0, then bm_draw_texts for each of CardMgrFormatTexts.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_draw_format_screen(void)
{
    jsr_push(0xD5E4);
    bm_fill_vram(0);
    jsr_pop();
    draw_text_list(COL(CMGRT->format_texts), 0xD5F0);
}

void abi_bm_draw_format_screen(void)
{
    bm_draw_format_screen();
}

/*
 * @card 03:D5F9 bm_draw_list_screen
 * WHAT IT DOES: Clears the screen and draws the file list.
 * HOW: bm_fill_vram 0, then falls into bm_redraw_list.
 * WAITS: as bm_redraw_list.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_draw_list_screen(void)
{
    jsr_push(0xD5FD);
    bm_fill_vram(0);
    jsr_pop();
    bm_redraw_list();
}

void abi_bm_draw_list_screen(void)
{
    bm_draw_list_screen();
}

/*
 * @card 03:D5FD bm_redraw_list
 * WHAT IT DOES: Draws the list screen's frame and, with no files, says so; then the page of files.
 * HOW: bm_draw_texts for each of CardMgrListTexts, text $0F when CardMgrFiles is $FF, then falls into bm_draw_page.
 * WAITS: as bm_draw_page.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_redraw_list(void)
{
    draw_text_list(COL(CMGRT->list_texts), 0xD609);
    if (RD8(CMGR->files) == NO_FILES) {
        jsr_push(0xD619);
        bm_draw_texts(TEXT_NO_FILES);
        jsr_pop();
    }
    bm_draw_page();
}

void abi_bm_redraw_list(void)
{
    bm_redraw_list();
}

/*
 * @card 03:D619 bm_draw_page
 * WHAT IT DOES: Draws the twenty rows of the page that starts at CardMgrListTop.
 * HOW: bm_draw_file_row for 0 to 19 plus the top, X kept on the stack.
 * WAITS: as bm_draw_file_row.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_draw_page(void)
{
    uint8_t row = 0;

    do {
        uint8_t top;

        push8(row);
        top = RD8(CMGR->list_top);
        jsr_push(0xD623);
        bm_draw_file_row((uint8_t)(row + top), row);
        jsr_pop();
        row = pull8();
        row++;
    } while (row < PAGE_FILES);
}

void abi_bm_draw_page(void)
{
    bm_draw_page();
}

/*
 * @card 03:D62E bm_fill_vram
 * WHAT IT DOES: Fills VRAM by fill number A of CardMgrFills: a word, a count of words and an address.
 * HOW: The record's six bytes are read through _AX; the value and count go to _BX and _CX, counted down to 0.
 * WAITS: no.
 * Entry: A the number. Exit: nothing a caller reads.
 */
void bm_fill_vram(uint8_t number)
{
    uint8_t at = (uint8_t)(number << 1);
    uint8_t value;
    uint8_t y = 0;

    value = RD8_IDX(COL(CMGRT->fill_pointers), at);
    WR8(CZP->a.lo, value);
    value = RD8_IDX((uint16_t)(COL(CMGRT->fill_pointers) + 1), at);
    WR8(CZP->a.hi, value);
    value = RD8_PTR_Y(CZP->a.lo, y);
    WR8(CZP->b.lo, value);
    y++;
    value = RD8_PTR_Y(CZP->a.lo, y);
    WR8(CZP->b.hi, value);
    y++;
    value = RD8_PTR_Y(CZP->a.lo, y);
    WR8(CZP->c.lo, value);
    y++;
    value = RD8_PTR_Y(CZP->a.lo, y);
    WR8(CZP->c.hi, value);
    y++;
    select_vdc_register(VDC_REG_MAWR);
    value = RD8_PTR_Y(CZP->a.lo, y);
    WR8(CVDC->data_lo, value);
    y++;
    value = RD8_PTR_Y(CZP->a.lo, y);
    WR8(CVDC->data_hi, value);
    select_vdc_register(VDC_REG_VWR);
    for (;;) {
        uint8_t low;
        uint8_t high;

        value = RD8(CZP->b.lo);
        WR8(CVDC->data_lo, value);
        value = RD8(CZP->b.hi);
        WR8(CVDC->data_hi, value);
        if (RD8(CZP->c.lo) == 0) {
            (void)DEC8(CZP->c.hi);
        }
        (void)DEC8(CZP->c.lo);
        low = RD8(CZP->c.lo);
        high = RD8(CZP->c.hi);
        if ((uint8_t)(low | high) == 0) {
            break;
        }
    }
}

void abi_bm_fill_vram(void)
{
    bm_fill_vram(cpu.a);
}

/*
 * @card 03:D6C9 bm_move_cursor
 * WHAT IT DOES: Moves the screen's cursor by the buttons.
 * HOW: A jump through CardMgrMoveTable by CardMgrScreen.
 * WAITS: as the routine jumped to.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_move_cursor(void)
{
    uint8_t at = (uint8_t)(RD8(CMGR->screen) << 1);

    switch (table_word(COL(CMGRT->move_table), at)) {
    case 0xD6DD:
        bm_move_menu();
        break;
    case 0xD6FD:
        bm_move_yes_no();
        break;
    case 0xD713:
        bm_move_list();
        break;
    default: /* $D7E1, the screens after a format or delete; the card puts no screen above 5 here */
        bm_move_none();
        break;
    }
}

void abi_bm_move_cursor(void)
{
    bm_move_cursor();
}

/*
 * @card 03:D6DD bm_move_menu
 * WHAT IT DOES: Moves the menu's cursor up or down within its three lines.
 * HOW: Up takes 1 from CardMgrCursor unless 0; down adds 1 unless 2 or more.
 * WAITS: no.
 * Entry: CardMgrPadRepeat. Exit: nothing a caller reads.
 */
void bm_move_menu(void)
{
    uint8_t pad = RD8(CMGR->pad[0]);

    if (pad & PAD_UP) {
        if (RD8(CMGR->cursor[0]) != 0) {
            (void)DEC8(CMGR->cursor[0]);
        }
    }
    if (pad & PAD_DOWN) {
        if (RD8(CMGR->cursor[0]) < MENU_LAST) {
            (void)INC8(CMGR->cursor[0]);
        }
    }
}

void abi_bm_move_menu(void)
{
    bm_move_menu();
}

/*
 * @card 03:D6FD bm_move_yes_no
 * WHAT IT DOES: Moves the second cursor between yes (left) and no (right).
 * HOW: CardMgrCursor+1 set to 0 for left, then to 1 for right.
 * WAITS: no.
 * Entry: CardMgrPadRepeat. Exit: nothing a caller reads.
 */
void bm_move_yes_no(void)
{
    uint8_t pad = RD8(CMGR->pad[0]);

    if (pad & PAD_LEFT) {
        WR8(CMGR->cursor[1], 0);
    }
    if (pad & PAD_RIGHT) {
        WR8(CMGR->cursor[1], 1);
    }
}

void abi_bm_move_yes_no(void)
{
    bm_move_yes_no();
}

/* The page changed: the sprites cleared, then the page's rows drawn. Each call is framed with the return address given. */
static void turn_page(uint16_t satclr_ret, uint16_t sprdma_ret)
{
    jsr_push(satclr_ret);
    (void)vec_ex_satclr();
    jsr_pop();
    jsr_push(sprdma_ret);
    (void)vec_ex_sprdma();
    jsr_pop();
    bm_draw_page();
}

/* The cursor or the top of the list moved by an amount: one read, one write. */
static void add_to(uint16_t field, uint8_t amount)
{
    uint8_t value = rd8(field);

    wr8(field, (uint8_t)(value + amount));
}

/*
 * @card 03:D713 bm_move_list
 * WHAT IT DOES: Moves the file list's cursor: up, down, left and right across two columns of ten, turning the page of
 * twenty at its ends.
 * HOW: Nothing without files. Up and down move one file, going to the page before or after; left and right move ten.
 * A page turn clears the sprites (ex_satclr, ex_sprdma) and jumps to bm_draw_page.
 * WAITS: as bm_draw_page when the page turns.
 * Entry: CardMgrPadRepeat. Exit: nothing a caller reads.
 */
void bm_move_list(void)
{
    uint8_t pad;

    if (RD8(CMGR->files) == NO_FILES) {
        return;
    }
    pad = RD8(CMGR->pad[0]);
    if (pad & PAD_UP) {
        if (RD8(CMGR->cursor[0]) != 0) {
            (void)DEC8(CMGR->cursor[0]);
        } else if (RD8(CMGR->list_top) != 0) {
            WR8(CMGR->cursor[0], PAGE_FILES - 1);
            add_to(ADDR_OF8(CMGR->list_top), (uint8_t)-PAGE_FILES);
            turn_page(0xD73E, 0xD741);
            return;
        }
    }
    if (pad & PAD_DOWN) {
        uint8_t cursor = RD8(CMGR->cursor[0]);
        uint8_t top = RD8(CMGR->list_top);
        uint8_t next = (uint8_t)(cursor + top + 1);

        if (next < RD8(CMGR->files)) {
            if (RD8(CMGR->cursor[0]) < PAGE_FILES - 1) {
                (void)INC8(CMGR->cursor[0]);
            } else {
                WR8(CMGR->cursor[0], 0);
                add_to(ADDR_OF8(CMGR->list_top), PAGE_FILES);
                turn_page(0xD76F, 0xD772);
                return;
            }
        }
    }
    if (pad & PAD_LEFT) {
        uint8_t cursor = RD8(CMGR->cursor[0]);

        if (cursor >= COLUMN_FILES) {
            WR8(CMGR->cursor[0], (uint8_t)(cursor - COLUMN_FILES));
        } else if (RD8(CMGR->list_top) != 0) {
            add_to(ADDR_OF8(CMGR->cursor[0]), COLUMN_FILES);
            add_to(ADDR_OF8(CMGR->list_top), (uint8_t)-PAGE_FILES);
            turn_page(0xD79E, 0xD7A1);
            return;
        }
    }
    if (pad & PAD_RIGHT) {
        uint8_t files = RD8(CMGR->files);
        uint8_t cursor = RD8(CMGR->cursor[0]);
        uint8_t top;

        files = (uint8_t)(files - cursor);
        top = RD8(CMGR->list_top);
        if ((uint8_t)(files - top) < COLUMN_FILES + 1) {
            return;
        }
        cursor = RD8(CMGR->cursor[0]);
        if (cursor < COLUMN_FILES) {
            WR8(CMGR->cursor[0], (uint8_t)(cursor + COLUMN_FILES));
        } else {
            WR8(CMGR->cursor[0], (uint8_t)(cursor - COLUMN_FILES));
            add_to(ADDR_OF8(CMGR->list_top), PAGE_FILES);
            turn_page(0xD7D5, 0xD7D8);
        }
    }
}

void abi_bm_move_list(void)
{
    bm_move_list();
}

/*
 * @card 03:D7E1 bm_move_none
 * WHAT IT DOES: Nothing: the screens after a format or delete have no cursor to move.
 * HOW: RTS.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_move_none(void)
{
}

void abi_bm_move_none(void)
{
    bm_move_none();
}

/*
 * @card 03:D7E2 bm_draw_cursors
 * WHAT IT DOES: Draws the cursors that are on, the second first.
 * HOW: bm_draw_cursor for X 1 and 0 where CardMgrCursorOn is set.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_draw_cursors(void)
{
    uint8_t cursor = 1;

    do {
        if (RD8(CMGR->cursor_on[cursor]) != 0) {
            jsr_push(0xD7EC);
            bm_draw_cursor(cursor);
            jsr_pop();
        }
        cursor--;
    } while (!(cursor & 0x80));
}

void abi_bm_draw_cursors(void)
{
    bm_draw_cursors();
}

/*
 * @card 03:D7F0 bm_draw_cursor
 * WHAT IT DOES: Puts cursor X's sprites at its place.
 * HOW: Pattern $180, or $182 for the file list's kind (nothing without files). The place is read from the kind's list of
 * CardMgrCursorPlaces, plus the screen's 32 and 64. One sprite, or seven 16 apart, with ex_sprput.
 * WAITS: no.
 * Entry: X the cursor. Exit: nothing a caller reads.
 */
void bm_draw_cursor(uint8_t cursor)
{
    uint8_t value;
    uint8_t at;
    uint8_t wide;
    uint8_t count;
    Sum low;

    WR8(CRAM->sprite_pattern, CURSOR_PATTERN);
    if (RD8(CMGR->cursor_kind[cursor]) == CURSOR_WIDE) {
        WR8(CRAM->sprite_pattern, CURSOR_PATTERN_WIDE);
        if (RD8(CMGR->files) == NO_FILES) {
            return;
        }
    }
    at = (uint8_t)(RD8(CMGR->cursor_kind[cursor]) << 1);
    value = RD8_IDX(COL(CMGRT->cursor_pointers), at);
    WR8(CZP->a.lo, value);
    value = RD8_IDX((uint16_t)(COL(CMGRT->cursor_pointers) + 1), at);
    WR8(CZP->a.hi, value);
    at = (uint8_t)(RD8(CMGR->cursor[cursor]) << 1);
    value = RD8_PTR_Y(CZP->a.lo, at);
    low = add8(value, CURSOR_SPRITE_X, false);
    WR8(CRAM->sprite_x, low.value);
    WR8(CRAM->sprite_x_hi, low.carry ? 1 : 0);
    at++;
    value = RD8_PTR_Y(CZP->a.lo, at);
    low = add8(value, CURSOR_SPRITE_Y, false);
    WR8(CRAM->sprite, low.value);
    WR8(CRAM->sprite_y_hi, low.carry ? 1 : 0);
    WR8(CRAM->sprite_pattern_hi, CURSOR_PATTERN_HIGH);
    value = RD8(CRAM->sprite_pattern);
    wide = (uint8_t)((value >> 1) & 1);
    value = RD8_IDX(COL(CMGRT->cursor_attributes), wide);
    WR8(CRAM->sprite_attribute, value);
    WR8(CRAM->sprite_attribute_hi, 0);
    count = RD8_IDX(COL(CMGRT->cursor_counts), wide);
    do {
        jsr_push(0xD857);
        (void)vec_ex_sprput(count);
        jsr_pop();
        value = RD8(CRAM->sprite_x);
        low = add8(value, CURSOR_STEP, false);
        WR8(CRAM->sprite_x, low.value);
        value = RD8(CRAM->sprite_x_hi);
        WR8(CRAM->sprite_x_hi, (uint8_t)(value + (low.carry ? 1 : 0)));
        count--;
    } while (!(count & 0x80));
}

void abi_bm_draw_cursor(void)
{
    bm_draw_cursor(cpu.x);
}

/*
 * @card 03:D8AE bm_act
 * WHAT IT DOES: Acts on the screen's buttons.
 * HOW: A jump through CardMgrActTable by CardMgrScreen.
 * WAITS: as the routine jumped to.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_act(void)
{
    uint8_t at = (uint8_t)(RD8(CMGR->screen) << 1);

    switch (table_word(COL(CMGRT->act_table), at)) {
    case 0xD8C2:
        bm_act_menu();
        break;
    case 0xD908:
        bm_act_format_ask();
        break;
    case 0xD95C:
        bm_act_list();
        break;
    case 0xD99A:
        bm_act_delete_ask();
        break;
    case 0xDA2B:
        bm_act_formatted();
        break;
    default: /* $DA42, screen 5; the card puts no screen above 5 here */
        bm_act_deleted();
        break;
    }
}

void abi_bm_act(void)
{
    bm_act();
}

/*
 * @card 03:D8C2 bm_act_menu
 * WHAT IT DOES: On I or Run, runs the menu's line.
 * HOW: A jump through CardMgrMenuTable by CardMgrCursor.
 * WAITS: as the routine jumped to.
 * Entry: CardPadPressed. Exit: nothing a caller reads.
 */
void bm_act_menu(void)
{
    uint8_t pressed = RD8(CRAM->pad_pressed[0]);

    if (pressed & (PAD_I | PAD_RUN)) {
        uint8_t at = (uint8_t)(RD8(CMGR->cursor[0]) << 1);

        switch (table_word(COL(CMGRT->menu_table), at)) {
        case 0xD8D8:
            bm_menu_list();
            break;
        case 0xD8EE:
            bm_menu_format();
            break;
        default: /* $D902, line 2: the menu's cursor stays 0 to 2 */
            bm_menu_exit();
            break;
        }
    }
}

void abi_bm_act_menu(void)
{
    bm_act_menu();
}

/*
 * @card 03:D8D8 bm_menu_list
 * WHAT IT DOES: The menu's first line: shows the files.
 * HOW: Screen 2, the list cursor, the sprites cleared, a jump to bm_draw_list_screen.
 * WAITS: as bm_draw_list_screen.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_menu_list(void)
{
    WR8(CMGR->screen, SCREEN_LIST);
    WR8(CMGR->cursor_kind[0], CURSOR_WIDE);
    WR8(CMGR->cursor[0], 0);
    jsr_push(0xD8E8);
    (void)vec_ex_satclr();
    jsr_pop();
    jsr_push(0xD8EB);
    (void)vec_ex_sprdma();
    jsr_pop();
    bm_draw_list_screen();
}

void abi_bm_menu_list(void)
{
    bm_menu_list();
}

/*
 * @card 03:D8EE bm_menu_format
 * WHAT IT DOES: The menu's second line: asks before a format, no chosen.
 * HOW: Screen 1, the yes or no cursor, a jump to bm_draw_format_screen.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_menu_format(void)
{
    WR8(CMGR->screen, SCREEN_FORMAT_ASK);
    WR8(CMGR->cursor_on[1], 1);
    WR8(CMGR->cursor_kind[1], 1);
    WR8(CMGR->cursor[1], 1);
    WR8(CMGR->cursor_on[0], 0);
    bm_draw_format_screen();
}

void abi_bm_menu_format(void)
{
    bm_menu_format();
}

/*
 * @card 03:D902 bm_menu_exit
 * WHAT IT DOES: The menu's third line: leaves the manager.
 * HOW: CardMgrScreen $FF.
 * WAITS: no.
 * Entry: nothing. Exit: nothing a caller reads.
 */
void bm_menu_exit(void)
{
    WR8(CMGR->screen, SCREEN_EXIT);
}

void abi_bm_menu_exit(void)
{
    bm_menu_exit();
}

/*
 * @card 03:D908 bm_act_format_ask
 * WHAT IT DOES: The format question: I on yes formats and says how it went; II, or I on no, goes back to the menu.
 * HOW: bm_format with "!BM FORMAT!" at $D94F; its result, kept over bm_count_files, picks the text; screen 4.
 * WAITS: as bm_format.
 * Entry: CardPadPressed. Exit: nothing a caller reads.
 */
void bm_act_format_ask(void)
{
    uint8_t pressed = RD8(CRAM->pad_pressed[0]);

    if (pressed & PAD_I) {
        if (RD8(CMGR->cursor[1]) == 0) {
            BackupAccess format;
            uint8_t result;
            uint8_t text;

            set_a_args(PASSWORD);
            jsr_push(0xD920);
            format = vec_bm_format(A_FORMAT);
            jsr_pop();
            push8(format.result);
            jsr_push(0xD924);
            bm_count_files();
            jsr_pop();
            result = pull8();
            text = RD8_IDX(COL(CMGRT->result_texts), result);
            jsr_push(0xD92C);
            bm_draw_texts(text);
            jsr_pop();
            WR8(CMGR->screen, SCREEN_FORMATTED);
            WR8(CMGR->cursor_on[1], 0);
            return;
        }
    } else if (!(pressed & PAD_II)) {
        return;
    }
    WR8(CMGR->screen, SCREEN_MENU);
    WR8(CMGR->cursor_on[1], 0);
    WR8(CMGR->cursor_on[0], 1);
    WR8(CMGR->cursor_kind[0], 0);
    WR8(CMGR->cursor[0], 0);
    jsr_push(0xD94E);
    bm_draw_menu_screen();
    jsr_pop();
}

void abi_bm_act_format_ask(void)
{
    bm_act_format_ask();
}

/*
 * @card 03:D95C bm_act_list
 * WHAT IT DOES: The file list: II goes back to the menu; I asks to delete the file at the cursor.
 * HOW: II resets the menu and jumps to bm_draw_menu_screen. I, with files, sets screen 3 with no chosen and jumps to
 * bm_draw_texts $0A.
 * WAITS: no.
 * Entry: CardPadPressed. Exit: nothing a caller reads.
 */
void bm_act_list(void)
{
    uint8_t pressed = RD8(CRAM->pad_pressed[0]);

    if (pressed & PAD_II) {
        WR8(CMGR->screen, SCREEN_MENU);
        WR8(CMGR->cursor_on[0], 1);
        WR8(CMGR->cursor_kind[0], 0);
        WR8(CMGR->list_top, 0);
        WR8(CMGR->cursor[0], 0);
        bm_draw_menu_screen();
    } else if (pressed & PAD_I) {
        if (RD8(CMGR->files) != NO_FILES) {
            WR8(CMGR->screen, SCREEN_DELETE_ASK);
            WR8(CMGR->cursor_kind[1], SCREEN_DELETE_ASK);
            WR8(CMGR->cursor_on[1], 1);
            WR8(CMGR->cursor[1], 1);
            bm_draw_texts(TEXT_DELETE_ASK);
        }
    }
}

void abi_bm_act_list(void)
{
    bm_act_list();
}

/* The delete itself: the file at the cursor named and removed, then the list stepped back if it was the last. */
static bool delete_file_at_cursor(void)
{
    BackupAccess access;
    uint8_t top = RD8(CMGR->list_top);
    uint8_t cursor = RD8(CMGR->cursor[0]);
    uint8_t files;

    WR8(CZP->a.lo, (uint8_t)(top + cursor + 1));
    set_b_args(FILE_ADDRESS);
    jsr_push(0xD9BC);
    access = vec_bm_files(A_FILES);
    jsr_pop();
    if (access.result != 0) {
        return false;
    }
    set_a_args(FILE_ADDRESS);
    jsr_push(0xD9CB);
    access = vec_bm_delete(A_FILES);
    jsr_pop();
    if (access.result >= 1) {
        return false;
    }
    jsr_push(0xD9D2);
    bm_count_files();
    jsr_pop();
    top = RD8(CMGR->list_top);
    cursor = RD8(CMGR->cursor[0]);
    files = RD8(CMGR->files);
    if ((uint8_t)(top + cursor) >= files) {
        if (RD8(CMGR->cursor[0]) != 0) {
            (void)DEC8(CMGR->cursor[0]);
        } else {
            top = RD8(CMGR->list_top);
            if (top != 0) {
                WR8(CMGR->list_top, (uint8_t)(top - PAGE_FILES));
            }
        }
    }
    return true;
}

/*
 * @card 03:D99A bm_act_delete_ask
 * WHAT IT DOES: The delete question: I on yes deletes the file and redraws the list; II, or I on no, goes back to it.
 * HOW: bm_files names file top+cursor+1, bm_delete removes it; the cursor or page steps back past the last file; text
 * $0D, screen 5 and a redraw of the page. A failure shows text $0E.
 * WAITS: as bm_delete and bm_draw_page.
 * Entry: CardPadPressed. Exit: nothing a caller reads.
 */
void bm_act_delete_ask(void)
{
    uint8_t pressed = RD8(CRAM->pad_pressed[0]);

    if (pressed & PAD_I) {
        if (RD8(CMGR->cursor[1]) == 0) {
            if (delete_file_at_cursor()) {
                jsr_push(0xD9F8);
                bm_draw_texts(TEXT_DELETED);
                jsr_pop();
                WR8(CMGR->screen, SCREEN_DELETED);
                WR8(CMGR->cursor_on[1], 0);
                turn_page(0xDA03, 0xDA06);
            } else {
                WR8(CMGR->screen, SCREEN_DELETED);
                WR8(CMGR->cursor_on[1], 0);
                bm_draw_texts(TEXT_DELETE_FAILED);
            }
            return;
        }
    } else if (!(pressed & PAD_II)) {
        return;
    }
    WR8(CMGR->screen, SCREEN_LIST);
    WR8(CMGR->cursor_on[1], 0);
    jsr_push(0xDA28);
    bm_draw_texts(TEXT_DELETE_NO);
    jsr_pop();
}

void abi_bm_act_delete_ask(void)
{
    bm_act_delete_ask();
}

/*
 * @card 03:DA2B bm_act_formatted
 * WHAT IT DOES: After a format: any new button goes back to the menu.
 * HOW: The menu's state and bm_draw_menu_screen.
 * WAITS: no.
 * Entry: CardPadPressed. Exit: nothing a caller reads.
 */
void bm_act_formatted(void)
{
    if (RD8(CRAM->pad_pressed[0]) != 0) {
        WR8(CMGR->screen, SCREEN_MENU);
        WR8(CMGR->cursor_on[0], 1);
        WR8(CMGR->cursor[0], 0);
        WR8(CMGR->cursor_kind[0], 0);
        jsr_push(0xDA41);
        bm_draw_menu_screen();
        jsr_pop();
    }
}

void abi_bm_act_formatted(void)
{
    bm_act_formatted();
}

/*
 * @card 03:DA42 bm_act_deleted
 * WHAT IT DOES: After a delete: any new button goes back to the list.
 * HOW: Screen 2 and bm_redraw_list.
 * WAITS: as bm_redraw_list.
 * Entry: CardPadPressed. Exit: nothing a caller reads.
 */
void bm_act_deleted(void)
{
    if (RD8(CRAM->pad_pressed[0]) != 0) {
        WR8(CMGR->screen, SCREEN_LIST);
        jsr_push(0xDA4F);
        bm_redraw_list();
        jsr_pop();
    }
}

void abi_bm_act_deleted(void)
{
    bm_act_deleted();
}
