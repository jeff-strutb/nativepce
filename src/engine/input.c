/* input.c: every keyboard, controller, mouse and touch screen, as each device
 * has it. The engine maps none of it to a game's controls; the game decides.
 * The system thread hands in events; the game thread samples the state once
 * per update, typed text with it, so a recorded run replays exactly. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rr_window.h"
#include "engine.h"
#include "host.h"
#include "inspect.h"

#define CONTROLLERS 8

static host_mutex *lock;

/* the system thread's, under lock */
static uint8_t key_down[256];
static uint32_t key_pressed[8], key_released[8];   /* since the last sample */
static float mouse_x, mouse_y, mouse_dx, mouse_dy, wheel_x, wheel_y;
static int mouse_buttons, mouse_here;
/* seen: a sample has had it; gone: lifted before any had, and kept for the next one, so that the shortest tap is seen */
static struct { int id; float x, y; uint8_t seen, gone; } touch[16];
static int touches;
static char typed[64];         /* typed since the last sample */
static uint32_t ntyped;
static char characters[64];               /* typed on the on-screen keyboard, as they were typed */
static uint32_t ncharacters;
/* the window's size in pixels the last sample's pointer was put in (the game
   thread's own): the same size maps it to the picture */
static int sample_w, sample_h, sampled;

/* the controllers' buttons as last looked at, on the game thread at each sample and on the system thread in between, under
   pad_lock: a press shorter than an update is seen, and kept until the next sample */
#define PAD_LOOK_NS 3000000ull
static host_mutex *pad_lock;
static struct { int on, gone; uint64_t id; uint16_t down, pressed, released; } pad_seen[CONTROLLERS];
static uint64_t pads_looked;              /* the system thread's own: when it last looked */

/* the game thread's */
typedef struct { char c[64]; uint32_t n; } Typed;
static Typed keys_typed;       /* typed, as sampled for the updates so far, until npce_text_read takes it */
static Typed chars_typed;      /* the characters, until npce_text_typed does */
static int text_on;            /* npce_text_input: text is collected only while on */
static host_pad pads[CONTROLLERS];
static int pad_on[CONTROLLERS];
static uint32_t pad_seq[CONTROLLERS];     /* counts connections and changes of device, per index */

/* --input: the devices held from each listed update on */
static FILE *replay;
static uint64_t replay_next = UINT64_MAX;
static npce_input replay_line, replay_held;
/* the line's places given in the picture's pixels (picture_pointer=, picture_touch=), by the fields they fill in
   replay_line / replay_held: turned into window pixels at each update's sample */
typedef struct { uint8_t pointer, touch[10]; } replay_pic;
static replay_pic replay_line_pic, replay_held_pic;
static npce_input replay_given;        /* the last sample's devices as given to the game (window pixels) */
static uint32_t replay_keys[8];
static int replay_inspect_key;            /* the inspection key held in the file, while the run inspects */
static uint32_t replay_seq[CONTROLLERS];   /* counts each controller coming on in the file */
#define REPLAY_LINE 8192               /* a whole state: every key, 8 controllers, 10 fingers is about 3,100 */
static uint16_t replay_buttons[CONTROLLERS];

void eng_input_start(const char *replay_path)
{
    lock = host_mutex_new();
    pad_lock = host_mutex_new();
    if (replay_path && !(replay = fopen(replay_path, "r")))
        fprintf(stderr, "nativepce: cannot read %s\n", replay_path);
}

/* what types: 'A'-'Z', digits, space, Backspace, Return */
static int types(int vk) { return vk == 0x20 || vk == 0x08 || vk == 0x0D || (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z'); }

/* on the game thread: n characters typed for this update, after those not yet read; nothing while text input is
   off (api.md 7) */
static void text_add(Typed *t, const char *c, uint32_t n)
{
    if (!text_on)
        return;
    if (n > sizeof t->c - t->n)
        n = (uint32_t)(sizeof t->c - t->n);
    memcpy(t->c + t->n, c, n);
    t->n += n;
}

/* on the game thread (npce_text_input): from the next update's sample on, typed text is collected, or not */
void eng_input_text_on(int on) { text_on = on; }

/* on the system thread */
void eng_input_event(const host_event *e)
{
    host_mutex_lock(lock);
    switch (e->type) {
    case HOST_EV_KEY:
        if (e->vk > 0 && e->vk < 256) {
            if (e->down && !key_down[e->vk])
                key_pressed[e->vk >> 5] |= 1u << (e->vk & 31);
            if (!e->down && key_down[e->vk])
                key_released[e->vk >> 5] |= 1u << (e->vk & 31);
            key_down[e->vk] = (uint8_t)(e->down != 0);
        }
        if (e->down && types(e->vk) && ntyped < sizeof typed)
            typed[ntyped++] = (char)e->vk;
        break;
    case HOST_EV_TYPED:
        if (((e->vk >= ' ' && e->vk <= '~') || e->vk == 0x08 || e->vk == 0x0D) && ncharacters < sizeof characters)
            characters[ncharacters++] = (char)e->vk;
        break;
    case HOST_EV_FOCUS:
        if (!e->down) {
            int k;
            for (k = 0; k < 256; k++)
                if (key_down[k])
                    key_released[k >> 5] |= 1u << (k & 31);
            memset(key_down, 0, sizeof key_down);
        }
        break;
    case HOST_EV_WHEEL:
        wheel_x += e->dx;
        wheel_y += e->dy;
        break;
    case HOST_EV_MOUSE:
        mouse_here = 1;
        mouse_x = e->x;
        mouse_y = e->y;
        mouse_dx += e->dx;
        mouse_dy += e->dy;
        mouse_buttons = e->buttons;
        break;
    case HOST_EV_TOUCH: {
        int i;
        for (i = 0; i < touches; i++)
            if (touch[i].id == e->id)
                break;
        if (e->phase == 2) {
            if (i < touches && !touch[i].seen) {
                touch[i].gone = 1;
            } else if (i < touches) {
                touch[i] = touch[touches - 1];
                touches--;
            }
        } else if (i < touches || touches < 16) {
            if (i == touches) {
                touches++;
                touch[i].seen = 0;
            }
            touch[i].gone = 0;
            touch[i].id = e->id;
            touch[i].x = e->x;
            touch[i].y = e->y;
        }
        break;
    }
    }
    host_mutex_unlock(lock);
}

/* controller p now, and what its buttons did since the last look; pad_lock held. What a controller holds as it connects is
   held, not pressed */
static int pad_look(int p, host_pad *now)
{
    int on = host_pad_read(p, now);
    uint16_t down = on ? (uint16_t)now->buttons : 0;
    if (on && pad_seen[p].on && pad_seen[p].id == now->id) {
        pad_seen[p].pressed |= (uint16_t)(down & ~pad_seen[p].down);
        pad_seen[p].released |= (uint16_t)(pad_seen[p].down & ~down);
    } else {
        if (pad_seen[p].on)
            pad_seen[p].gone = 1;
        pad_seen[p].pressed = pad_seen[p].released = 0;
    }
    pad_seen[p].on = on;
    pad_seen[p].id = on ? now->id : 0;
    pad_seen[p].down = down;
    return on;
}

/* on the system thread, between its events: the controllers connected at the last sample. A new one is found by the sample
   alone, as looking for one can be slow */
void eng_input_look(void)
{
    uint64_t t = host_ticks_ns();
    host_pad now;
    int p;
    if (replay || t - pads_looked < PAD_LOOK_NS)
        return;
    pads_looked = t;
    host_mutex_lock(pad_lock);
    for (p = 0; p < CONTROLLERS; p++)
        if (pad_seen[p].on)
            pad_look(p, &now);
    host_mutex_unlock(pad_lock);
}

/* one --input line: "UPDATE item...", the devices held from that update on.
   Items: key=VK (hex), controller=N,BUTTONS (hex), stick=N,LX,LY,RX,RY,
   trigger=N,LT,RT, pointer=X,Y[,BUTTONS], touch=ID,X,Y (window pixels),
   picture_pointer=X,Y[,BUTTONS], picture_touch=ID,X,Y (the picture's pixels,
   1.2), and returned (in that one update). 0 at the end */
static int replay_read(void)
{
    static char line[REPLAY_LINE];
    char *c, *w;
    for (;;) {
        if (!fgets(line, sizeof line, replay))
            return 0;
        if (!strchr(line, '\n') && !feof(replay)) {
            fprintf(stderr, "nativepce: --input: a line longer than %d characters; the file is read no further\n", REPLAY_LINE - 2);
            return 0;
        }
        if ((c = strchr(line, '#')))
            *c = 0;
        c = line;
        while (*c == ' ' || *c == '\t')
            c++;
        if (*c && *c != '\n' && *c != '\r')
            break;
    }
    replay_next = strtoull(c, &c, 10);
    memset(&replay_line, 0, sizeof replay_line);
    memset(&replay_line_pic, 0, sizeof replay_line_pic);
    for (;;) {
        unsigned n = 0, b = 0;
        int id = 0, px = 0, py = 0;
        float a[4] = { 0, 0, 0, 0 };
        /* the next word */
        while (*c == ' ' || *c == '\t' || *c == '\r' || *c == '\n')
            c++;
        if (!*c)
            break;
        w = c;
        while (*c && *c != ' ' && *c != '\t' && *c != '\r' && *c != '\n')
            c++;
        if (*c)
            *c++ = 0;
        if (sscanf(w, "key=%x", &n) == 1 && n > 0 && n < 256) {
            replay_line.keys[n >> 5] |= 1u << (n & 31);
        } else if (sscanf(w, "controller=%u,%x", &n, &b) == 2 && n < CONTROLLERS) {
            replay_line.controller[n].on = 1;
            replay_line.controller[n].buttons = (uint16_t)b;
        } else if (sscanf(w, "stick=%u,%f,%f,%f,%f", &n, &a[0], &a[1], &a[2], &a[3]) >= 3 && n < CONTROLLERS) {
            replay_line.controller[n].on = 1;
            replay_line.controller[n].lx = a[0];
            replay_line.controller[n].ly = a[1];
            replay_line.controller[n].rx = a[2];
            replay_line.controller[n].ry = a[3];
        } else if (sscanf(w, "trigger=%u,%f,%f", &n, &a[0], &a[1]) == 3 && n < CONTROLLERS) {
            replay_line.controller[n].on = 1;
            replay_line.controller[n].lt = a[0];
            replay_line.controller[n].rt = a[1];
        } else if (sscanf(w, "pointer=%f,%f,%x", &a[0], &a[1], &b) >= 2) {
            replay_line.pointer.x = a[0];
            replay_line.pointer.y = a[1];
            replay_line.pointer.buttons = (uint8_t)(b & 7);
            replay_line.pointer.inside = 1;
            replay_line_pic.pointer = 0;
        } else if (sscanf(w, "touch=%d,%f,%f", &id, &a[0], &a[1]) == 3 && replay_line.touches < 10) {
            replay_line.touch[replay_line.touches].id = id;
            replay_line.touch[replay_line.touches].x = a[0];
            replay_line.touch[replay_line.touches].y = a[1];
            replay_line_pic.touch[replay_line.touches] = 0;
            replay_line.touches++;
        } else if (sscanf(w, "picture_pointer=%d,%d,%x", &px, &py, &b) >= 2) {
            /* the picture's pixel, kept as given: its window place is found at each sample */
            replay_line.pointer.x = (float)px;
            replay_line.pointer.y = (float)py;
            replay_line.pointer.buttons = (uint8_t)(b & 7);
            replay_line.pointer.inside = 1;
            replay_line_pic.pointer = 1;
        } else if (sscanf(w, "picture_touch=%d,%d,%d", &id, &px, &py) == 3 && replay_line.touches < 10) {
            replay_line.touch[replay_line.touches].id = id;
            replay_line.touch[replay_line.touches].x = (float)px;
            replay_line.touch[replay_line.touches].y = (float)py;
            replay_line_pic.touch[replay_line.touches] = 1;
            replay_line.touches++;
        } else if (!strcmp(w, "returned")) {
            replay_line.returned = 1;
        } else {
            fprintf(stderr, "nativepce: --input: update %llu: %s is not an input\n", (unsigned long long)replay_next, w);
        }
    }
    return 1;
}

/* the window pixel (the middle of it, as float pixels) at the picture's pixel (px, py), in a window of ww x wh pixels
   (0: none, the screen being the window, a pixel for a pixel): npce_window_to_picture's inverse, through the same view
   of the picture's shape in the window (rr_view) and the same line's border and pixel width (eng_picture_place). 0
   where the last picture has no such pixel, or before any picture */
static int picture_to_window(int32_t px, int32_t py, int ww, int wh, float *x, float *y)
{
    int sw = 0, sh = 0, vx, vy, vw, vh;
    double fx, fy;
    if (!eng_picture_place(px, py, &fx, &fy))
        return 0;
    eng_picture_size(&sw, &sh);
    if (ww <= 0 || wh <= 0) {
        vx = vy = 0;
        vw = sw;
        vh = sh;
    } else {
        rr_view(eng_picture_aspect(), ww, wh, &vx, &vy, &vw, &vh);
    }
    if (vw <= 0 || vh <= 0)
        return 0;
    *x = (float)(vx + fx * vw);
    *y = (float)(vy + fy * vh);
    return 1;
}

/* the replayed devices for update n. A line holds its devices from its update on, so what it changes happens on
   that update: keys go down or up, a controller comes on (its seq counting up), and the pointer moves from where the
   last line held it (dx, dy; none when it was not over the window). A place in the picture's pixels is found in the
   window as this sample has it, each update, so the game's npce_window_to_picture gives it back at any window size */
static void replay_sample(npce_input *in, uint64_t n)
{
    npce_input was = replay_given;
    char typed_now[256];
    uint32_t c, ntyped_now = 0;
    int k, moved = 0, ww = 0, wh = 0;
    float pw = 0, ph = 0;
    for (;;) {
        if (replay_next == UINT64_MAX && !replay_read())
            break;
        if (replay_next > n)
            break;
        replay_held = replay_line;
        replay_held_pic = replay_line_pic;
        replay_next = UINT64_MAX;
        moved = 1;
    }
    *in = replay_held;
    replay_held.returned = 0;
    /* the window's size for this sample, which npce_window_to_picture then uses, as for live input */
    host_window_sizes(&ww, &wh, &pw, &ph);
    sample_w = ww;
    sample_h = wh;
    sampled = 1;
    if (replay_held_pic.pointer &&
        !picture_to_window((int32_t)replay_held.pointer.x, (int32_t)replay_held.pointer.y, ww, wh, &in->pointer.x, &in->pointer.y)) {
        if (moved)
            fprintf(stderr, "nativepce: --input: update %llu: picture_pointer=%d,%d is on no pixel of the picture; the pointer "
                    "is not over the window\n", (unsigned long long)n, (int)replay_held.pointer.x, (int)replay_held.pointer.y);
        in->pointer.x = in->pointer.y = 0;
        in->pointer.inside = 0;
    }
    {
        uint8_t t, kept = 0;
        for (t = 0; t < replay_held.touches; t++) {
            in->touch[kept] = replay_held.touch[t];
            if (replay_held_pic.touch[t] &&
                !picture_to_window((int32_t)replay_held.touch[t].x, (int32_t)replay_held.touch[t].y, ww, wh,
                                   &in->touch[kept].x, &in->touch[kept].y)) {
                if (moved)
                    fprintf(stderr, "nativepce: --input: update %llu: picture_touch=%d,%d,%d is on no pixel of the picture; "
                            "the finger is left out\n", (unsigned long long)n, (int)replay_held.touch[t].id,
                            (int)replay_held.touch[t].x, (int)replay_held.touch[t].y);
                continue;
            }
            kept++;
        }
        for (t = kept; t < 10; t++)
            memset(&in->touch[t], 0, sizeof in->touch[t]);
        in->touches = kept;
    }
    /* while the run inspects, the inspection key is the inspection's (loop.c's in a window): held in the file, it asks
       for one as it goes down (at the end of this update's picture) and the game never sees it */
    if (eng_inspecting()) {
        uint32_t bit = 1u << (ENG_INSPECT_KEY & 31);
        int held = (in->keys[ENG_INSPECT_KEY >> 5] & bit) != 0;
        if (held && !replay_inspect_key)
            eng_inspect_ask();
        replay_inspect_key = held;
        in->keys[ENG_INSPECT_KEY >> 5] &= ~bit;
    }
    for (k = 0; k < 8; k++) {
        in->keys_pressed[k] = in->keys[k] & ~replay_keys[k];
        in->keys_released[k] = replay_keys[k] & ~in->keys[k];
        replay_keys[k] = in->keys[k];
    }
    /* keys gone down type as a keyboard's do, in the order of their codes (the file has no order within a line) */
    for (k = 1; k < 256; k++)
        if (((in->keys_pressed[k >> 5] >> (k & 31)) & 1u) && types(k))
            typed_now[ntyped_now++] = (char)k;
    text_add(&keys_typed, typed_now, ntyped_now);
    /* and the characters those keys type: a letter small unless Shift is held */
    for (c = 0; c < ntyped_now; c++)
        if (typed_now[c] >= 'A' && typed_now[c] <= 'Z' && !((in->keys[0] >> 0x10) & 1u))
            typed_now[c] = (char)(typed_now[c] - 'A' + 'a');
    text_add(&chars_typed, typed_now, ntyped_now);
    for (c = 0; c < CONTROLLERS; c++) {
        if (in->controller[c].on && !was.controller[c].on)
            replay_seq[c]++;
        in->controller[c].seq = in->controller[c].on ? replay_seq[c] : 0;
    }
    if (moved && in->pointer.inside && was.pointer.inside) {
        in->pointer.dx = in->pointer.x - was.pointer.x;
        in->pointer.dy = in->pointer.y - was.pointer.y;
    }
    for (c = 0; c < CONTROLLERS; c++) {
        uint16_t b = in->controller[c].buttons;
        in->controller[c].pressed = (uint16_t)(b & ~replay_buttons[c]);
        in->controller[c].released = (uint16_t)(replay_buttons[c] & ~b);
        replay_buttons[c] = b;
    }
    replay_given = *in;
}

/* on the game thread: the input for update `n` */
void eng_input_sample(npce_input *in, uint64_t n, int headless)
{
    uint32_t p;
    memset(in, 0, sizeof *in);
    if (replay) {
        replay_sample(in, n);
        return;
    }
    if (headless)
        return;
    host_mutex_lock(pad_lock);
    for (p = 0; p < CONTROLLERS; p++) {
        host_pad now;
        int was = pad_on[p];
        pad_on[p] = pad_look((int)p, &now);
        if (pad_seen[p].gone)
            was = 0;
        if (pad_on[p]) {
            if (!was || now.id != pads[p].id)
                pad_seq[p]++;
            pads[p] = now;
            in->controller[p].seq = pad_seq[p];
            in->controller[p].id = now.id;
            in->controller[p].on = 1;
            in->controller[p].style = (uint8_t)(now.style == HOST_PAD_XBOX ? NPCE_STYLE_XBOX
                                                : now.style == HOST_PAD_PLAYSTATION ? NPCE_STYLE_PLAYSTATION
                                                : now.style == HOST_PAD_NINTENDO ? NPCE_STYLE_NINTENDO : NPCE_STYLE_GENERIC);
            in->controller[p].buttons = (uint16_t)now.buttons;
            in->controller[p].lx = now.x;
            in->controller[p].ly = now.y;
            in->controller[p].rx = now.rx;
            in->controller[p].ry = now.ry;
            in->controller[p].lt = now.lt;
            in->controller[p].rt = now.rt;
            in->controller[p].pressed = pad_seen[p].pressed;
            in->controller[p].released = pad_seen[p].released;
        }
        pad_seen[p].gone = 0;
        pad_seen[p].pressed = pad_seen[p].released = 0;
    }
    host_mutex_unlock(pad_lock);
    host_mutex_lock(lock);
    text_add(&keys_typed, typed, ntyped);
    text_add(&chars_typed, characters, ncharacters);
    ntyped = ncharacters = 0;
    {
        int k;
        for (k = 1; k < 256; k++)
            if (key_down[k])
                in->keys[k >> 5] |= 1u << (k & 31);
        memcpy(in->keys_pressed, key_pressed, sizeof key_pressed);
        memcpy(in->keys_released, key_released, sizeof key_released);
        memset(key_pressed, 0, sizeof key_pressed);
        memset(key_released, 0, sizeof key_released);
    }
    {
        /* the pointer and touches, from points to window pixels */
        float pw = 0, ph = 0, sx = 1, sy = 1;
        int ww = 0, wh = 0, t;
        host_window_sizes(&ww, &wh, &pw, &ph);   /* from the same resize */
        sample_w = ww;
        sample_h = wh;
        sampled = 1;
        if (pw > 0 && ph > 0 && ww > 0 && wh > 0) {
            sx = (float)ww / pw;
            sy = (float)wh / ph;
        }
        in->pointer.x = mouse_x * sx;
        in->pointer.y = mouse_y * sy;
        in->pointer.dx = mouse_dx * sx;
        in->pointer.dy = mouse_dy * sy;
        in->pointer.wheel_x = wheel_x;
        in->pointer.wheel_y = wheel_y;
        in->pointer.buttons = (uint8_t)(mouse_buttons & 7);
        in->pointer.inside = (uint8_t)(mouse_here && mouse_x >= 0 && mouse_y >= 0 && mouse_x < pw && mouse_y < ph);
        mouse_dx = mouse_dy = 0;
        wheel_x = wheel_y = 0;
        for (t = 0; t < touches && t < 10; t++) {
            in->touch[t].id = touch[t].id;
            in->touch[t].x = touch[t].x * sx;
            in->touch[t].y = touch[t].y * sy;
            touch[t].seen = 1;
        }
        in->touches = (uint8_t)t;
        while (t-- > 0)
            if (touch[t].gone)
                touch[t] = touch[--touches];
    }
    host_mutex_unlock(lock);
}

/* ---- calls ---- */
const char *npce_key_name(npce_key vk)
{
    static const char *const f[12] = { "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12" };
    static const char *const one[36] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "A", "B", "C", "D", "E", "F", "G", "H",
                                         "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z" };
    static const struct { int vk; const char *name; } named[] = {
        { 0x08, "Backspace" }, { 0x09, "Tab" }, { 0x0D, "Return" }, { 0x10, "Shift" }, { 0x11, "Control" },
        { 0x12, "Option" }, { 0x14, "Caps Lock" }, { 0x1B, "Escape" }, { 0x20, "Space" }, { 0x25, "Left" },
        { 0x26, "Up" }, { 0x27, "Right" }, { 0x28, "Down" }, { 0xBA, ";" }, { 0xBC, "," }, { 0xBE, "." }, { 0xBF, "/" },
    };
    size_t i;
    if (vk >= '0' && vk <= '9')
        return one[vk - '0'];
    if (vk >= 'A' && vk <= 'Z')
        return one[10 + vk - 'A'];
    if (vk >= 0x70 && vk <= 0x7B)
        return f[vk - 0x70];
    for (i = 0; i < sizeof named / sizeof named[0]; i++)
        if (named[i].vk == vk)
            return named[i].name;
    return "";
}

const char *npce_controller_name(uint32_t c)
{
    if (!eng_on("npce_controller_name", ENG_GAME) || c >= CONTROLLERS || !pad_on[c])
        return "";
    return pads[c].name;
}

const char *npce_controller_label(uint32_t c, uint32_t ctl)
{
    static const char *const xbox[16] = { "A", "B", "X", "Y", "LB", "RB", "View", "Menu", "LS", "RS", "LT", "RT", "Up", "Right", "Down", "Left" };
    static const char *const ps[16] = { "Cross", "Circle", "Square", "Triangle", "L1", "R1", "Create", "Options", "L3", "R3", "L2", "R2", "Up", "Right", "Down", "Left" };
    static const char *const nin[16] = { "B", "A", "Y", "X", "L", "R", "-", "+", "LS", "RS", "ZL", "ZR", "Up", "Right", "Down", "Left" };
    static const char *const gen[16] = { "Bottom", "Right", "Left", "Top", "L", "R", "Back", "Start", "LS", "RS", "LT", "RT", "Up", "Right", "Down", "Left" };
    int b;
    if (!eng_on("npce_controller_label", ENG_GAME) || c >= CONTROLLERS || !pad_on[c])
        return "";
    for (b = 0; b < 16 && ctl != 1u << b; b++)
        ;
    if (b == 16) {
        eng_report("npce_controller_label", "controller %u, button 0x%x", c, ctl);
        return "";
    }
    if (pads[c].label[b][0])
        return pads[c].label[b];
    return (pads[c].style == HOST_PAD_XBOX ? xbox : pads[c].style == HOST_PAD_PLAYSTATION ? ps : pads[c].style == HOST_PAD_NINTENDO ? nin : gen)[b];
}

int npce_window_to_picture(float x, float y, int32_t *picture_x, int32_t *picture_y)
{
    int ww = 0, wh = 0, sw = 256, sh = 240, vx, vy, vw, vh;
    if (!eng_on("npce_window_to_picture", ENG_GAME))
        return 0;
    /* the size the pointer was sampled in, so both are of one resize; before any sample, the window's now */
    if (sampled) {
        ww = sample_w;
        wh = sample_h;
    } else {
        host_window_pixels(&ww, &wh);
    }
    eng_picture_size(&sw, &sh);
    if (ww <= 0 || wh <= 0) {
        /* no window: the screen is the window, a pixel for a pixel */
        vx = vy = 0;
        vw = sw;
        vh = sh;
    } else {
        rr_view(eng_picture_aspect(), ww, wh, &vx, &vy, &vw, &vh);
    }
    if (vw <= 0 || vh <= 0)
        return 0;
    /* the screen (the picture and its border) fills the view; the picture's own pixels are found by its line */
    return eng_picture_at(((double)x - vx) / vw, ((double)y - vy) / vh, picture_x, picture_y);
}

/* what was typed as sampled for the updates so far: the game thread's own, so it replays with the rest. The first of
   it, no more than max, taken out of it */
static uint32_t take(Typed *t, char *buffer, uint32_t max)
{
    uint32_t n = t->n < max ? t->n : max;
    memcpy(buffer, t->c, n);
    memmove(t->c, t->c + n, t->n - n);
    t->n -= n;
    return n;
}

uint32_t npce_text_read(char *buffer, uint32_t max)
{
    if (!eng_on("npce_text_read", ENG_GAME) || eng_ahead)    /* what was typed is the real update's */
        return 0;
    return take(&keys_typed, buffer, max);
}

uint32_t npce_text_typed(char *buffer, uint32_t max)
{
    if (!eng_on("npce_text_typed", ENG_GAME) || eng_ahead)
        return 0;
    return take(&chars_typed, buffer, max);
}
