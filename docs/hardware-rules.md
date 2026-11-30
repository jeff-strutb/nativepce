# Appendix A: the PC Engine's rules

**Status: written at stage 1 of `native-engine-plan.md` (2026-11-29) from the documents alone, for the maintainer's
review, and read, not run, when written. Since then the scene suite holds many of these rules against Beetle PCE and
the documents ([`checks.md`](checks.md) section 3; `scenes.py --list` names each scene's rules, and the rules no scene
holds), and the engine has had to choose a reading where the sources are silent or OPEN: those readings, each the
engine's own and provisional, are in section 12.**

This is every feature of the hardware in scope, each as the console's observable output (what is seen, heard or read
back), in this document's own words, with where it comes from. It is the plan's appendix A. `api.md` section 12 maps
every rule here to a call, or lists it as retired with the reason. No game's code was read for any of it.

## How to read it

Each rule has an id (`V-3`), the rule, and its sources:

- **Docs**: published hardware documentation and reverse-engineering notes, by a tag and the section or page. Every
  tag, with its full name and where it is found, is in section 10. Hudson's own manuals (`HU-*`) are the primary
  documents; they were read from an OCR text, which is noisy in tables.
- **Beetle**: where Beetle PCE implements the rule, as `file:lines` in libretro's `beetle-pce-libretro` at commit
  `974fe085a9842be2069afc95beaf469a90e9ae44` (2026-11-22), under `mednafen/`. It was fetched into
  `references/beetle-pce` (not tracked) and read only; it is GPL, and nothing of its code or tables is in this
  repository. Beetle PCE is not cycle exact: it is a witness, not the truth (plan, stage 2).
- **Card**: where the System Card 3.0 record (`cards/super-3.0-j/src`) shows the BIOS using the rule, by its entry
  (`bank:address name`): evidence of how the hardware was driven, never the shape of anything native.

Marks:

- **OPEN**: the sources disagree, or the rule depends on when within a line or a picture something happens, which
  Beetle PCE cannot settle (plan, stage 2, "What the reference may decide"). Each reading is given; none is chosen.
- **UNSOURCED**: no published document was found for it. Where Beetle PCE is the only source, that is said.
- **SETTLED**: a reading chosen by the maintainer's direction of 2026-11-29 (plan, stage 2): where a primary document
  (Hudson's, NEC's or OKI's) or a hardware-tested note settles a rule and Beetle PCE differs, the rule follows the
  document. The rule's text above the mark is the settled reading; the reading set aside and why is in the mark.
  Documents that disagree among themselves, or a forum summary alone, settle nothing.

The rules still OPEN or UNSOURCED stay as documented guesses for now (the maintainer, 2026-11-30): he has a real PC
Engine and will test them later. The scenes whose ROMs would settle the most, and what to look at, are
[`console-tests.md`](console-tests.md).

Numbers: the master clock is 21.477 MHz (6 x the NTSC colour carrier, 3.579545 MHz). The console's pixel, processor
and sound clocks are divisions of it. They appear here because the rules are stated in them; nothing native counts
them (principle 5). Voices, sprites and palettes are numbered as the documents number them.

---

## 1. The video controller (HuC6270): the background

**V-1. Tiles.** A background tile ("character") is 8 x 8 texels of 4 bits, held as four bit planes in 16 words: words
0-7 a row each, plane 0 in the low byte and plane 1 in the high; words 8-15 the same for planes 2 and 3. The leftmost
texel is a byte's top bit. Tile n is the 16 words from word 16 n; 4,096 numbers, of which only 0-2,047 lie in a
64 KB console's memory.
Docs: [HU-VDC] 2.3.1, 2.3.3 (H7-13, H7-15); [MAC-PCE] 5.2; [SCHL] 2. Beetle: `hw_video/huc6270/vdc.cpp:34-51`.

**V-2. The map (background attribute table).** Entries of one word from video memory's start, row by row: bits 0-11
the tile, bits 12-15 the palette (entries 16 p to 16 p + 15). No flip and no priority.
Docs: [HU-VDC] 2.3.2 (H7-14); [MAC-PCE] 5.2. Beetle: `vdc.cpp:797-804, 816-818`.

**V-3. Map sizes.** 32, 64 or 128 tiles wide (the fourth setting 128 again) by 32 or 64 high. The map always repeats
in both directions. A size change takes effect at the start of the vertical blank.
Docs: [HU-VDC] (11)(c) (H7-9); [MAC-PCE] 5.1 register 9, 5.2. Beetle: `vdc.cpp:30-32, 767-770, 781, 797, 829`
(taken once a picture, `vdc.cpp:383, 500`). Card: `00:E267 ex_scrsiz`.

**V-4. Scroll.** The horizontal scroll is 10 bits and the vertical 9: the map's pixel at the picture's left and the
map's row at its first line, wrapping at the map's size.
Docs: [SCHL] 4 registers 7, 8; [HU-VDC] (9), (10) (H7-7). Beetle: `vdc.cpp:1263-1270`.

**V-5. When the scroll takes effect.** Each line takes the horizontal scroll: a change shows from the next line. The
first line shows the vertical scroll's row and each later line the next. A vertical scroll written during the display
shows on the next line as if it were *value + 1*, and the lines after go on from there (so a split writes the row
wanted less one).
Docs: [HU-VDC] (9), (10) (H7-7); [HU-TECH] "Displaying Status Lines"; [AP-6270] registers 7, 8. Beetle:
`vdc.cpp:329-338, 655-676, 1267-1270`.
**SETTLED:** next line and value + 1, by Hudson's manual and tech notes; [PCEDOC] Video "Scrolling" ("at once") is an
early unattributed note against the primary document. **OPEN (timing):** where in the line each is taken (no source
gives the dot; Beetle PCE's figures depend on the display start, `vdc.cpp:415-431`).

**V-6. The background off.** With the background off and the sprites on, the background draws nothing and the sprites
show over the backdrop (entry 0). The settings are taken from the next line's display.
Docs: [HU-VDC] (7)(c)(d) (H7-6). Beetle: `vdc.cpp:447-452, 695-710`.
**SETTLED:** the backdrop, by two independent notes ([MAC-PCE] 5.1 register 5, hardware-tested; [AP-6270] "VRAM
Access"), where Beetle PCE shows the border (`vdc.cpp:703`). The timing is Hudson's ("from the next horizontal display
period"); [MAC-PCE]'s "can be changed at any time" says when it may be written, not when it shows.

**V-7. Four-colour background.** With video memory read at its slowest setting, only one plane pair of each tile is
fetched, chosen by a bit: planes 0 and 1 (colours 0-3) or planes 2 and 3 (colours 0, 4, 8, 12, the missing planes
reading 0). The choice takes effect on the next line; the slowest setting itself at the vertical blank.
Docs: [HU-VDC] (11)(a)(d) (H7-8, H7-9), 2.3.5 (H7-18); [AP-6270] "VRAM pixel width"; [MAC-PCE] 5.1 register 9.
Beetle: `vdc.cpp:783-791, 803, 812-832`.
**SETTLED** (stage 4, under the maintainer's direction of 2026-11-29): the plane choice from the next line, by Hudson's
manual. Beetle PCE takes the whole register once a picture, at the vertical sync (`vdc.cpp:383, 500, 787`), so it
keeps the picture's first choice throughout (`scenes.py` `four-colour-by-line`, DOCUMENT).

**V-8. Picture width.** The picture is (display width + 1) x 8 pixels, the display width a 7-bit setting. The
horizontal settings can change on any line. Where a line has no picture, the border colour shows. Working widths
measured: 240, 256, 288 at the slowest pixel clock, 320, 336, 376 at the middle, 480, 512, 536 at the fastest.
Docs: [HU-VDC] (13)(a) (H7-10), (12), (13) (each period); [MAC-PCE] 7, 9; [SCHL] 4 register 11. Beetle:
`vdc.cpp:54-57, 447-452, 687, 693, 754-760`. Card: `00:E29D ex_scrmod` accepts 10 to 34 columns at the slowest clock
and 16 to 44 at the middle one.

**V-9. Picture height and place.** The television picture is 263 lines (14 blank at the top, 242 that can show
picture, 4 blank, 3 of sync); the vertical settings (sync width, display start, display height of 9 bits, display
end) place the picture's lines inside it, and are taken only outside the display. Usual heights are 192, 224 and 240.
Docs: [MAC-PCE] 7, 9; [HU-VDC] (14)-(16) (H7-10, H7-11). Beetle: `vdc.cpp:59-62, 377-388, 487-509`,
`pce/vce.cpp:417, 550, 611`. Card: `00:E341 set_screen_rows` (rows x 8 lines), `00:E29D ex_scrmod` (10 to 30 rows).
**OPEN:** 262 or 263 lines (C-9).

**V-24. A picture shorter than the frame repeats.** If the vertical settings leave lines over in the frame, the
controller starts its count again and the picture shows a second time lower down.
Docs: [MAC-PCE] 7. Beetle: `vdc.cpp:343-390` (its phases run round until the next vertical sync).

## 2. The video controller: sprites

**V-10. The sprite table.** 64 sprites of four words: y (10 bits), x (10 bits), the pattern number (10 bits, in bits
1-10, bit 0 the two-plane choice of V-17), and attributes: palette (bits 0-3, entries 256 + 16 p onward), in front of
the background (7), 32 wide (8), horizontal flip (11), height (12-13), vertical flip (15).
Docs: [HU-VDC] 2.4.2 (H7-20 to H7-23); [MAC-PCE] 5.3; [SCHL] 6; [PAT-4951038]. Beetle: `vdc.cpp:857-864, 873-880`.
Card: `00:E63C ex_sprput`, `00:E643 sat_put_sprite`.
**SETTLED:** height's third value shows 64, as the fourth ([MAC-PCE] 5.3, tested); Hudson's "not to be used" ([HU-VDC]
H7-23) forbids it without saying what it shows, so the two do not conflict. Y comes first, by Hudson's manual; the
patent's figures ([PAT-4951038] 6A, 6B) are an embodiment, not the chip.

**V-11. Sprite place.** Coordinates run 0-1,023; (32, 64) is the picture's top left pixel. Nothing wraps.
Docs: [HU-VDC] 2.4.2 (a)(b) (H7-21), fig. 2-2-1 (H7-13); [MAC-PCE] 5.3; [PAT-4951038]. Beetle: `vdc.cpp:873-874, 882,
974, 1001`.

**V-12. Sprite patterns.** A pattern is 16 x 16 texels in 64 words: 16 rows of plane 0, then planes 1, 2 and 3; the
leftmost texel is bit 15. Pattern n is the 64 words from word 64 n (0-511 in a 64 KB console). Texel 0 is
see-through.
Docs: [HU-VDC] 2.4.2 (c), 2.4.3, 2.4.4 (H7-21, H7-24); [MAC-PCE] 5.3; [SCHL] 6. Beetle: `vdc.cpp:923-941, 986-995`.
**SETTLED:** 64 words a pattern, by Hudson's manual and [MAC-PCE]; [PCEDOC] Video's 5-bit shift is against both.

**V-13. Sprites larger than a pattern.** A 32-wide sprite is the pattern with bit 0 clear on the left and set on the
right; 32 or 64 high take bits 1-2 for the rows. Those bits of the number are ignored (forced to 0), so a 32 x 64
sprite starts only on every eighth pattern: the cell at column c, row r is n + c + 2 r.
Docs: [HU-VDC] 2.4.2 (h)(i) (H7-22, H7-23); [MAC-PCE] 5.3; [PAT-4951038] figs 11B-12C. Beetle: `vdc.cpp:862-863,
906-910, 948-953`.

**V-14. Flips** mirror the whole sprite, its cells as a group.
Docs: [MAC-PCE] 5.3; [HU-VDC] 2.4.2 (h)(i). Beetle: `vdc.cpp:903-904, 914-915, 952, 988-989`.

**V-15. Priority.** A sprite in front of the background shows over it; one behind shows only where the background's
texel is 0. Between sprites the lower-numbered is in front, whatever their priority: a sprite behind the background in
front of a sprite in front of it hides it and lets the background show through.
Docs: [HU-VDC] 2.4.1 (2) (H7-19), 2.4.2 (e) (H7-21); [MAC-PCE] 5.3; [PAT-4951038] fig. 2B. Beetle: `vdc.cpp:972,
977-978, 1009, 1036, 1042-1051`.

**V-16. Sprites off; both off.** The sprites' setting is taken as the background's (V-6). With both off when a
picture's display begins, the controller does no fetching for that picture ("burst mode"), and puts out the border
colour (entry 256) throughout; it ends the picture after either is set again.
Docs: [HU-VDC] (7)(d) (H7-6), 2.3.6 (H7-18); [AP-6270] "VRAM Access"; [HU-TECH] "Displaying a Time Gage"; [MAC-PCE]
6. Beetle: `vdc.cpp:354-375, 610-639`.
**OPEN:** both off from a line inside a picture: the backdrop (entry 0; Beetle PCE, `vdc.cpp:700-701`) or the border
([MAC-PCE] 6: entry 256 is used inside the display "when both layers are off"). **OPEN (timing):** whether burst is
decided at the picture's start ([HU-VDC]) or the display's start ([AP-6270]); [MAC-PCE] 5.1 note 1 is unsure.

**V-17. Two-plane sprites.** At a slower sprite reading setting, bit 0 of a sprite's pattern word chooses planes 0
and 1 or planes 2 and 3, giving four colours.
Docs: [HU-VDC] (11)(b) (H7-8), H7-21; [AP-6270] "Sprite pixel width"; [MAC-PCE] 5.3. Beetle: `vdc.cpp:919-935`.
Card: `00:E272 ex_dotmod`; `00:E29D ex_scrmod` sets `0x0A` at the middle clock.
**OPEN:** which setting: the slowest only ([HU-VDC], the "2-dot 4-colour mode"; [AP-6270]) or either of the two
slower ([MAC-PCE]). Beetle PCE's reading, the second setting alone (`vdc.cpp:919`), is against all three and is set
aside. **UNSOURCED:** which colours the planes 2-3 choice gives (Beetle PCE: 0-3).

**V-18. The line limit.** A line shows at most 16 sprites, a 32-wide sprite taking two places; the lowest-numbered are
kept, and a 32-wide sprite with one place left shows its left half. The table is searched from 0 to 63 in the line
before.
Docs: [HU-VDC] 2.4.1 (6) (H7-19); [MAC-PCE] 5.3; [PAT-4951038]. Beetle: `vdc.cpp:866-900, 948-953`; an option lifts
it, `pce/vce.cpp:205`, `libretro.cpp:1100`.
**OPEN (timing):** the search and the fetching are done in the horizontal blank, so how many sprites a line can have
depends on the display width and the blank's length: under 32 columns fewer of the table are searched, and a short
blank fetches fewer than 16 ([HU-VDC] 2.4.1 (6) table, partly unreadable; [MAC-PCE] 5.3 note 1). Beetle PCE always
searches 64 and keeps 16. **SETTLED** that the count depends on those settings (Hudson's manual, with [MAC-PCE]),
which Beetle PCE does not have; **OPEN** in its exact numbers, the table being partly unreadable in the OCR.

**V-19. Overflow.** The controller raises its overflow status (and interrupt, if enabled) when a line has too many
sprites, or their patterns cannot all be fetched in the blank; it can be raised by sprites off the screen.
Docs: [HU-VDC] (2)(b) (H7-4); [MAC-PCE] 5, 5.3. Beetle: `vdc.cpp:891-897`.
**SETTLED:** raised when a 17th sprite is found for a line: [HU-VDC] H7-19 (16 shown, the 17th dropped) and
[MAC-PCE] (tested) agree, and H7-4's "more than 17" reads as the same 17th. **OPEN (timing):** the line it is raised on.

**V-20. Sprite 0's collision.** When an opaque texel of sprite 0 falls on an opaque texel of another sprite kept for
that line, the collision status is raised (and interrupt, if enabled); never outside the display.
Docs: [HU-VDC] (2)(a) (H7-4); [MAC-PCE] 5, 5.3. Beetle: `vdc.cpp:980-1011`.
**OPEN (timing):** when in the line it is raised.

**V-21. When the sprite table takes effect.** The controller draws from its own copy of the table, filled only from
video memory, once at the start of the vertical blank: when asked (once) or every picture (a setting). A change shows
from the next picture. Its completion status comes four lines after the last line of display.
Docs: [HU-VDC] (17)(e), (21), note (b) (H7-11, H7-12); [MAC-PCE] 5, 5.4. Beetle: `vdc.cpp:322-327, 556-577,
392-395`. Card: `00:E40B ex_sprdma`.
**SETTLED:** bit 4 repeats it, by Hudson's manual and [SCHL]; the patent text's bit 5 is an embodiment.

**V-22. Video memory and its copies.** 64 KB (the controller addresses 128 KB; the upper half mirrors). Writes and
reads go through an address that steps by 1, 32, 64 or 128 words. A block copy within it runs only in the vertical
blank or in burst mode.
Docs: [MAC-PCE] 5, 5.4; [HU-VDC] (3)-(7), (17)-(20) (H7-5, H7-6, H7-11, H7-12); [AP-6270]. Beetle:
`mednafen/settings.cpp:61-62`, `vdc.cpp:271-320, 1185-1302`. Card: `00:E382 ex_imode`, `00:E45D ex_setdma`,
`01:CBF0 clear_vram`.
**SETTLED:** a copy still running when the display starts is cancelled, with no completion status ([HU-VDC] (2)(e),
note (a), stated outright); [MAC-PCE] 5.4's "paused" is marked by its author as a guess ("It seems to me").

**V-23. Raster compare and the vertical blank.** The controller can interrupt on a chosen line, the count being 64
at the display's first line, so a display line is its value less 64; and once a picture at the vertical blank's start.
Docs: [HU-VDC] (8) (H7-7), (2) (H7-4); [HU-TECH] "Displaying Status Lines"; [MAC-PCE] 5, 5.1 register 6. Beetle:
`vdc.cpp:397-411, 678-684`. Card: `00:E41F ex_setrcr`, `00:E3C7 ex_rcron`, `00:E3B5 ex_vsync`.
**OPEN:** the count is 64 on the line before the display ([HU-VDC]) or on its first line ([MAC-PCE]): one line apart.
**OPEN (timing):** where in its line the interrupt falls, and so which line its handler's changes reach.

## 3. The colour encoder (HuC6260)

**C-1. Colours.** 512 entries of 9 bits: blue bits 0-2, red 3-5, green 6-8.
Docs: [HU-VCE] 2.1.2, 2.2 (H6-3 to H6-5); [HU-TECH] "Packing Color Data"; [MAC-PCE] 6. Beetle: `pce/vce.cpp:733-735,
812-826`. **UNSOURCED:** the levels each step gives on the video output (Beetle PCE's are its own, 36 of 255 a step).

**C-2. Palettes.** Entries 0-255 are the background's 16 palettes of 16; 256-511 the sprites'.
Docs: [HU-VCE] 2.2.1, 2.2.2 (H6-4, H6-5). Beetle: `vdc.cpp:1031, 1049`, `pce/vce.cpp:500, 512`.

**C-3. Colour 0.** Entry 0 is the backdrop; every background palette's colour 0 shows it, as the controller puts out
palette 0 for a texel 0. Entry 256 is the border. The other palettes' colour 0 entries are never seen.
Docs: [HU-VDC] 2.3.5 (H7-18); [HU-TECH] "Displaying a Time Gage"; [MAC-PCE] 6; [SCHL] 2. Beetle: `pce/vce.cpp:680-695`.

**C-4. When a colour takes effect.** A colour written shows from the pixel being drawn.
Beetle: `pce/vce.cpp:792-830`. Docs: [MAC-PCE] 6 "Palette flicker" (writes during the display are seen at once,
with C-10). **OPEN (timing):** where along the line a write lands.

**C-10. Writing colours during the display smears.** While the processor reads or writes the colour table during the
display, the encoder repeats the last pixel's colour, so short horizontal smears show.
Docs: [MAC-PCE] 6 "Palette flicker". Beetle: not modelled. Retired by the maintainer, 2026-11-29 (`api.md` section 12).

**C-5. Three pixel clocks.** The master clock divided by 4, 3 or 2: 5.37, 7.16 or 10.74 MHz (the fourth setting the
third again). Lines per picture do not change with it; about 342 pixels make a whole line at the slowest. Usual
widths: 256, 320-352 and 512.
Docs: [HU-VCE] 2.1.2 (1) (H6-3: only 4 and 3); [MAC-PCE] 2.4, 6, 9; [AP-6260] control. Beetle: `pce/vce.cpp:55,
563-570, 600, 709-710`. Card: `00:E29D ex_scrmod` uses the first two only.
The 10.74 MHz setting has no primary source but two independent ones ([MAC-PCE], tested; [AP-6260]). **OPEN:** how
its two values differ in colour fringing ([MAC-PCE] 6; [AP-6260] notes).

**C-6. Pixel shape.** Against a 4:3 picture: 8:7 at 5.37 MHz, 6:7 at 7.16 MHz, 4:7 at 10.74 MHz.
Docs: [PIN8] "Dot clock rates" (a general reference, read through a summary). Beetle: `pce/vce.cpp:55, 1025-1060`.
**OPEN / weakly sourced:** no PC Engine document gives it.

**C-7. The pixel clock by line.** Lines can differ in pixel clock (Beetle PCE takes a change at once, within a line).
Beetle: `pce/vce.cpp:104-155, 792-809`. Docs: [MAC-PCE] 6 (the clock changes pixels per line). [HU-VDC] (6) warns
against lowering the clock while video memory is being read or written. **OPEN (timing):** a change within a line.

**C-8. The colour burst.** Bit 7 removes the colour burst: the television shows grey.
Docs: [MAC-PCE] 6; [AP-6260] control. Beetle: `pce/vce.cpp:697-705, 746` (its grey). **UNSOURCED:** the greys shown,
and any primary source.
**The engine's provisional rule (not from a source):** a colour shown grey is its brightness by ITU-R BT.601's weights,
Y = 0.299 R + 0.587 G + 0.114 B, of the colour as the window shows it (C-1's levels), rounded to 0-255: the brightness
signal a composite television shows when no colour comes with it. Chosen by the maintainer's ruling of 2026-11-30 ("a
standard brightness formula, marked provisional until a real source turns up"); it is the engine's, not the console's.
Beside it, Beetle PCE's own greys (the `grey` and `line-grey` WITNESS scenes, recorded with no verdict): over the
`grey` scene's 68,040 pixels, the engine's level is the same as Beetle PCE's at 3,824 and above it by 1 to 3 at the
rest (a mean of 1.55 on 0-255); by line, Beetle PCE greys the picture's lines 100 to 138 whole, and line 139 differs
between its last two pictures, where the engine greys 100 to 139 as asked.

**C-9. Bit 2.** Either a 263-line picture in place of 262 ([AP-6260] control; Beetle `pce/vce.cpp:707, 611`), or a
half-pixel shift on alternate lines that blurs edges and alternates by picture ([MAC-PCE] 6; [AP-6260] notes describe
a per-picture shift as well). Card: `00:E341 set_screen_rows` writes the setting with it flipped.
**OPEN:** which, or both. No primary source.

**C-11. Composite blending at the middle clock.** At 7.16 MHz the pixel rate is twice the colour carrier, so alternate
pixels blend on a composite television.
Docs: [AP-6260] notes. Beetle: not modelled.

## 4. SuperGrafx: the second controller and the priority controller (HuC6202)

**S-1. Two controllers.** A second HuC6270 with its own 64 KB, all as sections 1 and 2; one encoder clocks both, so
they share the pixel clock and palette, each setting its own picture size.
Docs: [MAC-SGX] overview, "Video Priority Controller", "Miscellaneous". Beetle: `pce/vce.cpp:163, 420-422`,
`pce/pce.cpp:322-327`.

**S-2. How the two are combined.** Each of four regions (S-3) has its own four bits: show the first, show the second,
and an order. In the plain order the second's pixels are behind all of the first's. One order puts the first's
sprites behind the second's background (the first's background showing holes where its sprites are); another puts
the second's sprites in front of the first's background but behind the first's sprites. With both hidden, entry 0
shows, the border included.
Docs: [MAC-SGX] "Priority Control" (orders 00 and 11 plain, 01 first's sprites behind, 10 second's sprites between).
Beetle: `pce/vce.cpp:448-472` (its value 1 is the second's sprites between, value 2 the first's sprites behind).
**OPEN:** which value is which order: [MAC-SGX] and Beetle PCE give them the other way round. Run (stage 5, `scenes.py`
`sgx-order-value-0` to `-3`, `sgx-orders-random-1`, `-2`): Beetle PCE's values 0 and 3 show the plain order; its 1 shows,
pixel for pixel, the picture `api.md`'s `NPCE_ORDER_SECOND_SPRITES_BETWEEN` gives, and its 2 that of
`NPCE_ORDER_FIRST_SPRITES_BEHIND`, on content of single colours and on random content: its own code's reading, a witness,
not a second source. **OPEN (found at stage 5):** the border where the second controller is hidden. Beetle PCE shows
entry 0 in the margins wherever the second is hidden, the first shown or not (its first controller's border counting as
see-through, `pce/vce.cpp:472`), and entry 256 where the second is shown; [MAC-SGX] gives entry 0 only with both hidden,
"normally" 256. `api.md` 3.5 says nothing of the border under a region: the engine's stays entry 256.

**S-3. Windows.** Two windows of a 10-bit width each, counted from the left of the line, full height. Regions: neither
(second byte's high nibble), window 1 alone (second's low), window 2 alone (first's high), both (first's low).
Docs: [MAC-SGX] "Windows", "Priority Control". Beetle: `pce/vce.cpp:431-448, 896-901`.

**S-4. Where a window ends.** The width counts from the physical line's left, the display beginning at 64; below 64
the window is not seen; 1,023 is the whole width.
Docs: [MAC-SGX] "Windows". Beetle: `pce/vce.cpp:436-446, 534-539` (counts from the end of sync, plus 32 or 46).
**OPEN (timing):** the edge in picture columns depends on the display start. **UNSOURCED:** whether a window under 64
changes the border ([MAC-SGX] says it was not tested). Run (stage 5, `sgx-window-edge-c0`, `-c1`, with the System Card's
display settings): at the slowest pixel clock Beetle PCE's edge falls at picture column width - 64 exactly ([MAC-SGX]'s
reading); at the middle clock 14 columns later (its count starts from width + 46 there, + 32 at the others, `pce/vce.cpp:536`).

**S-5. At power on** both regions' bytes are `0x11`: the first controller shown everywhere, the second hidden, no
windows.
Docs: [MAC-SGX] "Priority Control". Beetle: `pce/vce.cpp:257-260`.

## 5. The sound generator (PSG, in the HuC6280)

Voices are numbered 1-6 here, as the documents number them.

**P-1. Six voices** of a 32-step wave, 5 bits a step, unsigned.
Docs: [HU-PSG] 1.1, 2.1, 2.4 (P8-1, P8-2); [PAT-4924744]. Beetle: `hw_sound/pce_psg/pce_psg.h:26-51`,
`pce_psg.cpp:483-503`.

**P-2. Period.** 12 bits: the pitch is 3,579,545 / (32 x period) Hz (Hudson's figure: 7.16 MHz / (64 x period)).
Docs: [HU-PSG] 2.2.1 (P8-9), 3 (P8-12); [MAC-PCE] 2.4. Beetle: `pce_psg.cpp:171-190, 434-448`, `pce/pce.cpp:184`.
**SETTLED:** a period of 0 plays as 4,096, the lowest pitch ([MAC-PCE] 10, tested); Hudson's "forbidden" ([HU-PSG]
2.2.1) does not say what it plays, so the two do not conflict.

**P-3. Writing the wave.** The voice's on and direct bits make four modes: off, writing (each value stored at the
next step); off and direct, the step counter reset; on, playing; on and direct, direct output (P-4). To write from the
first step: reset, then write 32 values. The counter also resets when direct mode goes off.
Docs: [HU-PSG] 2.1.5 (1), 2.1.7 (P8-4, P8-5); [PAT-4924744]; [MAC-PCE] 10. Beetle: `pce_psg.cpp:450-503`.
**OPEN:** writes while the voice plays: ignored ([MAC-PCE] 10) or stored at the step playing (TurboXray in
[PCEFX-LFO]; Beetle PCE, `pce_psg.cpp:487-492`). **UNSOURCED:** that turning a voice on moves it one step (Beetle PCE
alone, `pce_psg.cpp:460-467`).

**P-4. Direct mode (DDA).** Each value written goes straight to the output and holds until the next; the wave is not
changed. A game plays a sample by writing at its own rate.
Docs: [HU-PSG] 2.1.5 (1), 2.1.7 (3) (P8-4, P8-5); [PAT-4924744]. Beetle: `pce_psg.cpp:497-502, 576`.

**P-5. Volume.** A voice's level (5 bits), its left and right balance (4 bits each) and the PSG's left and right (4
bits each) are attenuations that add, upper four bits left and lower right. Each balance step and each step of the
level's top four bits is 3 dB; the level's lowest bit is 1.5 dB. A side is silent when any of the three is 0, or when
the three attenuations, counted in 3 dB steps from their tops (15 less each, the level by its top four bits), sum to
more than 15 (past 45 dB).
Docs: [HU-PSG] 2.1.2, 2.1.5 (2), 2.1.6, 2.3 (P8-3, P8-4, P8-10); [PAT-4924744]; [NESDEV-PSG]. Beetle:
`pce_psg.cpp:30-65, 394-409`.
**SETTLED:** by Hudson's manual, section 2.3 (P8-10), stated with its arithmetic. Beetle PCE differs in two ways and
is set aside: it maps a balance step to a 1.5 dB count through a table that is not a constant 3 dB a step
(`pce_psg.cpp:61-65`), and it silences at 31 of its 1.5 dB steps, 46.5 dB (`pce_psg.cpp:403-406`). [PCEDOC] Audio's
reversed nibbles and 4-bit level are against Hudson, the patent and [DC-PSG]. **OPEN (the curve):** Hudson gives
"about" 1.5 dB and 3 dB a step, so the curve's real shape beyond the nominal steps is not proven either way; the engine
is held to the nominal figures. What Beetle PCE showed (stage 6, `psg-level`, `psg-balance`, `psg-silence`, 2026-11-29):
within 0.14 dB of the nominal figures to 31.5 dB, then further under them as the attenuation grows: 0.18 dB at 33 dB,
0.19 at 36, 0.24 at 39, 0.27 at 42, 0.36 at 45, the same for a level, a balance or the PSG's balance at the same
attenuation. Its own table's 2^(-1/4) unit, truncated to whole numbers, gives 0.13 at 33 dB and 0.17 at 45; the rest
grows as its signal falls (its arithmetic past the voices' counts). Recorded as a WITNESS from 33 dB (the maintainer,
2026-11-29).

**P-6. When a volume change is heard.** Beetle PCE applies a change to one voice side at a time, in turn, about 256
of its 7.16 MHz counts apart.
Beetle: `pce_psg.cpp:626-699`. **UNSOURCED** (Beetle PCE alone); **OPEN (timing)**.

**P-7. The output's form.** Beetle PCE has two: the HuC6280's output always above zero (an offset volume changes
move), the HuC6280A's centred. It takes the first for a PC Engine and the second for a SuperGrafx.
Beetle: `pce_psg.cpp:30-58, 126-150`, `pce/pce.cpp:348-352`, `mednafen/settings.cpp:31`. **UNSOURCED** (Beetle PCE
alone); **OPEN:** which consoles have which.

**P-8. Noise.** Voices 5 and 6 can put out noise in place of the wave: a pseudo-random square wave, a new value each
64 x (31 - rate) cycles of 3.58 MHz for a 5-bit rate.
Docs: [HU-PSG] 2.1.8, 2.3.3 (P8-6, P8-9); [PAT-4924744]. Beetle: `pce_psg.cpp:192-205, 505-513, 113-119`.
**OPEN:** rate 31: undefined ([HU-PSG]), higher and quieter than 30 ([NESDEV-PSG]), every 32 cycles (Beetle PCE).
**UNSOURCED:** the shift register's length and taps (Beetle PCE's are 18 bits, `pce_psg.cpp:67`).

**P-9. Modulation (LFO).** Voice 2's wave bends voice 1's period: depth 1, 2 or 3 adds the step less 16 (16 is 0),
shifted up 0, 2 or 4 bits; voice 2 runs at its period times an 8-bit rate (one 20-bit divider). The trigger bit at 1
resets voice 2 and stops the modulation; at 0 it runs. It works only with both voices on; voice 2 is heard unless its
level is 0.
Docs: [HU-PSG] 2.1.9, 2.1.10, 2.2.2 (P8-6 to P8-9); [PAT-4924744]; [PCEFX-LFO]. Beetle: `pce_psg.cpp:175-189,
515-531, 576, 601-608, 636-646`.
**SETTLED:** depth shifts 0, 2, 4, by Hudson's manual and the measurements in [PCEFX-LFO] (MagicKit's x16 and x256
are reported there as its errors); the trigger bit resets and stops at 1 and runs at 0, by Hudson's manual (the
forum's "enable" is the same bit read as 0 to run). **OPEN:** that at the fastest rates the value seems to hold
([PCEFX-LFO], a summary); a rate of 0 (no source; Beetle PCE: 256). Beetle's author marks its modulated stepping as
not accurate (`pce_psg.cpp:607`): the rule is Hudson's 20-bit divider.

**P-10. Very high pitches.** Beetle PCE plays a period of 3 or less as the wave's average.
Beetle: `pce_psg.cpp:27-28, 126-150, 164-165, 581-592`. **UNSOURCED** (Beetle PCE's shortcut).

How Beetle PCE makes the PSG's sound, for decision D, is in section 9.

## 6. ADPCM (the CD unit's MSM5205)

**A-1. Memory.** 64 KB of sample memory, written and read through addresses. The chip sees it as 128K 4-bit codes, so
a sample can start on any code; lengths are in bytes, a length of 0 meaning 64K.
Docs: [AP-5205] overview, memory; [MAC-PCE] 8; [HU-CDSW] 5.8. Beetle: `pce/pcecd.cpp:437, 702-729, 781-795`. Card:
`00:F4D8 ad_write`, `00:F407 ad_read`.
**SETTLED:** a play can start on any code, by two independent notes ([AP-5205], from the memory's wiring; [MAC-PCE] 8,
the address bits' code offset); Beetle PCE starts on a byte (`pce/pcecd.cpp:768`) and is set aside.

**A-2. The code.** Two 4-bit codes a byte, the high first. Each code is a sign and three bits: the change is the step
times (b2 + b1/2 + b0/4 + 1/8), added to a 12-bit value; the step comes from a table of 49 (16 to 1,552), its index
moved by -1, -1, -1, -1, 2, 4, 6, 8 by the three bits and kept to 0-48. A play starts at half scale (2,048) and the
first step. Past either end the 12 bits wrap (the MSM5205 has no overflow protection). The chip's converter takes 10
of the 12 bits.
Docs: [OKI-1987] MSM5205 (pp. 21-26), "Basic ADPCM Method" (pp. 3-6); [DIALOGIC] pp. 3, 5-7; [AP-5205] "identical to
VOX". Beetle: `pce/pcecd.cpp:763-771, 944-958`, `sound/okiadpcm.h:74-108`, `sound/okiadpcm.cpp:22-35`.
**UNSOURCED for this console:** that the chip's table is Dialogic's (only "identical to VOX", [AP-5205]) and that the
high code comes first (implied by the same).

**A-3. Rates.** The chip's clock is about 1.54 MHz / (16 - n), n 0-15, giving about 2.005 kHz to 32.09 kHz.
Docs: [AP-5205] (measured); [MAC-PCE] 8 (32 kHz / (16 - n)); [HU-BIOS] AD_PLAY, AD_CPLAY (codes 0 to 14 only, so 2 to
16 kHz); [HU-CDSW] 5 (16, 8, 4, 2 kHz). Beetle: `pce/pcecd.cpp:441, 765, 800-805, 921` (32,087.5 Hz / (16 - n)). Card:
`00:F5C6 ad_play` refuses n of 16 and up, so takes 15.
**SETTLED:** all 16 values play, n = 15 at about 32 kHz: measured on the hardware ([AP-5205]), and the 3.0 card's own
code takes it. Hudson's 16 kHz is the BIOS manual's and tool's limit, not the chip's. **OPEN:** the base, 32,000 Hz
([MAC-PCE], quoting a list post), about 32,088 Hz (1.5402 MHz measured / 48, [AP-5205]; Beetle PCE's 32,087.5) or
about 31,980 Hz (the schematic's 9.21 MHz / 6 / 48, the same page); it may differ between consoles
(`pce/pcecd.cpp:23-24`).

**A-4. Playing a length.** A play starts at the read address and counts its length down a byte at a time. With the
stop bit, it stops at the length's end; without, it plays on. Under half the data left, a half status is raised;
at the end, an end status.
Docs: [MAC-PCE] 8 (ports 3, C, D); [HU-BIOS] AD_STAT, AD_PLAY. Beetle: `pce/pcecd.cpp:46-75, 760-778, 923-941`. Card:
`00:F5C6 ad_play`, `00:F5F5 ad_play_latch` (starting with both bits, `0x60`).
**UNSOURCED** at register level: [MAC-PCE] 8 says the end and half bits were not worked out. Beetle PCE's half status
is "under 32,768 bytes of length left", not half of the play.

**A-5. Repeat is the card's.** The chip has no repeat: the System Card's `ad_play` repeats by answering the end
interrupt, stopping the unit and starting the same play again.
Card: `00:F5C6 ad_play` (bit 7 of `_DL`), `irq_adpcm` under `00:E742 cd_interrupt`. Docs: [HU-BIOS] AD_PLAY (a mode bit
for repeat); the hardware source for it was not found.

**A-6. Reset and stop.** A reset bit, set then cleared, clears the pointers and stops the play; clearing the play bit
stops it.
Docs: [MAC-PCE] 8 port D. Beetle: `pce/pcecd.cpp:738-771`. Card: `00:F37F ad_reset`, `00:F6C1 ad_stop`.

**A-7. The fader.** The CD unit fades its CD audio or its ADPCM out, by a long or a short time.
Docs: [HU-BIOS] CD_FADE (6.0 s and 2.5 s); [MAC-PCE] 8 port F (about 8 s and 2 s measured for CD audio; ADPCM
untested). Beetle: `pce/pcecd.cpp:807-828, 622-637` (6.0 and 2.5 s, marked to be measured, `pce/pcecd.cpp:28`).
**OPEN:** the times, and the curve.

**A-8. The output filter.** Beetle PCE's model of the unit's analogue output: two low-pass stages.
Beetle: `pce/pcecd.cpp:834-991`. **UNSOURCED** (Beetle PCE alone).

## 7. Input devices

**I-1. The pad.** The port has two lines out (select, clear) and four in, a pressed button reading 0. Select high
gives the directions, select low I, II, select and run. Clear high gives 0 on all four lines.
Docs: [MAC-PCE] 4; [PCI] 2-button; [TILTON]; [AP-PORT]. Beetle: `pce/input/gamepad.cpp:71-94`, `pce/input.cpp:214-245`
(clear high not modelled, `gamepad.cpp:90-91`). Card: `00:E49A ex_joysns`.
**SETTLED:** up, right, down, left, by [PCI] (measured with a scope) and [TILTON] (the pins); [MAC-PCE] 4's order is
against both.

**I-2. The six-button pad.** Scans alternate with clear's pulses: one gives the four directions all pressed with select
high and III, IV, V, VI with select low; the other the normal pad. A switch turns it to a two-button pad.
Docs: [PCI] 6-button; [AP-AV6]; [PCEDOC] IO. Beetle: `pce/input/gamepad.cpp:75-81, 96-104` (changes set when clear
falls with select high). **OPEN:** what edge changes the set ([PCI]: clear's pulses; [PCEDOC]: a chip that switches
continuously).

**I-3. The multitap.** Five pads in turn: clear rising with select high goes back to pad 1, select rising with clear
low to the next; after the fifth, 0 on all lines; an empty port all 1s.
Docs: [MAC-PCE] 4 Turbo Tap; [TILTON]; [PCI] multitap. Beetle: `pce/input.cpp:185-212`. Card: `00:E49A ex_joysns`.

**I-4. The mouse.** Four scans a read: with select high the movement since the last read, x's high four bits, x's low,
y's high, y's low; with select low the buttons. The sequence starts again by itself if not read within about
0.55-0.6 ms.
Docs: [PCI] mouse. Beetle: `pce/input/mouse.cpp:75-113` (kept to -127..127, the sign reversed).
**UNSOURCED:** the sign of each direction and its range (Beetle PCE alone).

**I-5. The port's other lines** say whether a CD unit is attached and the console's region.
Docs: [MAC-PCE] 4; [AP-PORT]; [MAC-SGX] I/O. Beetle: `pce/input.cpp:223-228`.
**OPEN:** each line's sense ([MAC-PCE] against [AP-PORT], [PCEDOC]; [MAC-SGX] on the SuperGrafx's bit 7).

**I-6. Run and select together** resetting the game is the BIOS's and games' convention, not the pad's.
Card: `00:E49A ex_joysns`. Beetle: `pce/input/gamepad.cpp:53-64` (an option that hides it). Docs: none needed; no
hardware source has it.

## 8. Backup memory and Memory Base 128

**B-1. Backup memory.** 2 KB, battery-backed, on the CD interface (or a Tennokoe Bank, or the Duo). Locked at power on
(writes ignored, reads give 255); a write to the unit's unlock bit opens it, reading its status port locks it.
Docs: [MAC-PCE] 8 "Battery backed RAM"; [PCEDOC] IO; [AP-SCD]. Beetle: `pce/huc.cpp:45, 128-142`,
`pce/pcecd.cpp:543-544, 697-700`. Card: `00:FC49 bm_open`, `00:FC7F bm_close`.

**B-2. Its format is the BIOS's.** "HUBM", the size and the free space, then files of a checksum, a length and a
12-byte name; formatting takes a password. A software convention, not the hardware.
Docs: [HU-BIOS] "Back Up Memory Format", BM_FORMAT. Beetle: `pce/huc.cpp:30`. Card: `00:F858 bm_format`,
`00:FB96 bm_find_file`, `00:F8E3 bm_read`, `00:F955 bm_write`, `00:FA1A bm_delete`, `00:FA72 bm_files`.

**B-3. Memory Base 128.** 128 KB, battery-backed, between the port and the pad, read and written a bit at a time:
clear clocks a bit given on select; a set byte wakes it from passing the pad through; a command gives read or write,
an address in 128-byte units and a length; then it passes the pad through again. Its header is the games'
convention.
Docs: [MB128]; [PCI] Memory Base 128. Beetle: **not implemented**.
The length field is the same 20 bits read two ways ([PCI]: one count; [MB128]: 3 bits and 17): no difference in
what is stored.

## 9. The music code's timer, and decision D

**T-1. The timer.** The processor's timer counts a 7-bit value down once every 1,024 cycles of 7.16 MHz and interrupts
past 0: a driver on it ticks at about 6,991 / (value + 1) Hz.
Beetle: `pce/huc6280.cpp:498-531, 668-677`. Card: `02:C000 psg_on` (the driver on the timer or the vertical blank),
`02:C128 psg_tempo`. **UNSOURCED** in the documents gathered (the timer was not searched for; Beetle PCE and the card).

**D. How Beetle PCE produces the PSG's sound** (what decision D needs read first):

1. **Its time.** The PSG runs in counts of the master clock / 3 (7.159 MHz), brought up to each write and each
   picture's end (`pce/pce.cpp:184, 568-569`). Each voice changes at exact counts: its wave every 2 x period
   (`pce_psg.cpp:579-611`), noise at its rate (`pce_psg.cpp:550-569`).
2. **Band-limited steps.** Each change of a voice's output is added as a step into a buffer at the master clock / 12
   (1,789,772.7 Hz), spread over seven samples by one of two seven-tap tables, chosen by the count's half-sample phase
   (`pce_psg.cpp:69-103`).
3. **Filters.** That buffer is summed into levels, then through a one-pole low-pass (a quarter of the way a sample) and
   a one-pole high-pass (1/16,384 a sample), the author's model, noted as gentler than the author's own console
   (`pce/pce.cpp:580-589`, `sound/OwlResampler.cpp:120-200`). ADPCM and CD audio are mixed in there.
4. **Rate.** The 1.79 MHz stream is resampled by a polyphase filter to the output rate (`pce/pce.cpp:727-740`,
   `sound/OwlResampler.cpp`), 44,100 Hz in libretro (`libretro.cpp:1684, 1766`), at quality 3 and a rate error of
   0.0000009 (`mednafen/settings.cpp:36, 77-78`).
5. **Levels.** P-5's attenuations from a table of 2^-1/4 a step (`pce_psg.cpp:30-58`), P-7's two forms, P-10's
   shortcut, P-6's staggered volume, P-9's modulation stepped coarsely.

So Beetle PCE is exact in its counts up to its 1.79 MHz buffer, and from there a resampled approximation with its
author's filters. Decision D is the maintainer's: mix at the voices' own counts with exact phase and hold to Beetle PCE
within a stated tolerance (its filters and resampler not being the console's), or mix at a fixed rate by a stated rule
and compare sample for sample. Alongside it: P-5's volume follows Hudson's manual, where Beetle PCE's differs (SETTLED);
P-6 (when a volume change is heard) and P-7 (the output's form) are open.

---

## 10. Sources

Read 2026-11-29. Where a source was read through a summarising fetch, not line by line, it says so.

| Tag | Source | Where | Covers |
|---|---|---|---|
| HU-VDC | Hudson Soft, "HuC6270 CMOS Video Display Controller Manual" (English), pp. H7-1 to H7-25 | archive.org item `PCEDev` (OCR text) | Registers, timing, map, patterns, sprite table, burst, DMA, limits |
| HU-VCE | Hudson Soft, "HuC6260 CMOS Video Color Encoder Manual", pp. H6-1 to H6-6 | same | Colour table, clock divisions |
| HU-PSG | Hudson Soft, "HuC6280 CMOS Programmable Sound Generator Manual", pp. P8-1 to P8-12 | same | Every PSG rule, scale table |
| HU-TECH | Hudson Soft, "HuC62 Tech Notes" | same | Backdrop and border, raster +64, scroll -1 |
| HU-BIOS | Hudson Soft, "Hu7 CD System BIOS Manual" (BIOS 1.00) | same | ADPCM calls and rates, backup format, fade |
| HU-CDSW | Hudson Soft, "Hu7 CD System Software Manual", chapter 5 | same | ADPCM rates and memory |
| MAC-PCE | Charles MacDonald, "TurboGrafx-16 Hardware Notes" (`pcetech.txt`), 2002-02-28 | `cgfm2.emuviews.com/txt/pcetech.txt`, Wayback 2007-12-22 | Tested notes on every part |
| MAC-SGX | Charles MacDonald, "NEC SuperGrafx hardware notes" (`sgxtech.txt`), 2004-04-17 | `cgfm2.emuviews.com/txt/sgxtech.txt`, Wayback 2010-08-23 | The priority controller |
| AP-6270, AP-6260, AP-6280, AP-5205, AP-PORT, AP-AV6, AP-SCD | Archaic Pixels wiki: "HuC6270", "HuC6260", "HuC6280", "MSM5205", "Controller Port", "Avenue Pad 6", "Super CD-ROM²" | `archaicpixels.com` via the Wayback Machine, 2023 captures (the live wiki fails) | Latching, burst, control bits, ADPCM hardware and rates, port, pads |
| SCHL | Emanuel Schleussinger, "PC-Engine Video Display Controller Documentation" rev. 0.4 | `nakardo.github.io/emu-docs/PC Engine/vdcdox-0.4.txt` | Tile layout, registers, sprite table |
| PAT-4951038 | US patent 4,951,038, sprite display (as transcribed on AP-6270) | AP-6270 | Sprite order, 16 a line, sizes |
| PAT-4924744 | US patent 4,924,744, the PSG (as transcribed on AP-6280) | AP-6280 | PSG registers, volume, DDA, LFO |
| PCI | pce-devel, "PCE_Controller_Info" | `github.com/pce-devel/PCE_Controller_Info` | Pads, multitap, mouse, Memory Base 128, measured |
| MB128 | BlockoS, "mb128" | `github.com/BlockoS/mb128` | Memory Base 128 protocol |
| TILTON | Jay Tilton, "TurboGrafx-16 Controller", 2000 | `nakardo.github.io/emu-docs/PC Engine/tg16cont.html` | Pad pins, multitap |
| PCEDOC | "PC-Engine Documentation" (pce_doc) | `emudocs.org/PC Engine/pce_doc/` via the Wayback Machine | Early notes |
| OKI-1987 | OKI, "1987 Voice Synthesis LSI Data Book" | bitsavers mirror (`components/oki/_dataBooks`) | MSM5205: 12 bits, 10-bit output, overflow wraps |
| DIALOGIC | Dialogic, "Dialogic ADPCM Algorithm", note 00-1366-001, 1988 | `people.ece.cornell.edu/land/courses/ece4760/Speech/adpcm.pdf` | Decode rule, table, start, code order |
| PCEFX-LFO | PCEngine-FX forum thread on the LFO, 2014-12 to 2015-01 (summary) | `pcengine-fx.com/forums/index.php?msg=386527` | LFO measured |
| NESDEV-PSG | NESdev forum, "[PC Engine] PSG (sound) emulation", 2017-02 (summary) | `nesdev.nes.science/f23/t15517.xhtml` | Volume, noise rate 31 |
| DC-PSG | Data Crystal, "PSG (TG-16)", from David Shadoff's TGHack notes (summary) | `datacrystal.tcrf.net/wiki/PSG_(TG-16)` | PSG registers, 3.58 MHz |
| PIN8 | Pin Eight wiki, "Dot clock rates" (summary) | `pineight.com/mw/page/Dot_clock_rates.xhtml` | Pixel shapes |

## 11. Not found

- **The video controller:** the dot within a line at which the scrolls, enables and raster compare are taken; any
  hardware test of the sprite limit, its 16-pixel units or overflow timing; the line the sprite table's copy starts on.
- **The colour encoder:** a primary source for the 10.74 MHz clock, bit 2 and bit 7; a PC Engine source for pixel
  shape; the levels of the 3-bit colour steps and of grey.
- **The priority controller:** any NEC or Hudson document (US patent 5,355,175 was not read); a second write-up of its
  orders.
- **The PSG:** the noise register's length and taps; the output curve beyond the nominal steps; when a volume change is
  heard; the two chip revisions' outputs; Paul Clifford's PSG document (its download could not be reached).
- **ADPCM:** a register-level account of the end and half status and of playing on; that the chip's step table is
  Dialogic's; the code order on this console.
- **Input:** the mouse's signs; which edge changes the six-button pad's set.
- **Backup:** a hardware description of the HuCard-side backups (Tennokoe Bank).
- **The timer:** no document was gathered for it.
- Searched for and not found at all: David Michel's or MagicKit's hardware notes in readable form, a translated
  developer manual beyond the `PCEDev` item, Chris Covell's hardware test write-ups on sprites, burst or clocks.


## 12. The engine's readings where the sources are silent or OPEN

Where no source settles a rule, the engine has taken one reading so that it can be built and checked. Each is
provisional, the maintainer's to settle; none is claimed as the console's. The API's own readings (where `api.md` is
silent, not the hardware) are in [`api.md`](api.md) section 13.

**The colour encoder.**

- **C-1:** a colour's 3-bit step n is shown at n x 255 / 7 (the engine's own rule; the console's levels are
  unsourced). The scenes compare the engine with Beetle PCE in the console's 9-bit colours for that reason
  ([`checks.md`](checks.md) section 3).
- **C-6:** with `aspect` 0 the pixel's shape is taken from the general figures for the pixel clocks (no PC Engine
  source).
- **C-8:** grey is drawn by the provisional rule above (BT.601's brightness of the colour as shown), for a layer, the
  sprites, an image, a draw list, the backdrop and the border, by the picture or by line; the overlays stay in colour.

**The sound generator.**

- **P-2:** a period changed while a step plays takes effect from the next step (no primary source covers the reload).
- **P-3:** a voice turned on, or given its wave, starts its current step afresh at its period then, and one turned off
  keeps its step; leaving direct mode starts the wave at its first step.
- **P-4:** a direct value or a play replaces a play, and a play's last value holds.
- **P-5:** a decibel is 10^(-1/20): Hudson's "about 1.5 dB" a level step taken as 1.5 dB exactly. Beetle PCE takes
  2^(-1/4) a unit, which is 0.15 dB apart from it at 45 dB. A voice is silent where Hudson's 2.3 says, and heard by its
  arithmetic at the edge (level 2 with a balance of 14, 46.5 dB, which Beetle PCE silences).
- **P-7 (OPEN):** the output is centred: a step s is (s - 15.5) / 15.5 of the voice's swing.
- **P-8 (the register UNSOURCED):** noise is a 17-bit shift register, x^17 + x^14 + 1, seeded 1; a rate changed while
  noise is on takes effect from its next value; noise plays only in `NPCE_PSG_WAVE` mode.
- **P-9:** modulation needs voice 1 in `NPCE_PSG_WAVE` mode (Hudson: both voices on), and held, bends voice 0 by voice
  1's first step (Hudson: "using channel 2's sample 0").

**ADPCM.**

- **A-2:** Dialogic's quotients are taken whole (truncated): its pseudocode divides whole numbers into a whole 12-bit
  value, and A-2's "step times (b2 + b1/2 + b0/4 + 1/8)" is read so. Taken exactly and then rounded, codes would
  differ (17 x 1.875 is 31.875, against 17 + 8 + 4 + 2 = 31).
- **A-3 (OPEN):** the base rate is 32,087.5 Hz, the hardware's measured 1.5402 MHz / 48 ([AP-5205]); `adpcm_rate` n
  plays at 32,087.5 / (16 - n) Hz. Since API 1.2 the value is `NPCE_ADPCM_BASE_MHZ` in `npce.h`, which the engine
  plays by, so a game times a clip from the same value.
- **A-4 (UNSOURCED at register level):** `left` counts the code being heard to the length's end; `half` is playing with
  under half the length left, as [MAC-PCE] and [HU-BIOS] word it (not Beetle PCE's 32,768 bytes); past the length with
  `NPCE_END_ON`, ended 1, left 0 and half 1 while it plays on; a loop never ends; a stop does not set ended.
- **A-5:** a loop starts each pass from 2,048 and index 0, as the card's repeat restarted the play. A play's first value
  is heard from the call; after its end or a stop the voice is silent (the last value is not held).
- **A-7 (the curve OPEN):** the output is centred on half scale, (X / 4 - 512) / 512 of a voice's swing; a sample
  voice's full swing is a PSG voice's, 1/6 of full scale; its volume v is v / 255 of that on each side; a fade is even in
  those units, a step each output sample. The music player's volume and fade are the same, its full scale the output's.

