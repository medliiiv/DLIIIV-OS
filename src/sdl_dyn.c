#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef _WIN32
#include <dlfcn.h>
#include <unistd.h>
#include <fcntl.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_GIF
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

/* ---------- Minimal Binary-Exact SDL2 ABI Definitions ---------- */
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { uint32_t scancode; int32_t sym; uint16_t mod; uint32_t unused; } SDL_Keysym_raw;

typedef struct {
    int      freq;
    uint16_t format;
    uint8_t  channels;
    uint8_t  silence;
    uint16_t samples;
    uint16_t padding;
    uint32_t size;
    void    *callback;
    void    *userdata;
} SDL_AudioSpec_raw;

typedef union {
    uint32_t type;
    struct { uint32_t type, timestamp, windowID; uint8_t state, repeat, p2, p3; SDL_Keysym_raw keysym; } key;
    struct { uint32_t type, timestamp; int32_t which; uint8_t axis, p1, p2, p3; int16_t value; uint16_t p4; } jaxis;
    struct { uint32_t type, timestamp; int32_t which; uint8_t hat, value, p1, p2; } jhat;
    struct { uint32_t type, timestamp; int32_t which; uint8_t button, state, p1, p2; } jbutton;
    uint8_t pad[56];
} SDL_Event_raw;

#define DL_SDL_INIT_AUDIO       0x00000010u
#define DL_SDL_INIT_VIDEO       0x00000020u
#define DL_SDL_INIT_JOYSTICK    0x00000200u
#define DL_SDL_WINDOW_FULL      0x00000001u
#define DL_SDL_WINDOW_SHOWN     0x00000004u
#define DL_SDL_RENDER_ACCEL     0x00000002u
#define DL_SDL_RENDER_VSYNC     0x00000004u
#define DL_SDL_BLEND_BLEND      1
#define DL_SDL_BLEND_ADD        2
#define DL_SDL_TEX_STATIC       0
#define DL_SDL_PIXEL_ABGR8888   376840196u /* SDL_PIXELFORMAT_RGBA32 on little-endian */
#define DL_SDL_AUDIO_S16LSB     0x8010u

#define DL_EVT_QUIT             0x100u
#define DL_EVT_KEYDOWN          0x300u
#define DL_EVT_KEYUP            0x301u
#define DL_EVT_JOYAXISMOTION    0x600u
#define DL_EVT_JOYHATMOTION     0x602u
#define DL_EVT_JOYBUTTONDOWN    0x603u
#define DL_EVT_JOYBUTTONUP      0x604u
#define DL_EVT_JOYDEVADDED      0x605u

/* SDL Scancodes we support as keyboard / ssh debug fallback */
#define SC_RETURN   40
#define SC_ESC      41
#define SC_BSPACE   42
#define SC_TAB      43
#define SC_SPACE    44
#define SC_RIGHT    79
#define SC_LEFT     80
#define SC_DOWN     81
#define SC_UP       82
#define SC_Q        20
#define SC_E        8
#define SC_W        26
#define SC_A        4
#define SC_S        22
#define SC_D        7
#define SC_Z        29
#define SC_X        27
#define SC_C        6

/* Dynamic SDL Function Table */
static struct {
    void *lib;
    int  (*Init)(uint32_t);
    void (*Quit)(void);
    int  (*InitSubSystem)(uint32_t);
    void (*QuitSubSystem)(uint32_t);
    int  (*SetHint)(const char *, const char *);
    SDL_Window *(*CreateWindow)(const char *, int, int, int, int, uint32_t);
    void (*DestroyWindow)(SDL_Window *);
    SDL_Renderer *(*CreateRenderer)(SDL_Window *, int, uint32_t);
    void (*DestroyRenderer)(SDL_Renderer *);
    int  (*SetRenderDrawColor)(SDL_Renderer *, uint8_t, uint8_t, uint8_t, uint8_t);
    int  (*SetRenderDrawBlendMode)(SDL_Renderer *, int);
    int  (*RenderClear)(SDL_Renderer *);
    void (*RenderPresent)(SDL_Renderer *);
    int  (*RenderFillRect)(SDL_Renderer *, const SDL_Rect *);
    int  (*RenderDrawRect)(SDL_Renderer *, const SDL_Rect *);
    int  (*RenderDrawLine)(SDL_Renderer *, int, int, int, int);
    int  (*RenderSetClipRect)(SDL_Renderer *, const SDL_Rect *);
    SDL_Texture *(*CreateTexture)(SDL_Renderer *, uint32_t, int, int, int);
    void (*DestroyTexture)(SDL_Texture *);
    int  (*UpdateTexture)(SDL_Texture *, const SDL_Rect *, const void *, int);
    int  (*SetTextureBlendMode)(SDL_Texture *, int);
    int  (*SetTextureAlphaMod)(SDL_Texture *, uint8_t);
    int  (*SetTextureColorMod)(SDL_Texture *, uint8_t, uint8_t, uint8_t);
    int  (*RenderCopy)(SDL_Renderer *, SDL_Texture *, const SDL_Rect *, const SDL_Rect *);
    int  (*PollEvent)(SDL_Event_raw *);
    uint32_t (*GetTicks)(void);
    void (*Delay)(uint32_t);
    int  (*ShowCursor)(int);
    int  (*NumJoysticks)(void);
    void *(*JoystickOpen)(int);
    void (*JoystickClose)(void *);
    int16_t (*JoystickGetAxis)(void *, int);
    uint8_t (*JoystickGetHat)(void *, int);
    uint8_t (*JoystickGetButton)(void *, int);
    int  (*JoystickEventState)(int);
    int  (*JoystickRumble)(void *, uint16_t, uint16_t, uint32_t);
    uint32_t (*OpenAudioDevice)(const char *, int, const SDL_AudioSpec_raw *, SDL_AudioSpec_raw *, int);
    void (*CloseAudioDevice)(uint32_t);
    int  (*QueueAudio)(uint32_t, const void *, uint32_t);
    uint32_t (*GetQueuedAudioSize)(uint32_t);
    void (*ClearQueuedAudio)(uint32_t);
    void (*PauseAudioDevice)(uint32_t, int);
    const char *(*GetError)(void);
} S;

static SDL_Window   *g_win = NULL;
static SDL_Renderer *g_ren = NULL;
static void         *g_joy = NULL;
static uint32_t      g_aud_dev = 0;

static SDL_Texture *g_tex_glow = NULL;
static SDL_Texture *g_tex_corner = NULL;
static SDL_Texture *g_tex_corner_ring = NULL;
static SDL_Texture *g_tex_disk = NULL;
static int          g_glow_level = 1; /* 0=Subtle, 1=Vivid, 2=Max */

/* ---------- Font Baking (VCR OSD Mono + JetBrains Mono Symbol Fallback) ---------- */
static const uint32_t G_EXTRA_CP[] = {
    0x00B0, /* ° */
    0x2022, /* • */
    0x2026, /* … */
    0x2014, /* — */
    0x266A, /* ♪ */
    0x2605, /* ★ */
    0x25B6, /* ▶ */
    0x25C0, /* ◀ */
    0x25B2, /* ▲ */
    0x25BC, /* ▼ */
    0x2713, /* ✓ */
    0x26A1, /* ⚡ */
    0x2192, /* → */
    0x2190, /* ← */
    0x25A0, /* ■ */
};
#define EXTRA_CP_COUNT (int)(sizeof(G_EXTRA_CP) / sizeof(G_EXTRA_CP[0]))
#define TOTAL_GLYPHS   (95 + EXTRA_CP_COUNT)

typedef struct {
    float x0, y0, x1, y1;
    float xoff, yoff, xadvance;
    float xoff2, yoff2;
} BakedGlyph;

typedef struct {
    SDL_Texture *tex;
    int          atlas_w, atlas_h;
    float        size_px;
    float        ascent;
    float        descent;
    float        line_gap;
    BakedGlyph   glyphs[TOTAL_GLYPHS];
} FontFace;

static FontFace g_fonts[FONT_COUNT];

static int find_glyph_index(uint32_t cp) {
    if (cp >= 32 && cp <= 126) return (int)(cp - 32);
    for (int i = 0; i < EXTRA_CP_COUNT; i++) {
        if (G_EXTRA_CP[i] == cp) return 95 + i;
    }
    return '?' - 32;
}

static uint32_t utf8_next(const char **p) {
    const uint8_t *s = (const uint8_t *)*p;
    if (!*s) return 0;
    if (s[0] < 0x80) { *p += 1; return s[0]; }
    if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        uint32_t cp = ((uint32_t)(s[0] & 0x1F) << 6) | (uint32_t)(s[1] & 0x3F);
        *p += 2;
        return cp;
    }
    if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
        uint32_t cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (uint32_t)(s[2] & 0x3F);
        *p += 3;
        return cp;
    }
    if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        uint32_t cp = ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
                      ((uint32_t)(s[2] & 0x3F) << 6) | (uint32_t)(s[3] & 0x3F);
        *p += 4;
        return cp;
    }
    *p += 1;
    return '?';
}

static uint8_t *load_file_bytes(const char *path, size_t *out_sz) {
    *out_sz = 0;
    if (!path || !path[0]) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz <= 0 || fsz > 16 * 1024 * 1024) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)fsz, f) != (size_t)fsz) { free(buf); fclose(f); return NULL; }
    fclose(f);
    *out_sz = (size_t)fsz;
    return buf;
}

static bool bake_one_font(FontFace *ff, const char *pri_path, const char *fb_path, float px) {
    memset(ff, 0, sizeof(*ff));
    ff->size_px = px;
    ff->atlas_w = 512;
    ff->atlas_h = 512;

    size_t sz_pri = 0, sz_fb = 0;
    uint8_t *ttf_pri = load_file_bytes(pri_path, &sz_pri);
    uint8_t *ttf_fb  = load_file_bytes(fb_path, &sz_fb);
    if (!ttf_pri) {
        ttf_pri = ttf_fb;
        sz_pri = sz_fb;
        ttf_fb = NULL;
    }
    if (!ttf_pri) return false;

    stbtt_fontinfo info_pri, info_fb;
    if (!stbtt_InitFont(&info_pri, ttf_pri, 0)) {
        free(ttf_pri); free(ttf_fb);
        return false;
    }
    bool has_fb = (ttf_fb && stbtt_InitFont(&info_fb, ttf_fb, 0));

    float scale = stbtt_ScaleForPixelHeight(&info_pri, px);
    int asc = 0, desc = 0, gap = 0;
    stbtt_GetFontVMetrics(&info_pri, &asc, &desc, &gap);
    ff->ascent = asc * scale;
    ff->descent = desc * scale;
    ff->line_gap = gap * scale;

    uint8_t *alpha = (uint8_t *)calloc((size_t)(ff->atlas_w * ff->atlas_h), 1);
    uint8_t *rgba  = (uint8_t *)malloc((size_t)(ff->atlas_w * ff->atlas_h * 4));
    if (!alpha || !rgba) {
        free(alpha); free(rgba); free(ttf_pri); free(ttf_fb);
        return false;
    }

    int pri_cps[TOTAL_GLYPHS], fb_cps[TOTAL_GLYPHS];
    int pri_slot[TOTAL_GLYPHS], fb_slot[TOTAL_GLYPHS];
    int n_pri = 0, n_fb = 0;

    for (int i = 0; i < TOTAL_GLYPHS; i++) {
        uint32_t cp = (i < 95) ? (uint32_t)(32 + i) : G_EXTRA_CP[i - 95];
        if (stbtt_FindGlyphIndex(&info_pri, (int)cp) != 0 || !has_fb) {
            pri_slot[n_pri] = i;
            pri_cps[n_pri++] = (int)cp;
        } else {
            fb_slot[n_fb] = i;
            fb_cps[n_fb++] = (int)cp;
        }
    }

    stbtt_pack_context pc;
    stbtt_packedchar pchars[TOTAL_GLYPHS];
    stbtt_packedchar p_pri[TOTAL_GLYPHS], p_fb[TOTAL_GLYPHS];
    memset(pchars, 0, sizeof(pchars));

    stbtt_PackBegin(&pc, alpha, ff->atlas_w, ff->atlas_h, 0, 2, NULL);
    stbtt_PackSetOversampling(&pc, 2, 2);
    if (n_pri > 0) {
        stbtt_pack_range pr;
        memset(&pr, 0, sizeof(pr));
        pr.font_size = px;
        pr.array_of_unicode_codepoints = pri_cps;
        pr.num_chars = n_pri;
        pr.chardata_for_range = p_pri;
        stbtt_PackFontRanges(&pc, ttf_pri, 0, &pr, 1);
    }
    if (n_fb > 0 && has_fb) {
        stbtt_pack_range fr;
        memset(&fr, 0, sizeof(fr));
        fr.font_size = px;
        fr.array_of_unicode_codepoints = fb_cps;
        fr.num_chars = n_fb;
        fr.chardata_for_range = p_fb;
        stbtt_PackFontRanges(&pc, ttf_fb, 0, &fr, 1);
    }
    stbtt_PackEnd(&pc);
    free(ttf_pri);
    free(ttf_fb);

    for (int i = 0; i < n_pri; i++) pchars[pri_slot[i]] = p_pri[i];
    for (int i = 0; i < n_fb; i++)  pchars[fb_slot[i]]  = p_fb[i];

    for (int i = 0; i < TOTAL_GLYPHS; i++) {
        stbtt_packedchar *b = &pchars[i];
        ff->glyphs[i].x0 = (float)b->x0;
        ff->glyphs[i].y0 = (float)b->y0;
        ff->glyphs[i].x1 = (float)b->x1;
        ff->glyphs[i].y1 = (float)b->y1;
        ff->glyphs[i].xoff = b->xoff;
        ff->glyphs[i].yoff = b->yoff;
        ff->glyphs[i].xoff2 = b->xoff2;
        ff->glyphs[i].yoff2 = b->yoff2;
        ff->glyphs[i].xadvance = b->xadvance;
    }

    int px_cnt = ff->atlas_w * ff->atlas_h;
    for (int i = 0; i < px_cnt; i++) {
        rgba[i * 4 + 0] = 255;
        rgba[i * 4 + 1] = 255;
        rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = alpha[i];
    }

    ff->tex = S.CreateTexture(g_ren, DL_SDL_PIXEL_ABGR8888, DL_SDL_TEX_STATIC, ff->atlas_w, ff->atlas_h);
    if (ff->tex) {
        S.UpdateTexture(ff->tex, NULL, rgba, ff->atlas_w * 4);
        S.SetTextureBlendMode(ff->tex, DL_SDL_BLEND_BLEND);
    }

    free(alpha);
    free(rgba);
    return ff->tex != NULL;
}

static void init_fonts(void) {
    const char *dir = DLIIIV_HOME_DIR "/assets/fonts";
    char p_vcr[256], p_mono[256];
    snprintf(p_vcr,  sizeof(p_vcr),  "%s/VCR_OSD_MONO.ttf", dir);
    snprintf(p_mono, sizeof(p_mono), "%s/JetBrainsMono-SemiBold.ttf", dir);

    bake_one_font(&g_fonts[FONT_BODY],  p_vcr, p_mono, 15.0f);
    bake_one_font(&g_fonts[FONT_MED],   p_vcr, p_mono, 16.0f);
    bake_one_font(&g_fonts[FONT_TITLE], p_vcr, p_mono, 21.0f);
    bake_one_font(&g_fonts[FONT_HERO],  p_vcr, p_mono, 30.0f);
    bake_one_font(&g_fonts[FONT_MONO],  p_vcr, p_mono, 14.0f);
    bake_one_font(&g_fonts[FONT_SMALL], p_vcr, p_mono, 13.0f);
}

static void destroy_fonts(void) {
    for (int i = 0; i < FONT_COUNT; i++) {
        if (g_fonts[i].tex) {
            S.DestroyTexture(g_fonts[i].tex);
            g_fonts[i].tex = NULL;
        }
    }
}

/* ---------- Procedural Smooth Shapes (Glow, Rounded Quadrant, Disk) ---------- */
static void init_helper_textures(void) {
    /* 128x128 radial smooth glow */
    {
        int sz = 128;
        uint8_t *buf = (uint8_t *)malloc((size_t)(sz * sz * 4));
        float c = (sz - 1) * 0.5f;
        for (int y = 0; y < sz; y++) {
            for (int x = 0; x < sz; x++) {
                float dx = (x - c) / c, dy = (y - c) / c;
                float d = sqrtf(dx * dx + dy * dy);
                float a = d < 1.0f ? powf(1.0f - d, 2.35f) : 0.0f;
                int i = (y * sz + x) * 4;
                buf[i+0] = 255; buf[i+1] = 255; buf[i+2] = 255;
                buf[i+3] = (uint8_t)(a * 255.0f);
            }
        }
        g_tex_glow = S.CreateTexture(g_ren, DL_SDL_PIXEL_ABGR8888, DL_SDL_TEX_STATIC, sz, sz);
        S.UpdateTexture(g_tex_glow, NULL, buf, sz * 4);
        S.SetTextureBlendMode(g_tex_glow, DL_SDL_BLEND_BLEND);
        free(buf);
    }

    /* 64x64 4-quadrant rounded corner fill & border arc atlas (32px per quadrant: TL, TR, BL, BR) */
    {
        int q = 32, sz = 64;
        uint8_t *fill = (uint8_t *)malloc((size_t)(sz * sz * 4));
        uint8_t *ring = (uint8_t *)malloc((size_t)(sz * sz * 4));
        float R = (float)q;
        for (int qy = 0; qy < 2; qy++) {
            for (int qx = 0; qx < 2; qx++) {
                for (int y = 0; y < q; y++) {
                    for (int x = 0; x < q; x++) {
                        float lx = qx == 0 ? (R - 0.5f - x) : (x + 0.5f);
                        float ly = qy == 0 ? (R - 0.5f - y) : (y + 0.5f);
                        float d = sqrtf(lx * lx + ly * ly);
                        float af = (R - 0.5f) - d;
                        if (af < 0.0f) af = 0.0f;
                        if (af > 1.0f) af = 1.0f;
                        float ar = 1.0f - fabsf(d - (R - 1.2f));
                        if (ar < 0.0f) ar = 0.0f;
                        if (ar > 1.0f) ar = 1.0f;
                        int py = qy * q + y, px = qx * q + x;
                        int i = (py * sz + px) * 4;
                        fill[i+0] = 255; fill[i+1] = 255; fill[i+2] = 255; fill[i+3] = (uint8_t)(af * 255.0f);
                        ring[i+0] = 255; ring[i+1] = 255; ring[i+2] = 255; ring[i+3] = (uint8_t)(ar * 255.0f);
                    }
                }
            }
        }
        g_tex_corner = S.CreateTexture(g_ren, DL_SDL_PIXEL_ABGR8888, DL_SDL_TEX_STATIC, sz, sz);
        S.UpdateTexture(g_tex_corner, NULL, fill, sz * 4);
        S.SetTextureBlendMode(g_tex_corner, DL_SDL_BLEND_BLEND);

        g_tex_corner_ring = S.CreateTexture(g_ren, DL_SDL_PIXEL_ABGR8888, DL_SDL_TEX_STATIC, sz, sz);
        S.UpdateTexture(g_tex_corner_ring, NULL, ring, sz * 4);
        S.SetTextureBlendMode(g_tex_corner_ring, DL_SDL_BLEND_BLEND);
        free(fill);
        free(ring);
    }

    /* 64x64 filled AA circle */
    {
        int sz = 64;
        uint8_t *buf = (uint8_t *)malloc((size_t)(sz * sz * 4));
        float c = (sz - 1) * 0.5f;
        float R = c - 1.0f;
        for (int y = 0; y < sz; y++) {
            for (int x = 0; x < sz; x++) {
                float dx = x - c, dy = y - c;
                float d = sqrtf(dx * dx + dy * dy);
                float a = R - d;
                if (a < 0.0f) a = 0.0f;
                if (a > 1.0f) a = 1.0f;
                int i = (y * sz + x) * 4;
                buf[i+0] = 255; buf[i+1] = 255; buf[i+2] = 255; buf[i+3] = (uint8_t)(a * 255.0f);
            }
        }
        g_tex_disk = S.CreateTexture(g_ren, DL_SDL_PIXEL_ABGR8888, DL_SDL_TEX_STATIC, sz, sz);
        S.UpdateTexture(g_tex_disk, NULL, buf, sz * 4);
        S.SetTextureBlendMode(g_tex_disk, DL_SDL_BLEND_BLEND);
        free(buf);
    }
}

/* ---------- Image Cache (LRU, max 44 decoded textures) ---------- */
typedef struct {
    char         path[256];
    SDL_Texture *tex;
    int          w, h;
    uint32_t     last_used;
} TexCacheEntry;

static TexCacheEntry g_tex_cache[TEX_CACHE_CAP];
static uint32_t      g_tex_clock = 1;

static void clear_image_cache(void) {
    for (int i = 0; i < TEX_CACHE_CAP; i++) {
        if (g_tex_cache[i].tex && S.DestroyTexture) {
            S.DestroyTexture(g_tex_cache[i].tex);
        }
        memset(&g_tex_cache[i], 0, sizeof(g_tex_cache[i]));
    }
}

void ui_invalidate_image_tex(const char *path) {
    if (!path || !path[0]) return;
    for (int i = 0; i < TEX_CACHE_CAP; i++) {
        if (g_tex_cache[i].path[0] && strcmp(g_tex_cache[i].path, path) == 0) {
            if (g_tex_cache[i].tex && S.DestroyTexture) S.DestroyTexture(g_tex_cache[i].tex);
            memset(&g_tex_cache[i], 0, sizeof(g_tex_cache[i]));
        }
    }
}

SDL_Texture *ui_get_image_tex(const char *path, int *out_w, int *out_h) {
    if (!g_ren || !path || !path[0]) return NULL;
    g_tex_clock++;
    int empty_idx = -1, oldest_idx = 0;
    uint32_t oldest_t = 0xFFFFFFFFu;
    for (int i = 0; i < TEX_CACHE_CAP; i++) {
        if (g_tex_cache[i].path[0] && strcmp(g_tex_cache[i].path, path) == 0) {
            g_tex_cache[i].last_used = g_tex_clock;
            if (out_w) *out_w = g_tex_cache[i].w;
            if (out_h) *out_h = g_tex_cache[i].h;
            return g_tex_cache[i].tex;
        }
        if (!g_tex_cache[i].path[0] && empty_idx < 0) empty_idx = i;
        if (g_tex_cache[i].last_used < oldest_t) {
            oldest_t = g_tex_cache[i].last_used;
            oldest_idx = i;
        }
    }

    int slot = empty_idx >= 0 ? empty_idx : oldest_idx;
    if (g_tex_cache[slot].tex) S.DestroyTexture(g_tex_cache[slot].tex);
    memset(&g_tex_cache[slot], 0, sizeof(g_tex_cache[slot]));
    snprintf(g_tex_cache[slot].path, sizeof(g_tex_cache[slot].path), "%s", path);
    g_tex_cache[slot].last_used = g_tex_clock;

    int iw = 0, ih = 0, ch = 0;
    uint8_t *px = stbi_load(path, &iw, &ih, &ch, 4);
    if (!px || iw <= 0 || ih <= 0) {
        if (px) stbi_image_free(px);
        return NULL;
    }

    /* Downsample very large boxart (> 560px) to save RK3326 RAM & upload bandwidth */
    while (iw > 560 || ih > 560) {
        int nw = iw / 2, nh = ih / 2;
        if (nw < 32 || nh < 32) break;
        uint8_t *small = (uint8_t *)malloc((size_t)(nw * nh * 4));
        if (!small) break;
        for (int y = 0; y < nh; y++) {
            for (int x = 0; x < nw; x++) {
                int i0 = ((y * 2) * iw + (x * 2)) * 4;
                int i1 = ((y * 2) * iw + (x * 2 + 1)) * 4;
                int i2 = ((y * 2 + 1) * iw + (x * 2)) * 4;
                int i3 = ((y * 2 + 1) * iw + (x * 2 + 1)) * 4;
                int di = (y * nw + x) * 4;
                for (int c = 0; c < 4; c++) {
                    small[di + c] = (uint8_t)(((int)px[i0+c] + px[i1+c] + px[i2+c] + px[i3+c]) >> 2);
                }
            }
        }
        stbi_image_free(px);
        px = small;
        iw = nw;
        ih = nh;
    }

    SDL_Texture *tex = S.CreateTexture(g_ren, DL_SDL_PIXEL_ABGR8888, DL_SDL_TEX_STATIC, iw, ih);
    if (tex) {
        S.UpdateTexture(tex, NULL, px, iw * 4);
        S.SetTextureBlendMode(tex, DL_SDL_BLEND_BLEND);
    }
    free(px); /* Works for both stbi_load malloc & our downsample malloc */

    g_tex_cache[slot].tex = tex;
    g_tex_cache[slot].w = iw;
    g_tex_cache[slot].h = ih;
    if (out_w) *out_w = iw;
    if (out_h) *out_h = ih;
    return tex;
}

/* ---------- Init / Shutdown / DRM Handoff ---------- */
static bool load_sdl_syms(void) {
#ifdef _WIN32
    return false;
#else
    if (S.lib) return true;
    const char *cands[] = {
        "/usr/lib/aarch64-linux-gnu/libSDL2-2.0.so.0",
        "libSDL2-2.0.so.0",
        NULL
    };
    for (int i = 0; cands[i]; i++) {
        S.lib = dlopen(cands[i], RTLD_LAZY | RTLD_LOCAL);
        if (S.lib) break;
    }
    if (!S.lib) {
        fprintf(stderr, "[dliiiv-os] dlopen SDL2 failed: %s\n", dlerror());
        return false;
    }
#define RESOLVE(name) do { \
    *(void **)(&S.name) = dlsym(S.lib, "SDL_" #name); \
    if (!S.name) { fprintf(stderr, "[dliiiv-os] missing SDL_%s\n", #name); return false; } \
} while (0)
    RESOLVE(Init); RESOLVE(Quit); RESOLVE(InitSubSystem); RESOLVE(QuitSubSystem);
    RESOLVE(SetHint); RESOLVE(CreateWindow); RESOLVE(DestroyWindow);
    RESOLVE(CreateRenderer); RESOLVE(DestroyRenderer);
    RESOLVE(SetRenderDrawColor); RESOLVE(SetRenderDrawBlendMode);
    RESOLVE(RenderClear); RESOLVE(RenderPresent);
    RESOLVE(RenderFillRect); RESOLVE(RenderDrawRect); RESOLVE(RenderDrawLine);
    RESOLVE(RenderSetClipRect); RESOLVE(CreateTexture); RESOLVE(DestroyTexture);
    RESOLVE(UpdateTexture); RESOLVE(SetTextureBlendMode);
    RESOLVE(SetTextureAlphaMod); RESOLVE(SetTextureColorMod);
    RESOLVE(RenderCopy); RESOLVE(PollEvent); RESOLVE(GetTicks); RESOLVE(Delay);
    RESOLVE(ShowCursor); RESOLVE(NumJoysticks); RESOLVE(JoystickOpen);
    RESOLVE(JoystickClose); RESOLVE(JoystickGetAxis); RESOLVE(JoystickGetHat);
    RESOLVE(JoystickGetButton); RESOLVE(JoystickEventState);
    S.JoystickRumble = (int (*)(void *, uint16_t, uint16_t, uint32_t))dlsym(S.lib, "SDL_JoystickRumble");
    RESOLVE(OpenAudioDevice); RESOLVE(CloseAudioDevice); RESOLVE(QueueAudio);
    RESOLVE(GetQueuedAudioSize); RESOLVE(ClearQueuedAudio); RESOLVE(PauseAudioDevice);
    RESOLVE(GetError);
#undef RESOLVE
    return true;
#endif
}

bool ui_resume_video(void) {
    if (!load_sdl_syms()) return false;
    S.SetHint("SDL_VIDEO_KMSDRM_REQUIRE_DRM_MASTER", "1");
    S.SetHint("SDL_RENDER_SCALE_QUALITY", "1");

    if (S.Init(DL_SDL_INIT_VIDEO | DL_SDL_INIT_AUDIO | DL_SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "[dliiiv-os] SDL_Init failed: %s\n", S.GetError());
        return false;
    }

    g_win = S.CreateWindow("DLIIIV OS", 0x1FFF0000, 0x1FFF0000, SCREEN_W, SCREEN_H,
                           DL_SDL_WINDOW_FULL | DL_SDL_WINDOW_SHOWN);
    if (!g_win) {
        fprintf(stderr, "[dliiiv-os] SDL_CreateWindow failed: %s\n", S.GetError());
        S.Quit();
        return false;
    }

    g_ren = S.CreateRenderer(g_win, -1, DL_SDL_RENDER_ACCEL | DL_SDL_RENDER_VSYNC);
    if (!g_ren) {
        g_ren = S.CreateRenderer(g_win, -1, DL_SDL_RENDER_ACCEL);
    }
    if (!g_ren) {
        fprintf(stderr, "[dliiiv-os] SDL_CreateRenderer failed: %s\n", S.GetError());
        S.DestroyWindow(g_win); g_win = NULL;
        S.Quit();
        return false;
    }

    S.SetRenderDrawBlendMode(g_ren, DL_SDL_BLEND_BLEND);
    S.ShowCursor(0);
    S.JoystickEventState(1);
    if (S.NumJoysticks() > 0) g_joy = S.JoystickOpen(0);

    init_helper_textures();
    init_fonts();
    return true;
}

bool ui_init(void) {
    return ui_resume_video();
}

void ui_suspend_video(void) {
    ui_audio_close();
    clear_image_cache();
    destroy_fonts();
    if (g_tex_glow)        { S.DestroyTexture(g_tex_glow); g_tex_glow = NULL; }
    if (g_tex_corner)      { S.DestroyTexture(g_tex_corner); g_tex_corner = NULL; }
    if (g_tex_corner_ring) { S.DestroyTexture(g_tex_corner_ring); g_tex_corner_ring = NULL; }
    if (g_tex_disk)        { S.DestroyTexture(g_tex_disk); g_tex_disk = NULL; }
    if (g_joy && S.JoystickClose) { S.JoystickClose(g_joy); g_joy = NULL; }
    if (g_ren) { S.DestroyRenderer(g_ren); g_ren = NULL; }
    if (g_win) { S.DestroyWindow(g_win); g_win = NULL; }
    if (S.Quit) S.Quit();
#ifndef _WIN32
    int tty = open("/dev/tty1", O_WRONLY);
    if (tty >= 0) {
        if (write(tty, "\033c", 2) < 0) {}
        close(tty);
    }
#endif
}

void ui_shutdown(void) {
    ui_suspend_video();
}

void ui_set_glow_level(int level) {
    if (level < 0) level = 0;
    if (level > 2) level = 2;
    g_glow_level = level;
}

void ui_draw_busy_overlay(const char *title, const char *subtitle) {
    if (!g_ren) return;
    ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){4, 6, 12, 175});
    ui_fill_glass(262, 294, 500, 160, 20, (Color){18, 24, 38, 244}, (Color){0, 229, 255, 190});
    int tw = ui_text_width(FONT_TITLE, title ? title : "WORKING...");
    ui_draw_text(FONT_TITLE, 512 - tw / 2, 336, (Color){244, 247, 252, 255}, title ? title : "WORKING...");
    if (subtitle && subtitle[0]) {
        int sw = ui_text_width(FONT_BODY, subtitle);
        ui_draw_text(FONT_BODY, 512 - sw / 2, 384, (Color){154, 168, 194, 255}, subtitle);
    }
    S.RenderPresent(g_ren);
}

/* ---------- High-Level Drawing Primitives ---------- */
void ui_begin_frame(uint8_t bg_r, uint8_t bg_g, uint8_t bg_b,
                    uint8_t h1_r, uint8_t h1_g, uint8_t h1_b,
                    uint8_t h2_r, uint8_t h2_g, uint8_t h2_b) {
    (void)bg_r; (void)bg_g; (void)bg_b;
    S.SetRenderDrawColor(g_ren, 8, 10, 17, 255);
    S.RenderClear(g_ren);

    /* Subtle obsidian depth gradient bands */
    for (int band = 0; band < 12; band++) {
        int y = (SCREEN_H * band) / 12;
        int h = (SCREEN_H / 12) + 2;
        uint8_t rr = (uint8_t)(8 + (band < 6 ? band : 11 - band) * 1);
        uint8_t gg = (uint8_t)(10 + (band < 6 ? band : 11 - band) * 1);
        uint8_t bb = (uint8_t)(16 + (band < 6 ? band : 11 - band) * 2);
        S.SetRenderDrawColor(g_ren, rr, gg, bb, 255);
        SDL_Rect rc = {0, y, SCREEN_W, h};
        S.RenderFillRect(g_ren, &rc);
    }

    /* Ambient Left + Right RGB corner halos (intensity scales with user setting) */
    uint8_t ha1 = g_glow_level == 0 ? 18 : (g_glow_level == 2 ? 64 : 38);
    uint8_t ha2 = g_glow_level == 0 ? 16 : (g_glow_level == 2 ? 56 : 34);
    ui_draw_glow(130, 140, 420, (Color){h1_r, h1_g, h1_b, ha1});
    ui_draw_glow(SCREEN_W - 140, SCREEN_H - 120, 450, (Color){h2_r, h2_g, h2_b, ha2});
    ui_draw_glow(SCREEN_W / 2, 60, 360, (Color){40, 95, 190, 20});
}

void ui_end_frame(void) {
    S.RenderPresent(g_ren);
}

void ui_fill_rect(int x, int y, int w, int h, Color c) {
    if (w <= 0 || h <= 0 || c.a == 0) return;
    S.SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
    SDL_Rect rc = {x, y, w, h};
    S.RenderFillRect(g_ren, &rc);
}

void ui_draw_line(int x1, int y1, int x2, int y2, Color c) {
    if (c.a == 0 || !g_ren) return;
    S.SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
    S.RenderDrawLine(g_ren, x1, y1, x2, y2);
}

/* Draw quadrant flipped via RenderCopyEx? Wait - we didn't bind RenderCopyEx!
   Let's bake all 4 32x32 corners in one texture or generate 4 small corner sprites?
   Even simpler: let's handle corner quadrant cleanly by scanning tiny edge strips OR adding RenderCopyEx!
   Adding RenderCopyEx takes 2 lines! Better yet, let's build corner quads by simple horizontal spans when r<=24!
   Wait: drawing an antialiased/smooth rounded rect with 8-12 horizontal fill rects + middle fill rect is super crisp,
   ZERO texture orientation dependency, and works everywhere! Let's write crisp scanline rounded rect! */
void ui_draw_splash(const char *subtitle) {
    if (!g_ren) return;
    ui_begin_frame(8, 10, 17, 0, 229, 255, 168, 64, 255);
    ui_draw_glow(SCREEN_W / 2, SCREEN_H / 2 - 20, 220, (Color){0, 212, 255, 68});
    const char *brand = "DLIIIV OS";
    int bw = ui_text_width(FONT_HERO, brand);
    ui_draw_text(FONT_HERO, (SCREEN_W - bw) / 2, SCREEN_H / 2 - 48, (Color){244, 247, 252, 255}, brand);
    if (subtitle && subtitle[0]) {
        int sw = ui_text_width(FONT_BODY, subtitle);
        ui_draw_text(FONT_BODY, (SCREEN_W - sw) / 2, SCREEN_H / 2 + 8, (Color){154, 168, 194, 255}, subtitle);
    }
    ui_end_frame();
}

void ui_fill_rrect(int x, int y, int w, int h, int r, Color c) {
    if (w <= 0 || h <= 0 || c.a == 0) return;
    if (r <= 1) { ui_fill_rect(x, y, w, h, c); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    S.SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
    SDL_Rect center = {x, y + r, w, h - 2 * r};
    SDL_Rect topbar = {x + r, y, w - 2 * r, r};
    SDL_Rect botbar = {x + r, y + h - r, w - 2 * r, r};
    if (center.h > 0) S.RenderFillRect(g_ren, &center);
    if (topbar.w > 0) S.RenderFillRect(g_ren, &topbar);
    if (botbar.w > 0) S.RenderFillRect(g_ren, &botbar);

    if (g_tex_corner) {
        S.SetTextureColorMod(g_tex_corner, c.r, c.g, c.b);
        S.SetTextureAlphaMod(g_tex_corner, c.a);
        SDL_Rect s_tl = {0, 0, 32, 32}, s_tr = {32, 0, 32, 32}, s_bl = {0, 32, 32, 32}, s_br = {32, 32, 32, 32};
        SDL_Rect d_tl = {x, y, r, r};
        SDL_Rect d_tr = {x + w - r, y, r, r};
        SDL_Rect d_bl = {x, y + h - r, r, r};
        SDL_Rect d_br = {x + w - r, y + h - r, r, r};
        S.RenderCopy(g_ren, g_tex_corner, &s_tl, &d_tl);
        S.RenderCopy(g_ren, g_tex_corner, &s_tr, &d_tr);
        S.RenderCopy(g_ren, g_tex_corner, &s_bl, &d_bl);
        S.RenderCopy(g_ren, g_tex_corner, &s_br, &d_br);
    }
}

void ui_draw_rrect_border(int x, int y, int w, int h, int r, Color c) {
    if (w <= 2 || h <= 2 || c.a == 0) return;
    if (r <= 1) {
        S.SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
        SDL_Rect rc = {x, y, w, h};
        S.RenderDrawRect(g_ren, &rc);
        return;
    }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    S.SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);

    SDL_Rect t = {x + r, y, w - 2 * r, 1};
    SDL_Rect b = {x + r, y + h - 1, w - 2 * r, 1};
    SDL_Rect l = {x, y + r, 1, h - 2 * r};
    SDL_Rect rr = {x + w - 1, y + r, 1, h - 2 * r};
    if (t.w > 0) { S.RenderFillRect(g_ren, &t); S.RenderFillRect(g_ren, &b); }
    if (l.h > 0) { S.RenderFillRect(g_ren, &l); S.RenderFillRect(g_ren, &rr); }

    if (g_tex_corner_ring) {
        S.SetTextureColorMod(g_tex_corner_ring, c.r, c.g, c.b);
        S.SetTextureAlphaMod(g_tex_corner_ring, c.a);
        SDL_Rect s_tl = {0, 0, 32, 32}, s_tr = {32, 0, 32, 32}, s_bl = {0, 32, 32, 32}, s_br = {32, 32, 32, 32};
        SDL_Rect d_tl = {x, y, r, r};
        SDL_Rect d_tr = {x + w - r, y, r, r};
        SDL_Rect d_bl = {x, y + h - r, r, r};
        SDL_Rect d_br = {x + w - r, y + h - r, r, r};
        S.RenderCopy(g_ren, g_tex_corner_ring, &s_tl, &d_tl);
        S.RenderCopy(g_ren, g_tex_corner_ring, &s_tr, &d_tr);
        S.RenderCopy(g_ren, g_tex_corner_ring, &s_bl, &d_bl);
        S.RenderCopy(g_ren, g_tex_corner_ring, &s_br, &d_br);
    }
}

void ui_fill_glass(int x, int y, int w, int h, int r, Color bg, Color rim) {
    ui_fill_rrect(x, y, w, h, r, bg);
    /* Top soft inner sheen highlight */
    if (w > r * 2 + 8) {
        ui_fill_rect(x + r, y + 1, w - 2 * r, 1, (Color){255, 255, 255, (uint8_t)(rim.a > 24 ? rim.a / 2 : 14)});
    }
    ui_draw_rrect_border(x, y, w, h, r, rim);
}

void ui_draw_glow(int cx, int cy, int radius, Color c) {
    if (!g_tex_glow || radius <= 0 || c.a == 0) return;
    S.SetTextureColorMod(g_tex_glow, c.r, c.g, c.b);
    S.SetTextureAlphaMod(g_tex_glow, c.a);
    SDL_Rect dst = {cx - radius, cy - radius, radius * 2, radius * 2};
    S.RenderCopy(g_ren, g_tex_glow, NULL, &dst);
}

void ui_draw_circle(int cx, int cy, int radius, Color c) {
    if (!g_tex_disk || radius <= 0 || c.a == 0) return;
    S.SetTextureColorMod(g_tex_disk, c.r, c.g, c.b);
    S.SetTextureAlphaMod(g_tex_disk, c.a);
    SDL_Rect dst = {cx - radius, cy - radius, radius * 2, radius * 2};
    S.RenderCopy(g_ren, g_tex_disk, NULL, &dst);
}

void ui_set_clip(int x, int y, int w, int h) {
    SDL_Rect rc = {x, y, w, h};
    S.RenderSetClipRect(g_ren, &rc);
}

void ui_clear_clip(void) {
    S.RenderSetClipRect(g_ren, NULL);
}

/* ---------- Text Rendering ---------- */
int ui_text_width(FontId fid, const char *utf8) {
    if (!utf8 || !utf8[0] || fid < 0 || fid >= FONT_COUNT) return 0;
    FontFace *ff = &g_fonts[fid];
    if (!ff->tex) return (int)strlen(utf8) * 8;
    float w = 0.0f;
    const char *p = utf8;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        if (cp == '\n' || cp == '\r') continue;
        int idx = find_glyph_index(cp);
        w += ff->glyphs[idx].xadvance;
    }
    return (int)ceilf(w);
}

void ui_draw_text(FontId fid, int x, int y, Color c, const char *utf8) {
    if (!utf8 || !utf8[0] || !g_ren || fid < 0 || fid >= FONT_COUNT || c.a == 0) return;
    FontFace *ff = &g_fonts[fid];
    if (!ff->tex) return;

    S.SetTextureColorMod(ff->tex, c.r, c.g, c.b);
    S.SetTextureAlphaMod(ff->tex, c.a);

    float fx = (float)x;
    float fy = (float)y + ff->ascent;
    const char *p = utf8;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        if (cp == '\n' || cp == '\r') continue;
        int idx = find_glyph_index(cp);
        const BakedGlyph *g = &ff->glyphs[idx];
        int sw = (int)(g->x1 - g->x0);
        int sh = (int)(g->y1 - g->y0);
        if (sw > 0 && sh > 0) {
            SDL_Rect src = {(int)g->x0, (int)g->y0, sw, sh};
            SDL_Rect dst = {
                (int)floorf(fx + g->xoff + 0.5f),
                (int)floorf(fy + g->yoff + 0.5f),
                (int)ceilf(g->xoff2 - g->xoff),
                (int)ceilf(g->yoff2 - g->yoff)
            };
            S.RenderCopy(g_ren, ff->tex, &src, &dst);
        }
        fx += g->xadvance;
    }
}

void ui_draw_text_clip(FontId fid, int x, int y, int max_w, Color c, const char *utf8) {
    if (!utf8 || !utf8[0] || max_w <= 12) return;
    if (ui_text_width(fid, utf8) <= max_w) {
        ui_draw_text(fid, x, y, c, utf8);
        return;
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", utf8);
    size_t len = strlen(buf);
    while (len > 3) {
        /* Step back whole UTF-8 char */
        len--;
        while (len > 0 && ((uint8_t)buf[len] & 0xC0) == 0x80) len--;
        char test[260];
        memcpy(test, buf, len);
        memcpy(test + len, "...", 4);
        if (ui_text_width(fid, test) <= max_w) {
            ui_draw_text(fid, x, y, c, test);
            return;
        }
    }
    ui_draw_text(fid, x, y, c, "...");
}

int ui_draw_text_wrap(FontId fid, int x, int y, int max_w, int max_lines, int line_h, Color c, const char *utf8) {
    if (!utf8 || !utf8[0] || max_w <= 20 || max_lines <= 0) return 0;
    int lines = 0;
    const char *cur = utf8;
    while (*cur && lines < max_lines) {
        while (*cur == ' ' || *cur == '\n' || *cur == '\r') cur++;
        if (!*cur) break;

        char line[320] = {0};
        int last_space = -1;
        int pos = 0;
        const char *scan = cur;
        while (*scan && pos < (int)sizeof(line) - 8) {
            const char *prev = scan;
            uint32_t cp = utf8_next(&scan);
            if (cp == '\n') break;
            if (cp == '\r') continue;
            int bytes = (int)(scan - prev);
            memcpy(line + pos, prev, (size_t)bytes);
            line[pos + bytes] = '\0';
            if (cp == ' ') last_space = pos;
            if (ui_text_width(fid, line) > max_w) {
                if (last_space > 0) {
                    line[last_space] = '\0';
                    cur = cur + last_space + 1;
                } else {
                    line[pos] = '\0';
                    cur = prev;
                }
                break;
            }
            pos += bytes;
            if (!*scan) { cur = scan; break; }
        }
        if (*scan && line[0] && ui_text_width(fid, line) <= max_w && cur == scan) {}
        if (lines == max_lines - 1 && *cur) {
            ui_draw_text_clip(fid, x, y + lines * line_h, max_w, c, line);
        } else {
            ui_draw_text(fid, x, y + lines * line_h, c, line);
        }
        lines++;
        if (!*scan && cur == scan) break;
    }
    return lines;
}

/* ---------- Cover / Poster Image Helpers ---------- */
void ui_draw_image_cover(SDL_Texture *tex, int tw, int th, int x, int y, int w, int h, int radius, uint8_t alpha) {
    if (!tex || tw <= 0 || th <= 0 || w <= 0 || h <= 0) return;
    float s_x = (float)w / (float)tw;
    float s_y = (float)h / (float)th;
    float scale = (s_x > s_y) ? s_x : s_y;
    int src_w = (int)floorf((float)w / scale);
    int src_h = (int)floorf((float)h / scale);
    if (src_w > tw) src_w = tw;
    if (src_h > th) src_h = th;
    SDL_Rect src = {(tw - src_w) / 2, (th - src_h) / 2, src_w, src_h};
    SDL_Rect dst = {x, y, w, h};
    S.SetTextureAlphaMod(tex, alpha);
    S.SetTextureColorMod(tex, 255, 255, 255);
    S.RenderCopy(g_ren, tex, &src, &dst);
    S.SetTextureAlphaMod(tex, 255);
    (void)radius;
}

void ui_draw_image_contain(SDL_Texture *tex, int tw, int th, int x, int y, int w, int h, uint8_t alpha) {
    if (!tex || tw <= 0 || th <= 0 || w <= 0 || h <= 0) return;
    float s_x = (float)w / (float)tw;
    float s_y = (float)h / (float)th;
    float scale = (s_x < s_y) ? s_x : s_y;
    int dw = (int)floorf(tw * scale);
    int dh = (int)floorf(th * scale);
    SDL_Rect dst = {x + (w - dw) / 2, y + (h - dh) / 2, dw, dh};
    S.SetTextureAlphaMod(tex, alpha);
    S.SetTextureColorMod(tex, 255, 255, 255);
    S.RenderCopy(g_ren, tex, NULL, &dst);
    S.SetTextureAlphaMod(tex, 255);
}

/* ---------- Timing, Input Polling & Audio Streaming ---------- */
uint32_t ui_ticks(void) {
    return S.GetTicks ? S.GetTicks() : 0;
}

void ui_sleep_ms(uint32_t ms) {
    if (S.Delay) S.Delay(ms);
}

static int  g_deadzone_pct   = 20;
static int  g_stick_sens_pct = 100;
static int  g_repeat_spd     = 1; /* 0=Fast, 1=Normal, 2=Relaxed */
static int  g_phys_for_act[REMAP_BTN_COUNT] = {1, 0, 2, 3, 4, 5, 6, 7, 12, 13, 14, 15};
static bool g_btn_capturing  = false;
static int  g_captured_btn   = -1;

void ui_set_input_tuning(int deadzone_pct, int sens_pct, int repeat_spd, const int phys_for_act[REMAP_BTN_COUNT]) {
    if (deadzone_pct < 5) deadzone_pct = 5;
    if (deadzone_pct > 45) deadzone_pct = 45;
    if (sens_pct < 50) sens_pct = 50;
    if (sens_pct > 200) sens_pct = 200;
    if (repeat_spd < 0) repeat_spd = 0;
    if (repeat_spd > 2) repeat_spd = 2;
    g_deadzone_pct = deadzone_pct;
    g_stick_sens_pct = sens_pct;
    g_repeat_spd = repeat_spd;
    if (phys_for_act) {
        for (int i = 0; i < REMAP_BTN_COUNT; i++) g_phys_for_act[i] = phys_for_act[i];
    }
}

void ui_start_btn_capture(void) {
    g_btn_capturing = true;
    g_captured_btn = -1;
}

int ui_poll_captured_btn(void) {
    int r = g_captured_btn;
    if (r >= 0) {
        g_captured_btn = -1;
        g_btn_capturing = false;
    }
    return r;
}

void ui_cancel_btn_capture(void) {
    g_btn_capturing = false;
    g_captured_btn = -1;
}

void ui_rumble_pulse(int intensity_pct, int duration_ms) {
    if (intensity_pct <= 0 || duration_ms <= 0) return;
    if (intensity_pct > 100) intensity_pct = 100;
    if (g_joy && S.JoystickRumble) {
        uint16_t amp = (uint16_t)((intensity_pct * 65535) / 100);
        S.JoystickRumble(g_joy, amp, amp, (uint32_t)duration_ms);
    }
}

static InputAction map_joy_button(uint8_t b) {
    static const InputAction act_slots[REMAP_BTN_COUNT] = {
        ACT_A, ACT_B, ACT_X, ACT_Y, ACT_L1, ACT_R1, ACT_L2, ACT_R2,
        ACT_SELECT, ACT_START, ACT_L3, ACT_R3
    };
    for (int i = 0; i < REMAP_BTN_COUNT; i++) {
        if (g_phys_for_act[i] == (int)b) return act_slots[i];
    }
    switch (b) {
        case 8:  return ACT_UP;
        case 9:  return ACT_DOWN;
        case 10: return ACT_LEFT;
        case 11: return ACT_RIGHT;
        case 16: return ACT_FN;
        default: return ACT_NONE;
    }
}

static InputAction map_scancode(uint32_t sc) {
    switch (sc) {
        case SC_UP:     case SC_W: return ACT_UP;
        case SC_DOWN:   case SC_S: return ACT_DOWN;
        case SC_LEFT:   case SC_A: return ACT_LEFT;
        case SC_RIGHT:  case SC_D: return ACT_RIGHT;
        case SC_RETURN: case SC_Z: return ACT_A;
        case SC_ESC:    case SC_BSPACE: case SC_X: return ACT_B;
        case SC_C:      return ACT_X;
        case SC_Q:      return ACT_L1;
        case SC_E:      return ACT_R1;
        case SC_SPACE:  return ACT_START;
        case SC_TAB:    return ACT_SELECT;
        default:        return ACT_NONE;
    }
}

void ui_poll_inputs(bool held[24], bool pressed[24], float *lx, float *ly, float *rx, float *ry, bool *quit_req) {
    memset(pressed, 0, sizeof(bool) * 24);
    static bool s_prev[24] = {0};
    static uint32_t s_repeat_at[4] = {0};

    SDL_Event_raw ev;
    while (S.PollEvent && S.PollEvent(&ev)) {
        if (ev.type == DL_EVT_QUIT) {
            if (quit_req) *quit_req = true;
        } else if (ev.type == DL_EVT_JOYDEVADDED && !g_joy) {
            g_joy = S.JoystickOpen(ev.jbutton.which);
        } else if (ev.type == DL_EVT_JOYBUTTONDOWN || ev.type == DL_EVT_JOYBUTTONUP) {
            if (g_btn_capturing && ev.type == DL_EVT_JOYBUTTONDOWN) {
                uint8_t raw = ev.jbutton.button;
                if (raw != 8 && raw != 9 && raw != 10 && raw != 11 && raw != 16) {
                    g_captured_btn = (int)raw;
                    continue;
                }
            }
            InputAction act = map_joy_button(ev.jbutton.button);
            if (act != ACT_NONE) {
                bool down = (ev.type == DL_EVT_JOYBUTTONDOWN);
                if (down && !held[act]) pressed[act] = true;
                held[act] = down;
            }
        } else if (ev.type == DL_EVT_JOYHATMOTION) {
            uint8_t h = ev.jhat.value;
            bool u = (h & 1) != 0, r = (h & 2) != 0, d = (h & 4) != 0, l = (h & 8) != 0;
            if (u && !held[ACT_UP])    pressed[ACT_UP] = true;
            if (d && !held[ACT_DOWN])  pressed[ACT_DOWN] = true;
            if (l && !held[ACT_LEFT])  pressed[ACT_LEFT] = true;
            if (r && !held[ACT_RIGHT]) pressed[ACT_RIGHT] = true;
            held[ACT_UP] = u; held[ACT_DOWN] = d; held[ACT_LEFT] = l; held[ACT_RIGHT] = r;
        } else if (ev.type == DL_EVT_KEYDOWN || ev.type == DL_EVT_KEYUP) {
            if (ev.type == DL_EVT_KEYDOWN && ev.key.repeat) continue;
            InputAction act = map_scancode(ev.key.keysym.scancode);
            if (act != ACT_NONE) {
                bool down = (ev.type == DL_EVT_KEYDOWN);
                if (down && !held[act]) pressed[act] = true;
                held[act] = down;
            }
        }
    }

    float flx = 0, fly = 0, frx = 0, fry = 0;
    if (g_joy && S.JoystickGetAxis) {
        flx = S.JoystickGetAxis(g_joy, 0) / 32767.0f;
        fly = S.JoystickGetAxis(g_joy, 1) / 32767.0f;
        frx = S.JoystickGetAxis(g_joy, 2) / 32767.0f;
        fry = S.JoystickGetAxis(g_joy, 3) / 32767.0f;
    }
    float dz = g_deadzone_pct / 100.0f;
    float sens = g_stick_sens_pct / 100.0f;
    float vals[4] = {flx, fly, frx, fry};
    for (int i = 0; i < 4; i++) {
        float v = vals[i];
        if (fabsf(v) < dz) v = 0.0f;
        else {
            float sign = (v < 0.0f) ? -1.0f : 1.0f;
            float norm = (fabsf(v) - dz) / (1.0f - dz);
            v = sign * norm * sens;
            if (v > 1.0f) v = 1.0f;
            if (v < -1.0f) v = -1.0f;
        }
        vals[i] = v;
    }
    *lx = vals[0]; *ly = vals[1]; *rx = vals[2]; *ry = vals[3];

    /* Analog Left Stick + D-pad auto-repeat (respects Button Repeat Speed setting) */
    uint32_t now = ui_ticks();
    uint32_t rep_init = (g_repeat_spd == 0) ? 190u : (g_repeat_spd == 2 ? 430u : 300u);
    uint32_t rep_step = (g_repeat_spd == 0) ?  55u : (g_repeat_spd == 2 ? 140u :  90u);
    bool dirs[4] = {
        held[ACT_UP]    || vals[1] < -0.52f,
        held[ACT_DOWN]  || vals[1] >  0.52f,
        held[ACT_LEFT]  || vals[0] < -0.52f,
        held[ACT_RIGHT] || vals[0] >  0.52f
    };
    InputAction dacts[4] = {ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT};
    for (int i = 0; i < 4; i++) {
        InputAction a = dacts[i];
        if (dirs[i]) {
            if (!s_prev[a]) {
                pressed[a] = true;
                s_repeat_at[i] = now + rep_init;
            } else if (now >= s_repeat_at[i]) {
                pressed[a] = true;
                s_repeat_at[i] = now + rep_step;
            }
        }
        s_prev[a] = dirs[i];
    }
}

bool ui_audio_open(int freq) {
    if (g_aud_dev != 0) return true;
    if (!S.OpenAudioDevice) return false;
    SDL_AudioSpec_raw want, have;
    memset(&want, 0, sizeof(want));
    want.freq = freq;
    want.format = DL_SDL_AUDIO_S16LSB;
    want.channels = 2;
    want.samples = 2048;
    g_aud_dev = S.OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_aud_dev != 0) S.PauseAudioDevice(g_aud_dev, 0);
    return g_aud_dev != 0;
}

void ui_audio_close(void) {
    if (g_aud_dev != 0 && S.CloseAudioDevice) {
        S.ClearQueuedAudio(g_aud_dev);
        S.CloseAudioDevice(g_aud_dev);
        g_aud_dev = 0;
    }
}

void ui_audio_queue(const void *pcm, uint32_t bytes) {
    if (g_aud_dev != 0 && S.QueueAudio && pcm && bytes > 0) {
        S.QueueAudio(g_aud_dev, pcm, bytes);
    }
}

uint32_t ui_audio_queued_bytes(void) {
    if (g_aud_dev != 0 && S.GetQueuedAudioSize) {
        return S.GetQueuedAudioSize(g_aud_dev);
    }
    return 0;
}

void ui_audio_clear(void) {
    if (g_aud_dev != 0 && S.ClearQueuedAudio) {
        S.ClearQueuedAudio(g_aud_dev);
    }
}

void ui_audio_pause(bool pause_on) {
    if (g_aud_dev != 0 && S.PauseAudioDevice) {
        S.PauseAudioDevice(g_aud_dev, pause_on ? 1 : 0);
    }
}
