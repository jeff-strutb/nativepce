# Driftwood

A short original tale in the manner of a CD-ROM game. A lighthouse keeper finds a bottle on the shore. Each page is a
picture with a few lines of text, spoken by a voice. When the voice ends, the reader picks one of two replies, and the
tale goes on by the one picked, to one of two endings. The keeper's log keeps up to four named saves in the console's
2 KB of backup memory. Four do not fit, so the fourth is refused until one is erased.

The game is one C file, `driftwood.c`, and its data. Every file in `data/` is made by `make_data.py`, from nothing but
the script itself (Python 3, no packages):

```bash
python3 examples/driftwood/make_data.py
```

| File | What it is |
|---|---|
| `font.bin` | The game's own font: 6 × 10 glyphs drawn in the script, in `npce/font.h`'s form |
| `title.img`, `title.pal` | The title picture, drawn by a function of its pixel, as an indexed image (a byte a pixel, palette entry 16 + its colour) and its 16 colours |
| `music.flac`, `music.txt` | The music: a 4-second intro and a 16-second loop, synthesized and encoded by the script's own FLAC encoder (checked by the reference decoder, which decodes it to exactly the samples encoded); `music.txt` gives the frame the loop starts at |
| `voices.adpcm`, `voices.txt` | Five narrations (a voice speaking no language: syllables of noise and vowels) and a chime, encoded as the console's ADPCM by the engine's decoding rule, 52 KB, inside the console's 64 KB; `voices.txt` gives each clip's first code and length |
| `surf.pcm` | The sea: four seconds of 16-bit sound that loop without a seam |
| `jingle.bin` | A short tune in the PSG song player's format |
| `tale.txt` | The story: its pages, their pictures, narrations and choices |

## Building and running

```bash
tools/npce-build macos examples/driftwood
```

```bash
open examples/driftwood/build/macos/driftwood.app
```

Any platform `tools/npce-build` names builds the same way. Headless, from the replay in this folder:

```bash
examples/driftwood/build/macos/driftwood.app/Contents/MacOS/driftwood --headless --updates 2400 --input examples/driftwood/replay.txt --shots SHOTS --sound out.raw
```

`SHOTS` is made if it is not there. A build for the `headless` platform reads its files from its package, beside the
program (or a macOS app's `Contents/Resources`), or from the folder `PORT_RESDIR` names. A run reads the saves already
in the save folder (`PORT_SAVEDIR` names one), as `init` would find them. At the end the game prints a hash of its state.

## Controls

| | Keys | A controller | The mouse and touch |
|---|---|---|---|
| Choose | up and down | the d-pad | |
| Take a choice, show the whole page, save | Return or Z | south | click or tap a choice (on the log, a slot, then the word Save) |
| The log | S | north | |
| Load, erase (on the log) | L, Delete | west, back | the words Load and Erase |
| Back | Escape or X | east | the log's title |
| Pause | P | menu | the right button |
| Music off and on | M | right shoulder | |

Naming a save takes typed letters, Backspace and Return; Escape leaves it unsaved. On a touch screen without a keyboard,
the system's keyboard is shown while a name is typed.

## What each piece shows

| Piece | Engine | `docs/api.md` |
|---|---|---|
| The music from a FLAC file, looped from the intro's end with no seam: from the join the mix is sample for sample what it is 16 seconds later | `npce_track_open`, `npce_track_play` (`loop`, `loop_from`), `npce_track_close` | 6.6 |
| The music paused with the game, quieter on the log, faded out over 4 s at an ending, then stopped, then played from the start again | `npce_track_pause`, `npce_track_fade`, `npce_track_volume`, `npce_track_stop` | 6.6 |
| The pause shows where the music has got to (shown only, never kept: what it reads depends on the threads' timing) | `npce_track_read` | 6.6 |
| The narration: ADPCM clips at the console's rate 12, the page's chime played after it | `npce_sample_load` (`NPCE_SAMPLE_ADPCM`), `npce_voice_play` (`start`, `length`, `adpcm_rate`, `NPCE_END_STOP`) | 6.1, 6.4 |
| When a clip ends, worked out by the game from its length and the rate the engine plays rate 12 at, `NPCE_ADPCM_BASE_MHZ / (16 - 12)`, when it asks for the play (`docs/system-card.md` 4.3): the page's text appears as the voice speaks, and the choices wait for its end. `make_data.py` reads the same constant from `npce.h` to make the narration at that rate | `NPCE_ADPCM_BASE_MHZ` (the game's own count) | 6.4 |
| The music code keeps its own list of plays and starts the next when the voice has ended, as a game on the console did | `npce_voice_read` | 6.4 |
| A voice hushed when the reader skips or pauses | `npce_voice_stop` | 6.4 |
| The sea: 16-bit sound looping on a second voice, faded in and out | `NPCE_SAMPLE_PCM16`, `NPCE_END_LOOP`, `npce_voice_volume`, `npce_voice_fade` | 6.4 |
| The jingle when a save is written, in the PSG song player's format, with the game's own waves and envelope | `npce_songs_wave`, `npce_songs_envelope`, `npce_songs_data`, `npce_songs_reset`, `npce_songs_set_tables`, `npce_songs_on`, `npce_songs_play`, `npce_songs_tick`, `npce_songs_playing` | `npce/songs.h` |
| Two sample voices, the PSG's six, and the console's 64 KB of ADPCM memory: the narration's 52 KB held to it, the sea's 125 KB of 16-bit sound not counted | `npce_sound_limits_set` (`sample_bytes` 65,536) | 6.1 |
| Messages from the game to its music code, the first sent from `init` | `npce_music_send`, `npce_music_receive` | 6.1, 6.5 |
| Every file opened from the game's package | `npce_asset_open`, `npce_asset_read`, `npce_asset_close` | 8 |
| Saves kept to the console's 2 KB; a fourth refused | `npce_save_limit_set`, `npce_save_write` returning -1 | 8 |
| The log shows the room left and every save there is | `npce_save_space`, `npce_save_list` | 8 |
| Load and erase | `npce_save_read`, `npce_save_delete` | 8 |
| Saves beside the game where the system lets it, and the log says where they are | `npce_game.save_in_game_folder`, `npce_save_in_game_folder` | 8 |
| A save's name typed: text input turned on as the naming begins, so letters typed before it (the replay's S and L) never appear, and off at Return or Escape | `npce_text_input`, `npce_text_read` | 5, 7 |
| Each page's picture: boxes, filled boxes, lines, dots, flood fills (one up to a border), a large first letter, and the text, drawn on a 256 × 256 bitmap and shown as a layer | `npce_canvas_clear`, `_fill_box`, `_box`, `_line`, `_dot`, `_point`, `_paint`, `_paint_border`, `_char`, `_char_dots`, `_forget`, `_write`, `_map` | `npce/canvas.h` |
| Text from the game's font: glyphs by code, for the canvas and as tiles (the log, the title's words, the pause) | `npce_font_glyph`, `npce_font_tiles` | `npce/font.h` |
| The title picture as an indexed image, its colours past 9 bits, through the palette so it fades as the rest | `npce_image_create` (`NPCE_IMAGE_INDEXED`), `npce_image_write`, `npce_palette_write_rgb` | 3.2, 4 |
| The title in the second layer's place as a draw list: the picture as a quad textured with the image at the list's far depth, and in front of it a ring of five crystals, one octahedron mesh drawn five times by one call, turning as the view goes round them once in 20 seconds | `npce_draw_list_create`, `npce_draw_tris` (a material's image, `z`), `npce_mesh_create`, `npce_mesh_write`, `npce_view`, `npce_draw_mesh`, `npce_layer_set` (layer 1, `draw_list`) | 4 |
| The crystals faded with the title and crossed by a glint, by the game's own shader (`shaders/crystal.shade`) | `npce_shader_load`, `npce_material` (`shader`, `inputs`), `npce_pixel()`, `npce_game(... SHADERS shaders)` | 4 |
| Words over a picture: the first layer in front of the second | `npce_layer_set` (layers 0 and 1, `outside`) | 3.3, 3.5 |
| A border around the picture, its colour entry 256 | `npce_screen` `border_top`, `border_bottom` | 3.1 |
| Fades between screens by the palette; the darkest moment shows only the border | `npce_palette_write_rgb`, `npce_screen.blank` | 3.1, 3.2 |
| A letterbox that opens as each page begins | `npce_line` `NPCE_LINE_BLANK` | 3.6 |
| Keys (held and pressed), controllers, the mouse and fingers, each mapped by the game; a click or tap read as the picture's place | `npce_input`, `NPCE_KEY_PRESSED`, `npce_window_to_picture`, `npce_key_name` | 7 |

**Not used, and why:**
- **`npce_pause`:** it is the system's suspension (`api.md` 1): while it is on no `update` runs, so no key reaches the
  game to end it. **How Driftwood pauses:** in its own state, on a page. P, a controller's menu button or the right
  mouse button turns `paused` on and off in `update`, which runs on; while it is on the page's time stands still, the
  music player is paused (`npce_track_pause`), the sea fades out, the narration is hushed (a sample voice has no pause,
  as the console's ADPCM had none) and the page's text is shown whole when the game goes on.
