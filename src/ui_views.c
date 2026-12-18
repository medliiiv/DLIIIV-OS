#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

/* ---------- Color Palette Tokens (Obsidian Frosted Glass) ---------- */
static const Color C_GLASS_BG    = {16, 21, 34, 214};
static const Color C_GLASS_ALT   = {22, 29, 46, 224};
static const Color C_GLASS_RIM   = {255, 255, 255, 24};
static const Color C_GLASS_HI    = {255, 255, 255, 48};
static const Color C_TEXT_PRI    = {244, 247, 252, 255};
static const Color C_TEXT_SEC    = {154, 168, 194, 255};
static const Color C_TEXT_DIM    = {96, 110, 136, 255};
static const Color C_GOLD        = {255, 204, 72, 255};
static const Color C_GREEN       = {42, 228, 148, 255};
static const Color C_RED         = {255, 86, 102, 255};

static Color rgb_accent(const RgbConfig *rgb, bool left) {
    if (rgb->style == RGB_STYLE_OFF) return (Color){0, 212, 255, 255};
    if (rgb->style == RGB_STYLE_RAINBOW) return (Color){110, 200, 255, 255};
    uint8_t r = left ? rgb->r1 : rgb->r2;
    uint8_t g = left ? rgb->g1 : rgb->g2;
    uint8_t b = left ? rgb->b1 : rgb->b2;
    if (r < 40 && g < 40 && b < 40) return (Color){0, 212, 255, 255};
    return (Color){r, g, b, 255};
}

static float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static float ease_out_cubic(float t) {
    t = clamp01(t);
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

static float ease_out_back(float t) {
    t = clamp01(t);
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

static Color scale_alpha(Color c, float factor) {
    int a = (int)lroundf((float)c.a * clamp01(factor));
    return (Color){c.r, c.g, c.b, (uint8_t)(a < 0 ? 0 : (a > 255 ? 255 : a))};
}

static void time_greeting(char *out, size_t cap) {
    time_t now = time(NULL);
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    int hr = tmv.tm_hour;
    if (hr >= 5 && hr < 12)       snprintf(out, cap, "Good Morning");
    else if (hr >= 12 && hr < 17) snprintf(out, cap, "Good Afternoon");
    else if (hr >= 17 && hr < 22) snprintf(out, cap, "Good Evening");
    else                          snprintf(out, cap, "Late Night Session");
}

static void draw_ambient_motes(double t, Color ac1, Color ac2) {
    static const int mx[14] = {96, 210, 340, 460, 590, 720, 860, 940, 150, 290, 520, 660, 810, 410};
    static const int my[14] = {130, 540, 220, 640, 180, 580, 280, 490, 390, 660, 120, 360, 610, 430};
    for (int i = 0; i < 14; i++) {
        float px = (float)mx[i] + sinf((float)(t * 0.35 + i * 1.1)) * 18.0f;
        float py = (float)my[i] + cosf((float)(t * 0.28 + i * 0.9)) * 14.0f;
        float tw = 0.45f + 0.55f * sinf((float)(t * 1.4 + i * 1.7));
        Color mc = (i & 1) ? ac2 : ac1;
        uint8_t a = (uint8_t)(10 + (int)(tw * 18.0f));
        ui_draw_glow((int)px, (int)py, 16 + (i % 3) * 6, (Color){mc.r, mc.g, mc.b, a});
        ui_draw_circle((int)px, (int)py, 2 + (i % 2), (Color){230, 242, 255, (uint8_t)(22 + (int)(tw * 28.0f))});
    }
}

static void draw_shimmer_box(int x, int y, int w, int h, int r, double t, Color acc) {
    ui_fill_rrect(x, y, w, h, r, (Color){18, 24, 38, 220});
    float ph = (float)fmod(t * 0.9, 1.4) - 0.2f;
    int bw = w / 3;
    if (bw < 28) bw = 28;
    int sx = x + (int)(ph * (float)w) - bw / 2;
    if (sx < x + 4) sx = x + 4;
    if (sx + bw > x + w - 4) bw = (x + w - 4) - sx;
    if (bw > 6) {
        ui_fill_rrect(sx, y + 4, bw, h - 8, r > 4 ? r - 4 : 2, (Color){acc.r, acc.g, acc.b, 26});
    }
    ui_draw_rrect_border(x, y, w, h, r, (Color){255, 255, 255, 22});
}

static void draw_card_art(const char *path, int x, int y, int w, int h, int r,
                          const char *fallback_lbl, double t, Color acc, bool cover_crop) {
    int tw = 0, th = 0;
    SDL_Texture *tex = ui_get_image_tex(path, &tw, &th);
    if (tex) {
        if (cover_crop) ui_draw_image_cover(tex, tw, th, x, y, w, h, r, 255);
        else            ui_draw_image_contain(tex, tw, th, x, y, w, h, 255);
    } else if (ui_image_is_loading(path)) {
        draw_shimmer_box(x, y, w, h, r > 2 ? r : 8, t, acc);
    } else if (fallback_lbl && fallback_lbl[0]) {
        int lw = ui_text_width(FONT_MONO, fallback_lbl);
        if (lw > w - 12) lw = w - 12;
        ui_draw_text_clip(FONT_MONO, x + (w - lw) / 2, y + h / 2 - 7, w - 12, C_TEXT_DIM, fallback_lbl);
    }
}

static Color breath_border(Color c, double t, uint8_t min_a, uint8_t max_a) {
    float wave = 0.5f + 0.5f * sinf((float)(t * 3.4));
    uint8_t a = (uint8_t)(min_a + (int)lroundf((max_a - min_a) * wave));
    return (Color){c.r, c.g, c.b, a};
}

static void draw_gliding_bar(int x, float *cur_y, int target_y, int w, int h, int r, Color ac1, bool focused, bool init_snap) {
    float ty = (float)target_y;
    if (init_snap || fabsf(ty - *cur_y) > 420.0f) *cur_y = ty;
    else *cur_y += (ty - *cur_y) * 0.30f;
    int y = (int)lroundf(*cur_y);
    ui_fill_rrect(x, y, w, h, r, (Color){ac1.r, ac1.g, ac1.b, focused ? 46 : 24});
    if (focused) ui_draw_rrect_border(x, y, w, h, r, (Color){ac1.r, ac1.g, ac1.b, 165});
}

void ui_set_toast(AppState *app, const char *msg, uint32_t ms) {
    snprintf(app->toast, sizeof(app->toast), "%s", msg);
    app->toast_until = ui_ticks() + ms;
    app->toast_anim = 0.05f;
}

static void step_toggle_anim(float *val, bool on, bool snap) {
    float tgt = on ? 1.0f : 0.0f;
    if (snap) {
        *val = tgt;
    } else {
        *val += (tgt - *val) * 0.28f;
        if (fabsf(tgt - *val) < 0.01f) *val = tgt;
    }
}

static void draw_ios_toggle(int x, int y, int w, int h, float t, bool focused) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    Color track = {
        (uint8_t)(46 + (int)lroundf(2.0f * t)),
        (uint8_t)(54 + (int)lroundf(155.0f * t)),
        (uint8_t)(74 + (int)lroundf(14.0f * t)),
        245
    };
    if (t > 0.35f) {
        ui_draw_glow(x + w / 2, y + h / 2, w / 2 + 6, (Color){48, 209, 88, (uint8_t)(38.0f * t)});
    }
    ui_fill_rrect(x, y, w, h, h / 2, track);
    Color rim = focused ? C_TEXT_PRI
              : (t > 0.5f ? (Color){125, 245, 155, 130} : (Color){255, 255, 255, 52});
    ui_draw_rrect_border(x, y, w, h, h / 2, rim);

    int rad = (h - 6) / 2;
    if (rad < 4) rad = 4;
    int travel = w - h;
    int cx = x + h / 2 + (int)lroundf((float)travel * t);
    int cy = y + h / 2;
    ui_draw_circle(cx, cy + 1, rad, (Color){0, 0, 0, 75});
    ui_draw_circle(cx, cy, rad, (Color){250, 252, 255, 255});
}

static int draw_key_pill(int x, int y, const char *key, const char *label, Color acc) {
    int kw = ui_text_width(FONT_MONO, key) + 10;
    int lw = ui_text_width(FONT_SMALL, label);
    ui_fill_rrect(x, y, kw, 22, 6, (Color){255, 255, 255, 22});
    ui_draw_rrect_border(x, y, kw, 22, 6, (Color){acc.r, acc.g, acc.b, 90});
    ui_draw_text(FONT_MONO, x + 5, y + 4, C_TEXT_PRI, key);
    ui_draw_text(FONT_SMALL, x + kw + 5, y + 5, C_TEXT_SEC, label);
    return kw + 5 + lw + 12;
}

static void draw_top_bar(AppState *app, Color ac1) {
    ui_fill_glass(18, 12, 988, 50, 15, C_GLASS_BG, C_GLASS_RIM);

    /* DLIIIV OS Brand Pill */
    float br = 0.7f + 0.3f * sinf((float)(app->anim_t * 2.6));
    ui_draw_glow(40, 37, 24, (Color){ac1.r, ac1.g, ac1.b, (uint8_t)(80 + 40 * br)});
    ui_draw_circle(40, 37, 7, ac1);
    ui_draw_text(FONT_TITLE, 55, 26, C_TEXT_PRI, "DLIIIV");
    int bw_brand = ui_text_width(FONT_TITLE, "DLIIIV");
    int os_x = 55 + bw_brand + 6;
    int os_w = ui_text_width(FONT_SMALL, "OS") + 10;
    ui_fill_rrect(os_x, 27, os_w, 19, 6, (Color){ac1.r, ac1.g, ac1.b, 38});
    ui_draw_text(FONT_SMALL, os_x + 5, 30, ac1, "OS");

    /* Navigation Tabs with Smooth Gliding Active Pill */
    const char *tabs[TAB_COUNT] = {"Home", "Library", "Ports", "RGB", "Music", "Cinema", "System"};
    int tx = os_x + os_w + 10;
    int tab_x[TAB_COUNT], tab_w[TAB_COUNT];
    for (int i = 0; i < TAB_COUNT; i++) {
        tab_x[i] = tx;
        tab_w[i] = ui_text_width(FONT_MED, tabs[i]) + 16;
        tx += tab_w[i] + 4;
    }

    int act_idx = (int)app->tab;
    if (act_idx < 0 || act_idx >= TAB_COUNT) act_idx = 0;
    if (!app->tab_pill_init) {
        app->tab_pill_x = (float)tab_x[act_idx];
        app->tab_pill_w = (float)tab_w[act_idx];
        app->tab_pill_init = true;
    } else {
        app->tab_pill_x += ((float)tab_x[act_idx] - app->tab_pill_x) * 0.28f;
        app->tab_pill_w += ((float)tab_w[act_idx] - app->tab_pill_w) * 0.28f;
    }
    int px = (int)lroundf(app->tab_pill_x);
    int pw = (int)lroundf(app->tab_pill_w);
    ui_draw_glow(px + pw / 2, 37, pw / 2 + 12, (Color){ac1.r, ac1.g, ac1.b, 42});
    ui_fill_rrect(px, 20, pw, 34, 10, (Color){ac1.r, ac1.g, ac1.b, 44});
    ui_draw_rrect_border(px, 20, pw, 34, 10, (Color){ac1.r, ac1.g, ac1.b, 160});
    ui_fill_rrect(px + 8, 50, pw > 16 ? pw - 16 : pw, 3, 1, ac1);

    for (int i = 0; i < TAB_COUNT; i++) {
        bool active = (act_idx == i);
        ui_draw_text(FONT_MED, tab_x[i] + 8, 29, active ? C_TEXT_PRI : C_TEXT_SEC, tabs[i]);
    }

    /* Right Telemetry Strip */
    int rx = 990;

    /* Battery Badge */
    if (app->settings.show_battery) {
        char bat_s[16];
        snprintf(bat_s, sizeof(bat_s), "%s%d%%", app->sys.battery_charging ? "⚡" : "", app->sys.battery_pct);
        int bw = ui_text_width(FONT_MONO, bat_s) + 14;
        rx -= bw;
        Color bcol = app->sys.battery_charging ? C_GREEN : (app->sys.battery_pct <= 20 ? C_RED : C_TEXT_PRI);
        ui_fill_rrect(rx, 23, bw, 28, 8, (Color){255, 255, 255, 16});
        ui_draw_text(FONT_MONO, rx + 7, 30, bcol, bat_s);
        rx -= 6;
    }

    /* Clock */
    if (app->settings.show_clock) {
        int cw = ui_text_width(FONT_MONO, app->sys.clock_str) + 10;
        rx -= cw;
        ui_draw_text(FONT_MONO, rx + 5, 30, C_TEXT_PRI, app->sys.clock_str);
        rx -= 6;
    }

    /* Optional Live FPS Pill when Show FPS Overlay is active */
    if (app->settings.show_fps && rx - (tx + 6) > 84) {
        char fps_s[20];
        snprintf(fps_s, sizeof(fps_s), "%.0fFPS", app->perf.ui_fps > 1.0f ? app->perf.ui_fps : 60.0f);
        int fw = ui_text_width(FONT_SMALL, fps_s) + 12;
        rx -= fw;
        ui_fill_rrect(rx, 24, fw, 26, 7, (Color){42, 228, 148, 30});
        ui_draw_text(FONT_SMALL, rx + 6, 30, C_GREEN, fps_s);
        rx -= 6;
    }

    /* Wi-Fi + Temp or Mini Music Pill (guaranteed non-overlapping with tabs) */
    int avail = rx - (tx + 6);
    if (avail > 72) {
        if (app->media.playing && app->tab != TAB_MUSIC && app->media.cur_track >= 0) {
            char np[64];
            snprintf(np, sizeof(np), "♪ %.14s", app->media.tracks[app->media.cur_track].title);
            int nw = ui_text_width(FONT_SMALL, np) + 16;
            if (nw > avail) nw = avail;
            rx -= nw;
            ui_fill_rrect(rx, 23, nw, 28, 8, (Color){ac1.r, ac1.g, ac1.b, 35});
            ui_draw_text_clip(FONT_SMALL, rx + 8, 30, nw - 14, ac1, np);
        } else {
            char tel[48];
            snprintf(tel, sizeof(tel), "%s %d°C", app->sys.wifi_up ? "WiFi" : "Local", app->sys.cpu_temp_c);
            int tw2 = ui_text_width(FONT_SMALL, tel) + 6;
            if (tw2 <= avail) {
                rx -= tw2;
                ui_draw_text(FONT_SMALL, rx + 3, 31, app->sys.wifi_up ? C_GREEN : C_TEXT_DIM, tel);
            }
        }
    }
}

static void draw_bottom_bar(const AppState *app, Color ac1) {
    ui_fill_glass(18, 724, 988, 32, 10, (Color){12, 16, 28, 220}, C_GLASS_RIM);
    int x = 30;
    x += draw_key_pill(x, 729, "L1/R1", "Tab", ac1);
    if (app->wifi_modal == 1) {
        x += draw_key_pill(x, 729, "A", "Connect", ac1);
        x += draw_key_pill(x, 729, "X", "Rescan", ac1);
        x += draw_key_pill(x, 729, "Y", "Disconnect", ac1);
        draw_key_pill(x, 729, "B", "Close", ac1);
    } else if (app->wifi_modal == 2) {
        x += draw_key_pill(x, 729, "A", "Key", ac1);
        x += draw_key_pill(x, 729, "X", "Space", ac1);
        x += draw_key_pill(x, 729, "Y", "Shift", ac1);
        x += draw_key_pill(x, 729, "Start", "Connect", ac1);
        draw_key_pill(x, 729, "B", "Del/Back", ac1);
    } else if (app->tab == TAB_HOME) {
        x += draw_key_pill(x, 729, "A", "Launch", ac1);
        x += draw_key_pill(x, 729, "X", "Fav", ac1);
        x += draw_key_pill(x, 729, "Sel", "RGB Studio", ac1);
        draw_key_pill(x, 729, "Start", "System", ac1);
    } else if (app->tab == TAB_LIBRARY) {
        x += draw_key_pill(x, 729, "A", "Launch", ac1);
        x += draw_key_pill(x, 729, "B", "Systems", ac1);
        x += draw_key_pill(x, 729, "X", app->lib_grid_mode ? "List" : "Grid", ac1);
        x += draw_key_pill(x, 729, "Y", app->lib_fav_only ? "All" : "Favs", ac1);
        draw_key_pill(x, 729, "L2/R2", "Jump", ac1);
    } else if (app->tab == TAB_PORTS) {
        x += draw_key_pill(x, 729, "A", "Launch", ac1);
        x += draw_key_pill(x, 729, "X", "Favorite", ac1);
        draw_key_pill(x, 729, "L2/R2", "Page", ac1);
    } else if (app->tab == TAB_RGB) {
        x += draw_key_pill(x, 729, "L2/R2", "Sub-Tab", ac1);
        x += draw_key_pill(x, 729, "A", "Apply", ac1);
        x += draw_key_pill(x, 729, "Y", app->rgb_subtab == 0 ? "Switch Page" : (app->rgb_sync_rings ? "Synced L=R" : "Split L/R"), ac1);
        draw_key_pill(x, 729, "X", "LED Power", ac1);
    } else if (app->tab == TAB_MUSIC) {
        x += draw_key_pill(x, 729, "A", "Play/Pause", ac1);
        x += draw_key_pill(x, 729, "X", "BG Audio", ac1);
        x += draw_key_pill(x, 729, "L2/R2", "Seek 10s", ac1);
        draw_key_pill(x, 729, "Y", "Shuffle", ac1);
    } else if (app->tab == TAB_MOVIES) {
        x += draw_key_pill(x, 729, "A", "Watch", ac1);
        draw_key_pill(x, 729, "X", "Rescan", ac1);
    } else if (app->tab == TAB_SYSTEM) {
        x += draw_key_pill(x, 729, "L2/R2", "Section", ac1);
        if (app->sys_subtab == 1) {
            x += draw_key_pill(x, 729, "◀▶", "FPS Cap", ac1);
            x += draw_key_pill(x, 729, "X", "CPU Mode", ac1);
            draw_key_pill(x, 729, "Y", "Game FPS HUD", ac1);
        } else if (app->sys_subtab == 2) {
            x += draw_key_pill(x, 729, "A", app->ctrl_focus == 1 ? "Rebind" : "Edit Btns", ac1);
            x += draw_key_pill(x, 729, "B", "Switch Pane", ac1);
            x += draw_key_pill(x, 729, "X", app->ctrl_focus == 1 ? "Flip A/B" : "Test Vibe", ac1);
            draw_key_pill(x, 729, "Y", "Reset Scope", ac1);
        } else {
            x += draw_key_pill(x, 729, "A", "Select / Toggle", ac1);
            x += draw_key_pill(x, 729, "◀▶", "Adjust", ac1);
            draw_key_pill(x, 729, "X", "Refresh", ac1);
        }
    }
}

/* ---------- 1. HOME SPOTLIGHT VIEW ---------- */
static void render_home(AppState *app, Color ac1, Color ac2) {
    int hero_idx = -1;
    if (app->lib.recent_count > 0) {
        int sel = app->home_recent_sel;
        if (sel < 0 || sel >= app->lib.recent_count) sel = 0;
        hero_idx = app->lib.recents[sel];
    } else if (app->lib.game_count > 0) {
        hero_idx = 0;
    }

    /* Hero Spotlight Card */
    ui_fill_glass(24, 76, 976, 250, 20, C_GLASS_BG,
                  app->home_row == 0 ? breath_border(ac1, app->anim_t, 110, 185) : C_GLASS_RIM);

    int h_off = (int)lroundf(app->hero_anim * 12.0f);
    if (hero_idx >= 0 && hero_idx < app->lib.game_count) {
        const GameEntry *g = &app->lib.games[hero_idx];
        const SystemEntry *s = &app->lib.systems[g->sys_idx];
        int tw = 0, th = 0;
        SDL_Texture *tex = ui_get_image_tex(g->img_path, &tw, &th);

        /* Soft blurred ambient backdrop on right side of hero card */
        if (tex) {
            ui_set_clip(420, 78, 578, 246);
            ui_draw_image_cover(tex, tw, th, 420, 78, 578, 246, 0, 56);
            ui_clear_clip();
            ui_fill_rrect(420, 78, 578, 246, 0, (Color){12, 16, 28, 172});
        }

        /* Cover Box Card */
        ui_draw_glow(132, 201, 120, (Color){ac1.r, ac1.g, ac1.b, 72});
        ui_fill_glass(46, 96, 174, 210, 14, (Color){22, 28, 44, 240}, C_GLASS_HI);
        draw_card_art(g->img_path, 52, 102, 162, 198, 10, s->id, app->anim_t, ac1, false);

        /* Metadata & Action Pill (dynamic monospace sizing) */
        const char *sys_lbl = s->fullname[0] ? s->fullname : s->id;
        int sys_w = ui_text_width(FONT_MONO, sys_lbl) + 20;
        if (sys_w > 360) sys_w = 360;
        ui_fill_rrect(244, 98 + h_off, sys_w, 24, 8, (Color){ac1.r, ac1.g, ac1.b, 42});
        ui_draw_text_clip(FONT_MONO, 254, 103 + h_off, sys_w - 18, ac1, sys_lbl);

        if (g->favorite) {
            ui_draw_text(FONT_SMALL, 244 + sys_w + 14, 104 + h_off, C_GOLD, "★ FAVORITE");
        }

        ui_draw_text_clip(FONT_HERO, 244, 130 + h_off, 724, C_TEXT_PRI, g->name);

        char meta[160];
        snprintf(meta, sizeof(meta), "%s%s%s%s%s",
                 g->developer[0] ? g->developer : "Classic Edition",
                 g->genre[0] ? " • " : "", g->genre,
                 g->year[0] ? " • " : "", g->year);
        ui_draw_text_clip(FONT_SMALL, 244, 174 + h_off, 710, C_TEXT_SEC, meta);

        const char *desc = g->desc[0] ? g->desc : "Optimized for R36 Ultra X 1024x768 IPS & hardware GPU pipeline.";
        ui_draw_text_wrap(FONT_BODY, 244, 200 + h_off, 710, 2, 22, (Color){188, 200, 224, 255}, desc);

        /* Primary CTA with soft breathing halo */
        const char *cta = "▶ LAUNCH GAME";
        int ctw = ui_text_width(FONT_MED, cta) + 34;
        if (app->home_row == 0) ui_draw_glow(244 + ctw / 2, 285, ctw / 2 + 16, (Color){ac1.r, ac1.g, ac1.b, 55});
        ui_fill_rrect(244, 266, ctw, 38, 12, ac1);
        ui_draw_text(FONT_MED, 244 + 17, 276, (Color){8, 12, 20, 255}, cta);

        char stats[96];
        snprintf(stats, sizeof(stats), "%d Sys • %d Games • RGB: %s",
                 app->lib.sys_count, app->lib.game_count, app->rgb.name);
        int stx = 244 + ctw + 16;
        ui_draw_text_clip(FONT_SMALL, stx, 279, 980 - stx, C_TEXT_DIM, stats);
    } else {
        ui_draw_text(FONT_HERO, 48, 118, C_TEXT_PRI, "WELCOME TO DLIIIV OS");
        ui_draw_text(FONT_BODY, 48, 168, C_TEXT_SEC, "R36 Ultra X Native 1024x768 Obsidian Interface");
    }

    /* Recent & Featured Strip with Warm Greeting */
    char greet[32], strip_hdr[72];
    time_greeting(greet, sizeof(greet));
    snprintf(strip_hdr, sizeof(strip_hdr), "%s  •  Continue & Spotlight", greet);
    ui_draw_text(FONT_MED, 26, 338, C_TEXT_PRI, strip_hdr);
    const char *hint_s = (app->home_row == 0) ? "◀ ▶ Browse Strip" : "▼ Quick Dock";
    int hsw = ui_text_width(FONT_SMALL, hint_s);
    ui_draw_text(FONT_SMALL, 998 - hsw, 341, C_TEXT_SEC, hint_s);

    int strip_n = app->lib.recent_count;
    if (strip_n > 12) strip_n = 12;
    int card_w = 180, gap = 19, start_x = 24;
    float target_sx = 0.0f;
    if (app->home_recent_sel >= 3 && strip_n > 5) {
        int max_off = (strip_n - 5) * (card_w + gap);
        target_sx = (float)((app->home_recent_sel - 2) * (card_w + gap));
        if (target_sx > max_off) target_sx = (float)max_off;
    }
    app->home_scroll_x += (target_sx - app->home_scroll_x) * 0.24f;

    int lift = (int)lroundf(app->sel_pulse * 4.0f);
    ui_set_clip(20, 362, 984, 206);
    for (int i = 0; i < strip_n; i++) {
        int gi = app->lib.recents[i];
        if (gi < 0 || gi >= app->lib.game_count) continue;
        const GameEntry *ge = &app->lib.games[gi];
        bool sel = (app->home_row == 0 && app->home_recent_sel == i);
        int cx = start_x + i * (card_w + gap) - (int)app->home_scroll_x;
        int cy = sel ? (367 - lift / 2) : 374;
        int ch = sel ? 186 : 178;
        if (cx + card_w < 0 || cx > SCREEN_W) continue;

        if (sel) ui_draw_glow(cx + card_w / 2, cy + ch / 2, 124, (Color){ac1.r, ac1.g, ac1.b, 65});
        ui_fill_glass(cx, cy, card_w, ch, 14,
                      sel ? C_GLASS_ALT : C_GLASS_BG,
                      sel ? breath_border(ac1, app->anim_t, 165, 255) : C_GLASS_RIM);

        draw_card_art(ge->img_path, cx + 10, cy + 10, card_w - 20, ch - 52, 10, ge->sys_id, app->anim_t, ac1, false);
        ui_draw_text_clip(FONT_SMALL, cx + 10, cy + ch - 34, card_w - 20, sel ? C_TEXT_PRI : C_TEXT_SEC, ge->name);
    }
    ui_clear_clip();

    /* Bottom 4 Signature Quick Dock Cards */
    const char *dock_titles[4] = {"Game Library", "RGB Studio", "Music & Lyrics", "Movie Theater"};
    char dock_sub[4][64];
    snprintf(dock_sub[0], 64, "%d Consoles • %d Titles", app->lib.sys_count, app->lib.game_count);
    snprintf(dock_sub[1], 64, "%s • %d%% Bright", rgb_style_name(app->rgb.style), app->rgb.brightness);
    snprintf(dock_sub[2], 64, "%d Tracks • .lrc Sync", app->media.track_count);
    snprintf(dock_sub[3], 64, "%d Videos • .srt Cinema", app->media.movie_count);

    for (int i = 0; i < 4; i++) {
        int dx = 24 + i * 248;
        bool sel = (app->home_row == 1 && app->home_dock_sel == i);
        int dy = sel ? (572 - lift / 2) : 576;
        int dw = 232, dh = sel ? 136 : 132;
        Color da = (i == 1) ? ac2 : ac1;
        if (sel) ui_draw_glow(dx + dw / 2, dy + dh / 2, 118, (Color){da.r, da.g, da.b, 65});
        ui_fill_glass(dx, dy, dw, dh, 16, sel ? C_GLASS_ALT : C_GLASS_BG,
                      sel ? breath_border(da, app->anim_t, 165, 255) : C_GLASS_RIM);

        /* Sleek Dock Emblem (centered accurately) */
        ui_fill_rrect(dx + 16, dy + 16, 40, 40, 12, (Color){da.r, da.g, da.b, 38});
        const char *glyphs[4] = {"★", "■", "♪", "▶"};
        int gw = ui_text_width(FONT_TITLE, glyphs[i]);
        ui_draw_text(FONT_TITLE, dx + 16 + (40 - gw) / 2, dy + 25, da, glyphs[i]);

        ui_draw_text(FONT_MED, dx + 16, dy + 68, C_TEXT_PRI, dock_titles[i]);
        ui_draw_text_clip(FONT_SMALL, dx + 16, dy + 96, dw - 32, C_TEXT_SEC, dock_sub[i]);
    }
}

/* ---------- 2. GAMES LIBRARY VIEW ---------- */
static void render_library(AppState *app, Color ac1) {
    if (app->lib.sys_count <= 0) {
        ui_fill_glass(24, 78, 976, 632, 18, C_GLASS_BG, C_GLASS_RIM);
        ui_draw_text(FONT_TITLE, 52, 120, C_TEXT_PRI, "No ROM Systems Found");
        ui_draw_text(FONT_BODY, 52, 160, C_TEXT_SEC, "Insert ROMs in /roms/<system>/ and press X in System Hub to rescan.");
        return;
    }

    /* Left Rail: Systems */
    bool focus_sys = (app->lib_focus == 0);
    ui_fill_glass(24, 78, 252, 632, 16, C_GLASS_BG, focus_sys ? ac1 : C_GLASS_RIM);
    ui_draw_text(FONT_MONO, 40, 94, C_TEXT_DIM, "SYSTEMS");

    int row_h = 46;
    int vis_sys = 11;
    float target_ss = 0.0f;
    if (app->lib_sys_sel >= vis_sys / 2 && app->lib.sys_count > vis_sys) {
        int max_s = (app->lib.sys_count - vis_sys) * row_h;
        target_ss = (float)((app->lib_sys_sel - vis_sys / 2) * row_h);
        if (target_ss > max_s) target_ss = (float)max_s;
    }
    app->lib_sys_scroll += (target_ss - app->lib_sys_scroll) * 0.25f;

    ui_set_clip(30, 120, 240, 578);
    {
        int tgt_sy = 122 + app->lib_sys_sel * row_h - (int)app->lib_sys_scroll;
        draw_gliding_bar(34, &app->lib_sys_hl_y, tgt_sy, 232, 40, 10, ac1, focus_sys, !app->hl_inited);
    }
    for (int i = 0; i < app->lib.sys_count; i++) {
        const SystemEntry *s = &app->lib.systems[i];
        int ry = 122 + i * row_h - (int)app->lib_sys_scroll;
        if (ry + row_h < 115 || ry > 700) continue;
        bool sel = (app->lib_sys_sel == i);
        char cnt_s[16];
        snprintf(cnt_s, sizeof(cnt_s), "%d", s->game_count);
        int cw = ui_text_width(FONT_MONO, cnt_s) + 12;
        ui_draw_text_clip(FONT_BODY, 42, ry + 12, 206 - cw, sel ? C_TEXT_PRI : C_TEXT_SEC, s->fullname);
        ui_fill_rrect(258 - cw, ry + 10, cw, 20, 6, (Color){255, 255, 255, sel ? 34 : 16});
        ui_draw_text(FONT_MONO, 264 - cw, ry + 13, sel ? ac1 : C_TEXT_DIM, cnt_s);
    }
    ui_clear_clip();

    /* Right Games Pane */
    const SystemEntry *cs = &app->lib.systems[app->lib_sys_sel];
    ui_fill_glass(290, 78, 710, 632, 16, C_GLASS_BG, !focus_sys ? ac1 : C_GLASS_RIM);

    int vn = lib_get_visible(&app->lib, app->lib_sys_sel, app->lib_fav_only);
    int *vis_idx = app->lib.vis_idx;

    char cnt_hdr[32];
    snprintf(cnt_hdr, sizeof(cnt_hdr), "%d/%d", vn > 0 ? app->lib_game_sel + 1 : 0, vn);
    int chw = ui_text_width(FONT_MONO, cnt_hdr);
    ui_draw_text(FONT_MONO, 982 - chw, 100, C_TEXT_SEC, cnt_hdr);

    int tog_x = 982 - chw - 50;
    draw_ios_toggle(tog_x, 96, 38, 20, app->lib_fav_anim, false);
    const char *fav_lbl = "FAVS [Y]";
    int flw = ui_text_width(FONT_SMALL, fav_lbl);
    ui_draw_text(FONT_SMALL, tog_x - flw - 8, 100, app->lib_fav_only ? C_GREEN : C_TEXT_SEC, fav_lbl);
    ui_draw_text_clip(FONT_TITLE, 312, 94, (tog_x - flw - 22) - 312, C_TEXT_PRI, cs->fullname);

    if (!vis_idx || vn == 0) {
        ui_draw_text(FONT_BODY, 316, 160, C_TEXT_DIM, app->lib_fav_only ? "No favorites marked in this system yet (Press X on a game)." : "No games.");
        return;
    }
    if (app->lib_game_sel >= vn) app->lib_game_sel = vn - 1;
    if (app->lib_game_sel < 0) app->lib_game_sel = 0;

    if (app->lib_grid_mode) {
        /* 3 Columns Boxart Grid */
        int cols = 3, cw = 214, ch = 264, gx0 = 310, gy0 = 136, gapx = 14, gapy = 14;
        int cur_row = app->lib_game_sel / cols;
        int tot_rows = (vn + cols - 1) / cols;
        float target_gs = 0.0f;
        if (cur_row >= 1 && tot_rows > 2) {
            int max_s = (tot_rows - 2) * (ch + gapy);
            target_gs = (float)(cur_row * (ch + gapy));
            if (target_gs > max_s) target_gs = (float)max_s;
        }
        app->lib_game_scroll += (target_gs - app->lib_game_scroll) * 0.25f;

        ui_set_clip(296, 132, 698, 568);
        int lift = (int)lroundf(app->sel_pulse * 4.0f);
        for (int k = 0; k < vn; k++) {
            int gi = vis_idx[k];
            const GameEntry *g = &app->lib.games[gi];
            int r = k / cols, c = k % cols;
            int x = gx0 + c * (cw + gapx);
            bool sel = (!focus_sys && app->lib_game_sel == k);
            int y = gy0 + r * (ch + gapy) - (int)app->lib_game_scroll - (sel ? 3 + lift / 2 : 0);
            if (y + ch < 120 || y > 710) continue;

            if (sel) ui_draw_glow(x + cw / 2, y + ch / 2, 132, (Color){ac1.r, ac1.g, ac1.b, 58});
            ui_fill_glass(x, y, cw, ch, 14, sel ? C_GLASS_ALT : (Color){12, 16, 28, 220},
                          sel ? breath_border(ac1, app->anim_t, 160, 255) : C_GLASS_RIM);

            draw_card_art(g->img_path, x + 10, y + 10, cw - 20, ch - 58, 10, "NO BOXART", app->anim_t, ac1, false);

            if (g->favorite) ui_draw_text(FONT_SMALL, x + cw - 24, y + 10, C_GOLD, "★");
            ui_draw_text_clip(FONT_MED, x + 12, y + ch - 42, cw - 24, sel ? C_TEXT_PRI : C_TEXT_SEC, g->name);
        }
        ui_clear_clip();
    } else {
        /* Split List + Rich Metadata Inspector */
        int list_w = 344, rowh = 40;
        int vis_rows = 13;
        float target_gs = 0.0f;
        if (app->lib_game_sel >= vis_rows / 2 && vn > vis_rows) {
            int max_s = (vn - vis_rows) * rowh;
            target_gs = (float)((app->lib_game_sel - vis_rows / 2) * rowh);
            if (target_gs > max_s) target_gs = (float)max_s;
        }
        app->lib_game_scroll += (target_gs - app->lib_game_scroll) * 0.25f;

        ui_set_clip(306, 134, list_w, 560);
        {
            int tgt_ly = 136 + app->lib_game_sel * rowh - (int)app->lib_game_scroll;
            draw_gliding_bar(308, &app->lib_list_hl_y, tgt_ly, list_w - 6, 36, 9, ac1, !focus_sys, !app->hl_inited);
        }
        for (int k = 0; k < vn; k++) {
            const GameEntry *g = &app->lib.games[vis_idx[k]];
            int ry = 136 + k * rowh - (int)app->lib_game_scroll;
            if (ry + rowh < 130 || ry > 700) continue;
            bool sel = (app->lib_game_sel == k);
            if (g->favorite) ui_draw_text(FONT_SMALL, 316, ry + 10, C_GOLD, "★");
            ui_draw_text_clip(FONT_BODY, g->favorite ? 334 : 318, ry + 9, list_w - 38, sel ? C_TEXT_PRI : C_TEXT_SEC, g->name);
        }
        ui_clear_clip();

        /* Detail Inspector on Far Right */
        const GameEntry *sg = &app->lib.games[vis_idx[app->lib_game_sel]];
        ui_fill_glass(662, 136, 322, 558, 14, (Color){12, 16, 28, 225}, C_GLASS_RIM);
        draw_card_art(sg->img_path, 678, 150, 290, 224, 10, "NO COVER", app->anim_t, ac1, false);

        ui_draw_text_clip(FONT_TITLE, 678, 390, 290, C_TEXT_PRI, sg->name);
        char m[96];
        snprintf(m, sizeof(m), "%s%s%s", sg->developer[0] ? sg->developer : "Classic", sg->year[0] ? " • " : "", sg->year);
        ui_draw_text_clip(FONT_MONO, 678, 422, 290, ac1, m);
        const char *ds = sg->desc[0] ? sg->desc : "Ready to launch via hardware-accelerated core.";
        ui_draw_text_wrap(FONT_BODY, 678, 452, 290, 10, 21, C_TEXT_SEC, ds);
    }
}

/* ---------- 3. PORTS SHOWCASE VIEW ---------- */
static void render_ports(AppState *app, Color ac1) {
    if (app->lib.port_sys_idx < 0) {
        ui_fill_glass(24, 78, 976, 632, 18, C_GLASS_BG, C_GLASS_RIM);
        ui_draw_text(FONT_TITLE, 52, 120, C_TEXT_PRI, "No Ports Found in /roms/ports/");
        return;
    }
    const SystemEntry *ps = &app->lib.systems[app->lib.port_sys_idx];
    int pn = ps->game_count;
    if (pn <= 0) return;
    if (app->port_sel >= pn) app->port_sel = pn - 1;
    if (app->port_sel < 0) app->port_sel = 0;

    /* Left 3x2 Port Cards */
    ui_fill_glass(24, 78, 640, 632, 16, C_GLASS_BG, C_GLASS_RIM);
    int cols = 3, cw = 194, ch = 280, x0 = 40, y0 = 96, gx = 14, gy = 14;
    int crow = app->port_sel / cols, totr = (pn + cols - 1) / cols;
    float target_ps = 0.0f;
    if (crow >= 1 && totr > 2) {
        int max_s = (totr - 2) * (ch + gy);
        target_ps = (float)(crow * (ch + gy));
        if (target_ps > max_s) target_ps = (float)max_s;
    }
    app->port_scroll += (target_ps - app->port_scroll) * 0.25f;

    ui_set_clip(30, 88, 628, 614);
    int plift = (int)lroundf(app->sel_pulse * 4.0f);
    for (int i = 0; i < pn; i++) {
        const GameEntry *g = &app->lib.games[ps->first_game + i];
        int r = i / cols, c = i % cols;
        int x = x0 + c * (cw + gx);
        bool sel = (app->port_sel == i);
        int y = y0 + r * (ch + gy) - (int)app->port_scroll - (sel ? 3 + plift / 2 : 0);
        if (y + ch < 75 || y > 715) continue;

        if (sel) ui_draw_glow(x + cw / 2, y + ch / 2, 126, (Color){ac1.r, ac1.g, ac1.b, 65});
        ui_fill_glass(x, y, cw, ch, 14, sel ? C_GLASS_ALT : (Color){12, 16, 28, 224},
                      sel ? breath_border(ac1, app->anim_t, 165, 255) : C_GLASS_RIM);

        draw_card_art(g->img_path, x + 8, y + 8, cw - 16, ch - 58, 10, "NATIVE PORT", app->anim_t, ac1, false);

        if (g->favorite) ui_draw_text(FONT_SMALL, x + cw - 22, y + 8, C_GOLD, "★");
        ui_draw_text_clip(FONT_MED, x + 10, y + ch - 42, cw - 20, sel ? C_TEXT_PRI : C_TEXT_SEC, g->name);
    }
    ui_clear_clip();

    /* Right Spotlight Drawer */
    const GameEntry *sg = &app->lib.games[ps->first_game + app->port_sel];
    ui_fill_glass(678, 78, 322, 632, 16, C_GLASS_BG, breath_border(ac1, app->anim_t, 140, 235));

    ui_fill_rrect(696, 96, 286, 220, 12, (Color){10, 14, 24, 235});
    draw_card_art(sg->img_path, 704, 104, 270, 204, 10, "NATIVE PORT", app->anim_t, ac1, false);

    ui_draw_text_wrap(FONT_TITLE, 696, 330, 286, 2, 26, C_TEXT_PRI, sg->name);
    char tag[96];
    snprintf(tag, sizeof(tag), "AArch64 Port • #%d/%d", app->port_sel + 1, pn);
    ui_draw_text_clip(FONT_MONO, 696, 390, 286, ac1, tag);

    const char *ds = sg->desc[0] ? sg->desc : "Configured for 1024x768 R36 Ultra X with PortMaster & OpenAL ALSA acceleration.";
    ui_draw_text_wrap(FONT_BODY, 696, 422, 286, 9, 21, C_TEXT_SEC, ds);

    ui_fill_rrect(696, 646, 286, 44, 12, ac1);
    const char *p_cta = "▶ LAUNCH PORT";
    ui_draw_text(FONT_MED, 696 + (286 - ui_text_width(FONT_MED, p_cta)) / 2, 658, (Color){8, 12, 20, 255}, p_cta);
}

/* ---------- 4. DLIIIV RGB STUDIO (Interactive 8-LED Stick Preview!) ---------- */
static void render_rgb_studio(AppState *app, Color ac1, Color ac2) {
    /* Top Interactive Hardware Diagram Canvas */
    ui_fill_glass(24, 78, 976, 218, 18, C_GLASS_BG, C_GLASS_RIM);

    uint8_t leds[8][3];
    float avg_e = 0.0f;
    for (int i = 0; i < 12; i++) avg_e += app->media.spectrum[i];
    avg_e /= 12.0f;
    rgb_compute_8leds(&app->rgb, app->anim_t, avg_e, leds);

    /* Left Analog Stick + 4 Hardware LEDs (0..3) */
    int lcx = 230, lcy = 186;
    ui_draw_glow(lcx, lcy, 98, (Color){leds[0][0], leds[0][1], leds[0][2], 125});
    ui_draw_circle(lcx, lcy, 62, (Color){26, 32, 48, 255});
    ui_draw_circle(lcx, lcy, 46, (Color){14, 18, 28, 255});
    const int dx4[4] = {0, 54, 0, -54};
    const int dy4[4] = {-54, 0, 54, 0};
    for (int i = 0; i < 4; i++) {
        Color lc = {leds[i][0], leds[i][1], leds[i][2], 255};
        ui_draw_glow(lcx + dx4[i], lcy + dy4[i], 24, (Color){lc.r, lc.g, lc.b, 140});
        ui_draw_circle(lcx + dx4[i], lcy + dy4[i], 8, lc);
    }
    ui_draw_circle(lcx, lcy, 30, (Color){44, 52, 74, 255});
    int lw_s = ui_text_width(FONT_MONO, "LEFT STICK");
    ui_draw_text(FONT_MONO, lcx - lw_s / 2, 260, C_TEXT_SEC, "LEFT STICK");

    /* Right Analog Stick + 4 Hardware LEDs (4..7) */
    int rcx = 794, rcy = 186;
    ui_draw_glow(rcx, rcy, 98, (Color){leds[4][0], leds[4][1], leds[4][2], 125});
    ui_draw_circle(rcx, rcy, 62, (Color){26, 32, 48, 255});
    ui_draw_circle(rcx, rcy, 46, (Color){14, 18, 28, 255});
    for (int i = 0; i < 4; i++) {
        Color rc = {leds[4 + i][0], leds[4 + i][1], leds[4 + i][2], 255};
        ui_draw_glow(rcx + dx4[i], rcy + dy4[i], 24, (Color){rc.r, rc.g, rc.b, 140});
        ui_draw_circle(rcx + dx4[i], rcy + dy4[i], 8, rc);
    }
    ui_draw_circle(rcx, rcy, 30, (Color){44, 52, 74, 255});
    int rw_s = ui_text_width(FONT_MONO, "RIGHT STICK");
    ui_draw_text(FONT_MONO, rcx - rw_s / 2, 260, C_TEXT_SEC, "RIGHT STICK");

    /* Center Live Telemetry */
    ui_fill_rrect(348, 96, 328, 26, 8, (Color){ac1.r, ac1.g, ac1.b, 35});
    char mode_lbl[64];
    snprintf(mode_lbl, sizeof(mode_lbl), "STYLE: %s • BRIGHT: %d%%",
             rgb_style_name(app->rgb.style), app->rgb.brightness);
    int mlw = ui_text_width(FONT_MONO, mode_lbl);
    ui_draw_text(FONT_MONO, 512 - mlw / 2, 102, ac1, mode_lbl);

    int nw = ui_text_width(FONT_TITLE, app->rgb.name);
    ui_draw_text(FONT_TITLE, 512 - nw / 2, 140, C_TEXT_PRI, app->rgb.name);

    char hex_s[64];
    snprintf(hex_s, sizeof(hex_s), "L #%02X%02X%02X • R #%02X%02X%02X",
             app->rgb.r1, app->rgb.g1, app->rgb.b1,
             app->rgb.r2, app->rgb.g2, app->rgb.b2);
    int hw = ui_text_width(FONT_MONO, hex_s);
    ui_draw_text(FONT_MONO, 512 - hw / 2, 182, C_TEXT_SEC, hex_s);

    /* Brightness mini bar */
    ui_fill_rrect(390, 220, 244, 10, 5, (Color){255, 255, 255, 22});
    ui_fill_rrect(390, 220, (244 * app->rgb.brightness) / 100, 10, 5, ac1);
    const char *hk = "FN+L3 Cycle 36 Presets • FN+R3 Toggle Power";
    ui_draw_text(FONT_SMALL, 512 - ui_text_width(FONT_SMALL, hk) / 2, 248, C_TEXT_DIM, hk);

    /* Top-right LED Master Power iOS Toggle badge */
    draw_ios_toggle(940, 92, 42, 22, app->rgb_power_anim, false);
    const char *pwr_tag = "PWR [X]";
    ui_draw_text(FONT_SMALL, 932 - ui_text_width(FONT_SMALL, pwr_tag), 97,
                 app->rgb.style != RGB_STYLE_OFF ? C_GREEN : C_TEXT_DIM, pwr_tag);

    /* Sub-tab Pills */
    const char *stabs[4] = {"Colors & Combos (36)", "Animations (7)", "Custom RGB / HSV Mixer", "Brightness & Hotkeys"};
    int sx = 24;
    for (int i = 0; i < 4; i++) {
        int sw = 235;
        bool sel = (app->rgb_subtab == i);
        ui_fill_glass(sx, 310, sw, 38, 12,
                      sel ? (Color){ac1.r, ac1.g, ac1.b, 44} : C_GLASS_BG,
                      sel ? ac1 : C_GLASS_RIM);
        int tw = ui_text_width(FONT_MONO, stabs[i]);
        ui_draw_text(FONT_MONO, sx + (sw - tw) / 2, 322, sel ? C_TEXT_PRI : C_TEXT_SEC, stabs[i]);
        sx += sw + 12;
    }

    /* Bottom Interactive Deck */
    ui_fill_glass(24, 360, 976, 350, 18, C_GLASS_BG, C_GLASS_RIM);

    if (app->rgb_subtab == 0) {
        /* 2 Clean Pages x (6 x 3 = 18 cards): Page 1 Solids (18) / Page 2 Dual Combos (18) */
        int page = app->rgb_preset_sel / 18;
        if (page > 1) page = 1;

        ui_fill_rrect(42, 369, 210, 24, 7, page == 0 ? (Color){ac1.r, ac1.g, ac1.b, 45} : (Color){255, 255, 255, 14});
        ui_draw_text(FONT_SMALL, 54, 374, page == 0 ? ac1 : C_TEXT_SEC, "PAGE 1: SOLIDS (18)");
        ui_fill_rrect(262, 369, 242, 24, 7, page == 1 ? (Color){ac2.r, ac2.g, ac2.b, 45} : (Color){255, 255, 255, 14});
        ui_draw_text(FONT_SMALL, 274, 374, page == 1 ? ac2 : C_TEXT_SEC, "PAGE 2: DUAL COMBOS (18)");
        const char *pg_hint = "Press [Y] or Arrow Past Edge to Flip";
        ui_draw_text(FONT_SMALL, 980 - ui_text_width(FONT_SMALL, pg_hint), 374, C_TEXT_DIM, pg_hint);

        int cols = 6, cw = 148, ch = 90, x0 = 42, y0 = 402, gx = 10, gy = 10;
        int start = page * 18;
        int end = start + 18;
        if (end > G_RGB_PRESETS_COUNT) end = G_RGB_PRESETS_COUNT;
        for (int i = start; i < end; i++) {
            const RgbPreset *p = &G_RGB_PRESETS[i];
            int idx = i - start;
            int r = idx / cols, c = idx % cols;
            int x = x0 + c * (cw + gx), y = y0 + r * (ch + gy);
            bool sel = (app->rgb_preset_sel == i);
            ui_fill_glass(x, y, cw, ch, 12, sel ? C_GLASS_ALT : (Color){12, 16, 28, 210}, sel ? ac1 : C_GLASS_RIM);

            if (p->is_combo) {
                ui_draw_circle(x + 20, y + 32, 10, (Color){p->r1, p->g1, p->b1, 255});
                ui_draw_circle(x + 34, y + 32, 10, (Color){p->r2, p->g2, p->b2, 255});
                ui_draw_text_wrap(FONT_SMALL, x + 48, y + 22, cw - 54, 2, 15, sel ? C_TEXT_PRI : C_TEXT_SEC, p->label);
                ui_draw_text(FONT_SMALL, x + 12, y + 66, ac2, "DUAL STICK");
            } else {
                ui_draw_glow(x + 26, y + 34, 20, (Color){p->r1, p->g1, p->b1, 90});
                ui_draw_circle(x + 26, y + 34, 12, (Color){p->r1, p->g1, p->b1, 255});
                ui_draw_text_wrap(FONT_SMALL, x + 46, y + 24, cw - 52, 2, 16, sel ? C_TEXT_PRI : C_TEXT_SEC, p->label);
            }
        }
    } else if (app->rgb_subtab == 1) {
        /* 7 Animation Cards */
        const char *anames[7] = {
            "Static Solid", "Breathing Wave", "Dual Opposing Pulse",
            "4-LED Orbital Chase", "Rainbow Spectrum", "Synth / Audio Pulse", "Lights Off"
        };
        const char *adesc[7] = {
            "Steady crisp pure glow across both thumbstick rings",
            "Smooth organic inhale-exhale luminance breathing",
            "Left and right rings alternate in harmonic opposing phase",
            "Rotating 4-LED comet chasing cleanly around each thumbstick",
            "Flowing 8-LED prismatic hue spectrum wheel",
            "Reacts to live DLIIIV Music spectrum energy & smooth pulse",
            "Powers down WS2812B LEDs cleanly to zero draw"
        };
        for (int i = 0; i < 7; i++) {
            int col = i % 2, row = i / 2;
            int w = 458, h = 72;
            int x = 44 + col * 476, y = 378 + row * 82;
            bool sel = (app->rgb_anim_sel == i);
            bool cur = ((int)app->rgb.style == i);
            ui_fill_glass(x, y, w, h, 14, sel ? C_GLASS_ALT : (Color){12, 16, 28, 210},
                          sel ? ac1 : (cur ? C_GREEN : C_GLASS_RIM));
            ui_draw_text(FONT_MED, x + 18, y + 14, C_TEXT_PRI, anames[i]);
            ui_draw_text_clip(FONT_SMALL, x + 18, y + 43, w - 36, C_TEXT_SEC, adesc[i]);
            if (cur) {
                int aw = ui_text_width(FONT_MONO, "ACTIVE");
                ui_draw_text(FONT_MONO, x + w - aw - 16, y + 16, C_GREEN, "ACTIVE");
            }
        }
    } else if (app->rgb_subtab == 2) {
        /* Custom Mixer Rows */
        const char *labels[8] = {
            "Link Rings (Sync L = R)",
            "Left Stick - Red", "Left Stick - Green", "Left Stick - Blue",
            "Right Stick - Red", "Right Stick - Green", "Right Stick - Blue",
            "Master Brightness (%)"
        };
        int vals[8] = {
            app->rgb_sync_rings ? 100 : 0,
            app->rgb.r1, app->rgb.g1, app->rgb.b1,
            app->rgb.r2, app->rgb.g2, app->rgb.b2,
            app->rgb.brightness
        };
        int maxv[8] = {100, 255, 255, 255, 255, 255, 255, 100};
        Color bcols[8] = {
            ac1,
            {255, 64, 80, 255}, {48, 232, 130, 255}, {48, 148, 255, 255},
            {255, 64, 80, 255}, {48, 232, 130, 255}, {48, 148, 255, 255},
            ac2
        };
        {
            int tgt_my = 376 + app->rgb_mixer_row * 40;
            float ty = (float)tgt_my;
            if (!app->hl_inited || fabsf(ty - app->rgb_mix_hl_y) > 400.0f) app->rgb_mix_hl_y = ty;
            else app->rgb_mix_hl_y += (ty - app->rgb_mix_hl_y) * 0.32f;
            ui_fill_rrect(44, (int)lroundf(app->rgb_mix_hl_y), 936, 34, 10, (Color){255, 255, 255, 24});
        }
        for (int i = 0; i < 8; i++) {
            int y = 376 + i * 40;
            bool sel = (app->rgb_mixer_row == i);
            ui_draw_text(FONT_MED, 60, y + 8, sel ? C_TEXT_PRI : C_TEXT_SEC, labels[i]);
            if (i == 0) {
                draw_ios_toggle(376, y + 4, 50, 26, app->rgb_link_anim, sel);
                ui_draw_text(FONT_MONO, 438, y + 9, app->rgb_sync_rings ? C_GREEN : C_TEXT_DIM,
                             app->rgb_sync_rings ? "LINKED (Left = Right)" : "INDEPENDENT (Split L / R)");
            } else {
                ui_fill_rrect(376, y + 12, 470, 10, 5, (Color){255, 255, 255, 22});
                ui_fill_rrect(376, y + 12, (470 * vals[i]) / maxv[i], 10, 5, bcols[i]);
                char vbuf[16];
                snprintf(vbuf, sizeof(vbuf), i == 7 ? "%d%%" : "%3d", vals[i]);
                ui_draw_text(FONT_MONO, 868, y + 9, C_TEXT_PRI, vbuf);
            }
        }
    } else {
        /* Master Power Toggle + Brightness & Sleep Behavior */
        bool pwr_on = (app->rgb.style != RGB_STYLE_OFF);
        bool r0 = (app->rgb_power_row == 0);
        bool r1 = (app->rgb_power_row == 1);

        ui_fill_glass(48, 376, 928, 58, 12,
                      r0 ? (Color){ac1.r, ac1.g, ac1.b, 38} : (Color){12, 16, 28, 210},
                      r0 ? ac1 : C_GLASS_RIM);
        ui_draw_text(FONT_MED, 66, 387, r0 ? C_TEXT_PRI : C_TEXT_SEC, "LED Master Power");
        ui_draw_text(FONT_SMALL, 66, 410, C_TEXT_DIM, "Toggle WS2812B thumbstick lighting ON or OFF ([A] / ◀▶ / [X])");
        draw_ios_toggle(906, 391, 52, 28, app->rgb_power_anim, r0);
        const char *plbl = pwr_on ? "ON" : "OFF";
        ui_draw_text(FONT_MONO, 894 - ui_text_width(FONT_MONO, plbl), 398, pwr_on ? C_GREEN : C_TEXT_DIM, plbl);

        ui_fill_glass(48, 444, 928, 86, 12,
                      r1 ? (Color){ac1.r, ac1.g, ac1.b, 32} : (Color){12, 16, 28, 210},
                      r1 ? ac1 : C_GLASS_RIM);
        ui_draw_text(FONT_MED, 66, 456, r1 ? C_TEXT_PRI : C_TEXT_SEC, "Master LED Brightness");
        ui_draw_text(FONT_SMALL, 66, 476, C_TEXT_DIM, "Adjust smoothly from 5% to 100% with ◀ / ▶");

        ui_fill_rrect(66, 500, 810, 16, 8, (Color){255, 255, 255, 22});
        ui_fill_rrect(66, 500, (810 * app->rgb.brightness) / 100, 16, 8, ac1);
        char bstr[16];
        snprintf(bstr, sizeof(bstr), "%d%%", app->rgb.brightness);
        ui_draw_text(FONT_TITLE, 896, 495, C_TEXT_PRI, bstr);

        ui_fill_glass(48, 544, 454, 146, 14, (Color){12, 16, 28, 210}, C_GLASS_RIM);
        ui_draw_text(FONT_MED, 70, 564, ac1, "Hardware Hotkeys Active Everywhere");
        ui_draw_text(FONT_BODY, 70, 600, C_TEXT_SEC, "FN + L3 : Cycle through 36 RGB presets");
        ui_draw_text(FONT_BODY, 70, 632, C_TEXT_SEC, "FN + R3 : Instant LEDs On / Off toggle");

        ui_fill_glass(518, 544, 458, 146, 14, (Color){12, 16, 28, 210}, C_GLASS_RIM);
        ui_draw_text(FONT_MED, 540, 564, ac2, "Power & Sleep Integration");
        ui_draw_text(FONT_BODY, 540, 600, C_TEXT_SEC, "LEDs fade dark on sleep and restore your");
        ui_draw_text(FONT_BODY, 540, 632, C_TEXT_SEC, "exact dual-ring setup cleanly on wake.");
    }
}

/* ---------- 5. MUSIC & SYNCED .LRC LYRICS STAGE ---------- */
static void fmt_mmss(double sec, char *out, size_t cap) {
    if (sec < 0) sec = 0;
    int t = (int)sec;
    snprintf(out, cap, "%02d:%02d", t / 60, t % 60);
}

static void render_music(AppState *app, Color ac1, Color ac2) {
    /* Left Player & Playlist Deck */
    ui_fill_glass(24, 78, 384, 632, 18, C_GLASS_BG, C_GLASS_RIM);

    int cur = app->media.cur_track >= 0 ? app->media.cur_track : app->music_sel;
    const MusicTrack *tr = (cur >= 0 && cur < app->media.track_count) ? &app->media.tracks[cur] : NULL;

    /* Cover Art Squircle + Glow */
    int ax = 128, ay = 98, asz = 176;
    ui_draw_glow(ax + asz / 2, ay + asz / 2, 110, (Color){ac1.r, ac1.g, ac1.b, app->media.playing ? 85 : 35});
    ui_fill_glass(ax, ay, asz, asz, 20, (Color){22, 28, 44, 240}, (Color){ac1.r, ac1.g, ac1.b, 140});
    if (tr && tr->cover_path[0]) {
        int tw = 0, th = 0;
        SDL_Texture *art = ui_get_image_tex(tr->cover_path, &tw, &th);
        if (art) ui_draw_image_cover(art, tw, th, ax + 6, ay + 6, asz - 12, asz - 12, 16, 255);
        else     ui_draw_text(FONT_HERO, ax + 72, ay + 68, ac1, "♪");
    } else {
        ui_draw_text(FONT_HERO, ax + 72, ay + 68, ac1, "♪");
    }

    /* Title & Artist */
    const char *title = tr ? tr->title : "Drop Music in /roms/music/";
    const char *artist = tr ? tr->artist : "Supports MP3, FLAC, OGG, WAV + .lrc Lyrics";
    ui_draw_text_clip(FONT_TITLE, 44, 286, 344, C_TEXT_PRI, title);
    ui_draw_text_clip(FONT_SMALL, 44, 316, 344, ac1, artist);

    /* 28-Band Real-Time Spectrum Visualizer */
    for (int b = 0; b < 28; b++) {
        float val = app->media.spectrum[b];
        int bh = 4 + (int)(val * 36.0f);
        int bx = 46 + b * 12;
        int by = 376 - bh;
        Color bc = (b < 14) ? ac1 : ac2;
        ui_fill_rrect(bx, by, 8, bh, 3, bc);
    }

    /* Scrubber Bar */
    char ts1[16], ts2[16];
    fmt_mmss(app->media.pos_sec, ts1, sizeof(ts1));
    fmt_mmss(app->media.dur_sec, ts2, sizeof(ts2));
    double frac = (app->media.dur_sec > 0.1) ? (app->media.pos_sec / app->media.dur_sec) : 0.0;
    if (frac > 1.0) frac = 1.0;
    ui_fill_rrect(46, 388, 340, 6, 3, (Color){255, 255, 255, 28});
    ui_fill_rrect(46, 388, (int)(340 * frac), 6, 3, ac1);
    ui_draw_text(FONT_MONO, 46, 400, C_TEXT_DIM, ts1);
    ui_draw_text(FONT_MONO, 386 - ui_text_width(FONT_MONO, ts2), 400, C_TEXT_DIM, ts2);

    /* Tracklist */
    ui_draw_text(FONT_MONO, 46, 426, C_TEXT_DIM, "LIBRARY TRACKS");
    if (app->media.track_count == 0) {
        ui_draw_text_wrap(FONT_BODY, 46, 456, 336, 4, 22, C_TEXT_SEC,
                          "Add .mp3 / .flac audio files and optional <song>.lrc lyrics to /roms/music/ or /roms/BGM/");
    } else {
        int vis = 5, rh = 46;
        float tscr = 0.0f;
        if (app->music_sel >= 2 && app->media.track_count > vis) {
            int max_s = (app->media.track_count - vis) * rh;
            tscr = (float)((app->music_sel - 2) * rh);
            if (tscr > max_s) tscr = (float)max_s;
        }
        app->music_scroll += (tscr - app->music_scroll) * 0.25f;

        ui_set_clip(36, 450, 360, 244);
        {
            int tgt_ty = 454 + app->music_sel * rh - (int)app->music_scroll;
            draw_gliding_bar(42, &app->music_hl_y, tgt_ty, 348, 40, 10, ac1, true, !app->hl_inited);
        }
        for (int i = 0; i < app->media.track_count; i++) {
            const MusicTrack *mt = &app->media.tracks[i];
            int ry = 454 + i * rh - (int)app->music_scroll;
            if (ry + rh < 448 || ry > 700) continue;
            bool sel = (app->music_sel == i);
            bool playing_this = (app->media.playing && app->media.cur_track == i);
            if (!sel) ui_fill_rrect(42, ry, 348, 40, 10, (Color){255, 255, 255, 10});
            int lrc_w = mt->has_lrc ? (ui_text_width(FONT_MONO, "LRC") + 14) : 0;
            ui_draw_text_clip(FONT_BODY, 54, ry + 12, 326 - lrc_w, playing_this ? ac1 : (sel ? C_TEXT_PRI : C_TEXT_SEC), mt->title);
            if (mt->has_lrc) ui_draw_text(FONT_MONO, 378 - ui_text_width(FONT_MONO, "LRC"), ry + 13, C_GREEN, "LRC");
        }
        ui_clear_clip();
    }

    /* Right Synced .LRC Lyrics Stage */
    ui_fill_glass(422, 78, 578, 632, 18, C_GLASS_BG, C_GLASS_RIM);
    ui_draw_text(FONT_MONO, 448, 96, C_TEXT_DIM, "SYNCED LYRICS STAGE");
    draw_ios_toggle(942, 92, 38, 20, app->music_bg_anim, false);
    const char *bg_l = "BG [X]";
    int bgl_w = ui_text_width(FONT_SMALL, bg_l);
    ui_draw_text(FONT_SMALL, 936 - bgl_w, 96, app->media.bg_mode ? C_GREEN : C_TEXT_DIM, bg_l);

    int sh_tx = 936 - bgl_w - 50;
    draw_ios_toggle(sh_tx, 92, 38, 20, app->music_shuf_anim, false);
    const char *sh_l = "SHUF [Y]";
    int shl_w = ui_text_width(FONT_SMALL, sh_l);
    ui_draw_text(FONT_SMALL, sh_tx - shl_w - 6, 96, app->media.shuffle ? C_GREEN : C_TEXT_DIM, sh_l);

    if (app->media.lrc_count <= 0) {
        ui_draw_text(FONT_TITLE, 464, 300, C_TEXT_PRI, "No Synced .lrc Lyrics For This Track");
        ui_draw_text_wrap(FONT_BODY, 464, 342, 480, 3, 24, C_TEXT_SEC,
                          "Place a matching <track_name>.lrc file beside the audio file (or inside /roms/music/lyrics/) to unlock live timestamp-synced scrolling lyrics.");
    } else {
        int active = media_active_lrc_index(&app->media);
        int line_h = 54;
        int center_y = 382;
        float target_ly = (float)(active * line_h);
        app->lrc_scroll_y += (target_ly - app->lrc_scroll_y) * 0.16f;

        ui_set_clip(438, 132, 546, 560);
        for (int i = 0; i < app->media.lrc_count; i++) {
            int ly = center_y + (int)(i * line_h - app->lrc_scroll_y);
            if (ly < 120 || ly > 685) continue;
            int dist = abs(i - active);
            if (dist == 0) {
                ui_fill_rrect(448, ly - 8, 524, 42, 12, (Color){ac1.r, ac1.g, ac1.b, 32});
                ui_draw_text_clip(FONT_TITLE, 464, ly + 2, 496, C_TEXT_PRI, app->media.lrc[i].text);
            } else {
                uint8_t a = (dist == 1) ? 175 : (dist == 2 ? 105 : 55);
                Color tc = {184, 198, 224, a};
                ui_draw_text_clip(FONT_MED, 464, ly + 6, 496, tc, app->media.lrc[i].text);
            }
        }
        ui_clear_clip();
    }
}

/* ---------- 6. MOVIE THEATER VIEW ---------- */
static void render_movies(AppState *app, Color ac1) {
    ui_fill_glass(24, 78, 976, 632, 18, C_GLASS_BG, C_GLASS_RIM);
    ui_draw_text(FONT_TITLE, 46, 94, C_TEXT_PRI, "DLIIIV Movie Theater (1024x768 Cinema)");

    if (app->media.movie_count == 0) {
        ui_draw_text(FONT_MED, 46, 160, C_TEXT_SEC, "No movies detected yet.");
        ui_draw_text_wrap(FONT_BODY, 46, 194, 880, 3, 24, C_TEXT_DIM,
                          "Copy .mp4, .mkv, .avi, or .mov films (plus optional matching .srt subtitles) into /roms/movies/ or /roms/videos/ and press [X] to rescan.");
        return;
    }

    int cols = 3, cw = 298, ch = 252, x0 = 46, y0 = 142, gx = 18, gy = 18;
    int crow = app->movie_sel / cols, totr = (app->media.movie_count + cols - 1) / cols;
    float ts = 0.0f;
    if (crow >= 1 && totr > 2) {
        int max_s = (totr - 2) * (ch + gy);
        ts = (float)(crow * (ch + gy));
        if (ts > max_s) ts = (float)max_s;
    }
    app->movie_scroll += (ts - app->movie_scroll) * 0.24f;

    ui_set_clip(34, 134, 956, 562);
    int mlift = (int)lroundf(app->sel_pulse * 4.0f);
    for (int i = 0; i < app->media.movie_count; i++) {
        const MovieEntry *mv = &app->media.movies[i];
        int r = i / cols, c = i % cols;
        bool sel = (app->movie_sel == i);
        int x = x0 + c * (cw + gx), y = y0 + r * (ch + gy) - (int)app->movie_scroll - (sel ? 3 + mlift / 2 : 0);
        if (y + ch < 120 || y > 710) continue;

        if (sel) ui_draw_glow(x + cw / 2, y + ch / 2, 140, (Color){ac1.r, ac1.g, ac1.b, 58});
        ui_fill_glass(x, y, cw, ch, 14, sel ? C_GLASS_ALT : (Color){12, 16, 28, 224},
                      sel ? breath_border(ac1, app->anim_t, 165, 255) : C_GLASS_RIM);

        ui_fill_rrect(x + 10, y + 10, cw - 20, 174, 10, (Color){8, 12, 20, 255});
        draw_card_art(mv->thumb_path, x + 10, y + 10, cw - 20, 174, 10, "▶", app->anim_t, ac1, true);

        if (mv->has_sub) {
            ui_fill_rrect(x + 20, y + 18, 46, 20, 6, (Color){42, 228, 148, 200});
            ui_draw_text(FONT_MONO, x + 28, y + 20, (Color){8, 12, 20, 255}, "SRT");
        }
        ui_draw_text_clip(FONT_MED, x + 14, y + 198, cw - 28, sel ? C_TEXT_PRI : C_TEXT_SEC, mv->title);
    }
    ui_clear_clip();
}

/* ---------- 7. SYSTEM CONSOLE (3 Sub-Tabs: Settings / Live Monitor / Controls & Remap) ---------- */
static void draw_chart_trace(int gx, int gy, int gw, int gh, const float *hist, int head,
                             float max_val, Color col, bool draw_bars) {
    for (int i = 0; i < PERF_HIST_LEN; i++) {
        int slot = (head + i) % PERF_HIST_LEN;
        float v = hist[slot];
        if (v < 0.0f) v = 0.0f;
        if (v > max_val) v = max_val;
        float frac = (max_val > 0.001f) ? (v / max_val) : 0.0f;
        int x1 = gx + (i * gw) / PERF_HIST_LEN;
        int x2 = gx + ((i + 1) * gw) / PERF_HIST_LEN;
        int bw = x2 - x1 - 1;
        if (bw < 2) bw = 2;
        int bh = (int)(frac * (float)(gh - 8));
        if (draw_bars && bh > 0) {
            ui_fill_rect(x1, gy + gh - bh, bw, bh, (Color){col.r, col.g, col.b, 72});
        }
        if (i > 0) {
            int pslot = (head + i - 1) % PERF_HIST_LEN;
            float pv = hist[pslot];
            if (pv < 0.0f) pv = 0.0f;
            if (pv > max_val) pv = max_val;
            int px = gx + ((i - 1) * gw) / PERF_HIST_LEN + bw / 2;
            int py = gy + gh - (int)((pv / max_val) * (float)(gh - 8));
            int cx = x1 + bw / 2;
            int cy = gy + gh - bh;
            ui_draw_line(px, py, cx, cy, col);
            ui_draw_line(px, py + 1, cx, cy + 1, col);
        }
    }
}

static void render_sys_monitor(AppState *app, Color ac1, Color ac2) {
    const PerfTelemetry *pt = &app->perf;

    /* Row 1: 4 Real-Time Telemetry Metric Cards */
    ui_fill_glass(40, 138, 226, 102, 14, (Color){12, 16, 28, 225}, C_GLASS_RIM);
    ui_draw_text(FONT_SMALL, 56, 150, C_TEXT_DIM, "CPU LOAD");
    char b1[32], s1[48];
    snprintf(b1, sizeof(b1), "%d%%", pt->cpu_pct);
    ui_draw_text(FONT_HERO, 56, 174, ac1, b1);
    snprintf(s1, sizeof(s1), "%dMHz • %d°C • %.4s", pt->cpu_mhz, app->sys.cpu_temp_c, app->sys.gov_mode);
    ui_draw_text_clip(FONT_SMALL, 56, 214, 198, C_TEXT_SEC, s1);

    ui_fill_glass(278, 138, 226, 102, 14, (Color){12, 16, 28, 225}, C_GLASS_RIM);
    ui_draw_text(FONT_SMALL, 294, 150, C_TEXT_DIM, "MEMORY & GPU");
    char b2[32], s2[48];
    snprintf(b2, sizeof(b2), "%d%%", pt->ram_pct);
    ui_draw_text(FONT_HERO, 294, 174, ac2, b2);
    snprintf(s2, sizeof(s2), "%d/%dM • GPU %dMHz", pt->ram_used_mb, pt->ram_total_mb, pt->gpu_mhz);
    ui_draw_text_clip(FONT_SMALL, 294, 214, 198, C_TEXT_SEC, s2);

    ui_fill_glass(516, 138, 226, 102, 14, (Color){12, 16, 28, 225}, C_GLASS_RIM);
    ui_draw_text(FONT_SMALL, 532, 150, C_TEXT_DIM, "FRAME PACING");
    char b3[32], s3[48];
    snprintf(b3, sizeof(b3), "%.1f FPS", pt->ui_fps > 1.0f ? pt->ui_fps : 60.0f);
    ui_draw_text(FONT_HERO, 532, 174, C_GREEN, b3);
    const char *cap_lbl = (app->settings.ui_fps_mode == 1) ? "Cap 30" : (app->settings.ui_fps_mode == 2 ? "Free" : "Cap 60");
    snprintf(s3, sizeof(s3), "%.1fms • %s • HUD:%s", pt->frame_ms > 0.1f ? pt->frame_ms : 16.6f, cap_lbl, app->settings.show_fps ? "ON" : "OFF");
    ui_draw_text_clip(FONT_SMALL, 532, 214, 198, C_TEXT_SEC, s3);

    ui_fill_glass(754, 138, 230, 102, 14, (Color){12, 16, 28, 225}, C_GLASS_RIM);
    ui_draw_text(FONT_SMALL, 770, 150, C_TEXT_DIM, "WI-FI & NETWORK");
    char b4[32], s4[48];
    if (app->sys.wifi_up) snprintf(b4, sizeof(b4), "%d%%", pt->wifi_sig_pct);
    else snprintf(b4, sizeof(b4), "OFFLINE");
    ui_draw_text(FONT_HERO, 770, 174, app->sys.wifi_up ? C_GREEN : C_TEXT_DIM, b4);
    snprintf(s4, sizeof(s4), "Rx %.1f Tx %.1f KB/s", pt->net_rx_kbps, pt->net_tx_kbps);
    ui_draw_text_clip(FONT_SMALL, 770, 214, 202, C_TEXT_SEC, s4);

    /* Row 2 Left: 60-Sample CPU & RAM Real-Time Chart */
    ui_fill_glass(40, 252, 464, 440, 16, (Color){10, 14, 24, 230}, C_GLASS_RIM);
    ui_draw_text(FONT_MED, 58, 268, C_TEXT_PRI, "CPU USAGE & MEMORY CHART");
    ui_draw_text(FONT_MONO, 358, 270, ac1, "■ CPU%");
    ui_draw_text(FONT_MONO, 428, 270, ac2, "- RAM%");

    int gx = 58, gy = 304, gw = 428, gh = 310;
    for (int p = 0; p <= 4; p++) {
        int ly = gy + (gh * p) / 4;
        ui_draw_line(gx, ly, gx + gw, ly, (Color){255, 255, 255, 20});
        char pct_l[8];
        snprintf(pct_l, sizeof(pct_l), "%d%%", 100 - p * 25);
        ui_draw_text(FONT_SMALL, gx + 4, ly + 2, C_TEXT_DIM, pct_l);
    }
    draw_chart_trace(gx, gy, gw, gh, pt->hist_cpu, pt->hist_head, 100.0f, ac1, true);
    draw_chart_trace(gx, gy, gw, gh, pt->hist_ram, pt->hist_head, 100.0f, ac2, false);

    float avg_c = 0.0f, peak_c = 0.0f;
    for (int i = 0; i < PERF_HIST_LEN; i++) {
        avg_c += pt->hist_cpu[i];
        if (pt->hist_cpu[i] > peak_c) peak_c = pt->hist_cpu[i];
    }
    avg_c /= (float)PERF_HIST_LEN;
    char c_foot[96];
    snprintf(c_foot, sizeof(c_foot), "Avg %.1f%% • Peak %.0f%% • GPU %d%% • Swap %dMB",
             avg_c, peak_c, pt->gpu_load_pct, pt->swap_used_mb);
    ui_draw_text_clip(FONT_SMALL, 58, 634, 428, C_TEXT_SEC, c_foot);
    ui_draw_text(FONT_SMALL, 58, 660, C_TEXT_DIM, "[X] Cycle CPU Performance / Ondemand");

    /* Row 2 Right Top: FPS History Curve */
    ui_fill_glass(516, 252, 468, 212, 16, (Color){10, 14, 24, 230}, C_GLASS_RIM);
    ui_draw_text(FONT_MED, 534, 266, C_TEXT_PRI, "FPS STABILITY");
    const char *fps_c_s = (app->settings.ui_fps_mode == 1) ? "30 FPS CAP" : (app->settings.ui_fps_mode == 2 ? "UNLOCKED" : "60 FPS CAP");
    int fcw = ui_text_width(FONT_MONO, fps_c_s);
    ui_draw_text(FONT_MONO, 966 - fcw, 268, C_GREEN, fps_c_s);
    int fhx = 966 - fcw - 48;
    draw_ios_toggle(fhx, 265, 36, 18, app->mon_fps_anim, false);
    const char *hud_l = "HUD [Y]";
    ui_draw_text(FONT_SMALL, fhx - ui_text_width(FONT_SMALL, hud_l) - 6, 268,
                 app->settings.show_fps ? C_GREEN : C_TEXT_DIM, hud_l);

    int fx = 534, fy = 298, fw = 432, fh = 128;
    ui_draw_line(fx, fy, fx + fw, fy, (Color){255, 255, 255, 20});
    ui_draw_line(fx, fy + fh / 2, fx + fw, fy + fh / 2, (Color){255, 255, 255, 20});
    ui_draw_line(fx, fy + fh, fx + fw, fy + fh, (Color){255, 255, 255, 28});
    draw_chart_trace(fx, fy, fw, fh, pt->hist_fps, pt->hist_head, 70.0f, C_GREEN, true);
    ui_draw_text(FONT_SMALL, 534, 436, C_TEXT_DIM, "[◀/▶] UI FPS Cap • [Y] Toggle Game FPS HUD");

    /* Row 2 Right Bottom: Wi-Fi Signal Strength & Net Throughput Speed */
    ui_fill_glass(516, 476, 468, 216, 16, (Color){10, 14, 24, 230}, C_GLASS_RIM);
    ui_draw_text(FONT_MED, 534, 490, C_TEXT_PRI, "NETWORK SPEED & SIGNAL");
    char net_pk[32];
    snprintf(net_pk, sizeof(net_pk), "Peak %.0f KB/s", pt->net_peak_kbps);
    ui_draw_text(FONT_MONO, 966 - ui_text_width(FONT_MONO, net_pk), 492, ac1, net_pk);

    ui_fill_rrect(534, 520, 432, 10, 5, (Color){255, 255, 255, 20});
    ui_fill_rrect(534, 520, (432 * pt->wifi_sig_pct) / 100, 10, 5, app->sys.wifi_up ? C_GREEN : C_TEXT_DIM);

    int nx = 534, ny = 540, nw = 432, nh = 112;
    ui_draw_line(nx, ny + nh, nx + nw, ny + nh, (Color){255, 255, 255, 24});
    float peak_k = pt->net_peak_kbps > 10.0f ? pt->net_peak_kbps : 50.0f;
    draw_chart_trace(nx, ny, nw, nh, pt->hist_rx, pt->hist_head, peak_k, ac1, true);
    draw_chart_trace(nx, ny, nw, nh, pt->hist_tx, pt->hist_head, peak_k, C_GOLD, false);
    char net_foot[96];
    snprintf(net_foot, sizeof(net_foot), "%.16s (%ddBm) • Rx %.1f • Tx %.1f KB/s",
             app->sys.wifi_ssid, pt->wifi_dbm, pt->net_rx_kbps, pt->net_tx_kbps);
    ui_draw_text_clip(FONT_SMALL, 534, 662, 432, C_TEXT_SEC, net_foot);
}

static void render_sys_controls(AppState *app, Color ac1, Color ac2) {
    bool foc_tune = (app->ctrl_focus == 0);
    bool foc_btns = (app->ctrl_focus == 1);

    /* Left Panel: Live Sticks + Scope + Sensitivity + Vibration */
    ui_fill_glass(40, 138, 432, 554, 16, (Color){12, 16, 28, 225}, foc_tune ? ac1 : C_GLASS_RIM);
    ui_draw_text(FONT_MED, 58, 152, C_TEXT_PRI, "STICKS, SENSITIVITY & HAPTICS");

    /* Live Analog Stick Deadzone & Deflection Tester */
    const int cx[2] = {152, 360};
    const int cy = 224;
    const float sx[2] = {app->stick_lx, app->stick_rx};
    const float sy[2] = {app->stick_ly, app->stick_ry};
    const char *slbl[2] = {"LEFT STICK", "RIGHT STICK"};
    int dz_r = (46 * app->settings.deadzone_pct) / 100;
    if (dz_r < 3) dz_r = 3;
    for (int i = 0; i < 2; i++) {
        ui_draw_circle(cx[i], cy, 46, (Color){24, 30, 48, 255});
        ui_draw_circle(cx[i], cy, dz_r, (Color){ac1.r, ac1.g, ac1.b, 55});
        int dx = (int)(sx[i] * 38.0f), dy = (int)(sy[i] * 38.0f);
        ui_draw_line(cx[i], cy, cx[i] + dx, cy + dy, ac2);
        ui_draw_circle(cx[i] + dx, cy + dy, 8, (fabsf(sx[i]) > 0.01f || fabsf(sy[i]) > 0.01f) ? ac1 : C_TEXT_PRI);
        ui_draw_text(FONT_SMALL, cx[i] - ui_text_width(FONT_SMALL, slbl[i]) / 2, cy + 54, C_TEXT_DIM, slbl[i]);
    }

    const char *scope_name = (app->ctrl_scope_idx == 0)
        ? "Universal (All Games)"
        : app->lib.systems[app->ctrl_scope_idx - 1].fullname;
    const char *rep_names[3] = {"Fast (55ms)", "Normal (90ms)", "Relaxed (140ms)"};
    const char *t_lbl[5] = {
        "Remap Target Scope",
        "Vibration Intensity",
        "Analog Deadzone",
        "Stick Sensitivity",
        "Button Repeat Speed"
    };
    char t_val[5][64];
    snprintf(t_val[0], 64, "< %.18s >", scope_name);
    snprintf(t_val[1], 64, "< %d%% >", app->settings.rumble_pct);
    snprintf(t_val[2], 64, "< %d%% >", app->settings.deadzone_pct);
    snprintf(t_val[3], 64, "< %d%% >", app->settings.stick_sens_pct);
    snprintf(t_val[4], 64, "< %s >", rep_names[app->settings.btn_repeat_spd % 3]);

    for (int i = 0; i < 5; i++) {
        int ry = 304 + i * 66;
        bool sel = (foc_tune && app->ctrl_tune_sel == i);
        ui_fill_glass(56, ry, 400, 56, 11,
                      sel ? (Color){ac1.r, ac1.g, ac1.b, 40} : (Color){18, 24, 38, 220},
                      sel ? ac1 : C_GLASS_RIM);
        ui_draw_text(FONT_SMALL, 70, ry + 10, C_TEXT_SEC, t_lbl[i]);
        ui_draw_text_clip(FONT_MED, 70, ry + 30, 370, sel ? ac1 : C_TEXT_PRI, t_val[i]);
    }
    if (app->ctrl_scope_idx > 0) {
        ui_draw_text_clip(FONT_SMALL, 58, 650, 396, app->scope_remap.overridden ? C_GREEN : C_TEXT_DIM,
                          app->scope_remap.overridden ? "SYSTEM OVERRIDE ACTIVE [Y: Clear]" : "INHERITING UNIVERSAL [B: Edit Right]");
    } else {
        ui_draw_text_clip(FONT_SMALL, 58, 650, 396, C_TEXT_SEC, "[X] Test Vibration • [B] Edit Buttons ->");
    }

    /* Right Panel: 12-Button Remapping Matrix */
    ui_fill_glass(484, 138, 500, 554, 16, (Color){12, 16, 28, 225}, foc_btns ? ac1 : C_GLASS_RIM);
    char hdr_r[64];
    snprintf(hdr_r, sizeof(hdr_r), "REMAP: %.24s", scope_name);
    ui_draw_text_clip(FONT_MED, 502, 152, 464, C_TEXT_PRI, hdr_r);

    const ButtonRemap *rm = (app->ctrl_scope_idx == 0) ? &app->uni_remap : &app->scope_remap;
    static const int def_ids[REMAP_BTN_COUNT] = {1, 0, 2, 3, 4, 5, 6, 7, 12, 13, 14, 15};

    for (int i = 0; i < REMAP_BTN_COUNT; i++) {
        int col = i % 2, row = i / 2;
        int bx = 502 + col * 236;
        int by = 186 + row * 74;
        bool sel = (foc_btns && app->ctrl_btn_sel == i);
        bool custom = (rm->phys_btn[i] != def_ids[i]);
        ui_fill_glass(bx, by, 226, 64, 11,
                      sel ? (Color){ac1.r, ac1.g, ac1.b, 42} : (Color){18, 24, 38, 220},
                      (app->ctrl_capturing && sel) ? C_GOLD : (sel ? ac1 : (custom ? ac2 : C_GLASS_RIM)));

        ui_draw_text(FONT_SMALL, bx + 12, by + 10, custom ? ac2 : C_TEXT_SEC, sys_remap_btn_name(i));
        const char *pval = (app->ctrl_capturing && sel) ? "PRESS PHYSICAL BTN..." : sys_phys_btn_name(rm->phys_btn[i]);
        ui_draw_text_clip(FONT_MED, bx + 12, by + 33, 202,
                          (app->ctrl_capturing && sel) ? C_GOLD : (sel ? ac1 : C_TEXT_PRI), pval);
    }

    const char *bfoot = app->ctrl_capturing
        ? "Press any button on handheld to bind (D-Pad/FN safe)"
        : "[A] Bind • [X] Flip A/B X/Y • [Y] Reset Scope";
    ui_draw_text_clip(FONT_SMALL, 502, 650, 464, app->ctrl_capturing ? C_GOLD : C_TEXT_SEC, bfoot);
}

static void render_system(AppState *app, Color ac1, Color ac2) {
    ui_fill_glass(24, 78, 976, 632, 18, C_GLASS_BG, C_GLASS_RIM);

    /* Sub-tab Pills inside System Console */
    const char *stabs[3] = {"1. Settings (34)", "2. Live Perf & Network", "3. Controls & Remap"};
    int sx = 40;
    for (int i = 0; i < 3; i++) {
        int sw = 304;
        bool sel = (app->sys_subtab == i);
        ui_fill_glass(sx, 90, sw, 36, 10,
                      sel ? (Color){ac1.r, ac1.g, ac1.b, 46} : (Color){12, 16, 28, 220},
                      sel ? ac1 : C_GLASS_RIM);
        int tw = ui_text_width(FONT_MONO, stabs[i]);
        ui_draw_text(FONT_MONO, sx + (sw - tw) / 2, 101, sel ? C_TEXT_PRI : C_TEXT_SEC, stabs[i]);
        sx += sw + 16;
    }

    if (app->sys_subtab == 1) { render_sys_monitor(app, ac1, ac2); return; }
    if (app->sys_subtab == 2) { render_sys_controls(app, ac1, ac2); return; }

    static const char *cats[SYS_SETTING_COUNT] = {
        "NET", "NET", "NET",
        "DSP", "DSP", "DSP", "DSP", "DSP", "DSP",
        "AUD", "AUD", "AUD",
        "INP", "INP", "INP", "INP", "INP", "INP",
        "FPS", "FPS", "FPS",
        "GAM", "GAM", "GAM", "GAM",
        "PRF", "PRF",
        "LIB", "LIB", "LIB",
        "SYS", "SYS", "PWR", "PWR"
    };
    static const char *labels[SYS_SETTING_COUNT] = {
        "Wi-Fi Network Manager (Scan & Connect)",
        "SSH Remote Shell Access",
        "Sync Clock via Internet (NTP)",
        "Screen Backlight Brightness",
        "Idle Screen Auto-Dim Timer (ES Saver)",
        "Ambient Obsidian Glow Level",
        "Top Bar Clock Display",
        "Top Bar Battery Indicator",
        "Startup Landing Tab",
        "Master Audio Volume (Safe RK817)",
        "Audio Output Route (Mute-Switch)",
        "Background Menu Music",
        "Vibration / Rumble Intensity",
        "UI Haptic Feedback (Menu Clicks)",
        "Analog Stick Deadzone",
        "Analog Stick Sensitivity",
        "D-Pad & Button Tap/Repeat Speed",
        "Universal & Per-Game Button Remap",
        "UI & Frame Pacing Mode (FPS)",
        "In-Game & OS FPS Counter HUD",
        "Emulator Fast-Forward Speed Cap",
        "Quick Mode (Auto-Save & Auto-Load)",
        "Rewind (Instant Time-Back in Games)",
        "Default Game Aspect Ratio",
        "2D Scaling Filter & Shaders",
        "CPU Governor Profile",
        "Mali-G31 GPU Performance Lock",
        "Game Library Sort Order",
        "Default Library Layout Style",
        "Rescan Games, Ports & Media",
        "Clear Thumbnail & Cover Cache",
        "Switch Boot Launcher (DLIIIV / ES)",
        "Reboot Console",
        "Power Off Console"
    };

    const char *start_names[5] = {"Home", "Library", "Ports", "Home", "Music"};
    int st_idx = (app->settings.startup_tab >= 0 && app->settings.startup_tab < 5) ? app->settings.startup_tab : 0;
    const char *glow_names[3] = {"Subtle", "Vivid", "Max"};
    const char *rep_names[3] = {"Fast", "Normal", "Relaxed"};
    const char *fps_names[3] = {"60 FPS Smooth", "30 FPS Saver", "Unlocked"};
    const char *ff_names[4] = {"Unlimited", "2.0x Speed", "3.0x Speed", "4.0x Speed"};
    const char *asp_names[4] = {"Core Auto", "4:3 Classic", "1024x768 Full", "Integer Crisp"};
    const char *shd_names[3] = {"Sharp-Bilinear", "Smooth Bilinear", "Raw Pixels"};

    bool is_bool[SYS_SETTING_COUNT] = {false};
    bool bool_state[SYS_SETTING_COUNT] = {false};
    is_bool[1]  = true; bool_state[1]  = app->sys.ssh_active;
    is_bool[7]  = true; bool_state[7]  = app->settings.show_battery;
    is_bool[11] = true; bool_state[11] = app->settings.bg_music;
    is_bool[13] = true; bool_state[13] = app->settings.ui_haptics;
    is_bool[19] = true; bool_state[19] = app->settings.show_fps;
    is_bool[21] = true; bool_state[21] = app->settings.quick_mode;
    is_bool[22] = true; bool_state[22] = app->settings.rewind_enabled;
    is_bool[26] = true; bool_state[26] = app->settings.gpu_perf;

    char vals[SYS_SETTING_COUNT][96];
    if (app->sys.wifi_up) snprintf(vals[0], 96, "%s (%s)", app->sys.wifi_ssid, app->sys.wifi_ip[0] ? app->sys.wifi_ip : "OK");
    else                  snprintf(vals[0], 96, "Offline - [A] Connect");
    snprintf(vals[1], 96, "%s", app->sys.ssh_active ? "Port 22" : "OFF");
    snprintf(vals[2], 96, "%s - [A] Sync", app->sys.clock_str);
    snprintf(vals[3], 96, "< %d%% >", app->sys.brightness_pct);
    if (app->settings.dim_timer_min > 0) snprintf(vals[4], 96, "< %d min >", app->settings.dim_timer_min);
    else snprintf(vals[4], 96, "< Off >");
    snprintf(vals[5], 96, "< %s >", glow_names[app->settings.glow_level % 3]);
    snprintf(vals[6], 96, "< %s >", !app->settings.show_clock ? "Hidden" : (app->settings.clock_24h ? "Show 24h" : "Show 12h"));
    snprintf(vals[7], 96, "%s", app->settings.show_battery ? "ON" : "OFF");
    snprintf(vals[8], 96, "< %s >", start_names[st_idx]);
    snprintf(vals[9], 96, "< %d%% >", app->sys.volume_pct);
    snprintf(vals[10], 96, "< %s >", strcmp(app->sys.audio_path, "HP") == 0 ? "Headphones" : "Stereo SPK");
    snprintf(vals[11], 96, "%s", app->settings.bg_music ? "ON" : "OFF");
    snprintf(vals[12], 96, "< %d%% >", app->settings.rumble_pct);
    snprintf(vals[13], 96, "%s", app->settings.ui_haptics ? "ON" : "OFF");
    snprintf(vals[14], 96, "< %d%% >", app->settings.deadzone_pct);
    snprintf(vals[15], 96, "< %d%% >", app->settings.stick_sens_pct);
    snprintf(vals[16], 96, "< %s >", rep_names[app->settings.btn_repeat_spd % 3]);
    snprintf(vals[17], 96, "Press [A] Open Mapper");
    snprintf(vals[18], 96, "< %s >", fps_names[app->settings.ui_fps_mode % 3]);
    snprintf(vals[19], 96, "%s", app->settings.show_fps ? "HUD ON" : "OFF");
    snprintf(vals[20], 96, "< %s >", ff_names[app->settings.ff_speed % 4]);
    snprintf(vals[21], 96, "%s", app->settings.quick_mode ? "Auto S/L" : "OFF");
    snprintf(vals[22], 96, "%s", app->settings.rewind_enabled ? "ON" : "OFF");
    snprintf(vals[23], 96, "< %s >", asp_names[app->settings.aspect_mode % 4]);
    snprintf(vals[24], 96, "< %s >", shd_names[app->settings.shader_mode % 3]);
    snprintf(vals[25], 96, "< %s >", app->sys.gov_mode);
    snprintf(vals[26], 96, "%s", app->settings.gpu_perf ? "520 MHz" : "Dynamic");
    snprintf(vals[27], 96, "< %s >", app->settings.sort_fav_first ? "Favorites First" : "A-Z Alpha");
    snprintf(vals[28], 96, "< %s >", app->settings.default_grid ? "Boxart Grid" : "Detailed List");
    snprintf(vals[29], 96, "%d Games • %d Audio", app->lib.game_count, app->media.track_count);
    snprintf(vals[30], 96, "[A] Clear Caches");
    snprintf(vals[31], 96, "%s", app->sys.use_es ? "Legacy ES Next" : "DLIIIV OS");
    snprintf(vals[32], 96, "Restart Console");
    snprintf(vals[33], 96, "Safe Shutdown");

    int vis = 8, row_h = 68;
    float tscroll = 0.0f;
    if (app->sys_sel >= vis / 2) {
        int max_s = (SYS_SETTING_COUNT - vis) * row_h;
        tscroll = (float)((app->sys_sel - vis / 2) * row_h);
        if (tscroll > max_s) tscroll = (float)max_s;
    }
    app->sys_scroll += (tscroll - app->sys_scroll) * 0.25f;

    ui_set_clip(40, 140, 944, 552);
    {
        int tgt_sy = 144 + app->sys_sel * row_h - (int)app->sys_scroll;
        draw_gliding_bar(46, &app->sys_hl_y, tgt_sy, 932, 56, 12, ac1, true, !app->hl_inited);
    }
    for (int i = 0; i < SYS_SETTING_COUNT; i++) {
        int y = 144 + i * row_h - (int)app->sys_scroll;
        if (y + row_h < 135 || y > 700) continue;
        bool sel = (app->sys_sel == i);
        Color cat_col = (i < 3) ? ac1 : ((i >= 32) ? C_GOLD : (i >= 12 && i <= 26 ? ac2 : C_TEXT_DIM));
        if (!sel) ui_fill_glass(46, y, 932, 56, 12, (Color){12, 16, 28, 205}, C_GLASS_RIM);

        int cw = ui_text_width(FONT_SMALL, cats[i]) + 14;
        ui_fill_rrect(62, y + 16, cw, 24, 6, (Color){cat_col.r, cat_col.g, cat_col.b, 32});
        ui_draw_text(FONT_SMALL, 69, y + 21, cat_col, cats[i]);

        int vw = ui_text_width(FONT_MONO, vals[i]);
        int right_reserved = is_bool[i] ? (vw + 68) : vw;
        int max_lbl = 946 - right_reserved - (62 + cw + 22);
        ui_draw_text_clip(FONT_MED, 62 + cw + 14, y + 19, max_lbl, sel ? C_TEXT_PRI : C_TEXT_SEC, labels[i]);

        if (is_bool[i]) {
            Color vc = bool_state[i] ? C_GREEN : C_TEXT_DIM;
            ui_draw_text(FONT_MONO, 956 - 52 - 12 - vw, y + 20, vc, vals[i]);
            draw_ios_toggle(956 - 52, y + 14, 52, 28, app->sys_toggle_anim[i], sel);
        } else {
            Color vc = (i == 0 && app->sys.wifi_up) ? C_GREEN
                       : ((i >= 32) ? C_GOLD : (sel ? ac1 : C_TEXT_PRI));
            ui_draw_text(FONT_MONO, 956 - vw, y + 20, vc, vals[i]);
        }
    }
    ui_clear_clip();
}

static void render_wifi_modal(AppState *app, Color ac1, Color ac2) {
    ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){4, 6, 12, 200});

    if (app->wifi_modal == 1) {
        /* Wi-Fi Network Scanner List */
        ui_fill_glass(132, 94, 760, 560, 20, C_GLASS_ALT, ac1);
        ui_draw_text(FONT_TITLE, 164, 120, C_TEXT_PRI, "WI-FI NETWORK SCANNER");
        char status_s[96];
        if (app->sys.wifi_up) snprintf(status_s, sizeof(status_s), "CONNECTED: %s • %s", app->sys.wifi_ssid, app->sys.wifi_ip);
        else snprintf(status_s, sizeof(status_s), "STATUS: OFFLINE • SELECT NETWORK & PRESS [A]");
        ui_draw_text_clip(FONT_SMALL, 164, 152, 696, app->sys.wifi_up ? C_GREEN : C_TEXT_SEC, status_s);

        if (app->wifi_count <= 0) {
            ui_draw_text(FONT_MED, 164, 240, C_TEXT_PRI, "No Wi-Fi networks detected.");
            ui_draw_text(FONT_BODY, 164, 274, C_TEXT_SEC, "Press [X] to trigger a fresh rk915 scan, or [B] to close.");
            return;
        }

        int vis = 8, rh = 54;
        float tw = 0.0f;
        if (app->wifi_sel >= vis / 2 && app->wifi_count > vis) {
            int max_s = (app->wifi_count - vis) * rh;
            tw = (float)((app->wifi_sel - vis / 2) * rh);
            if (tw > max_s) tw = (float)max_s;
        }
        app->wifi_scroll += (tw - app->wifi_scroll) * 0.28f;

        ui_set_clip(154, 186, 716, 444);
        for (int i = 0; i < app->wifi_count; i++) {
            const WifiNet *w = &app->wifi_nets[i];
            int y = 192 + i * rh - (int)app->wifi_scroll;
            if (y + rh < 180 || y > 640) continue;
            bool sel = (app->wifi_sel == i);
            ui_fill_glass(164, y, 696, 46, 10,
                          sel ? (Color){ac1.r, ac1.g, ac1.b, 42} : (Color){10, 14, 24, 220},
                          sel ? ac1 : (w->active ? C_GREEN : C_GLASS_RIM));

            char sig_s[32];
            snprintf(sig_s, sizeof(sig_s), "%s%d%% • %s", w->active ? "✓ " : "", w->signal, w->sec[0] ? w->sec : "OPEN");
            int sw = ui_text_width(FONT_MONO, sig_s);
            ui_draw_text_clip(FONT_MED, 182, y + 14, 660 - sw - 20, w->active ? C_GREEN : C_TEXT_PRI, w->ssid);
            ui_draw_text(FONT_MONO, 842 - sw, y + 15, w->signal >= 65 ? C_GREEN : (w->signal >= 35 ? C_GOLD : C_RED), sig_s);
        }
        ui_clear_clip();
    } else if (app->wifi_modal == 2) {
        /* GamePad On-Screen Virtual Keyboard for Wi-Fi Password */
        const char *ssid = (app->wifi_sel >= 0 && app->wifi_sel < app->wifi_count) ? app->wifi_nets[app->wifi_sel].ssid : "";
        ui_fill_glass(102, 92, 820, 576, 20, C_GLASS_ALT, ac1);

        char hdr[96];
        snprintf(hdr, sizeof(hdr), "CONNECT TO: %.28s", ssid);
        ui_draw_text(FONT_TITLE, 134, 118, C_TEXT_PRI, hdr);
        const char *sh_lbl = app->kb_shift ? "CAPS / SYMBOLS ON [Y]" : "lowercase [Y: Shift]";
        ui_draw_text(FONT_SMALL, 890 - ui_text_width(FONT_SMALL, sh_lbl), 124, app->kb_shift ? ac2 : C_TEXT_SEC, sh_lbl);

        /* Password Display Box */
        ui_fill_glass(134, 158, 756, 52, 12, (Color){10, 14, 24, 245}, ac1);
        char masked[96];
        if (app->wifi_pass_show) {
            snprintf(masked, sizeof(masked), "%s_", app->wifi_pass);
        } else {
            size_t len = strlen(app->wifi_pass);
            if (len > 62) len = 62;
            for (size_t i = 0; i < len; i++) masked[i] = '*';
            masked[len] = '_';
            masked[len + 1] = '\0';
        }
        ui_draw_text_clip(FONT_TITLE, 152, 172, 620, C_TEXT_PRI, masked);
        const char *vis_lbl = app->wifi_pass_show ? "HIDE [Sel]" : "SHOW [Sel]";
        ui_draw_text(FONT_SMALL, 874 - ui_text_width(FONT_SMALL, vis_lbl), 178, ac1, vis_lbl);

        /* 4 Rows x 12 Character Keys + Row 4 Action Bar (6 Buttons) */
        static const char *rows_lo[4] = {
            "1234567890-_",
            "qwertyuiop@#",
            "asdfghjkl./:",
            "zxcvbnm*+=~!"
        };
        static const char *rows_hi[4] = {
            "!@#$%^&*()-+",
            "QWERTYUIOP[]",
            "ASDFGHJKL?;\\",
            "ZXCVBNM,<>/|"
        };
        for (int r = 0; r < 4; r++) {
            const char *row_str = app->kb_shift ? rows_hi[r] : rows_lo[r];
            for (int c = 0; c < 12; c++) {
                int kx = 134 + c * 63;
                int ky = 230 + r * 66;
                bool sel = (app->kb_row == r && app->kb_col == c);
                ui_fill_glass(kx, ky, 58, 56, 10,
                              sel ? ac1 : (Color){16, 22, 36, 235},
                              sel ? C_TEXT_PRI : C_GLASS_RIM);
                char ks[2] = {row_str[c], '\0'};
                int kw = ui_text_width(FONT_TITLE, ks);
                ui_draw_text(FONT_TITLE, kx + (58 - kw) / 2, ky + 17, sel ? (Color){8, 12, 20, 255} : C_TEXT_PRI, ks);
            }
        }

        /* Row 4: 6 Wide Action Keys */
        const char *acts[6] = {"SHIFT", "SPACE", "DEL", "SHOW", "CONNECT", "CANCEL"};
        int aw[6] = {104, 130, 96, 104, 180, 112};
        int ax = 134;
        for (int c = 0; c < 6; c++) {
            bool sel = (app->kb_row == 4 && app->kb_col == c);
            Color fill = sel ? (c == 4 ? C_GREEN : (c == 5 ? C_RED : ac1)) : (c == 4 ? (Color){42, 228, 148, 36} : (Color){16, 22, 36, 235});
            ui_fill_glass(ax, 512, aw[c], 54, 10, fill, sel ? C_TEXT_PRI : C_GLASS_RIM);
            int tw = ui_text_width(FONT_MED, acts[c]);
            ui_draw_text(FONT_MED, ax + (aw[c] - tw) / 2, 529, sel ? (Color){8, 12, 20, 255} : C_TEXT_PRI, acts[c]);
            ax += aw[c] + 6;
        }
        const char *kb_tip = "Gamepad: [A] Press Key • [Start] Connect • [B] Delete / Back";
        ui_draw_text(FONT_SMALL, 512 - ui_text_width(FONT_SMALL, kb_tip) / 2, 600, C_TEXT_DIM, kb_tip);
    }
}

static void draw_obsidian_crest(int cx, int cy, int r, double t, float alpha_f, Color ac1, Color ac2);

static void render_power_splash_menu(const AppState *app, Color ac1, Color ac2) {
    float pa = ease_out_cubic(app->power_anim);
    if (pa < 0.02f) return;
    int dy = (int)lroundf((1.0f - pa) * 28.0f);

    ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){4, 6, 12, (uint8_t)(218.0f * pa)});
    ui_draw_glow(280, 220 + dy, 320, scale_alpha(ac1, 0.24f * pa));
    ui_draw_glow(744, 540 + dy, 320, scale_alpha(ac2, 0.22f * pa));

    int px = 112, py = 72 + dy, pw = 800, ph = 624;
    ui_fill_glass(px, py, pw, ph, 26, scale_alpha(C_GLASS_ALT, pa), scale_alpha(ac1, 0.72f * pa));

    draw_obsidian_crest(px + 54, py + 52, 24, app->anim_t, pa, ac1, ac2);
    ui_draw_text(FONT_HERO, px + 94, py + 28, scale_alpha(C_TEXT_PRI, pa), "POWER & SYSTEM MENU");

    char ctx[140];
    Color ctx_col = C_TEXT_SEC;
    if (app->power_from_game && app->power_last_game_idx >= 0 && app->power_last_game_idx < app->lib.game_count) {
        const char *gname = app->lib.games[app->power_last_game_idx].name;
        snprintf(ctx, sizeof(ctx), "%s: %.46s", app->power_from_frozen ? "Recovered Frozen Game" : "Active Game", gname);
        ctx_col = app->power_from_frozen ? C_GOLD : ac1;
    } else {
        snprintf(ctx, sizeof(ctx), "R36 Ultra X  •  Hold Power > 4s Anytime");
    }
    ui_draw_text_clip(FONT_MONO, px + 94, py + 64, 440, scale_alpha(ctx_col, pa), ctx);

    char stat_s[48];
    snprintf(stat_s, sizeof(stat_s), "%s%d%%  •  %d°C  •  %s",
             app->sys.battery_charging ? "⚡" : "", app->sys.battery_pct,
             app->sys.cpu_temp_c, app->sys.clock_str);
    int sw = ui_text_width(FONT_SMALL, stat_s) + 18;
    ui_fill_rrect(px + pw - 26 - sw, py + 34, sw, 28, 8, (Color){255, 255, 255, (uint8_t)(20.0f * pa)});
    ui_draw_text(FONT_SMALL, px + pw - 26 - sw + 9, py + 41, scale_alpha(C_TEXT_PRI, pa), stat_s);

    const char *icons[6], *titles[6], *subs[6];
    Color cols[6];
    int rgb_slot = app->power_from_game ? 5 : 4;
    bool rgb_on = (app->rgb.style != RGB_STYLE_OFF);

    if (app->power_from_game) {
        icons[0] = "▶"; titles[0] = "RELOAD GAME";  subs[0] = "Restart cleanly";      cols[0] = ac1;
        icons[1] = "■"; titles[1] = "HOME MENU";    subs[1] = "Exit to DLIIIV OS";    cols[1] = C_GREEN;
        icons[2] = "•"; titles[2] = "SLEEP MODE";   subs[2] = "Instant standby";      cols[2] = ac2;
        icons[3] = "→"; titles[3] = "RESTART";      subs[3] = "Reboot console";       cols[3] = C_GOLD;
        icons[4] = "⚡"; titles[4] = "POWER OFF";   subs[4] = "Safe shutdown";        cols[4] = C_RED;
        icons[5] = "★"; titles[5] = "RGB LIGHTS";   subs[5] = rgb_on ? "Currently ON" : "Currently OFF"; cols[5] = ac1;
    } else {
        icons[0] = "▶"; titles[0] = "RESUME";       subs[0] = "Back to DLIIIV OS";    cols[0] = ac1;
        icons[1] = "•"; titles[1] = "SLEEP MODE";   subs[1] = "Instant standby";      cols[1] = ac2;
        icons[2] = "→"; titles[2] = "RESTART";      subs[2] = "Reboot console";       cols[2] = C_GOLD;
        icons[3] = "⚡"; titles[3] = "POWER OFF";   subs[3] = "Safe shutdown";        cols[3] = C_RED;
        icons[4] = "★"; titles[4] = "RGB LIGHTS";   subs[4] = rgb_on ? "Currently ON" : "Currently OFF"; cols[4] = ac1;
        icons[5] = "▲"; titles[5] = "LAUNCHER";     subs[5] = app->sys.use_es ? "Switch to DLIIIV" : "Switch to ES"; cols[5] = C_TEXT_SEC;
    }

    int gx0 = px + 30, gy0 = py + 114, cw = 236, ch = 146, gap_x = 16, gap_y = 16;
    for (int i = 0; i < 6; i++) {
        int c = i % 3, r = i / 3;
        int cx = gx0 + c * (cw + gap_x);
        int cy = gy0 + r * (ch + gap_y);
        bool sel = (app->power_sel == i);
        Color kc = cols[i];

        if (sel) {
            ui_draw_glow(cx + cw / 2, cy + ch / 2, 130, scale_alpha(kc, 0.34f * pa));
        }
        Color fill = sel ? (Color){kc.r, kc.g, kc.b, (uint8_t)(46.0f * pa)}
                         : (Color){16, 22, 36, (uint8_t)(225.0f * pa)};
        Color rim = sel ? scale_alpha(breath_border(kc, app->anim_t, 185, 255), pa)
                        : scale_alpha(C_GLASS_RIM, pa);
        ui_fill_glass(cx, cy, cw, ch, 18, fill, rim);

        ui_fill_rrect(cx + 18, cy + 18, 42, 42, 12, (Color){kc.r, kc.g, kc.b, (uint8_t)((sel ? 82.0f : 36.0f) * pa)});
        int iw = ui_text_width(FONT_TITLE, icons[i]);
        ui_draw_text(FONT_TITLE, cx + 18 + (42 - iw) / 2, cy + 27, scale_alpha(sel ? C_TEXT_PRI : kc, pa), icons[i]);

        if (i == rgb_slot) {
            draw_ios_toggle(cx + cw - 70, cy + 26, 52, 26, rgb_on ? 1.0f : 0.0f, sel);
        }

        ui_draw_text_clip(FONT_TITLE, cx + 18, cy + 78, cw - 36, scale_alpha(C_TEXT_PRI, pa), titles[i]);
        ui_draw_text_clip(FONT_BODY, cx + 18, cy + 110, cw - 36, scale_alpha(sel ? C_TEXT_PRI : C_TEXT_SEC, pa), subs[i]);
    }

    int bx = px + 30, by = py + 446, bw = pw - 60, bh = 58;
    ui_fill_glass(bx, by, bw, bh, 16, (Color){14, 19, 32, (uint8_t)(230.0f * pa)}, scale_alpha(C_GLASS_RIM, pa));
    ui_draw_text(FONT_MED, bx + 20, by + 19, scale_alpha(C_TEXT_PRI, pa), "DISPLAY BRIGHTNESS");
    char br_s[16];
    snprintf(br_s, sizeof(br_s), "%d%%", app->sys.brightness_pct);
    ui_draw_text(FONT_MONO, bx + 220, by + 20, scale_alpha(ac1, pa), br_s);

    int track_x = bx + 286, track_w = 340, track_y = by + 23;
    ui_fill_rrect(track_x, track_y, track_w, 12, 6, (Color){255, 255, 255, (uint8_t)(28.0f * pa)});
    int fill_w = (track_w * app->sys.brightness_pct) / 100;
    if (fill_w < 12) fill_w = 12;
    ui_fill_rrect(track_x, track_y, fill_w, 12, 6, scale_alpha(ac1, pa));
    ui_draw_text(FONT_SMALL, bx + bw - 92, by + 21, scale_alpha(C_TEXT_SEC, pa), "L1- / R1+");

    int lx = px + 72, ly = py + 544;
    lx += draw_key_pill(lx, ly, "Stick/D-Pad", "Navigate", ac1);
    lx += draw_key_pill(lx, ly, "A", "Confirm", ac1);
    lx += draw_key_pill(lx, ly, "L1/R1", "Brightness", ac1);
    draw_key_pill(lx, ly, "B", "Close", ac1);
}

static void render_crash_reload_modal(const AppState *app, Color ac1, Color ac2) {
    (void)ac2;
    float ca = ease_out_cubic(app->crash_anim);
    if (ca < 0.02f) return;
    int dy = (int)lroundf((1.0f - ca) * 24.0f);

    Color wcol = app->crash_info.was_frozen ? C_GOLD : C_RED;
    ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){4, 6, 12, (uint8_t)(205.0f * ca)});
    ui_draw_glow(512, 360 + dy, 300, scale_alpha(wcol, 0.25f * ca));

    int mx = 172, my = 174 + dy, mw = 680, mh = 420;
    ui_fill_glass(mx, my, mw, mh, 24, scale_alpha(C_GLASS_ALT, ca), scale_alpha(wcol, 0.85f * ca));

    const char *badge = app->crash_info.was_frozen ? "GAME FROZE"
                      : (app->crash_info.term_sig > 0 ? "GAME CRASHED" : "GAME ISSUE");
    int badge_w = ui_text_width(FONT_MONO, badge) + 22;
    ui_fill_rrect(mx + 28, my + 24, badge_w, 26, 8, (Color){wcol.r, wcol.g, wcol.b, (uint8_t)(48.0f * ca)});
    ui_draw_rrect_border(mx + 28, my + 24, badge_w, 26, 8, scale_alpha(wcol, 0.85f * ca));
    ui_draw_text(FONT_MONO, mx + 39, my + 29, scale_alpha(wcol, ca), badge);

    const GameEntry *g = (app->crash_game_idx >= 0 && app->crash_game_idx < app->lib.game_count)
                       ? &app->lib.games[app->crash_game_idx] : NULL;
    int ax = mx + 28, ay = my + 68, aw = 136, ah = 176;
    ui_fill_rrect(ax, ay, aw, ah, 12, (Color){10, 14, 24, (uint8_t)(235.0f * ca)});
    draw_card_art(g ? g->img_path : "", ax + 6, ay + 6, aw - 12, ah - 12, 8, "★", app->anim_t, wcol, false);

    int tx = ax + aw + 24, tw = mw - (tx - mx) - 28;
    ui_draw_text_wrap(FONT_TITLE, tx, my + 68, tw, 2, 26, scale_alpha(C_TEXT_PRI, ca),
                      g ? g->name : "Interrupted Title");
    ui_draw_text_wrap(FONT_BODY, tx, my + 128, tw, 2, 21, scale_alpha(C_TEXT_SEC, ca),
                      app->crash_info.reason[0] ? app->crash_info.reason : "Game exited unexpectedly");
    if (app->crash_info.detail[0]) {
        ui_draw_text_clip(FONT_SMALL, tx, my + 180, tw, scale_alpha(C_TEXT_DIM, ca), app->crash_info.detail);
    }
    ui_draw_text(FONT_MED, tx, my + 220, scale_alpha(C_TEXT_PRI, ca), "Want to reload this game?");

    int bw = 276, bh = 62, by = my + 286;
    int bx_yea  = mx + 44;
    int bx_naah = mx + mw - 44 - bw;
    bool sel_yea  = (app->crash_sel == 0);
    bool sel_naah = (app->crash_sel != 0);

    if (sel_yea) {
        ui_draw_glow(bx_yea + bw / 2, by + bh / 2, 140, scale_alpha(ac1, 0.45f * ca));
    }
    Color y_bg  = sel_yea ? scale_alpha(ac1, ca) : (Color){20, 28, 44, (uint8_t)(235.0f * ca)};
    Color y_rim = sel_yea ? scale_alpha(breath_border(C_TEXT_PRI, app->anim_t, 190, 255), ca) : scale_alpha(C_GLASS_RIM, ca);
    ui_fill_glass(bx_yea, by, bw, bh, 14, y_bg, y_rim);
    int ytw = ui_text_width(FONT_TITLE, "Yea");
    ui_draw_text(FONT_TITLE, bx_yea + (bw - ytw) / 2, by + 11,
                 scale_alpha(sel_yea ? (Color){8, 12, 20, 255} : C_TEXT_PRI, ca), "Yea");
    const char *ysub = "Clean & Reload Game";
    ui_draw_text(FONT_SMALL, bx_yea + (bw - ui_text_width(FONT_SMALL, ysub)) / 2, by + 39,
                 scale_alpha(sel_yea ? (Color){14, 24, 38, 225} : C_TEXT_SEC, ca), ysub);

    if (sel_naah) {
        ui_draw_glow(bx_naah + bw / 2, by + bh / 2, 140, scale_alpha(C_RED, 0.35f * ca));
    }
    Color n_bg  = sel_naah ? scale_alpha(C_RED, ca) : (Color){20, 28, 44, (uint8_t)(235.0f * ca)};
    Color n_rim = sel_naah ? scale_alpha(breath_border(C_TEXT_PRI, app->anim_t, 190, 255), ca) : scale_alpha(C_GLASS_RIM, ca);
    ui_fill_glass(bx_naah, by, bw, bh, 14, n_bg, n_rim);
    int ntw = ui_text_width(FONT_TITLE, "Naah");
    ui_draw_text(FONT_TITLE, bx_naah + (bw - ntw) / 2, by + 11,
                 scale_alpha(sel_naah ? (Color){8, 12, 20, 255} : C_TEXT_PRI, ca), "Naah");
    const char *nsub = "Back to DLIIIV OS";
    ui_draw_text(FONT_SMALL, bx_naah + (bw - ui_text_width(FONT_SMALL, nsub)) / 2, by + 39,
                 scale_alpha(sel_naah ? (Color){24, 12, 16, 225} : C_TEXT_SEC, ca), nsub);

    const char *tip = "Left / Right: Choose  •  A: Confirm  •  B: Naah";
    ui_draw_text(FONT_SMALL, mx + (mw - ui_text_width(FONT_SMALL, tip)) / 2, my + mh - 36,
                 scale_alpha(C_TEXT_SEC, ca), tip);
}

void ui_render_app(AppState *app) {
    bool snap = !app->toggles_inited;
    app->toggles_inited = true;
    step_toggle_anim(&app->sys_toggle_anim[1],  app->sys.ssh_active, snap);
    step_toggle_anim(&app->sys_toggle_anim[7],  app->settings.show_battery, snap);
    step_toggle_anim(&app->sys_toggle_anim[11], app->settings.bg_music, snap);
    step_toggle_anim(&app->sys_toggle_anim[13], app->settings.ui_haptics, snap);
    step_toggle_anim(&app->sys_toggle_anim[19], app->settings.show_fps, snap);
    step_toggle_anim(&app->sys_toggle_anim[21], app->settings.quick_mode, snap);
    step_toggle_anim(&app->sys_toggle_anim[22], app->settings.rewind_enabled, snap);
    step_toggle_anim(&app->sys_toggle_anim[26], app->settings.gpu_perf, snap);
    step_toggle_anim(&app->rgb_link_anim,       app->rgb_sync_rings, snap);
    step_toggle_anim(&app->rgb_power_anim,      app->rgb.style != RGB_STYLE_OFF, snap);
    step_toggle_anim(&app->music_bg_anim,       app->media.bg_mode, snap);
    step_toggle_anim(&app->music_shuf_anim,     app->media.shuffle, snap);
    step_toggle_anim(&app->lib_fav_anim,        app->lib_fav_only, snap);
    step_toggle_anim(&app->mon_fps_anim,        app->settings.show_fps, snap);

    /* Decay per-frame lightweight spring animations */
    app->tab_anim    *= 0.78f; if (app->tab_anim < 0.01f) app->tab_anim = 0.0f;
    app->sel_pulse   *= 0.75f; if (app->sel_pulse < 0.01f) app->sel_pulse = 0.0f;
    app->hero_anim   *= 0.80f; if (app->hero_anim < 0.01f) app->hero_anim = 0.0f;
    app->resume_fade *= 0.82f; if (app->resume_fade < 0.01f) app->resume_fade = 0.0f;
    bool modal_open = (app->wifi_modal > 0 || app->confirm_modal);
    app->modal_anim += ((modal_open ? 1.0f : 0.0f) - app->modal_anim) * 0.28f;
    if (fabsf((modal_open ? 1.0f : 0.0f) - app->modal_anim) < 0.01f) app->modal_anim = modal_open ? 1.0f : 0.0f;

    app->power_anim += ((app->power_menu ? 1.0f : 0.0f) - app->power_anim) * 0.28f;
    if (fabsf((app->power_menu ? 1.0f : 0.0f) - app->power_anim) < 0.01f) app->power_anim = app->power_menu ? 1.0f : 0.0f;

    app->crash_anim += ((app->crash_modal ? 1.0f : 0.0f) - app->crash_anim) * 0.28f;
    if (fabsf((app->crash_modal ? 1.0f : 0.0f) - app->crash_anim) < 0.01f) app->crash_anim = app->crash_modal ? 1.0f : 0.0f;

    bool toast_live = (app->toast[0] && ui_ticks() < app->toast_until);
    app->toast_anim += ((toast_live ? 1.0f : 0.0f) - app->toast_anim) * 0.26f;

    Color ac1 = rgb_accent(&app->rgb, true);
    Color ac2 = rgb_accent(&app->rgb, false);

    ui_begin_frame(8, 10, 17, ac1.r, ac1.g, ac1.b, ac2.r, ac2.g, ac2.b);
    draw_ambient_motes(app->anim_t, ac1, ac2);
    draw_top_bar(app, ac1);

    switch (app->tab) {
        case TAB_HOME:    render_home(app, ac1, ac2); break;
        case TAB_LIBRARY: render_library(app, ac1); break;
        case TAB_PORTS:   render_ports(app, ac1); break;
        case TAB_RGB:     render_rgb_studio(app, ac1, ac2); break;
        case TAB_MUSIC:   render_music(app, ac1, ac2); break;
        case TAB_MOVIES:  render_movies(app, ac1); break;
        case TAB_SYSTEM:  render_system(app, ac1, ac2); break;
        default: break;
    }

    /* Soft tab cross-dissolve veil + sweeping accent hairline */
    if (app->tab_anim > 0.01f) {
        ui_fill_rect(0, 66, SCREEN_W, SCREEN_H - 98, (Color){8, 10, 18, (uint8_t)(app->tab_anim * 115.0f)});
        int sweep_x = (app->tab_slide_dir >= 0)
            ? (int)(SCREEN_W * (1.0f - app->tab_anim)) - 220
            : (int)(SCREEN_W * app->tab_anim);
        ui_fill_rrect(sweep_x, 63, 240, 2, 1, scale_alpha(ac1, app->tab_anim));
    }

    draw_bottom_bar(app, ac1);
    app->hl_inited = true;

    /* Wi-Fi Selector / Keyboard Modal */
    if (app->wifi_modal > 0) {
        render_wifi_modal(app, ac1, ac2);
    }

    /* Animated Confirmation Modal */
    if (app->confirm_modal) {
        float ma = ease_out_cubic(app->modal_anim);
        int dy = (int)lroundf((1.0f - ma) * 20.0f);
        ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){4, 6, 12, (uint8_t)(185.0f * ma)});
        ui_draw_glow(512, 374 + dy, 260, (Color){ac1.r, ac1.g, ac1.b, (uint8_t)(48.0f * ma)});
        ui_fill_glass(262, 264 + dy, 500, 220, 20, C_GLASS_ALT, ac1);
        const char *msg = app->confirm_action == 1
            ? (app->sys.use_es ? "Switch Boot Launcher to DLIIIV OS?" : "Switch Boot Launcher to Legacy EmulationStation?")
            : (app->confirm_action == 2 ? "Reboot R36 Ultra X Now?" : "Safely Shut Down R36 Ultra X?");
        ui_draw_text(FONT_TITLE, 294, 304 + dy, C_TEXT_PRI, "Confirm Action");
        ui_draw_text_wrap(FONT_BODY, 294, 348 + dy, 436, 2, 24, C_TEXT_SEC, msg);
        ui_fill_rrect(294, 418 + dy, 180, 40, 10, ac1);
        ui_draw_text(FONT_MED, 294 + (180 - ui_text_width(FONT_MED, "A : Confirm")) / 2, 429 + dy, (Color){8, 12, 20, 255}, "A : Confirm");
        ui_fill_rrect(494, 418 + dy, 180, 40, 10, (Color){255, 255, 255, 24});
        ui_draw_text(FONT_MED, 494 + (180 - ui_text_width(FONT_MED, "B : Cancel")) / 2, 429 + dy, C_TEXT_PRI, "B : Cancel");
    }

    /* Power Splash Menu & Game Crash/Freeze "Yea" / "Naah" Dialog */
    if (app->power_menu || app->power_anim > 0.02f) {
        render_power_splash_menu(app, ac1, ac2);
    }
    if (app->crash_modal || app->crash_anim > 0.02f) {
        render_crash_reload_modal(app, ac1, ac2);
    }

    /* Animated Slide-Up Floating Glass Toast */
    if (app->toast[0] && (toast_live || app->toast_anim > 0.02f)) {
        float ta = ease_out_cubic(app->toast_anim);
        int ty = 668 + (int)lroundf((1.0f - ta) * 24.0f);
        int tw = ui_text_width(FONT_MED, app->toast) + 44;
        if (tw > 940) tw = 940;
        int tx = (SCREEN_W - tw) / 2;
        ui_fill_glass(tx, ty, tw, 40, 12, (Color){16, 22, 38, (uint8_t)(240.0f * ta)}, scale_alpha(ac1, ta));
        ui_draw_text_clip(FONT_MED, tx + 22, ty + 11, tw - 44, scale_alpha(C_TEXT_PRI, ta), app->toast);
    }

    /* Smooth Welcome-Back Fade Overlay When Returning From Game / Cinema */
    if (app->resume_fade > 0.01f) {
        ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){8, 10, 17, (uint8_t)(app->resume_fade * 235.0f)});
    }

    ui_end_frame();
}

/* ---------- 8. LIVE LOADING, WELCOME, LAUNCH & POWER ANIMATIONS ---------- */
static void draw_obsidian_crest(int cx, int cy, int r, double t, float alpha_f, Color ac1, Color ac2) {
    ui_draw_glow(cx, cy, (int)(r * 2.1f), scale_alpha(ac1, 0.35f * alpha_f));
    ui_draw_glow(cx + 18, cy + 12, (int)(r * 1.6f), scale_alpha(ac2, 0.25f * alpha_f));
    ui_draw_circle(cx, cy, r, (Color){14, 20, 34, (uint8_t)(235 * alpha_f)});
    ui_draw_circle(cx, cy, r - 3, (Color){18, 25, 42, (uint8_t)(220 * alpha_f)});

    /* Rotating luminous orbital dots around crest */
    for (int i = 0; i < 6; i++) {
        double ang = t * 1.8 + i * (6.2831853 / 6.0);
        int ox = cx + (int)(cos(ang) * (r + 12));
        int oy = cy + (int)(sin(ang) * (r + 12));
        Color dc = (i & 1) ? ac2 : ac1;
        ui_draw_glow(ox, oy, 14, scale_alpha(dc, 0.55f * alpha_f));
        ui_draw_circle(ox, oy, 4, scale_alpha(dc, alpha_f));
    }

    ui_draw_circle(cx, cy, 18, scale_alpha(ac1, 0.35f * alpha_f));
    ui_draw_circle(cx, cy, 8, (Color){244, 248, 255, (uint8_t)(250 * alpha_f)});
}

void ui_render_loading_frame(double t_sec, int progress_pct, const char *stage_msg, Color ac1, Color ac2) {
    if (progress_pct < 0) progress_pct = 0;
    if (progress_pct > 100) progress_pct = 100;

    ui_begin_frame(8, 10, 17, ac1.r, ac1.g, ac1.b, ac2.r, ac2.g, ac2.b);
    draw_ambient_motes(t_sec, ac1, ac2);

    draw_obsidian_crest(512, 254, 66, t_sec, 1.0f, ac1, ac2);

    const char *brand = "DLIIIV OS";
    ui_draw_text(FONT_HERO, 512 - ui_text_width(FONT_HERO, brand) / 2, 356, C_TEXT_PRI, brand);
    const char *sub = "R36 ULTRA X  •  OBSIDIAN CONSOLE OS";
    ui_draw_text(FONT_MONO, 512 - ui_text_width(FONT_MONO, sub) / 2, 418, C_TEXT_SEC, sub);

    /* Sleek Pill Progress Track aligned cleanly with boot_logo.bmp (x=292, y=528, w=440, h=14) */
    ui_fill_glass(292, 528, 440, 14, 7, (Color){16, 22, 36, 245}, C_GLASS_RIM);
    int fw = (434 * progress_pct) / 100;
    if (fw < 24) fw = 24;
    ui_fill_rrect(295, 531, fw, 8, 4, ac1);
    /* Sweeping luminous highlight inside bar */
    float sh_x = 295.0f + (float)fmod(t_sec * 310.0, (double)fw);
    ui_draw_glow((int)sh_x, 535, 22, (Color){240, 252, 255, 160});

    char cap[96];
    snprintf(cap, sizeof(cap), "%s  (%d%%)", (stage_msg && stage_msg[0]) ? stage_msg : "Preparing Console...", progress_pct);
    ui_draw_text_clip(FONT_MONO, 512 - ui_text_width(FONT_MONO, cap) / 2, 566, 620, C_TEXT_SEC, cap);

    ui_end_frame();
}

void ui_play_welcome_screen(AppState *app) {
    Color ac1 = rgb_accent(&app->rgb, true);
    Color ac2 = rgb_accent(&app->rgb, false);

    char greet[32], headline[80];
    time_greeting(greet, sizeof(greet));
    snprintf(headline, sizeof(headline), "%s  •  Welcome Back", greet);

    char p1[40], p2[40], p3[40];
    snprintf(p1, sizeof(p1), "%d Consoles", app->lib.sys_count);
    snprintf(p2, sizeof(p2), "%d Games Ready", app->lib.game_count);
    snprintf(p3, sizeof(p3), "%d Music  •  %d Cinema", app->media.track_count, app->media.movie_count);

    uint32_t t0 = ui_ticks();
    const double total_s = 0.75;
    bool held[24] = {0}, pressed[24] = {0};
    float lx = 0, ly = 0, rx = 0, ry = 0;

    for (;;) {
        uint32_t now = ui_ticks();
        double elapsed = (now - t0) / 1000.0;
        if (elapsed >= total_s) break;

        bool quit_req = false;
        ui_poll_inputs(held, pressed, &lx, &ly, &rx, &ry, &quit_req);
        if (quit_req || pressed[ACT_A] || pressed[ACT_B] || pressed[ACT_START] || pressed[ACT_X] || pressed[ACT_Y]) {
            break;
        }

        /* Synchronized harmonic wave on physical joystick rings */
        uint8_t leds[8][3];
        RgbConfig wcfg = app->rgb;
        if (wcfg.style != RGB_STYLE_OFF) {
            wcfg.style = RGB_STYLE_CHASE;
            rgb_compute_8leds(&wcfg, elapsed * 1.4, 0.5f, leds);
            rgb_hw_preview_leds(leds);
        }

        float p = (float)(elapsed / total_s);
        float enter_e = ease_out_back(p < 0.35f ? p / 0.35f : 1.0f);
        float cards_e = ease_out_cubic(p > 0.22f ? (p - 0.22f) / 0.35f : 0.0f);
        float fade_out = (p > 0.78f) ? (1.0f - (p - 0.78f) / 0.22f) : 1.0f;

        ui_begin_frame(8, 10, 17, ac1.r, ac1.g, ac1.b, ac2.r, ac2.g, ac2.b);
        draw_ambient_motes(elapsed + 2.0, ac1, ac2);

        int crest_r = (int)lroundf(72.0f * (0.45f + 0.55f * enter_e));
        draw_obsidian_crest(512, 240, crest_r, elapsed + 1.0, fade_out, ac1, ac2);

        int ty_off = (int)lroundf((1.0f - enter_e) * 24.0f);
        const char *brand = "DLIIIV OS";
        ui_draw_text(FONT_HERO, 512 - ui_text_width(FONT_HERO, brand) / 2, 344 + ty_off, scale_alpha(C_TEXT_PRI, fade_out), brand);

        if (cards_e > 0.01f) {
            int gy = 398 + (int)lroundf((1.0f - cards_e) * 18.0f);
            float ca = cards_e * fade_out;
            ui_draw_text(FONT_TITLE, 512 - ui_text_width(FONT_TITLE, headline) / 2, gy, scale_alpha(ac1, ca), headline);

            const char *pills[3] = {p1, p2, p3};
            int pw = 210, gap = 16, sx = 512 - (3 * pw + 2 * gap) / 2;
            int py = 466 + (int)lroundf((1.0f - cards_e) * 26.0f);
            for (int i = 0; i < 3; i++) {
                Color pc = (i == 1) ? ac2 : ac1;
                ui_fill_glass(sx + i * (pw + gap), py, pw, 48, 14,
                              scale_alpha(C_GLASS_ALT, ca), scale_alpha(pc, 0.7f * ca));
                int tw = ui_text_width(FONT_MONO, pills[i]);
                ui_draw_text_clip(FONT_MONO, sx + i * (pw + gap) + (pw - tw) / 2, py + 17, pw - 20,
                                  scale_alpha(C_TEXT_PRI, ca), pills[i]);
            }
            const char *skip = "Press any button to continue";
            ui_draw_text(FONT_SMALL, 512 - ui_text_width(FONT_SMALL, skip) / 2, 650, scale_alpha(C_TEXT_DIM, 0.75f * ca), skip);
        }

        ui_end_frame();
        if (!ui_has_vsync()) ui_sleep_ms(16);
    }

    rgb_hw_release_preview();
    app->anim_t += total_s;
    app->tab_anim = 0.45f;
}

void ui_play_launch_anim(AppState *app, const char *title, const char *subtitle, const char *img_path) {
    Color ac1 = rgb_accent(&app->rgb, true);
    Color ac2 = rgb_accent(&app->rgb, false);

    if (app->settings.ui_haptics) {
        int amp = app->settings.rumble_pct > 0 ? (app->settings.rumble_pct * 3) / 4 : 45;
        ui_rumble_pulse(amp > 100 ? 100 : amp, 40);
    }

    uint32_t t0 = ui_ticks();
    const double total_s = 0.44;
    for (;;) {
        double elapsed = (ui_ticks() - t0) / 1000.0;
        if (elapsed >= total_s) break;
        float p = (float)(elapsed / total_s);
        float pop = ease_out_back(p < 0.55f ? p / 0.55f : 1.0f);
        float fade_out = (p > 0.76f) ? ((p - 0.76f) / 0.24f) : 0.0f;

        ui_begin_frame(8, 10, 17, ac1.r, ac1.g, ac1.b, ac2.r, ac2.g, ac2.b);
        draw_ambient_motes(app->anim_t + elapsed, ac1, ac2);

        int cw = (int)lroundf(440.0f + 120.0f * pop);
        int ch = (int)lroundf(250.0f + 70.0f * pop);
        int cx = (SCREEN_W - cw) / 2;
        int cy = (SCREEN_H - ch) / 2;

        ui_draw_glow(512, 384, cw / 2 + 50, scale_alpha(ac1, 0.35f * (1.0f - fade_out * 0.5f)));
        ui_fill_glass(cx, cy, cw, ch, 22, C_GLASS_ALT, ac1);

        int art_w = 136, art_h = 166;
        int ax = cx + 28, ay = cy + (ch - art_h) / 2;
        ui_fill_rrect(ax, ay, art_w, art_h, 12, (Color){10, 14, 24, 240});
        draw_card_art(img_path, ax + 6, ay + 6, art_w - 12, art_h - 12, 8, "▶", elapsed, ac1, false);

        int tx = ax + art_w + 26;
        int tw = cw - (tx - cx) - 24;
        const char *tag = "LAUNCHING";
        ui_fill_rrect(tx, cy + 46, 112, 24, 7, (Color){ac1.r, ac1.g, ac1.b, 44});
        ui_draw_text(FONT_MONO, tx + 12, cy + 51, ac1, tag);
        ui_draw_text_wrap(FONT_TITLE, tx, cy + 88, tw, 2, 28, C_TEXT_PRI, title ? title : "Starting Title");
        ui_draw_text_clip(FONT_BODY, tx, cy + 162, tw, C_TEXT_SEC, subtitle ? subtitle : "Preparing Hardware Pipeline...");

        /* Energy progress bar */
        int bx = tx, by = cy + ch - 62, bw = tw;
        ui_fill_rrect(bx, by, bw, 10, 5, (Color){255, 255, 255, 24});
        ui_fill_rrect(bx, by, (int)(bw * ease_out_cubic(p)), 10, 5, ac1);

        if (fade_out > 0.01f) {
            ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){4, 6, 10, (uint8_t)(255.0f * fade_out)});
        }
        ui_end_frame();
        if (!ui_has_vsync()) ui_sleep_ms(16);
    }
}

void ui_play_power_anim(AppState *app, bool is_reboot) {
    Color ac1 = rgb_accent(&app->rgb, true);
    Color ac2 = rgb_accent(&app->rgb, false);

    if (app->settings.ui_haptics) ui_rumble_pulse(60, 55);

    uint32_t t0 = ui_ticks();
    const double total_s = 1.15;
    for (;;) {
        double elapsed = (ui_ticks() - t0) / 1000.0;
        if (elapsed >= total_s) break;
        float p = (float)(elapsed / total_s);

        /* Synchronize joystick LEDs with shutdown/reboot motion */
        uint8_t leds[8][3];
        RgbConfig pcfg = app->rgb;
        if (is_reboot) {
            if (pcfg.style == RGB_STYLE_OFF) pcfg.style = RGB_STYLE_SOLID;
            pcfg.style = RGB_STYLE_CHASE;
            rgb_compute_8leds(&pcfg, elapsed * 2.5, 0.7f, leds);
        } else {
            pcfg.brightness = (int)lroundf((float)app->rgb.brightness * (1.0f - p));
            if (pcfg.brightness < 1) {
                memset(leds, 0, sizeof(leds));
            } else {
                rgb_compute_8leds(&pcfg, elapsed, 0.0f, leds);
            }
        }
        rgb_hw_preview_leds(leds);

        ui_begin_frame(8, 10, 17, ac1.r, ac1.g, ac1.b, ac2.r, ac2.g, ac2.b);

        if (is_reboot) {
            float fade_end = (p > 0.75f) ? (1.0f - (p - 0.75f) / 0.25f) : 1.0f;
            draw_ambient_motes(app->anim_t + elapsed, ac1, ac2);
            draw_obsidian_crest(512, 270, 66, elapsed * 3.0, fade_end, ac1, ac2);
            const char *t1 = "RESTARTING DLIIIV OS";
            const char *t2 = "Saving system state & syncing SD card...";
            ui_draw_text(FONT_HERO, 512 - ui_text_width(FONT_HERO, t1) / 2, 384, scale_alpha(C_TEXT_PRI, fade_end), t1);
            ui_draw_text(FONT_BODY, 512 - ui_text_width(FONT_BODY, t2) / 2, 434, scale_alpha(C_TEXT_SEC, fade_end), t2);
        } else {
            /* Graceful CRT/Obsidian radial iris close */
            float open_f = 1.0f - ease_out_cubic(p < 0.78f ? p / 0.78f : 1.0f);
            float txt_a = (p < 0.65f) ? (1.0f - p / 0.65f) : 0.0f;
            int rad = (int)lroundf(420.0f * open_f);
            if (rad > 4) {
                ui_draw_glow(512, 340, rad, scale_alpha(ac1, 0.35f));
                ui_draw_circle(512, 340, rad / 4 > 4 ? rad / 4 : 4, scale_alpha(ac1, 0.55f));
            } else {
                ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){0, 0, 0, 255});
            }
            if (txt_a > 0.01f) {
                const char *t1 = "POWERING OFF";
                const char *t2 = "See you next session";
                ui_draw_text(FONT_HERO, 512 - ui_text_width(FONT_HERO, t1) / 2, 322, scale_alpha(C_TEXT_PRI, txt_a), t1);
                ui_draw_text(FONT_BODY, 512 - ui_text_width(FONT_BODY, t2) / 2, 372, scale_alpha(C_TEXT_SEC, txt_a), t2);
            }
        }

        ui_end_frame();
        if (!ui_has_vsync()) ui_sleep_ms(16);
    }

    if (!is_reboot) {
        /* Hold clean pure black screen right before halt */
        ui_begin_frame(0, 0, 0, 0, 0, 0, 0, 0, 0);
        ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){0, 0, 0, 255});
        ui_end_frame();
    } else {
        rgb_hw_release_preview();
    }
}
