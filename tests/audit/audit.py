#!/usr/bin/env python3
"""Stage 16's audit of the tree against the principles and decisions (docs/audit.md; docs/checks.md section 15).

    python3 tests/audit/audit.py [--root DIR] [--only NAME,...] [--prove]

Each part reads the source and prints what it finds, with file and line. What it finds is held to a record kept here
(KNOWN, each entry with what it is): anything found that is not recorded fails, and so does a record no longer found
(stale). A KNOWN entry is a finding, not a pass: docs/audit.md says which are violations awaiting the maintainer.

Parts:
  api        every function declared in include/npce/*.h is defined in src/engine or src/modules, and is held by a check
             (HELD: the check that asserts what it does); one only an example calls, or a check calls asserting nothing
             of it, is recorded as such
  pixels     every loop over x and y, or over a tile's or image's texels, in src: none may make a picture pixel
  leftovers  names and constants of another console, an emulator, a card or a game; nativeshvc's leftovers; TODOs; the
             renderer interface's names the engine never uses
  modules    each module includes only the public headers and holds no card data (no table but arithmetic)
  platform   no platform conditional in the examples, the modules or the engine outside its hosts and renderers
  hosts      every host defines every function of host.h; each one that does nothing is recorded with why
  audio      what the mix and the music code's calls reach: no lock, wait, allocation, file or stdio call
  determinism  what each game-thread call reaches that depends on real time, the window, the machine or another thread
  version    the build's version is the API's
  open       every rule OPEN or UNSOURCED in docs/hardware-rules.md, and every reading in its section 12 and in
             docs/api.md section 13, is in docs/open.md

--prove: each part run on a copy of the tree with one fault planted for it; each must fail.
"""
import argparse, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT0 = os.path.dirname(os.path.dirname(HERE))


def strip_c(s):
    """comments out, lines kept"""
    s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
    s = re.sub(r"//[^\n]*", "", s)
    return s


def strip_strings(s):
    return re.sub(r'"(?:\\.|[^"\\\n])*"', '""', s)


def files(root, pats):
    out = []
    for p in pats:
        for dp, dn, fn in os.walk(os.path.join(root, p)):
            dn[:] = [d for d in dn if d != "build"]
            for f in fn:
                if f.endswith((".c", ".h", ".m", ".glsl", ".vert", ".frag")):
                    out.append(os.path.relpath(os.path.join(dp, f), root))
    return sorted(out)


def line_of(s, i):
    return s.count("\n", 0, i) + 1


def functions(path_text):
    """{name: (body, line)} of every function defined at the left margin"""
    s = strip_strings(strip_c(path_text))
    out = {}
    for m in re.finditer(r"^[A-Za-z_][^;{}()#=]*?\b(\w+)\s*\(([^;{}]*)\)\s*\{", s, flags=re.M):
        i, d = m.end(), 1
        while d and i < len(s):
            d += s[i] == "{"
            d -= s[i] == "}"
            i += 1
        out.setdefault(m.group(1), (s[m.end():i - 1], line_of(s, m.start())))
    return out


class Result:
    def __init__(self, name):
        self.name, self.found, self.lines = name, {}, []

    def add(self, key, where, what=""):
        self.found.setdefault(key, []).append(where + (": " + what if what else ""))

    def judge(self, known):
        bad = 0
        for k in sorted(self.found):
            tag = "KNOWN" if k in known else "NEW"
            bad += tag == "NEW"
            self.lines.append("  %s %s  %s%s" % (tag, k, "; ".join(self.found[k][:3]),
                                                 " (+%d)" % (len(self.found[k]) - 3) if len(self.found[k]) > 3 else ""))
            if k in known:
                self.lines.append("        %s" % known[k])
        for k in sorted(set(known) - set(self.found)):
            bad += 1
            self.lines.append("  STALE %s  (recorded, no longer found: %s)" % (k, known[k]))
        return bad


# ---- api -----------------------------------------------------------------------------------------------------------

# Each declared function: the check that holds it (asserts what it does), or, after "-", why none does.
# "inspect" is tests/inspect (the inspection holds that the engine kept the value given, not its effect).
HELD = {
    "npce_run": "tests/link.c", "npce_updates": "tests/link.c", "npce_quit": "tests/feature/feature.c",
    "npce_seconds": "tests/feature/feature.c", "npce_pause": "tests/feature/feature.c",
    "npce_jobs": "tests/feature/feature.c",
    "npce_jobs_begin": "- example only (Glowjar): its replay's state hash and pictures",
    "npce_jobs_wait": "- example only (Glowjar): its replay's state hash and pictures",
    "npce_cores": "- example only (Glowjar prints it); no check",
    "npce_profile_begin": "- example only (Glowjar); no check of a zone's time",
    "npce_profile_end": "- example only (Glowjar); no check of a zone's time",
    "npce_profile_frame": "- example and tests/speed (stage 16) read it; nothing asserts its figures",
    "npce_picture_read": "tests/draw/features.c", "npce_display_info": "tests/feature/feature.c",
    "npce_full_screen": "- example only (Glowjar's options); never run in a check",
    "npce_overlay_set": "tests/draw/features.c", "npce_text_input": "tests/feature/feature.c",
    "npce_text_read": "tests/feature/feature.c", "npce_window_to_picture": "tests/feature/feature.c",
    "npce_key_name": "- examples only (their prompts); no check of a name",
    "npce_controller_name": "- called nowhere: no check, no example",
    "npce_controller_label": "- example only (Glowjar's prompts); no check",
    "npce_save_write": "tests/feature/feature.c", "npce_save_read": "tests/feature/feature.c",
    "npce_save_delete": "tests/feature/feature.c", "npce_save_in_game_folder": "tests/feature/feature.c",
    "npce_save_limit_set": "tests/feature/feature.c", "npce_save_space": "tests/feature/feature.c",
    "npce_save_list": "tests/feature/feature.c",
    "npce_asset_open": "tests/feature/feature.c", "npce_asset_read": "tests/feature/feature.c",
    "npce_asset_close": "tests/feature/feature.c",
    "npce_screen_set": "tests/scenes/player.c", "npce_limits_set": "tests/scenes/player.c",
    "npce_tiles_create": "tests/scenes/player.c", "npce_tiles_write": "tests/scenes/player.c",
    "npce_map_create": "tests/scenes/player.c", "npce_map_write": "tests/inspect/scene.c",
    "npce_map_write_pce": "tests/scenes/player.c", "npce_palette_write": "tests/scenes/player.c",
    "npce_palette_write_rgb": "tests/inspect/scene.c", "npce_layer_set": "tests/scenes/player.c",
    "npce_sprites_set": "tests/scenes/player.c", "npce_sprites_show": "tests/scenes/player.c",
    "npce_sprites_events": "- tests/scenes/player.c prints it under SCENE_EVENTS for a check by hand; nothing asserts it",
    "npce_windows_set": "tests/scenes/player.c", "npce_line": "tests/scenes/player.c",
    "npce_line_from": "tests/scenes/player.c", "npce_lines": "tests/inspect/scene.c",
    "npce_image_create": "tests/draw/features.c", "npce_image_write": "tests/draw/features.c",
    "npce_shader_load": "tests/draw/features.c", "npce_draw_list_create": "tests/draw/features.c",
    "npce_draw_list_clear": "tests/draw/features.c", "npce_draw_tris": "tests/draw/features.c",
    "npce_draw_lines": "tests/draw/pixel.c", "npce_draw_image": "tests/draw/features.c",
    "npce_draw_rule": "tests/draw/features.c", "npce_draw_samples": "tests/draw/pixel.c",
    "npce_draw_state_set": "tests/draw/depth.c", "npce_draw_depth_own": "tests/draw/depth.c",
    "npce_draw_depth_order": "tests/draw/depth.c", "npce_mesh_create": "tests/draw/mesh.c",
    "npce_mesh_write": "tests/draw/mesh.c", "npce_draw_mesh": "tests/draw/mesh.c",
    "npce_sample_load": "tests/music/music_check.c", "npce_sound_limits_set": "tests/music/music_check.c",
    "npce_music_send": "- tests/scenes/player.c sends under SCENE_MESSAGES for a check by hand; the examples use it",
    "npce_music_receive": "- tests/scenes/player.c, by hand (SCENE_MESSAGES); the examples use it",
    "npce_psg_mode": "tests/scenes/player.c", "npce_psg_wave": "tests/scenes/player.c",
    "npce_psg_period": "tests/scenes/player.c", "npce_psg_volume": "tests/scenes/player.c",
    "npce_psg_direct": "tests/scenes/player.c", "npce_psg_play": "tests/scenes/player.c",
    "npce_psg_noise": "tests/scenes/player.c", "npce_psg_lfo": "tests/scenes/player.c",
    "npce_psg_balance": "tests/scenes/player.c",
    "npce_psg_read": "- tests/scenes/player.c has a `read` op, and no scene uses it: nothing asserts it",
    "npce_sound_mute": "- tests/scenes/player.c has a `mute` op, and no scene uses it; Glowjar calls it",
    "npce_voice_play": "tests/music/music_check.c", "npce_voice_stop": "tests/music/music_check.c",
    "npce_voice_volume": "tests/music/music_check.c", "npce_voice_fade": "tests/music/music_check.c",
    "npce_voice_read": "tests/music/music_check.c",
    "npce_track_open": "tests/music/music_check.c", "npce_track_close": "tests/music/music_check.c",
    "npce_track_play": "tests/music/music_check.c", "npce_track_pause": "tests/music/music_check.c",
    "npce_track_stop": "tests/music/music_check.c", "npce_track_volume": "tests/music/music_check.c",
    "npce_track_fade": "tests/music/music_check.c", "npce_track_read": "tests/music/music_check.c",
}
for _f in ("data", "set_tables", "wave", "envelope", "reset", "on", "off", "play", "playing", "stop", "stop_all", "pause",
           "resume", "fade", "divider", "tempo", "step", "tick", "read"):
    HELD["npce_songs_" + _f] = "tests/modules/songs_check.c"
for _f in ("glyph", "tiles"):
    HELD["npce_font_" + _f] = "tests/modules/modules_check.c"
for _f in ("clear", "forget", "dot", "point", "line", "box", "fill_box", "paint", "paint_border", "char", "char_dots",
           "write", "map"):
    HELD["npce_canvas_" + _f] = "tests/modules/modules_check.c"


def part_api(root):
    r = Result("api")
    decl = {}
    for h in files(root, ["include/npce"]):
        s = re.sub(r"#[^\n]*", "", strip_c(open(os.path.join(root, h)).read()))
        for m in re.finditer(r"(?<![\w*(])(?:const\s+)?[A-Za-z_]\w*(?:\s*\*)*\s+\**\s*(npce_\w+)\s*\(([^;{}()]*(?:\([^()]*\)"
                             r"[^;{}()]*)*)\)\s*;", s):
            decl[m.group(1)] = "%s:%d" % (h, line_of(s, m.start()))
    defs = {}
    for f in files(root, ["src/engine", "src/modules"]):
        for name, (body, ln) in functions(open(os.path.join(root, f)).read()).items():
            if name.startswith("npce_"):
                defs.setdefault(name, "%s:%d" % (f, ln))
    calls = {}
    for f in files(root, ["tests", "examples"]):
        s = strip_c(open(os.path.join(root, f)).read())
        for m in re.finditer(r"\b(npce_\w+)\s*\(", s):
            calls.setdefault(m.group(1), set()).add(f)
    for d, where in sorted(decl.items()):
        if d not in defs:
            r.add("declared, not defined: " + d, where)
        held = HELD.get(d)
        if held is None:
            r.add("declared, no record of what holds it: " + d, where)
        elif held.startswith("-"):
            r.add("not held by a check: " + d, where, held[2:])
        elif held not in calls.get(d, ()):
            r.add("its check does not call it: " + d, where, held)
    for d in sorted(set(HELD) - set(decl)):
        r.add("recorded, not declared: " + d, "tests/audit/audit.py")
    r.summary = "%d declared, %d defined" % (len(decl), len(set(decl) & set(defs)))
    return r


KNOWN_API = {
    "not held by a check: npce_controller_name": "VIOLATION of 'every call held by a check': called nowhere",
    "not held by a check: npce_controller_label": "gap: example only",
    "not held by a check: npce_key_name": "gap: examples only",
    "not held by a check: npce_cores": "gap: example only",
    "not held by a check: npce_full_screen": "gap: example only; never run in a window by a check",
    "not held by a check: npce_jobs_begin": "gap: example only (its replay's hash would change if a job were lost)",
    "not held by a check: npce_jobs_wait": "gap: example only (as npce_jobs_begin)",
    "not held by a check: npce_profile_begin": "gap: example only",
    "not held by a check: npce_profile_end": "gap: example only",
    "not held by a check: npce_profile_frame": "gap: read, never asserted",
    "not held by a check: npce_sprites_events": "VIOLATION: built (api.md 3.4, V-19, V-20) and asserted nowhere",
    "not held by a check: npce_psg_read": "VIOLATION: built (api.md 6.3) and asserted nowhere",
    "not held by a check: npce_sound_mute": "gap: built (api.md 6.5); only Glowjar calls it",
    "not held by a check: npce_music_send": "gap: the message queue (api.md 6.1, 6.5) checked only by hand",
    "not held by a check: npce_music_receive": "gap: as npce_music_send",
}

# ---- pixels -----------------------------------------------------------------------------------------------------------

KNOWN_PIXELS = {
    "src/engine/picture.c:planar": "a tile's texels from the console's planar bytes into a byte each, as written by the "
                                   "game (texture data, not a pixel: the GPU draws it)",
    "src/engine/picture.c:npce_tiles_write": "the tile's texels copied into the texture write and classed blank, solid or "
                                            "mixed (texture data)",
    "src/engine/picture.c:npce_sprites_events": "the console's sprite status worked out from sprite texels on the game "
                                               "thread, when asked (api.md 3.4; api.md 13 item 3 for the maintainer): "
                                               "per-texel CPU work, no pixel made",
    "src/engine/picture.c:eng_sprite_cells": "the line limit's bookkeeping, a sprite's cells kept each line: lines, not pixels",
    "src/engine/picture.c:map_put": "an inspection writing a map's entries (stage 16)",
    "src/engine/loop.c:write_shot": "--shots: the read-back picture written to a file, byte by byte (a copy of the GPU's "
                                    "pixels)",
    "src/render/d3d12/rr_d3d12.c:record_texops": "a texture write's rows copied into the upload heap at its row pitch "
                                                 "(texture data the engine was given, not a pixel)",
}


def part_pixels(root):
    r = Result("pixels")
    for f in files(root, ["src"]):
        if f.endswith(("rr_msl.h", "rr_spv.h", "rr_dxil.h")):
            continue
        for name, (body, ln) in functions(open(os.path.join(root, f)).read()).items():
            if re.search(r"for\s*\([^;]*\b(y|row|py|ty)\s*=[^;]*;[^;]*\b\1\s*<", body) and \
                    re.search(r"for\s*\([^;]*\b(x|col|px|tx|k)\s*=", body) and \
                    re.search(r"\b(w|h|width|height|last_w|last_h|size|s|o->w|o->h|tb|x1)\b", body):
                r.add("%s:%s" % (f, name), "%s:%d" % (f, ln))
    return r


# ---- leftovers ------------------------------------------------------------------------------------------------------------

WORDS = r"\b(snes|super nintendo|nshvc|nativeshvc|bsnes|shvc|aladdin|rondo|dracula|hdma|mode ?7|cgram|vram|oam|brr|spc700|" \
        r"s-dsp|ppu|interlace[ds]?|mednafen|beetle|libretro|syscard|system card|bios|ex_\w+|cd_\w+|ad_\w+|bm_\w+|" \
        r"psg_\w+|grp_\w+|_ax|_bx|_cx|_dx|mpr|tam|tma|todo|fixme|xxx|hack)\b"
CONSTS = r"\b(32040|32000|21477272|3579545|7159090|1789773|7670000|224\b|0x21\d\d|0x2100|0x4200|0x1fe|512 x 448)\b"


def part_leftovers(root):
    r = Result("leftovers")
    for f in files(root, ["src", "include"]):
        if f.endswith(("rr_msl.h", "rr_spv.h", "rr_dxil.h", "pad_db_linux.h", "pad_db_windows.h")):
            continue
        module_doc = f in ("include/npce/canvas.h", "include/npce/font.h", "include/npce/songs.h")   # the modules part's
        text = open(os.path.join(root, f)).read()
        for i, line in enumerate(text.split("\n"), 1):
            for m in re.finditer(WORDS, line, flags=re.I):
                w = m.group(1).lower()
                if (w in ("bios",) and "no bios" in line.lower()) or w == "psg_voices":
                    continue
                if module_doc and re.match(r"(grp_|psg_|ex_|_[abcd][xhl]$|system card|bios)", w):
                    continue
                r.add("%s %s" % (f, w), "%s:%d" % (f, i))
            for m in re.finditer(CONSTS, strip_strings(line)):
                r.add("%s const %s" % (f, m.group(1)), "%s:%d" % (f, i))
    # the renderer interface's names the engine never uses
    rr = open(os.path.join(root, "src/render/rr.h")).read()
    eng = "".join(open(os.path.join(root, f)).read() for f in files(root, ["src/engine"]))
    for n in sorted(set(re.findall(r"\b(RR_[A-Z0-9_]+)\b", rr))):
        if n in ("RR_H",) or re.search(r"\b%s\b" % n, eng):
            continue
        r.add("rr.h unused by the engine: " + n, "src/render/rr.h:%d" % line_of(rr, rr.index(n)))
    return r


NSHVC = "nativeshvc's own words, adapted with credit (same owner and licence): a credit, not a leftover"
INTERLACE = ("LEFTOVER: nativeshvc's interlaced picture (the SNES's), a picture target kept between frames; the PC Engine "
             "has no interlace and compose.c never makes that pass: dead in every backend")
KNOWN_LEFTOVERS = {
    "src/engine/compose.c nativeshvc": NSHVC, "src/engine/draw.c nativeshvc": NSHVC,
    "src/engine/picture.c nativeshvc": NSHVC, "src/engine/picture.h nativeshvc": NSHVC,
    "src/engine/shaders/common.glsl nativeshvc": NSHVC, "src/engine/shaders/list.vert nativeshvc": NSHVC,
    "src/engine/shaders/list_fs.glsl nativeshvc": NSHVC, "src/engine/shaders/list_mesh.vert nativeshvc": NSHVC,
    "src/engine/shaders/lines.vert nativeshvc": NSHVC, "src/engine/shaders/overlay.vert nativeshvc": NSHVC,
    "src/engine/shaders/placed.vert nativeshvc": NSHVC,
    "src/engine/shaders/common.glsl snes": "a credit's words: the SNES's colour maths and Mode 7 left out",
    "src/engine/shaders/common.glsl mode 7": "as above",
    "src/engine/shaders/list_fs.glsl snes": "a credit's words: the SNES's colour maths left out",
    "src/render/rr.h interlaced": INTERLACE, "src/render/metal/rr_metal.m interlaced": INTERLACE,
    "src/render/vulkan/rr_vulkan.c interlaced": INTERLACE, "src/render/d3d12/rr_d3d12.c interlaced": INTERLACE,
    "src/render/d3d12/rr_d3d12.c const 224": ("LEFTOVER: the swap chain's size before the window gives one is 256 x 224, "
                                              "the SNES's picture (the PC Engine's default is 256 x 240); harmless, the "
                                              "window's size replaces it"),
}
for _n in ("RR_TARGET_FRAME", "RR_TARGET_EXTRA0", "RR_TARGET_EXTRA1", "RR_TARGET_TEXTURE", "RR_TARGET_PICTURE",
           "RR_TEX_FRAME", "RR_TEX_EXTRA0", "RR_TEX_EXTRA1", "RR_TEX_EXTRA", "RR_TEX_PICTURE", "RR_TEX_MIPS", "RR_MIPS",
           "RR_MIPS_LAYER", "RR_SHOW", "RR_TEX_ARRAY", "RR_TEX_TARGET"):
    KNOWN_LEFTOVERS["rr.h unused by the engine: " + _n] = (
        "LEFTOVER: nativeshvc's targets, textures and programs for its SNES picture (colour maths' frame and extra "
        "targets, the interlaced picture, its mipmaps); no pass of this engine uses it")
for _n in ("RR_BLENDS", "RR_CLIP_PROGRAM", "RR_CULL_", "RR_CULL_BACK", "RR_CULL_FRONT", "RR_CULL_NONE", "RR_DEPTHS",
           "RR_DRAW", "RR_PROGRAMS", "RR_SIZE", "RR_STENCILS", "RR_STENCIL_OFF", "RR_TEX_SLOTS"):
    KNOWN_LEFTOVERS["rr.h unused by the engine: " + _n] = (
        "a count, a value the engine passes as 0 or by number, or a setting the backends read (RR_DRAW, RR_SIZE): "
        "the interface's own, not a leftover")


# ---- modules ------------------------------------------------------------------------------------------------------------

def part_modules(root):
    r = Result("modules")
    for f in files(root, ["src/modules"]):
        s = open(os.path.join(root, f)).read()
        for m in re.finditer(r'#include\s+[<"]([^>"]+)[>"]', s):
            inc = m.group(1)
            if not (inc.startswith("npce/") or re.fullmatch(r"(std\w+|string|math|limits|stddef|assert)\.h", inc)):
                r.add("%s includes %s" % (f, inc), "%s:%d" % (f, line_of(s, m.start())))
        c = strip_c(s)
        for m in re.finditer(r"\b(?:static\s+)?const\s+\w+\s+(\w+)\s*\[[^\]]*\]\s*=\s*\{", c):
            i = c.index("}", m.end())
            n = len(re.findall(r"[^,{}\s]+", c[m.end():i]))
            if n >= 16:
                r.add("%s table %s" % (f, m.group(1)), "%s:%d" % (f, line_of(c, m.start())), "%d values" % n)
    for f in files(root, ["include/npce"]):
        if f.endswith("npce.h"):
            continue
        s = open(os.path.join(root, f)).read()
        names = sorted(set(re.findall(r"\b(grp_\w+|psg_\w+|ex_\w+|_[ABCD][XLH])\b", s)))
        if names:
            m = re.search(r"\b(grp_\w+|psg_\w+|ex_\w+|_[ABCD][XLH])\b", s)
            r.add("%s names the card's entries and registers" % f, "%s:%d" % (f, line_of(s, m.start())),
                  "%d names: %s" % (len(names), " ".join(names)))
    return r


CARD_DOC = ("a public header's comment maps the module's call to the card's entry and registers it replaces (as "
            "system-card.md does): principle 12 says no System Card name is in the engine; for the maintainer whether "
            "a module's documentation may name the entry it replaces")
KNOWN_MODULES = {"include/npce/%s.h names the card's entries and registers" % m: CARD_DOC
                 for m in ("canvas", "font", "songs")}


# ---- platform --------------------------------------------------------------------------------------------------------------

PLAT = r"#\s*(?:el)?if.*\b(_WIN32|_WIN64|__APPLE__|__ANDROID__|__linux__|_MSC_VER|__MINGW\w*|TARGET_OS_\w+|__unix__|" \
       r"__FreeBSD__|__EMSCRIPTEN__|__aarch64__|__x86_64__)\b"


def part_platform(root):
    r = Result("platform")
    for f in files(root, ["examples", "src/modules", "src/engine", "src/dsp", "include"]):
        s = open(os.path.join(root, f)).read()
        for i, line in enumerate(s.split("\n"), 1):
            m = re.search(PLAT, line)
            if m:
                r.add("%s %s" % (f, m.group(1)), "%s:%d" % (f, i))
    return r


KNOWN_PLATFORM = {
    "src/engine/files.c __ANDROID__": ("VIOLATION of principle 10 (a new platform is one host and one renderer): the "
                                       "engine's game data reads Android's package through the host under #ifdef, "
                                       "where every other host gives a folder; for the maintainer"),
}

# ---- hosts -------------------------------------------------------------------------------------------------------------------

HOSTS = {"null": ["null/host_null.c", "posix/host_posix.c"], "macos": ["macos/host_macos.m", "posix/host_posix.c"],
         "ios": ["ios/host_ios.m", "posix/host_posix.c"],
         "android": ["android/host_android.c", "posix/host_posix.c", "common/pad_map.c"],
         "linux": ["linux/host_linux.c", "linux/pad_evdev.c", "posix/host_posix.c", "common/pad_map.c"],
         "windows": ["windows/host_windows.c", "windows/pad_wgi.c", "win32/host_win32.c", "common/pad_map.c"]}
TRIVIAL = {"", "return0;", "returnNULL;", "return1;", 'return"";', "return0.0f;", "return1.0f;", "return-1;"}


def part_hosts(root):
    r = Result("hosts")
    h = strip_c(open(os.path.join(root, "src/host/host.h")).read())
    want = [n for n in dict.fromkeys(re.findall(r"\b(host_\w+)\s*\(", h)) if n != "host_audio_fn"]
    for host, fl in HOSTS.items():
        have = {}
        for f in fl:
            for n, (body, ln) in functions(open(os.path.join(root, "src/host", f)).read()).items():
                have.setdefault(n, (body, "src/host/%s:%d" % (f, ln)))
        for n in want:
            if n not in have:
                r.add("%s leaves out %s" % (host, n), "src/host/host.h")
            elif re.sub(r"\(void\)\s*\w+\s*;|\s", "", have[n][0]) in TRIVIAL:
                r.add("%s does nothing in %s" % (host, n), have[n][1], re.sub(r"\s+", " ", have[n][0]).strip())
    return r


NO_WINDOW = "headless: there is no window, display or audio device (the null host's purpose)"
KNOWN_HOSTS = {}
for _n in ("set_save_in_game_folder", "save_in_game_folder", "window_open", "window_show", "window_close", "window_visible",
           "window_handle", "windowed", "window_give", "window_watch", "display_scale", "full_screen_switch",
           "window_full_screen", "window_set_full_screen", "audio_open", "audio_close", "text_input", "keyboard_attached",
           "shutdown"):
    KNOWN_HOSTS["null does nothing in host_" + _n] = NO_WINDOW
for _h in ("macos", "linux", "windows"):
    KNOWN_HOSTS[_h + " does nothing in host_window_give"] = "a desktop window is never taken from the renderer (only a phone's)"
    KNOWN_HOSTS[_h + " does nothing in host_text_input"] = "a desktop has its keyboard: no on-screen keyboard to show (api.md 5)"
    KNOWN_HOSTS[_h + " does nothing in host_keyboard_attached"] = (
        "GAP: answers 1 always: a desktop with no keyboard (a Steam Deck in Gaming Mode, a living-room PC) is said to "
        "have one; for the maintainer")
KNOWN_HOSTS["linux does nothing in host_shutdown"] = "GAP: nothing let go at exit (the process ends): recorded"
for _h in ("ios", "android"):
    for _n in ("set_save_in_game_folder", "save_in_game_folder", "window_show", "window_close", "full_screen_switch",
               "window_full_screen", "window_set_full_screen"):
        KNOWN_HOSTS["%s does nothing in host_%s" % (_h, _n)] = "a phone: the system owns the window and the save folder (api.md 5, 8)"
KNOWN_HOSTS["android does nothing in host_resource_dir"] = "Android's files are in its package, read through the host (files.c)"
KNOWN_HOSTS["android does nothing in host_window_open"] = "the activity's window comes from the system"
KNOWN_HOSTS["android does nothing in host_windowed"] = "a phone's window is the app's whole screen"
KNOWN_HOSTS["android does nothing in host_set_app_name"] = "the manifest names the app"
KNOWN_HOSTS["android does nothing in host_shutdown"] = "GAP: nothing let go at exit: recorded"

# ---- a call graph, for audio and determinism ------------------------------------------------------------------------------


def graph(root, dirs):
    fns, where = {}, {}
    for f in files(root, dirs):
        if f.endswith(".h"):
            continue
        for n, (body, ln) in functions(open(os.path.join(root, f)).read()).items():
            calls = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", body)) - {"if", "for", "while", "switch", "return", "sizeof"}
            for m in re.finditer(r"atomic_load(?:_explicit)?\s*\(\s*&\s*(\w+)", body):
                calls.add("atomic:" + m.group(1))
            if n not in fns:
                fns[n], where[n] = calls, "%s:%d" % (f, ln)
    return fns, where


def reach(fns, roots, stop=()):
    seen, todo, via = set(), list(roots), {}
    while todo:
        n = todo.pop()
        if n in seen:
            continue
        seen.add(n)
        for c in fns.get(n, ()):
            via.setdefault(c, n)
            if c not in seen and c not in stop:
                todo.append(c)
    return seen, via


AUDIO_BAD = {"malloc", "calloc", "realloc", "free", "fopen", "fclose", "fread", "fwrite", "fprintf", "printf", "fputs",
             "fflush", "exit", "getenv", "host_mutex_lock", "host_cond_wait", "host_sleep_ms", "host_thread_join",
             "pthread_mutex_lock", "pthread_cond_wait", "usleep", "nanosleep", "Sleep"}


def part_audio(root):
    r = Result("audio")
    fns, where = graph(root, ["src/engine", "src/dsp", "src/modules"])
    roots = ["make"] + [n for n in fns if re.match(r"npce_(psg_|voice_|sound_mute|music_receive|songs_(tick|step))", n)]
    seen, via = reach(fns, roots)
    for bad in sorted(AUDIO_BAD & seen):
        chain, n = [bad], bad
        while n in via and n not in roots and len(chain) < 8:
            n = via[n]
            chain.append(n)
        r.add("reaches %s" % bad, where.get(chain[1], "?") if len(chain) > 1 else "?", " <- ".join(chain))
    return r


KNOWN_AUDIO = {
    "reaches fprintf": ("VIOLATION of the audio thread's rule (api.md 6.5): a game's misuse of an audio-thread call is "
                        "reported by eng_report, which writes to stderr from the audio thread (and in a debug build "
                        "ends the run); for the maintainer how a report leaves that thread"),
    "reaches exit": "the same path: eng_report ends a debug build (api.md 0: errors end the run in debug builds)",
}

# ---- determinism ------------------------------------------------------------------------------------------------------------

LIVE = {"host_ticks_ns": "real time", "host_window_sizes": "the window", "host_safe_area": "the window",
        "host_display_scale": "the display", "host_keyboard_attached": "the machine", "host_window_full_screen": "the window",
        "host_full_screen_switch": "the machine", "host_cores": "the machine", "rr_read": "the render thread's picture",
        "eng_sound_cost_ms": "the audio thread", "host_save_in_game_folder": "the file system",
        "atomic:st_seq": "the audio thread (the mix's state)", "atomic:cost_ns": "the audio thread",
        "host_pad_name": "the device", "host_controller_name": "the device", "host_window_pixels": "the window",
        "eng_picture_at": "the last picture drawn"}


def part_determinism(root):
    r = Result("determinism")
    fns, where = graph(root, ["src/engine", "src/modules", "src/host/common"])
    game = [n for n in fns if n.startswith("npce_") and n != "npce_run" and
            not re.match(r"npce_(psg_|voice_|sound_mute|music_receive)", n)]
    for g in sorted(game):
        seen, via = reach(fns, [g], stop={"eng_report", "eng_on"})
        for leaf in sorted(set(LIVE) & seen):
            r.add("%s reads %s" % (g, LIVE[leaf]), where[g], leaf)
    # what a call graph cannot see: a value another thread or the machine set, kept in a variable
    for g, what, how in MANUAL_DETERMINISM:
        if g in fns:
            r.add("%s reads %s" % (g, what), where[g], how)
    return r


MANUAL_DETERMINISM = [
    ("npce_cores", "the machine", "jobs.c: `cores`, host_cores() at start"),
    ("npce_sprites_events", "the last picture drawn", "picture.c: the list set in the last draw (called from update)"),
]


KNOWN_DETERMINISM = {
    "npce_seconds reads real time": "documented (api.md 1): the game's own choice",
    "npce_profile_frame reads the audio thread": "profiling: the audio thread's cost (api.md 9)",
    "npce_profile_begin reads real time": "profiling", "npce_profile_end reads real time": "profiling",
    "npce_pause reads real time": "the system's suspension: the clock stops (api.md 1)",
    "npce_track_read reads the audio thread (the mix's state)": "KNOWN to the maintainer (api.md 13, 'Not settled')",
    "npce_display_info reads the window": "the window's size and safe area: a game that keeps them in its state "
                                          "does not replay at another size (api.md 5 does not say so: a GAP in the document)",
    "npce_display_info reads the display": "as above", "npce_display_info reads the machine": "as above",
    "npce_cores reads the machine": "the machine's cores (api.md 2): a game that keeps it in its state does not replay "
                                    "on another machine; not said in api.md 2 (GAP)",
    "npce_picture_read reads the render thread's picture": "documented (api.md 10): the picture, for checks",
    "npce_full_screen reads the machine": "whether the window can be switched: an action, nothing read back",
    "npce_sprites_events reads the last picture drawn": "documented (api.md 3.4): does not replay exactly when kept",
    "npce_window_to_picture reads the window": "the window's size, with the last picture (below)",
    "npce_window_to_picture reads the last picture drawn": ("GAP: in a window, which picture was drawn last before an "
                                                            "update depends on timing (as npce_sprites_events, which "
                                                            "api.md 3.4 says; api.md 7 does not say it of this call)"),
    "npce_save_in_game_folder reads the file system": "the save folder in use (api.md 8): the machine's, by design",
}

# ---- open ------------------------------------------------------------------------------------------------------------------


def open_items(root):
    """the rules marked OPEN or UNSOURCED, the engine's readings (hardware-rules.md 12) and the API's (api.md 13)"""
    items = []
    cur = None
    text = open(os.path.join(root, "docs/hardware-rules.md")).read()
    head, _, sec12 = text.partition("## 12. ")
    for line in head.split("\n"):
        m = re.match(r"\*\*([A-Z]-\d+)\. ", line)
        if m:
            cur = m.group(1)
        if cur and re.search(r"\*\*(OPEN|UNSOURCED)", line) and cur not in items:
            items.append(cur)
    for m in re.finditer(r"^- \*\*([A-Z]-\d+)", sec12, flags=re.M):
        items.append("reading " + m.group(1))
    api = open(os.path.join(root, "docs/api.md")).read().split("## 13. ")[1]
    block = "13"
    k = 0
    for line in api.split("\n"):
        m = re.match(r"^(?:#+ |\*\*)([^*:.]+)", line)
        if line.startswith("###") or re.match(r"^\*\*[A-Z][a-z ,]+\.?\*\*", line):
            block = re.sub(r"\W+", "-", m.group(1).strip().lower()).strip("-") if m else block
            k = 0
            continue
        if re.match(r"^(\d+\.|-) ", line):
            k += 1
            items.append("api %s %d" % (block, k))
    return items


def part_open(root):
    r = Result("open")
    doc = os.path.join(root, "docs/open.md")
    have = open(doc).read() if os.path.exists(doc) else ""
    ids = set(re.findall(r"<!-- (.+?) -->", have))
    items = open_items(root)
    for it in items:
        if it not in ids:
            r.add("not in docs/open.md: " + it, "docs/hardware-rules.md or docs/api.md")
    for it in sorted(ids - set(items)):
        r.add("in docs/open.md, no longer open: " + it, "docs/open.md")
    r.summary = "%d items" % len(items)
    return r


def part_version(root):
    """the build's version (CMakeLists.txt's project) is the API's (npce.h)"""
    r = Result("version")
    h = open(os.path.join(root, "include/npce/npce.h")).read()
    api = ".".join(re.search(r"#define NPCE_VERSION_%s (\d+)" % k, h).group(1) for k in ("MAJOR", "MINOR", "PATCH"))
    c = open(os.path.join(root, "CMakeLists.txt")).read()
    m = re.search(r"project\(nativepce VERSION ([\d.]+)", c)
    if not m or m.group(1) != api:
        r.add("CMakeLists.txt's version %s is not the API's %s" % (m.group(1) if m else "(none)", api),
              "CMakeLists.txt:%d" % (line_of(c, m.start()) if m else 1))
    return r


PARTS = {"version": (part_version, {}), "api": (part_api, KNOWN_API), "pixels": (part_pixels, KNOWN_PIXELS),
         "leftovers": (part_leftovers, KNOWN_LEFTOVERS), "modules": (part_modules, KNOWN_MODULES),
         "platform": (part_platform, KNOWN_PLATFORM), "hosts": (part_hosts, KNOWN_HOSTS),
         "audio": (part_audio, KNOWN_AUDIO), "determinism": (part_determinism, KNOWN_DETERMINISM),
         "open": (part_open, {})}

# each plant: a file of the copy changed, and the part that must fail
PLANTS = {
    "version": ("CMakeLists.txt", "project(nativepce VERSION ", "project(nativepce VERSION 9"),
    "api": ("include/npce/npce.h", "uint32_t npce_cores(void);", "uint32_t npce_cores(void);\nvoid npce_planted(void);"),
    "pixels": ("src/engine/compose.c", "/* ---- ", "static void planted(uint32_t *o, int w, int h)\n{\n    int x, y;\n"
               "    for (y = 0; y < h; y++)\n        for (x = 0; x < w; x++)\n            o[y * w + x] = 0;\n}\n\n/* ---- "),
    "leftovers": ("src/engine/jobs.c", "#include", "/* TODO: planted */\n#include"),
    "modules": ("src/modules/font.c", '#include "npce/font.h"', '#include "npce/font.h"\n#include "engine.h"'),
    "platform": ("examples/glowjar/glowjar.c", "#include", "#ifdef _WIN32\n#endif\n#include"),
    "hosts": ("src/host/linux/host_linux.c", "void host_message_box(", "void host_message_box_x("),
    "audio": ("src/engine/sound.c", "static void sv_set(SVoice *x, int64_t t, double w)\n{",
              "static void sv_set(SVoice *x, int64_t t, double w)\n{\n    free(malloc(1));"),
    "determinism": ("src/engine/files.c", "uint32_t npce_save_space(void)\n{", "uint32_t npce_save_space(void)\n{\n    (void)host_ticks_ns();"),
    "open": ("docs/hardware-rules.md", "**V-4. Scroll.**", "**OPEN:** planted.\n\n**V-4. Scroll.**"),
}


def run_parts(root, only):
    bad = 0
    for name, (fn, known) in PARTS.items():
        if only and name not in only:
            continue
        r = fn(root)
        n = r.judge(known)
        print("%s %s: %d found, %d new or stale%s" % ("FAIL" if n else "ok", name, len(r.found), n,
                                                      " (%s)" % r.summary if hasattr(r, "summary") else ""))
        for l in r.lines:
            print(l)
        bad += bool(n)
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=ROOT0)
    ap.add_argument("--only", default="")
    ap.add_argument("--prove", action="store_true")
    a = ap.parse_args()
    only = set(a.only.split(",")) if a.only else None
    if not a.prove:
        bad = run_parts(a.root, only)
        print("audit: %s" % ("FAILED" if bad else "passed (every finding recorded; see docs/audit.md)"))
        sys.exit(1 if bad else 0)
    failed = 0
    for name, (path, old, new) in PLANTS.items():
        if only and name not in only:
            continue
        d = tempfile.mkdtemp(prefix="npce-audit-")
        try:
            for sub in ("include", "src", "examples", "tests", "docs"):
                shutil.copytree(os.path.join(a.root, sub), os.path.join(d, sub),
                                ignore=shutil.ignore_patterns("build", "*.o"))
            shutil.copy(os.path.join(a.root, "CMakeLists.txt"), d)
            p = os.path.join(d, path)
            s = open(p).read()
            assert old in s, (name, old)
            open(p, "w").write(s.replace(old, new, 1))
            fn, known = PARTS[name]
            r = fn(d)
            n = r.judge(known)
            print("%s plant %s (%s): %s" % ("ok" if n else "FAIL", name, path,
                                            "fails: " + "; ".join(l.strip() for l in r.lines if l.strip().startswith(("NEW", "STALE")))[:300]
                                            if n else "passed"))
            failed += not n
        finally:
            shutil.rmtree(d)
    print("audit --prove: %s" % ("FAILED" if failed else "every plant failed its part"))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
