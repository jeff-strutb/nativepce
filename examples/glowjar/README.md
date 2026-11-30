# Glowjar

A small original game in the manner of a HuCard. A lamplighter walks a night lane, catching fireflies in a jar. Bats
swoop down: a hop onto one knocks it out of the air, and three hits from them end the run. A golden jar is worth five
fireflies. The best score is kept.

All of it is one C file, `glowjar.c`. Its art is drawn in the file as data (a hex digit for each texel), or made by its
code: the far hills, the moon, the stars and the touch buttons. The font is its own 4 × 5 bitmap. Its music and sound
effects are notes and a kick drum's steps, played by its own music code on the PSG. It reads one file of its package:
its moon's shader, `shaders/moon.shade`, which its build compiles for every backend (`npce_game`'s `SHADERS`).

## Building and running

```bash
tools/npce-build macos examples/glowjar
```

```bash
open examples/glowjar/build/macos/glowjar.app
```

Any platform `tools/npce-build` names builds the same way: `headless`, `macos`, `ios`, `ios-simulator`, `android`,
`windows`, `windows-vulkan`, `linux`. The engine's own build adds both examples with `-DNPCE_EXAMPLES=ON`.

Headless, from the replay in this folder, with every picture and the sound kept:

```bash
examples/glowjar/build/macos/glowjar.app/Contents/MacOS/glowjar --headless --updates 1600 --input examples/glowjar/replay.txt --shots SHOTS --sound out.raw
```

`SHOTS` is made if it is not there. At the end the game prints a hash of its state. The same replay gives the same
hash however the threads ran, and on every machine it has been run on.

## Controls

| | Keys | A controller | The mouse | Touch |
|---|---|---|---|---|
| Walk | arrows, or A and D | the d-pad or left stick | hold the left button: walk toward the pointer | the two arrows at the bottom left |
| Hop | Z, space or up | south | the left button above the lamplighter's head | the arrow at the bottom right |
| Start | Return | south or menu | a click | a tap anywhere |
| Pause | P or Escape | menu | the right button | the button at the top right |
| Full screen | F | back | | |
| Sound on and off | M | north | | |
| A snapshot of the window | F2 | | | |
| Quit, from the title | Escape | | | |

The touch buttons are shown once a finger has touched the screen. The full-screen choice and the sound setting are
kept with the best score.

## What each piece shows

| Piece | Engine | `docs/api.md` |
|---|---|---|
| The game's loop: `init`, `update` at 60 a second, `draw` once a picture, `shutdown` | `npce_game`, `npce_run`, `npce_updates`, `npce_seconds`, `npce_quit` | 1 |
| Fireflies and bats moved in parallel; the line tables worked out while the picture is set | `npce_jobs`, `npce_jobs_begin`, `npce_jobs_wait`, `npce_cores` | 2 |
| A picture 336 pixels wide at the console's middle pixel width | `npce_screen` (`width`, `height`, `pixel_width` `NPCE_PIXEL_341`) | 3.1 |
| Sixteen sprite cells a line, and sprites kept to the picture | `npce_limits_set` | 3.1 |
| The lane's tiles and the sprite cells, from byte-a-texel art | `npce_tiles_create`, `npce_tiles_write` (`NPCE_TILES_PACKED`) | 3.2 |
| The lane's map, its columns written as the camera reaches them | `npce_map_create`, `npce_map_write` | 3.2 |
| The status bar, as the console's 16-bit map words | `npce_map_write_pce` | 3.2 |
| Every colour of the lane, the status bar and the sprites in the console's 9 bits | `npce_palette_write` | 3.2 |
| The lane, scrolled, between pixels as the camera moves between updates | `npce_layer_set` (layer 0), `NPCE_LINE_SCROLL_X_SUB` | 3.3, 3.6 |
| The lamplighter (16 × 32), a firefly (16 × 16), a bat (32 × 16), the golden jar (32 × 32), the touch buttons (32 × 32) | `npce_sprite` `width`, `height`, `cell` by the console's rule | 3.4 |
| The lamplighter faces the way it walks; a knocked bat turns over; the right button is the left one mirrored | `hflip`, `vflip` | 3.4 |
| Fireflies pass behind the hedges, shown only where the lane's texel is 0 | `in_front` 0 | 3.4 |
| The lamplighter placed between pixels | `x_sub` | 3.4 |
| The far sky in the SuperGrafx's second layer's place: a draw list the game fills in a job each picture, placed at a quarter of the lane's scroll: hills of its own triangles under the same curve as before, smooth at any window size, and stars as small quads that twinkle | `npce_layer_set` (layer 1, `draw_list`), `npce_draw_list_create`, `npce_draw_list_clear`, `npce_draw_tris`, `npce_jobs_begin` | 3.5, 4, 2 |
| The moon drawn by the game's own shader (`shaders/moon.shade`): a disc lit from the upper left with dark specks, its brightness rising and falling by an input; the disc's edge covering as much of the pixel as lies inside it | `npce_shader_load`, `npce_material` (`shader`, `inputs`), `npce_game(... SHADERS shaders)` | 4 |
| Clouds: the SuperGrafx's second sprite set, which clears when the run ends | `npce_sprites_set` (set 1), `npce_sprites_show` | 3.5 |
| A wipe that opens the picture at each run's start: window 1 grows across, and both sets are hidden outside it | `npce_windows_set`, `NPCE_LINE_REGION` | 3.5, 3.6 |
| The status bar stays still while the lane scrolls: a split at line 16 | `npce_line` `NPCE_LINE_SCROLL_X` | 3.6 |
| The far sky is kept out of the status bar | `NPCE_LINE_REGION` (the second set hidden on lines 0 to 15) | 3.6 |
| The sky's colour changes line by line, with alternate lines mixing each step | `npce_lines` `NPCE_LINE_PALETTE` + 0 (the backdrop) | 3.6 |
| The pond mirrors the lane: each of its lines is given the row of the line it reflects, by the console's rule (a value v shows row v + 1) | `npce_lines` `NPCE_LINE_SCROLL_Y` | 3.6 |
| The pond ripples | `npce_lines` `NPCE_LINE_SCROLL_X` | 3.6 |
| The pond's colours, darker and bluer from its first line | `npce_line` `NPCE_LINE_PALETTE` + entry | 3.6 |
| No far sky in the pond | `NPCE_LINE_LAYER_ON` + 1 | 3.6 |
| The status text white, and gold from column 192 on each of its lines | `npce_line_from` | 3.6 |
| Full screen, kept in the save and set again in `init` | `npce_display_info` (`full_screen`, `full_screen_switch`), `npce_full_screen` | 5 |
| The game's own music code on the audio thread, at 240 ticks a second | `npce_music` | 6.2 |
| The six voices held to the console's six | `npce_sound_limits_set` | 6.1 |
| Effects and settings sent to the music code; read there | `npce_music_send`, `npce_music_receive` | 6.1, 6.5 |
| A lead with vibrato from voice 1, a bass, effects on a saw, a hi-hat of noise | `npce_psg_wave`, `npce_psg_period`, `npce_psg_volume`, `npce_psg_mode`, `npce_psg_lfo`, `npce_psg_noise` | 6.3 |
| A kick drum played from steps on a voice in direct mode | `npce_sample_load` (`NPCE_SAMPLE_STEPS`), `npce_psg_play` | 6.1, 6.3 |
| Quieter while paused; the sound turned off and on | `npce_psg_balance`, `npce_sound_mute` | 6.3, 6.5 |
| Keys, controllers (buttons and stick), the mouse (buttons, and where it is over the picture) and fingers, each mapped by the game | `npce_input`, `NPCE_KEY_HELD`, `npce_window_to_picture` | 7 |
| The title names the button to press as the player's device shows it | `npce_key_name`, `npce_controller_label` | 7 |
| The best score, full screen and sound, read in `init` and written when they change | `npce_save_read`, `npce_save_write` | 8 |
| F2 keeps the window's picture as `snapshot.ppm` among the saves | `npce_picture_read` | 10 |
| The time in its update and draw, shown at the end | `npce_profile_begin`, `npce_profile_end`, `npce_profile_frame` | 9 |

**Not used, and why:**
- **Overlays** (`npce_overlay_set`, `api.md` 5): the touch buttons are sprites, placed and touched in the picture's
  pixels, as stage 15 made them.
- **`npce_pause`:** it is the system's suspension (`api.md` 1): while it is on the engine calls no `update`, so no key
  reaches the game to end it. **How Glowjar pauses:** in its own state. P, Escape, a controller's menu button, the
  right mouse button or the touch button at the top right turns `paused` on and off in `update`, which runs on; while
  it is on the game's play does not move, and its music code turns the PSG's balance down (`npce_psg_balance`).
- **`npce_sprites_events`:** it answers for one picture, and how many pictures an update gets varies with timing, so
  its answer cannot be kept in the game's state.
