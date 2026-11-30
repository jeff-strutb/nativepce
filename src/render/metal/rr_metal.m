/*
 * rr_metal.m: the renderer (rr.h) on Metal (macOS, iOS). The frame's
 * textures are Metal textures; its words and uniforms are copied into two
 * buffers; each pass is a render encoder, its draws instanced draws with no
 * vertex buffers. Pipelines and depth-stencil states are made when first
 * used and kept (a failure too), found by hashing. The programs are MSL
 * (rr_msl.h), compiled at start-up; a game's shaders are MSL too, compiled
 * when loaded. The multisampled targets are never kept past their pass, so
 * they take no memory where the GPU can do without (memoryless). The window
 * pass resolves straight into the drawable. One frame is in flight. A frame
 * read back (rr_read) is run again: the backend keeps a reference to the last
 * frame it ran, and its passes but the textures' are encoded again, the
 * window's into a texture.
 */
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <TargetConditionals.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rr.h"
#include "rr_window.h"
#include "rr_msl.h"
#include "host.h"

CAMetalLayer *host_metal_layer(void);
void host_metal_layer_fit(int *w, int *h);
__attribute__((weak)) CAMetalLayer *host_metal_layer(void) { return nil; }
__attribute__((weak)) void host_metal_layer_fit(int *w, int *h) { *w = *h = 0; }

typedef struct { const void *vs; size_t vs_size; const void *fs; size_t fs_size; } Program;
static const Program programs[RR_PROGRAMS] = { RR_PROGRAM_TABLE };

#define MAX_TEXTURES 16384
#define MAX_SHADERS 256
#define DEPTH_FORMAT MTLPixelFormatDepth32Float_Stencil8
#define UNUSED_FRAMES 120               /* a side target unused this many frames is let go */

static id<MTLDevice> dev;
static id<MTLCommandQueue> queue;
static dispatch_semaphore_t inflight;
static id<MTLFunction> vfn[RR_PROGRAMS], ffn[RR_PROGRAMS], game_fns[MAX_SHADERS];
static id<MTLTexture> tex[MAX_TEXTURES];
static uint8_t tex_format[MAX_TEXTURES];
static id<MTLTexture> none_colour, none_index, none_array;
/* the screens by index: 0 the window (resolved into the drawable), 1 and on the side targets (RR_SIDES, resolved into
   screen_res, or drawn into it at one sample) */
#define SCREENS (1 + RR_SIDES)
static id<MTLTexture> screen_ms[SCREENS], screen_ds[SCREENS], screen_res[SCREENS], read_tex;
static int screen_samples[SCREENS];     /* the samples a side target was made with */
static int draw_all;                    /* RR_DRAW, read at rr_open: with no window, the window's pass is run too, into draw_tex */
static id<MTLTexture> draw_tex;
static int pass_samples, samples_have;  /* the screens' samples a pixel; the counts the device has (a bit each) */
static int memoryless;
static int windowed;                    /* drawn for a window's layer, not headless */
static uint64_t screen_used[SCREENS], frame_no;
static const rr_frame *last_frame;      /* the last frame run, for rr_read: its owner leaves it whole until a later one is run */
static float last_aspect;
static id<MTLBuffer> ubuf, dbuf, rbuf;
static id<MTLSamplerState> sampler, filtered, bordered;   /* at texels; filtered repeating; filtered, transparent outside */
static int last_w, last_h, ever;

/* pipelines by program (and game shader), blend and pass kind; depth-stencil
   states by their settings: hashed, a failure kept as NSNull */
static NSMutableDictionary *pipes, *dss;

static id<MTLFunction> function_of(const char *src, const char *what)
{
    NSError *err = nil;
    NSString *s = [NSString stringWithUTF8String:src];
    id<MTLLibrary> lib = s ? [dev newLibraryWithSource:s options:nil error:&err] : nil;
    id<MTLFunction> fn = lib ? [lib newFunctionWithName:@"main0"] : nil;
    if (!fn)
        fprintf(stderr, "rr: metal: %s: %s\n", what, err ? [[err description] UTF8String] : "no main0");
    return fn;
}

int rr_open(void)
{
    @autoreleasepool {
        CAMetalLayer *ml;
        int k;
        /* first, so that rr_close can let go of whatever is made if a later step fails */
        inflight = dispatch_semaphore_create(1);
        dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            rr_close();
            return 0;
        }
        queue = [dev newCommandQueue];
        pipes = [NSMutableDictionary new];
        dss = [NSMutableDictionary new];
        /* memoryless targets on Apple's own GPUs */
        memoryless = 0;
        if (@available(macOS 11.0, iOS 13.0, *))
            memoryless = [dev supportsFamily:MTLGPUFamilyApple1];
        {
            const char *e = getenv("RR_DRAW");
            draw_all = e && *e && strcmp(e, "0");
        }
        /* the samples the screens have: 8 where the device has them, else 4 */
        samples_have = 1;
        for (k = 2; k <= 16; k *= 2)
            if ([dev supportsTextureSampleCount:(NSUInteger)k])
                samples_have |= k;
        pass_samples = samples_have & 8 ? 8 : samples_have & 4 ? 4 : samples_have & 2 ? 2 : 1;
        for (k = 0; k < RR_PROGRAMS; k++) {
            vfn[k] = function_of((const char *)programs[k].vs, "a program's vertex stage");
            ffn[k] = function_of((const char *)programs[k].fs, "a program's fragment stage");
            if (!vfn[k] || !ffn[k]) {
                rr_close();
                return 0;
            }
        }
        {
            MTLSamplerDescriptor *sd = [MTLSamplerDescriptor new];
            sd.minFilter = sd.magFilter = MTLSamplerMinMagFilterNearest;
            sd.sAddressMode = sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
            sampler = [dev newSamplerStateWithDescriptor:sd];
            sd = [MTLSamplerDescriptor new];
            sd.minFilter = sd.magFilter = MTLSamplerMinMagFilterLinear;
            sd.mipFilter = MTLSamplerMipFilterLinear;
            sd.maxAnisotropy = 16;
            sd.sAddressMode = sd.tAddressMode = MTLSamplerAddressModeRepeat;
            filtered = [dev newSamplerStateWithDescriptor:sd];
            sd.sAddressMode = sd.tAddressMode = MTLSamplerAddressModeClampToZero;   /* (0, 0, 0, 0) outside: it has alpha */
            bordered = [dev newSamplerStateWithDescriptor:sd];
        }
        {
            MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:1 height:1 mipmapped:NO];
            static const uint32_t zero = 0;
            none_colour = [dev newTextureWithDescriptor:td];
            [none_colour replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:&zero bytesPerRow:4];
            td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Uint width:1 height:1 mipmapped:NO];
            none_index = [dev newTextureWithDescriptor:td];
            [none_index replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:&zero bytesPerRow:1];
            td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:1 height:1 mipmapped:NO];
            td.textureType = MTLTextureType2DArray;
            td.arrayLength = 1;
            none_array = [dev newTextureWithDescriptor:td];
            [none_array replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 slice:0 withBytes:&zero bytesPerRow:4 bytesPerImage:4];
        }
        ml = host_metal_layer();
        windowed = ml != nil;
        if (ml) {
            [ml setDevice:dev];
            [ml setMaximumDrawableCount:3];
        }
    }
    return 1;
}

void rr_close(void)
{
    int k;
    if (!inflight)
        return;
    dispatch_semaphore_wait(inflight, DISPATCH_TIME_FOREVER);
    for (k = 0; k < MAX_TEXTURES; k++)
        tex[k] = nil;
    for (k = 0; k < SCREENS; k++)
        screen_ms[k] = screen_ds[k] = screen_res[k] = nil;
    for (k = 0; k < MAX_SHADERS; k++)
        game_fns[k] = nil;
    for (k = 0; k < RR_PROGRAMS; k++)
        vfn[k] = ffn[k] = nil;
    read_tex = draw_tex = nil;
    none_colour = none_index = none_array = nil;
    ubuf = dbuf = rbuf = nil;
    pipes = dss = nil;
    sampler = filtered = bordered = nil;
    queue = nil;
    dev = nil;
    ever = 0;
    /* everything as before the first rr_open, so another opens soundly */
    memset(tex_format, 0, sizeof tex_format);
    memset(screen_used, 0, sizeof screen_used);
    memset(screen_samples, 0, sizeof screen_samples);
    pass_samples = samples_have = draw_all = 0;
    memoryless = windowed = 0;
    last_frame = NULL;
    last_aspect = 0;
    frame_no = 0;
    last_w = last_h = 0;
    dispatch_semaphore_signal(inflight);
    inflight = nil;
}

const char *rr_name(void) { return "metal"; }
int rr_depth_own(void) { return 1; }      /* Depth32Float is the frame's depth already */
int rr_samples(void) { return pass_samples ? pass_samples : 4; }
int rr_samples_at_most(int n)
{
    int c;
    for (c = 16; c > 1; c /= 2)
        if (c <= n && (samples_have & c))
            return c;
    return 1;
}
const char *rr_shader_ext(void) { return "metal"; }

static MTLPixelFormat format_of(int f) { return f == RR_R8U ? MTLPixelFormatR8Uint : f == RR_R32U ? MTLPixelFormatR32Uint : MTLPixelFormatBGRA8Unorm; }
static int bytes_of(int f) { return f == RR_R8U ? 1 : 4; }

/* a texture just made reads 0 until written (rr.h): written with zeros (it is the CPU's to write, as every write here
   is) */
static void zero_new(id<MTLTexture> t, int format)
{
    static uint8_t *zero;
    static size_t cap;
    size_t row = t.width * (size_t)bytes_of(format), need = row * t.height;
    if (need > cap) {
        free(zero);
        if (!(zero = (uint8_t *)calloc(need, 1)))
            exit(70);
        cap = need;
    }
    [t replaceRegion:MTLRegionMake2D(0, 0, t.width, t.height) mipmapLevel:0 withBytes:zero bytesPerRow:(NSUInteger)row];
}

static void apply_texops(const rr_frame *f)
{
    size_t i;
    for (i = 0; i < f->ntexops; i++) {
        const rr_tex_op *o = &f->texops[i];
        if (o->id >= MAX_TEXTURES) {
            fprintf(stderr, "rr: metal: texture %u past the most\n", o->id);
            continue;
        }
        if (o->op == RR_TEX_CREATE) {
            MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format_of(o->format) width:o->w height:o->h
                                                                                         mipmapped:NO];
            /* the default storage: it is written from here (replaceRegion) */
            td.usage = MTLTextureUsageShaderRead;
            tex[o->id] = [dev newTextureWithDescriptor:td];
            tex_format[o->id] = o->format;
            if (tex[o->id])
                zero_new(tex[o->id], o->format);
        } else if (tex[o->id] && ((uint64_t)o->x + o->w > tex[o->id].width || (uint64_t)o->y + o->h > tex[o->id].height || !o->w || !o->h)) {
            fprintf(stderr, "rr: metal: a write past texture %u's edge left out\n", o->id);
        } else if (tex[o->id]) {
            [tex[o->id] replaceRegion:MTLRegionMake2D(o->x, o->y, o->w, o->h) mipmapLevel:0 withBytes:f->upload + o->at
                          bytesPerRow:(NSUInteger)o->w * (NSUInteger)bytes_of(tex_format[o->id])];
        }
    }
}

/* a target of w x h; one never kept past its pass takes no memory where the GPU allows */
static id<MTLTexture> target(id<MTLTexture> t, MTLPixelFormat f, int w, int h, int samples, MTLTextureUsage u, int transient)
{
    MTLTextureDescriptor *td;
    if (t && (int)t.width == w && (int)t.height == h)
        return t;
    td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:(NSUInteger)w height:(NSUInteger)h mipmapped:NO];
    td.usage = u;
    td.storageMode = MTLStorageModePrivate;
    if (transient && memoryless) {
        if (@available(macOS 11.0, iOS 10.0, *))
            td.storageMode = MTLStorageModeMemoryless;
    }
    if (samples > 1) {
        td.textureType = MTLTextureType2DMultisample;
        td.sampleCount = (NSUInteger)samples;
    }
    return [dev newTextureWithDescriptor:td];
}

/* blending: every target is a colour one */
static void blend_of(MTLRenderPipelineColorAttachmentDescriptor *a, int blend)
{
    a.blendingEnabled = blend == RR_BLEND_OVER;
    a.writeMask = blend == RR_BLEND_NOCOLOUR ? MTLColorWriteMaskNone : MTLColorWriteMaskAll;
    a.rgbBlendOperation = a.alphaBlendOperation = MTLBlendOperationAdd;
    a.sourceRGBBlendFactor = a.sourceAlphaBlendFactor = MTLBlendFactorOne;
    a.destinationRGBBlendFactor = a.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
}

/* a draw's pipeline into a screen (the window's target or a side target): colour, depth and stencil, `samples` a pixel */
static id<MTLRenderPipelineState> pipe_of(const rr_cmd *c, int samples)
{
    NSNumber *key = @((uint64_t)c->program | (uint64_t)c->shader << 8 | (uint64_t)c->blend << 24 | (uint64_t)samples << 40);
    id found = pipes[key];
    MTLRenderPipelineDescriptor *d;
    NSError *err = nil;
    id<MTLRenderPipelineState> p;
    id<MTLFunction> fs = c->shader ? (c->shader < MAX_SHADERS ? game_fns[c->shader] : nil) : ffn[c->program];
    if (found)
        return found == [NSNull null] ? nil : found;
    p = nil;
    if (fs) {
        d = [MTLRenderPipelineDescriptor new];
        d.vertexFunction = vfn[c->program];
        d.fragmentFunction = fs;
        d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        blend_of(d.colorAttachments[0], c->blend);
        d.depthAttachmentPixelFormat = DEPTH_FORMAT;
        d.stencilAttachmentPixelFormat = DEPTH_FORMAT;
        d.rasterSampleCount = (NSUInteger)samples;
        p = [dev newRenderPipelineStateWithDescriptor:d error:&err];
        if (!p)
            fprintf(stderr, "rr: metal: pipeline %u: %s\n", c->program, [[err description] UTF8String]);
    } else {
        fprintf(stderr, "rr: metal: no shader for program %u (game shader %u)\n", c->program, c->shader);
    }
    pipes[key] = p ? (id)p : (id)[NSNull null];
    return p;
}

/* greater: the pass keeps nearer as greater (rr_pass.depth_greater) */
static id<MTLDepthStencilState> ds_of(const rr_cmd *c, int greater)
{
    uint32_t k = (uint32_t)c->depth | (uint32_t)c->stencil << 4 | (uint32_t)c->read_mask << 8 | (uint32_t)c->write_mask << 16 |
                 (uint32_t)(greater != 0) << 24;
    NSNumber *key = @(k);
    id found = dss[key];
    id<MTLDepthStencilState> s;
    MTLDepthStencilDescriptor *d;
    if (found)
        return found == [NSNull null] ? nil : found;
    d = [MTLDepthStencilDescriptor new];
    d.depthCompareFunction = MTLCompareFunctionAlways;
    d.depthWriteEnabled = NO;
    if (c->depth == RR_DEPTH_LEQUAL || c->depth == RR_DEPTH_KEEP) {
        d.depthCompareFunction = greater ? MTLCompareFunctionGreaterEqual : MTLCompareFunctionLessEqual;
        d.depthWriteEnabled = c->depth == RR_DEPTH_LEQUAL;
    }
    if (c->stencil != RR_STENCIL_OFF) {
        MTLStencilDescriptor *st = [MTLStencilDescriptor new];
        st.readMask = c->read_mask;
        st.writeMask = c->write_mask;
        st.stencilFailureOperation = MTLStencilOperationKeep;
        st.depthFailureOperation = MTLStencilOperationKeep;
        st.depthStencilPassOperation = MTLStencilOperationKeep;
        st.stencilCompareFunction = MTLCompareFunctionEqual;
        if (c->stencil == RR_STENCIL_EQUAL_INC) {
            st.depthFailureOperation = MTLStencilOperationIncrementClamp;
            st.depthStencilPassOperation = MTLStencilOperationIncrementClamp;
        } else if (c->stencil == RR_STENCIL_SET) {
            st.stencilCompareFunction = MTLCompareFunctionAlways;
            st.depthFailureOperation = MTLStencilOperationReplace;
            st.depthStencilPassOperation = MTLStencilOperationReplace;
        } else if (c->stencil == RR_STENCIL_EQUAL_SET) {
            st.depthStencilPassOperation = MTLStencilOperationReplace;
        }
        d.frontFaceStencil = st;
        d.backFaceStencil = st;
    }
    s = [dev newDepthStencilStateWithDescriptor:d];
    if (!s)
        fprintf(stderr, "rr: metal: a depth and stencil state could not be made\n");
    dss[key] = s ? (id)s : (id)[NSNull null];
    return s;
}

/* the texture binding `slot` reads: one of another kind than the binding's
   (colour, integer, array of colour) reads as none, said once a frame */
static id<MTLTexture> slot_texture(int32_t t, int slot)
{
    static uint64_t said;
    id<MTLTexture> r = nil;
    if (t <= RR_TEX_SIDE0 && t > RR_TEX_SIDE0 - RR_SIDES)
        r = screen_res[1 + (RR_TEX_SIDE0 - t)];
    else if (t > 0 && t < MAX_TEXTURES)
        r = tex[t];
    if (r) {
        int array = r.textureType == MTLTextureType2DArray;
        int integer = r.pixelFormat != MTLPixelFormatBGRA8Unorm;
        if (slot < 3 || slot >= 9 ? !array && !integer : slot < 6 ? !array && integer : array && !integer)
            return r;
        if (said != frame_no) {
            said = frame_no;
            fprintf(stderr, "rr: metal: texture %d is of another kind than binding %d reads: read as none\n", (int)t, slot + 2);
        }
    }
    return slot >= 9 || slot < 3 ? none_colour : slot >= 6 ? none_array : none_index;
}

static id<MTLBuffer> buffer_fit(id<MTLBuffer> b, size_t bytes)
{
    if (b && [b length] >= bytes)
        return b;
    return [dev newBufferWithLength:bytes * 2 options:MTLResourceStorageModeShared];
}

/* the screen (screen_ms's index) a pass target is: the window's, a side target */
static int screen_at(const rr_pass *ps) { return ps->target == RR_TARGET_SIDE ? 1 + (int)(ps->layer % RR_SIDES) : 0; }

/* the samples a pixel of what a pass draws into has: the window's, a side target's own */
static int pass_n(const rr_pass *ps) { return screen_at(ps) == 0 ? pass_samples : (int)ps->samples; }

/* the window-sized targets the passes draw into, made at this size, and only
   while passes use them (`window`: the passes run, the window's pass with a
   drawable or a texture to draw into); one not drawn into is let go when long
   unused, or no longer the window's size, and reads of it read nothing */
static void targets_fit(const rr_frame *f, int w, int h, int window)
{
    int k, used[SCREENS] = { 0 }, count[SCREENS] = { 0 };
    size_t p;
    for (p = 0; p < f->npasses && window; p++) {
        int sc = screen_at(&f->passes[p]);
        used[sc] = 1;
        count[sc] = pass_n(&f->passes[p]);
    }
    for (k = 0; k < SCREENS; k++) {
        if (used[k]) {
            int n = count[k];
            if (screen_ds[k] && screen_samples[k] != n)
                screen_ms[k] = screen_ds[k] = screen_res[k] = nil;      /* made again at the samples a side target now has */
            screen_samples[k] = n;
            if (n > 1)
                screen_ms[k] = target(screen_ms[k], MTLPixelFormatBGRA8Unorm, w, h, n, MTLTextureUsageRenderTarget, 1);
            else
                screen_ms[k] = nil;
            screen_ds[k] = target(screen_ds[k], DEPTH_FORMAT, w, h, n, MTLTextureUsageRenderTarget, 1);
            if (k != 0)
                screen_res[k] = target(screen_res[k], MTLPixelFormatBGRA8Unorm, w, h, 1, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead, 0);
            screen_used[k] = frame_no;
        } else if (screen_ds[k] && (frame_no - screen_used[k] > UNUSED_FRAMES || (int)screen_ds[k].width != w || (int)screen_ds[k].height != h)) {
            /* not drawn into this frame: let go when long unused, or when no longer the window's size */
            screen_ms[k] = screen_ds[k] = screen_res[k] = nil;
        }
    }
}

/* a pass's target: its texture (the window's, `win`) and whether it can be drawn into */
static int pass_target(const rr_pass *ps, id<MTLTexture> win, id<MTLTexture> *to)
{
    int k = screen_at(ps);
    *to = k == 0 ? win : screen_res[k];
    return screen_ds[k] != nil && (screen_samples[k] <= 1 || screen_ms[k] != nil) && *to != nil;
}

/* the layer is the host's for good: nothing kept on a window that went */
void rr_window(void) {}

/* whether the frame has a pass into the window's target */
static int has_window(const rr_frame *f)
{
    size_t p;
    for (p = 0; p < f->npasses; p++)
        if (f->passes[p].target == RR_TARGET_WINDOW)
            return 1;
    return 0;
}

/* the frame's passes encoded, when `window` (none run without it). The window's resolves into the drawable of `ml`,
   taken when its pass comes (*shown, if one of this size is there; with none, no window pass runs), else into `win` */
static void encode(id<MTLCommandBuffer> cb, const rr_frame *f, int ow, int oh, float aspect, int window, CAMetalLayer *ml,
                   id<MTLTexture> win, id<CAMetalDrawable> *shown)
{
    size_t i, p;
    int k;
    for (p = 0; p < f->npasses; p++) {
        const rr_pass *ps = &f->passes[p];
        MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
        id<MTLRenderCommandEncoder> e;
        id<MTLTexture> to;
        int tw, th, vx, vy, vw, vh, sc = screen_at(ps);
        if (!window)
            continue;
        if (ps->target == RR_TARGET_WINDOW && ml) {
            /* shown only when a drawable of this size is there; paced only when shown */
            id<CAMetalDrawable> dr = [ml nextDrawable];
            if (!dr || (int)[dr texture].width != ow || (int)[dr texture].height != oh)
                continue;
            *shown = dr;
            win = [dr texture];
        }
        if (!pass_target(ps, win, &to)) {
            if (ps->count)
                fprintf(stderr, "rr: metal: a pass into no target (%u, layer %u) left out\n", ps->target, ps->layer);
            continue;
        }
        tw = (int)to.width;
        th = (int)to.height;
        /* the view: the frame's units shown at their aspect, centred in this target; a
           window-sized target with no window and no RR_SIZE is the units themselves, filled */
        rr_view(aspect, tw, th, &vx, &vy, &vw, &vh);
        rp.colorAttachments[0].loadAction = MTLLoadActionClear;
        rp.colorAttachments[0].clearColor = MTLClearColorMake(ps->clear[0], ps->clear[1], ps->clear[2], ps->clear[3]);
        if (screen_ms[sc]) {
            rp.colorAttachments[0].texture = screen_ms[sc];
            rp.colorAttachments[0].storeAction = MTLStoreActionMultisampleResolve;
            rp.colorAttachments[0].resolveTexture = to;
        } else {
            rp.colorAttachments[0].texture = to;            /* one sample: drawn straight into its texture */
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        }
        rp.depthAttachment.texture = screen_ds[sc];
        rp.depthAttachment.loadAction = MTLLoadActionClear;
        rp.depthAttachment.clearDepth = ps->depth_own ? (double)ps->depth_clear : 1.0;
        rp.depthAttachment.storeAction = MTLStoreActionDontCare;
        rp.stencilAttachment.texture = screen_ds[sc];
        rp.stencilAttachment.loadAction = MTLLoadActionClear;
        rp.stencilAttachment.clearStencil = 0;
        rp.stencilAttachment.storeAction = MTLStoreActionDontCare;
        e = [cb renderCommandEncoderWithDescriptor:rp];
        for (i = ps->first; i < ps->first + ps->count; i++) {
            const rr_cmd *c = &f->cmds[i];
            id<MTLRenderPipelineState> pl = pipe_of(c, pass_n(ps));
            MTLViewport vp;
            MTLScissorRect scr = { 0, 0, (NSUInteger)tw, (NSUInteger)th };
            int view = c->space == RR_SPACE_VIEW;
            if (!pl || !c->vertices || !c->instances)
                continue;
            [e setRenderPipelineState:pl];
            [e setDepthStencilState:ds_of(c, ps->depth_own && ps->depth_greater)];
            [e setStencilReferenceValue:c->ref];
            /* the front's winding as the draw's view has it: Metal judges it in clip space, y up, which the engine's programs draw
               upright (rr.h: clip y up, no turn or mirror here), so counter-clockwise there is counter-clockwise in the view */
            [e setCullMode:c->cull == RR_CULL_BACK ? MTLCullModeBack : c->cull == RR_CULL_FRONT ? MTLCullModeFront : MTLCullModeNone];
            [e setFrontFacingWinding:c->front_ccw ? MTLWindingCounterClockwise : MTLWindingClockwise];
            /* positive bias is nearer: added to the depth where nearer is greater, taken from it where less */
            {
                int up = ps->depth_own && ps->depth_greater;
                [e setDepthBias:(c->bias != 0.0f ? (up ? c->bias : -c->bias) : 0.0f) slopeScale:(c->slope != 0.0f ? (up ? c->slope : -c->slope) : 0.0f) clamp:0.0f];
            }
            vp = view ? (MTLViewport){ vx, vy, vw, vh, 0, 1 } : (MTLViewport){ 0, 0, tw, th, 0, 1 };
            [e setViewport:vp];
            if (c->scissor) {
                /* the rectangle in the draw's own units: the frame's in view space, target pixels else */
                int x0, y0, x1, y1;
                rr_scissor(f->uniforms[c->uniform].f[2], view ? f->width : tw, view ? f->height : th, (int)vp.originX, (int)vp.originY,
                           (int)vp.width, (int)vp.height, &x0, &y0, &x1, &y1);
                if (x1 <= x0 || y1 <= y0)
                    continue;
                scr = (MTLScissorRect){ (NSUInteger)x0, (NSUInteger)y0, (NSUInteger)(x1 - x0), (NSUInteger)(y1 - y0) };
            }
            [e setScissorRect:scr];
            [e setVertexBuffer:ubuf offset:(NSUInteger)c->uniform * 256 atIndex:0];
            [e setFragmentBuffer:ubuf offset:(NSUInteger)c->uniform * 256 atIndex:0];
            [e setVertexBuffer:dbuf offset:0 atIndex:1];
            [e setFragmentBuffer:dbuf offset:0 atIndex:1];
            for (k = 0; k < RR_TEX_SLOTS; k++) {
                id<MTLTexture> t = slot_texture(c->tex[k], k);
                id<MTLSamplerState> sm = k == 1 || k == 6 ? filtered : k == 2 || (k >= 7 && k < 9) ? bordered : sampler;
                [e setVertexTexture:t atIndex:(NSUInteger)(2 + k)];
                [e setFragmentTexture:t atIndex:(NSUInteger)(2 + k)];
                [e setVertexSamplerState:sm atIndex:(NSUInteger)(2 + k)];
                [e setFragmentSamplerState:sm atIndex:(NSUInteger)(2 + k)];
            }
            [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:c->vertices instanceCount:c->instances];
        }
        [e endEncoding];
    }
}

/* What the display did with the pictures shown (from Metal's presented handler, on its own thread): the host clock's
   time of the newest one it showed, and how many shown in a row it did not (a covered window: nothing on screen) */
static _Atomic unsigned unseen;
#define UNSEEN_UNPACED 3
#define DRAWABLES 2                     /* the layer's drawables (CAMetalLayer's own is 3) */                /* so many not seen in a row: the pictures are not paced by the display */

/* NPCE_DEV_PRESENT_LOG=FILE, the developer's: a line a picture shown, as the display showed it: the game update it
   was drawn after, its between, the host clock's time it was handed to Metal and the time it was on screen (0: not
   seen), in nanoseconds */
#if TARGET_OS_SIMULATOR
/* the iOS Simulator's SDK has no presented handler (addPresentedHandler:, presentedTime): every picture shown is
   taken as seen, so it is paced by the display (nextDrawable waits for it), as before the handler was watched */
static void present_watch(id<CAMetalDrawable> dr, const rr_frame *f) { (void)dr; (void)f; }
#else
static _Atomic uint64_t presented_ns;
static FILE *present_log;

static void present_watch(id<CAMetalDrawable> dr, const rr_frame *f)
{
    static int known;
    uint64_t handed = host_ticks_ns();
    unsigned long long u = (unsigned long long)f->update;
    double between = f->between;
    FILE *log;

    if (!known) {
        const char *v = getenv("NPCE_DEV_PRESENT_LOG");

        known = 1;
        if (v && *v)
            present_log = fopen(v, "w");
    }
    log = present_log;
    [dr addPresentedHandler:^(id<MTLDrawable> d) {
        CFTimeInterval at = d.presentedTime;
        uint64_t ns = 0;

        if (at > 0) {
            /* the handler's clock (the media time) put in the host's: their difference now */
            ns = host_ticks_ns() - (uint64_t)((CACurrentMediaTime() - at) * 1e9);
            atomic_store(&presented_ns, ns);
            atomic_store(&unseen, 0);
        } else {
            atomic_fetch_add(&unseen, 1);
        }
        if (log) {
            fprintf(log, "%llu %.4f %llu %llu\n", u, between, (unsigned long long)handed, (unsigned long long)ns);
            fflush(log);
        }
    }];
}
#endif

int rr_draw(rr_frame *f)
{
    int paced = 0;
    @autoreleasepool {
        /* the layer, held until the frame is committed (iOS lets none be drawn while the app is away) */
        CAMetalLayer *ml = windowed ? (__bridge CAMetalLayer *)host_window_take(NULL, NULL) : nil;
        if (ml && ml.maximumDrawableCount != DRAWABLES)
            ml.maximumDrawableCount = DRAWABLES;    /* two in flight, not three: a picture is on screen a refresh sooner */
        id<CAMetalDrawable> dr = nil;
        id<MTLCommandBuffer> cb;
        int ow = 0, oh = 0, show, window;
        float aspect = f->aspect;
        size_t i, p;
        dispatch_semaphore_wait(inflight, DISPATCH_TIME_FOREVER);
        frame_no++;
        read_tex = nil;                 /* made again if this frame is read */
        apply_texops(f);
        for (i = 0; i < f->nshaders; i++) {
            /* a game's fragment stage, with a program's vertex stage; its code is ours to let go */
            const rr_shader_load *s = &f->shaders[i];
            if (s->id && s->id < MAX_SHADERS) {
                char *src = (char *)malloc(s->size + 1);
                if (!src)
                    exit(70);
                memcpy(src, s->code, s->size);
                src[s->size] = 0;
                game_fns[s->id] = function_of(src, "a game's shader");
                free(src);
            } else {
                fprintf(stderr, "rr: metal: shader %u past the most\n", s->id);
            }
            free((void *)s->code);
            f->shaders[i].code = NULL;
        }
        f->nshaders = 0;
        if (ml)
            host_metal_layer_fit(&ow, &oh);
        if (ow < 1 || oh < 1) {
            if (windowed) {
                /* no window to show in now: drawn as before (at the frame's own
                   units before any), not shown */
                ow = last_w ? last_w : f->width;
                oh = last_h ? last_h : f->height;
            } else {
                const char *e = getenv("RR_SIZE");
                ow = f->width;
                oh = f->height;
                if (e)
                    sscanf(e, "%dx%d", &ow, &oh);
                else
                    aspect = 0;
            }
            ml = nil;
        }
        if (ow < 1 || oh < 1)
            ow = oh = 1;
        /* the window's passes run only where a drawable of this size can be had */
        show = ml && CGSizeEqualToSize([ml drawableSize], CGSizeMake(ow, oh));
        /* with no window at all and RR_DRAW, the window's pass runs into a texture kept for it, never read or shown */
        if (draw_all && !windowed && has_window(f))
            draw_tex = target(draw_tex, MTLPixelFormatBGRA8Unorm, ow, oh, 1, MTLTextureUsageRenderTarget, 0);
        else
            draw_tex = nil;
        window = show || draw_tex != nil;
        targets_fit(f, ow, oh, window);
        last_w = ow;
        last_h = oh;
        last_aspect = aspect;
        last_frame = f;
        ever = 1;

        /* the uniforms, each block given its target's size and samples */
        ubuf = buffer_fit(ubuf, (f->nuniforms + 1) * 256);
        dbuf = buffer_fit(dbuf, (f->data_words + 1) * 4);
        memcpy([dbuf contents], f->data, f->data_words * 4);
        for (p = 0; p < f->npasses; p++) {
            const rr_pass *ps = &f->passes[p];
            int samples = pass_n(ps);
            for (i = ps->first; i < ps->first + ps->count; i++) {
                rr_uniform u = f->uniforms[f->cmds[i].uniform];
                u.f[0][0] = (float)ow;
                u.f[0][1] = (float)oh;
                u.f[0][2] = (float)samples;
                u.f[0][3] = 0.0f;               /* the orientation code (rr.h): clip y up, not turned */
                memcpy((char *)[ubuf contents] + (size_t)f->cmds[i].uniform * 256, &u, sizeof u);
            }
        }

        cb = [queue commandBuffer];
        {
            dispatch_semaphore_t s = inflight;
            [cb addCompletedHandler:^(id<MTLCommandBuffer> b) { (void)b; dispatch_semaphore_signal(s); }];
        }
        encode(cb, f, ow, oh, aspect, window, show ? ml : nil, draw_tex, &dr);
        if (dr) {
            present_watch(dr, f);
            [cb presentDrawable:dr];
            /* paced by the display, but not while it shows none of them (the loop then asks once an update) */
            paced = atomic_load(&unseen) < UNSEEN_UNPACED;
        }
        [cb commit];
        if (windowed)
            host_window_give(NULL);     /* the layer is the host's for good: nothing kept on it */
    }
    return paced;
}

int rr_read(uint32_t *argb, int *w, int *h)
{
    size_t p;
    int window = 0;
    *w = last_w;
    *h = last_h;
    if (!ever || !last_frame)
        return 0;
    for (p = 0; p < last_frame->npasses; p++)
        window |= last_frame->passes[p].target == RR_TARGET_WINDOW;
    if (!window)
        return 0;
    if (argb) {
        @autoreleasepool {
            id<MTLCommandBuffer> cb;
            id<MTLBlitCommandEncoder> b;
            size_t bytes = (size_t)last_w * (size_t)last_h * 4;
            dispatch_semaphore_wait(inflight, DISPATCH_TIME_FOREVER);
            if (!rbuf || [rbuf length] < bytes)
                rbuf = [dev newBufferWithLength:bytes options:MTLResourceStorageModeShared];
            /* the last frame's passes again (its buffers are as it left them), the window's into a texture of the window's size */
            targets_fit(last_frame, last_w, last_h, 1);
            read_tex = target(read_tex, MTLPixelFormatBGRA8Unorm, last_w, last_h, 1, MTLTextureUsageRenderTarget, 0);
            cb = [queue commandBuffer];
            encode(cb, last_frame, last_w, last_h, last_aspect, 1, nil, read_tex, NULL);
            b = [cb blitCommandEncoder];
            [b copyFromTexture:read_tex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
                    sourceSize:MTLSizeMake((NSUInteger)last_w, (NSUInteger)last_h, 1) toBuffer:rbuf destinationOffset:0
               destinationBytesPerRow:(NSUInteger)last_w * 4 destinationBytesPerImage:bytes];
            [b endEncoding];
            [cb commit];
            [cb waitUntilCompleted];
            /* BGRA bytes are 0xAARRGGBB words */
            memcpy(argb, [rbuf contents], bytes);
            read_tex = nil;
            dispatch_semaphore_signal(inflight);
        }
    }
    return 1;
}
