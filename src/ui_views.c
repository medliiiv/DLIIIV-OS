#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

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

void ui_set_toast(AppState *app, const char *msg, uint32_t ms) {
    snprintf(app->toast, sizeof(app->toast), "%s", msg);
    app->toast_until = ui_ticks() + ms;
}

static int draw_key_pill(int x, int y, const char *key, const char *label, Color acc) {
    int kw = ui_text_width(FONT_MONO, key) + 12;
    int lw = ui_text_width(FONT_SMALL, label);
    ui_fill_rrect(x, y, kw, 22, 6, (Color){255, 255, 255, 22});
    ui_draw_rrect_border(x, y, kw, 22, 6, (Color){acc.r, acc.g, acc.b, 90});
    ui_draw_text(FONT_MONO, x + 6, y + 4, C_TEXT_PRI, key);
    ui_draw_text(FONT_SMALL, x + kw + 6, y + 4, C_TEXT_SEC, label);
    return kw + 6 + lw + 18;
}

static void draw_top_bar(const AppState *app, Color ac1) {
    ui_fill_glass(18, 12, 988, 50, 15, C_GLASS_BG, C_GLASS_RIM);

    /* DLIIIV OS Brand Pill */
    ui_draw_glow(42, 37, 22, (Color){ac1.r, ac1.g, ac1.b, 95});
    ui_draw_circle(42, 37, 7, ac1);
    ui_draw_text(FONT_TITLE, 58, 25, C_TEXT_PRI, "DLIIIV");
    ui_fill_rrect(132, 27, 28, 19, 6, (Color){ac1.r, ac1.g, ac1.b, 38});
    ui_draw_text(FONT_MONO, 138, 29, ac1, "OS");

    /* Navigation Tabs */
    const char *tabs[TAB_COUNT] = {"Home", "Library", "Ports", "RGB", "Music", "Cinema", "System"};
    int tx = 180;
    for (int i = 0; i < TAB_COUNT; i++) {
        int tw = ui_text_width(FONT_MED, tabs[i]) + 22;
        bool active = ((int)app->tab == i);
        if (active) {
            ui_fill_rrect(tx, 20, tw, 34, 10, (Color){ac1.r, ac1.g, ac1.b, 42});
            ui_draw_rrect_border(tx, 20, tw, 34, 10, (Color){ac1.r, ac1.g, ac1.b, 145});
            ui_draw_text(FONT_MED, tx + 11, 28, C_TEXT_PRI, tabs[i]);
            ui_fill_rrect(tx + 10, 50, tw - 20, 3, 1, ac1);
        } else {
            ui_draw_text(FONT_MED, tx + 11, 28, C_TEXT_SEC, tabs[i]);
        }
        tx += tw + 6;
    }

    /* Right Telemetry Strip */
    int rx = 986;

    /* Battery Badge */
    char bat_s[16];
    snprintf(bat_s, sizeof(bat_s), "%s%d%%", app->sys.battery_charging ? "⚡" : "", app->sys.battery_pct);
    int bw = ui_text_width(FONT_MONO, bat_s) + 18;
    rx -= bw;
    Color bcol = app->sys.battery_charging ? C_GREEN : (app->sys.battery_pct <= 20 ? C_RED : C_TEXT_PRI);
    ui_fill_rrect(rx, 23, bw, 28, 8, (Color){255, 255, 255, 16});
    ui_draw_text(FONT_MONO, rx + 9, 29, bcol, bat_s);

    /* Clock */
    rx -= 8;
    int cw = ui_text_width(FONT_MONO, app->sys.clock_str) + 14;
    rx -= cw;
    ui_draw_text(FONT_MONO, rx + 7, 29, C_TEXT_PRI, app->sys.clock_str);

    /* Wi-Fi + Temp or Mini Music Pill */
    rx -= 10;
    if (app->media.playing && app->tab != TAB_MUSIC && app->media.cur_track >= 0) {
        char np[64];
        snprintf(np, sizeof(np), "♪ %.18s", app->media.tracks[app->media.cur_track].title);
        int nw = ui_text_width(FONT_SMALL, np) + 18;
        if (nw > 165) nw = 165;
        rx -= nw;
        ui_fill_rrect(rx, 23, nw, 28, 8, (Color){ac1.r, ac1.g, ac1.b, 35});
        ui_draw_text_clip(FONT_SMALL, rx + 9, 29, nw - 16, ac1, np);
    } else {
        char tel[48];
        snprintf(tel, sizeof(tel), "%s • %d°C", app->sys.wifi_up ? "Wi-Fi" : "Local", app->sys.cpu_temp_c);
        int tw2 = ui_text_width(FONT_MONO, tel) + 8;
        rx -= tw2;
        ui_draw_text(FONT_MONO, rx + 4, 29, app->sys.wifi_up ? C_GREEN : C_TEXT_DIM, tel);
    }
}

static void draw_bottom_bar(const AppState *app, Color ac1) {
    ui_fill_glass(18, 724, 988, 32, 10, (Color){12, 16, 28, 220}, C_GLASS_RIM);
    int x = 32;
    x += draw_key_pill(x, 729, "L1/R1", "Switch Tab", ac1);
    if (app->tab == TAB_HOME) {
        x += draw_key_pill(x, 729, "A", "Launch / Open", ac1);
        x += draw_key_pill(x, 729, "X", "Favorite", ac1);
        draw_key_pill(x, 729, "Select", "RGB Studio", ac1);
    } else if (app->tab == TAB_LIBRARY) {
        x += draw_key_pill(x, 729, "A", "Launch Game", ac1);
        x += draw_key_pill(x, 729, "B", "Systems Rail", ac1);
        x += draw_key_pill(x, 729, "X", app->lib_grid_mode ? "List View" : "Grid View", ac1);
        x += draw_key_pill(x, 729, "Y", app->lib_fav_only ? "Show All" : "Favorites", ac1);
        draw_key_pill(x, 729, "L2/R2", "Fast Scroll", ac1);
    } else if (app->tab == TAB_PORTS) {
        x += draw_key_pill(x, 729, "A", "Launch Port", ac1);
        x += draw_key_pill(x, 729, "X", "Favorite", ac1);
        draw_key_pill(x, 729, "L2/R2", "Page", ac1);
    } else if (app->tab == TAB_RGB) {
        x += draw_key_pill(x, 729, "L2/R2", "Sub-Tab", ac1);
        x += draw_key_pill(x, 729, "A", "Save & Apply", ac1);
        x += draw_key_pill(x, 729, "Y", app->rgb_sync_rings ? "Synced L=R" : "Split L/R", ac1);
        draw_key_pill(x, 729, "X", "Toggle Power", ac1);
    } else if (app->tab == TAB_MUSIC) {
        x += draw_key_pill(x, 729, "A", "Play / Pause", ac1);
        x += draw_key_pill(x, 729, "X", "Background Mode", ac1);
        x += draw_key_pill(x, 729, "L2/R2", "Seek +/-10s", ac1);
        draw_key_pill(x, 729, "Y", "Shuffle", ac1);
    } else if (app->tab == TAB_MOVIES) {
        x += draw_key_pill(x, 729, "A", "Watch Fullscreen", ac1);
        draw_key_pill(x, 729, "X", "Rescan Media", ac1);
    } else {
        x += draw_key_pill(x, 729, "A", "Adjust / Select", ac1);
        draw_key_pill(x, 729, "X", "Refresh Telemetry", ac1);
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
                  app->home_row == 0 ? (Color){ac1.r, ac1.g, ac1.b, 145} : C_GLASS_RIM);

    if (hero_idx >= 0 && hero_idx < app->lib.game_count) {
        const GameEntry *g = &app->lib.games[hero_idx];
        const SystemEntry *s = &app->lib.systems[g->sys_idx];
        int tw = 0, th = 0;
        SDL_Texture *tex = ui_get_image_tex(g->img_path, &tw, &th);

        /* Soft blurred ambient backdrop on right side of hero card */
        if (tex) {
            ui_set_clip(420, 78, 578, 246);
            ui_draw_image_cover(tex, tw, th, 420, 78, 578, 246, 0, 52);
            ui_clear_clip();
            ui_fill_rrect(420, 78, 578, 246, 0, (Color){12, 16, 28, 175});
        }

        /* Cover Box Card */
        ui_draw_glow(132, 201, 115, (Color){ac1.r, ac1.g, ac1.b, 65});
        ui_fill_glass(46, 96, 174, 210, 14, (Color){22, 28, 44, 240}, C_GLASS_HI);
        if (tex) {
            ui_draw_image_contain(tex, tw, th, 52, 102, 162, 198, 255);
        } else {
            ui_draw_text_clip(FONT_TITLE, 64, 185, 140, C_TEXT_DIM, s->id);
        }

        /* Metadata & Action Pill */
        ui_fill_rrect(244, 98, 128, 24, 8, (Color){ac1.r, ac1.g, ac1.b, 42});
        ui_draw_text(FONT_MONO, 254, 103, ac1, s->fullname[0] ? s->fullname : s->id);

        if (g->favorite) {
            ui_draw_text(FONT_SMALL, 386, 103, C_GOLD, "★ Favorite");
        }

        ui_draw_text_clip(FONT_HERO, 244, 132, 725, C_TEXT_PRI, g->name);

        char meta[160];
        snprintf(meta, sizeof(meta), "%s%s%s%s%s",
                 g->developer[0] ? g->developer : "Classic Edition",
                 g->genre[0] ? " • " : "", g->genre,
                 g->year[0] ? " • " : "", g->year);
        ui_draw_text_clip(FONT_SMALL, 244, 174, 710, C_TEXT_SEC, meta);

        const char *desc = g->desc[0] ? g->desc : "Optimized for R36 Ultra X 1024x768 IPS & hardware GPU pipeline.";
        ui_draw_text_wrap(FONT_BODY, 244, 200, 710, 2, 22, (Color){188, 200, 224, 255}, desc);

        /* Primary CTA */
        ui_fill_rrect(244, 268, 176, 38, 12, ac1);
        ui_draw_text(FONT_MED, 272, 277, (Color){8, 12, 20, 255}, "▶  Launch Game");

        char stats[96];
        snprintf(stats, sizeof(stats), "%d Systems  •  %d Games  •  RGB: %s",
                 app->lib.sys_count, app->lib.game_count, app->rgb.name);
        ui_draw_text_clip(FONT_MONO, 438, 279, 535, C_TEXT_DIM, stats);
    } else {
        ui_draw_text(FONT_HERO, 48, 118, C_TEXT_PRI, "Welcome to DLIIIV OS");
        ui_draw_text(FONT_BODY, 48, 168, C_TEXT_SEC, "R36 Ultra X Native 1024x768 Obsidian Interface");
    }

    /* Recent & Featured Strip */
    ui_draw_text(FONT_MED, 26, 338, C_TEXT_PRI, "Continue & Spotlight");
    ui_draw_text(FONT_SMALL, 845, 341, C_TEXT_SEC, app->home_row == 0 ? "◀ ▶ Browse Strip" : "▼ Quick Dock");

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

    ui_set_clip(20, 366, 984, 198);
    for (int i = 0; i < strip_n; i++) {
        int gi = app->lib.recents[i];
        if (gi < 0 || gi >= app->lib.game_count) continue;
        const GameEntry *ge = &app->lib.games[gi];
        bool sel = (app->home_row == 0 && app->home_recent_sel == i);
        int cx = start_x + i * (card_w + gap) - (int)app->home_scroll_x;
        int cy = sel ? 368 : 374;
        int ch = sel ? 186 : 178;
        if (cx + card_w < 0 || cx > SCREEN_W) continue;

        if (sel) ui_draw_glow(cx + card_w / 2, cy + ch / 2, 118, (Color){ac1.r, ac1.g, ac1.b, 55});
        ui_fill_glass(cx, cy, card_w, ch, 14,
                      sel ? C_GLASS_ALT : C_GLASS_BG,
                      sel ? ac1 : C_GLASS_RIM);

        int tw = 0, th = 0;
        SDL_Texture *t = ui_get_image_tex(ge->img_path, &tw, &th);
        if (t) ui_draw_image_contain(t, tw, th, cx + 10, cy + 10, card_w - 20, ch - 52, 255);
        else   ui_draw_text_clip(FONT_MONO, cx + 14, cy + 62, card_w - 28, C_TEXT_DIM, ge->sys_id);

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
        int dy = 576;
        int dw = 232, dh = 132;
        bool sel = (app->home_row == 1 && app->home_dock_sel == i);
        Color da = (i == 1) ? ac2 : ac1;
        if (sel) ui_draw_glow(dx + dw / 2, dy + dh / 2, 110, (Color){da.r, da.g, da.b, 55});
        ui_fill_glass(dx, dy, dw, dh, 16, sel ? C_GLASS_ALT : C_GLASS_BG, sel ? da : C_GLASS_RIM);

        /* Sleek Dock Emblem */
        ui_fill_rrect(dx + 16, dy + 16, 40, 40, 12, (Color){da.r, da.g, da.b, 38});
        const char *glyphs[4] = {"★", "●", "♪", "▶"};
        ui_draw_text(FONT_TITLE, dx + 27, dy + 23, da, glyphs[i]);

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
    for (int i = 0; i < app->lib.sys_count; i++) {
        const SystemEntry *s = &app->lib.systems[i];
        int ry = 122 + i * row_h - (int)app->lib_sys_scroll;
        if (ry + row_h < 115 || ry > 700) continue;
        bool sel = (app->lib_sys_sel == i);
        if (sel) {
            ui_fill_rrect(34, ry, 232, 40, 10, (Color){ac1.r, ac1.g, ac1.b, focus_sys ? 48 : 26});
            if (focus_sys) ui_draw_rrect_border(34, ry, 232, 40, 10, (Color){ac1.r, ac1.g, ac1.b, 140});
        }
        ui_draw_text_clip(FONT_MED, 44, ry + 10, 152, sel ? C_TEXT_PRI : C_TEXT_SEC, s->fullname);

        char cnt_s[16];
        snprintf(cnt_s, sizeof(cnt_s), "%d", s->game_count);
        int cw = ui_text_width(FONT_MONO, cnt_s) + 12;
        ui_fill_rrect(258 - cw, ry + 10, cw, 20, 6, (Color){255, 255, 255, sel ? 34 : 16});
        ui_draw_text(FONT_MONO, 264 - cw, ry + 12, sel ? ac1 : C_TEXT_DIM, cnt_s);
    }
    ui_clear_clip();

    /* Right Games Pane */
    const SystemEntry *cs = &app->lib.systems[app->lib_sys_sel];
    ui_fill_glass(290, 78, 710, 632, 16, C_GLASS_BG, !focus_sys ? ac1 : C_GLASS_RIM);

    ui_draw_text_clip(FONT_TITLE, 312, 94, 420, C_TEXT_PRI, cs->fullname);
    char filter_s[64];
    snprintf(filter_s, sizeof(filter_s), "%s  •  %d/%d",
             app->lib_fav_only ? "★ Favorites" : "All Games",
             cs->game_count > 0 ? app->lib_game_sel + 1 : 0, cs->game_count);
    ui_draw_text(FONT_MONO, 760, 100, C_TEXT_SEC, filter_s);

    /* Build temporary filtered index slice on heap */
    int *vis_idx = app->lib.vis_idx;
    if (!vis_idx) return;
    int vn = 0;
    for (int i = 0; i < cs->game_count && vn < MAX_GAMES; i++) {
        int gi = cs->first_game + i;
        if (app->lib_fav_only && !app->lib.games[gi].favorite) continue;
        vis_idx[vn++] = gi;
    }
    if (vn == 0) {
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
        for (int k = 0; k < vn; k++) {
            int gi = vis_idx[k];
            const GameEntry *g = &app->lib.games[gi];
            int r = k / cols, c = k % cols;
            int x = gx0 + c * (cw + gapx);
            int y = gy0 + r * (ch + gapy) - (int)app->lib_game_scroll;
            if (y + ch < 120 || y > 710) continue;

            bool sel = (!focus_sys && app->lib_game_sel == k);
            if (sel) ui_draw_glow(x + cw / 2, y + ch / 2, 128, (Color){ac1.r, ac1.g, ac1.b, 48});
            ui_fill_glass(x, y, cw, ch, 14, sel ? C_GLASS_ALT : (Color){12, 16, 28, 220}, sel ? ac1 : C_GLASS_RIM);

            int tw = 0, th = 0;
            SDL_Texture *tex = ui_get_image_tex(g->img_path, &tw, &th);
            if (tex) ui_draw_image_contain(tex, tw, th, x + 10, y + 10, cw - 20, ch - 58, 255);
            else     ui_draw_text_clip(FONT_MONO, x + 16, y + 92, cw - 32, C_TEXT_DIM, "NO BOXART");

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
        for (int k = 0; k < vn; k++) {
            const GameEntry *g = &app->lib.games[vis_idx[k]];
            int ry = 136 + k * rowh - (int)app->lib_game_scroll;
            if (ry + rowh < 130 || ry > 700) continue;
            bool sel = (app->lib_game_sel == k);
            if (sel) {
                ui_fill_rrect(308, ry, list_w - 6, 36, 9, (Color){ac1.r, ac1.g, ac1.b, !focus_sys ? 44 : 24});
                if (!focus_sys) ui_draw_rrect_border(308, ry, list_w - 6, 36, 9, (Color){ac1.r, ac1.g, ac1.b, 140});
            }
            if (g->favorite) ui_draw_text(FONT_SMALL, 316, ry + 10, C_GOLD, "★");
            ui_draw_text_clip(FONT_BODY, g->favorite ? 334 : 318, ry + 9, list_w - 38, sel ? C_TEXT_PRI : C_TEXT_SEC, g->name);
        }
        ui_clear_clip();

        /* Detail Inspector on Far Right */
        const GameEntry *sg = &app->lib.games[vis_idx[app->lib_game_sel]];
        ui_fill_glass(662, 136, 322, 558, 14, (Color){12, 16, 28, 225}, C_GLASS_RIM);
        int tw = 0, th = 0;
        SDL_Texture *tex = ui_get_image_tex(sg->img_path, &tw, &th);
        if (tex) ui_draw_image_contain(tex, tw, th, 678, 150, 290, 230, 255);
        else     ui_draw_text(FONT_MONO, 765, 252, C_TEXT_DIM, "NO COVER");

        ui_draw_text_clip(FONT_TITLE, 678, 396, 290, C_TEXT_PRI, sg->name);
        char m[96];
        snprintf(m, sizeof(m), "%s%s%s", sg->developer[0] ? sg->developer : "Classic", sg->year[0] ? " • " : "", sg->year);
        ui_draw_text_clip(FONT_MONO, 678, 426, 290, ac1, m);
        const char *ds = sg->desc[0] ? sg->desc : "Ready to launch via hardware-accelerated core.";
        ui_draw_text_wrap(FONT_BODY, 678, 456, 290, 9, 21, C_TEXT_SEC, ds);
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
    for (int i = 0; i < pn; i++) {
        const GameEntry *g = &app->lib.games[ps->first_game + i];
        int r = i / cols, c = i % cols;
        int x = x0 + c * (cw + gx);
        int y = y0 + r * (ch + gy) - (int)app->port_scroll;
        if (y + ch < 75 || y > 715) continue;

        bool sel = (app->port_sel == i);
        if (sel) ui_draw_glow(x + cw / 2, y + ch / 2, 120, (Color){ac1.r, ac1.g, ac1.b, 55});
        ui_fill_glass(x, y, cw, ch, 14, sel ? C_GLASS_ALT : (Color){12, 16, 28, 224}, sel ? ac1 : C_GLASS_RIM);

        int tw = 0, th = 0;
        SDL_Texture *tex = ui_get_image_tex(g->img_path, &tw, &th);
        if (tex) ui_draw_image_contain(tex, tw, th, x + 8, y + 8, cw - 16, ch - 58, 255);
        else     ui_draw_text_clip(FONT_MONO, x + 16, y + 100, cw - 32, C_TEXT_DIM, "NATIVE PORT");

        if (g->favorite) ui_draw_text(FONT_SMALL, x + cw - 22, y + 8, C_GOLD, "★");
        ui_draw_text_clip(FONT_MED, x + 10, y + ch - 42, cw - 20, sel ? C_TEXT_PRI : C_TEXT_SEC, g->name);
    }
    ui_clear_clip();

    /* Right Spotlight Drawer */
    const GameEntry *sg = &app->lib.games[ps->first_game + app->port_sel];
    ui_fill_glass(678, 78, 322, 632, 16, C_GLASS_BG, ac1);

    int tw = 0, th = 0;
    SDL_Texture *tex = ui_get_image_tex(sg->img_path, &tw, &th);
    ui_fill_rrect(696, 96, 286, 220, 12, (Color){10, 14, 24, 235});
    if (tex) ui_draw_image_contain(tex, tw, th, 704, 104, 270, 204, 255);

    ui_draw_text_wrap(FONT_TITLE, 696, 332, 286, 2, 26, C_TEXT_PRI, sg->name);
    char tag[96];
    snprintf(tag, sizeof(tag), "AArch64 / GLES Port  •  #%d of %d", app->port_sel + 1, pn);
    ui_draw_text(FONT_MONO, 696, 392, ac1, tag);

    const char *ds = sg->desc[0] ? sg->desc : "Configured for 1024x768 R36 Ultra X with PortMaster & OpenAL ALSA acceleration.";
    ui_draw_text_wrap(FONT_BODY, 696, 424, 286, 9, 21, C_TEXT_SEC, ds);

    ui_fill_rrect(696, 646, 286, 44, 12, ac1);
    ui_draw_text(FONT_MED, 772, 658, (Color){8, 12, 20, 255}, "▶  Launch Port");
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
    ui_draw_text(FONT_MONO, lcx - 32, 260, C_TEXT_SEC, "LEFT STICK");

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
    ui_draw_text(FONT_MONO, rcx - 38, 260, C_TEXT_SEC, "RIGHT STICK");

    /* Center Live Telemetry */
    ui_fill_rrect(360, 96, 304, 26, 8, (Color){ac1.r, ac1.g, ac1.b, 35});
    char mode_lbl[64];
    snprintf(mode_lbl, sizeof(mode_lbl), "STYLE: %s  •  BRIGHT: %d%%",
             rgb_style_name(app->rgb.style), app->rgb.brightness);
    int mlw = ui_text_width(FONT_MONO, mode_lbl);
    ui_draw_text(FONT_MONO, 512 - mlw / 2, 102, ac1, mode_lbl);

    int nw = ui_text_width(FONT_TITLE, app->rgb.name);
    ui_draw_text(FONT_TITLE, 512 - nw / 2, 140, C_TEXT_PRI, app->rgb.name);

    char hex_s[64];
    snprintf(hex_s, sizeof(hex_s), "L #%02X%02X%02X   •   R #%02X%02X%02X",
             app->rgb.r1, app->rgb.g1, app->rgb.b1,
             app->rgb.r2, app->rgb.g2, app->rgb.b2);
    int hw = ui_text_width(FONT_MONO, hex_s);
    ui_draw_text(FONT_MONO, 512 - hw / 2, 182, C_TEXT_SEC, hex_s);

    /* Brightness mini bar */
    ui_fill_rrect(390, 220, 244, 10, 5, (Color){255, 255, 255, 22});
    ui_fill_rrect(390, 220, (244 * app->rgb.brightness) / 100, 10, 5, ac1);
    const char *hk = "FN+L3 Cycle Colors   •   FN+R3 Quick Toggle";
    ui_draw_text(FONT_SMALL, 512 - ui_text_width(FONT_SMALL, hk) / 2, 248, C_TEXT_DIM, hk);

    /* Sub-tab Pills */
    const char *stabs[4] = {"Colors & Combos (24)", "Animations (7)", "Custom RGB / HSV Mixer", "Brightness & Hotkeys"};
    int sx = 24;
    for (int i = 0; i < 4; i++) {
        int sw = 235;
        bool sel = (app->rgb_subtab == i);
        ui_fill_glass(sx, 310, sw, 38, 12,
                      sel ? (Color){ac1.r, ac1.g, ac1.b, 44} : C_GLASS_BG,
                      sel ? ac1 : C_GLASS_RIM);
        int tw = ui_text_width(FONT_MED, stabs[i]);
        ui_draw_text(FONT_MED, sx + (sw - tw) / 2, 319, sel ? C_TEXT_PRI : C_TEXT_SEC, stabs[i]);
        sx += sw + 12;
    }

    /* Bottom Interactive Deck */
    ui_fill_glass(24, 360, 976, 350, 18, C_GLASS_BG, C_GLASS_RIM);

    if (app->rgb_subtab == 0) {
        /* 6 x 4 Preset & Dual Combo Grid */
        int cols = 6, cw = 148, ch = 74, x0 = 42, y0 = 376, gx = 10, gy = 10;
        for (int i = 0; i < G_RGB_PRESETS_COUNT; i++) {
            const RgbPreset *p = &G_RGB_PRESETS[i];
            int r = i / cols, c = i % cols;
            int x = x0 + c * (cw + gx), y = y0 + r * (ch + gy);
            bool sel = (app->rgb_preset_sel == i);
            ui_fill_glass(x, y, cw, ch, 12, sel ? C_GLASS_ALT : (Color){12, 16, 28, 210}, sel ? ac1 : C_GLASS_RIM);

            if (p->is_combo) {
                ui_draw_circle(x + 22, y + 32, 10, (Color){p->r1, p->g1, p->b1, 255});
                ui_draw_circle(x + 36, y + 32, 10, (Color){p->r2, p->g2, p->b2, 255});
            } else {
                ui_draw_glow(x + 28, y + 32, 20, (Color){p->r1, p->g1, p->b1, 90});
                ui_draw_circle(x + 28, y + 32, 12, (Color){p->r1, p->g1, p->b1, 255});
            }
            ui_draw_text_clip(FONT_SMALL, x + 50, y + 24, cw - 58, sel ? C_TEXT_PRI : C_TEXT_SEC, p->label);
            if (p->is_combo) ui_draw_text(FONT_MONO, x + 50, y + 44, C_TEXT_DIM, "DUAL");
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
            ui_draw_text_clip(FONT_SMALL, x + 18, y + 42, w - 95, C_TEXT_SEC, adesc[i]);
            if (cur) ui_draw_text(FONT_MONO, x + w - 72, y + 16, C_GREEN, "ACTIVE");
        }
    } else if (app->rgb_subtab == 2) {
        /* Custom Mixer Rows: 0=Sync L=R, 1..3=L R/G/B, 4..6=R R/G/B, 7=Hue */
        const char *labels[8] = {
            "Link Rings (Sync L = R)",
            "Left Stick — Red", "Left Stick — Green", "Left Stick — Blue",
            "Right Stick — Red", "Right Stick — Green", "Right Stick — Blue",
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
        for (int i = 0; i < 8; i++) {
            int y = 376 + i * 40;
            bool sel = (app->rgb_mixer_row == i);
            if (sel) ui_fill_rrect(44, y, 936, 34, 10, (Color){255, 255, 255, 22});
            ui_draw_text(FONT_MED, 60, y + 6, sel ? C_TEXT_PRI : C_TEXT_SEC, labels[i]);
            if (i == 0) {
                ui_draw_text(FONT_MONO, 360, y + 8, app->rgb_sync_rings ? C_GREEN : C_TEXT_DIM,
                             app->rgb_sync_rings ? "[ LINKED: BOTH STICKS MATCH ]" : "[ INDEPENDENT: LEFT & RIGHT ]");
            } else {
                ui_fill_rrect(360, y + 12, 480, 10, 5, (Color){255, 255, 255, 22});
                ui_fill_rrect(360, y + 12, (480 * vals[i]) / maxv[i], 10, 5, bcols[i]);
                char vbuf[16];
                snprintf(vbuf, sizeof(vbuf), i == 7 ? "%d%%" : "%3d", vals[i]);
                ui_draw_text(FONT_MONO, 864, y + 8, C_TEXT_PRI, vbuf);
            }
        }
    } else {
        /* Brightness & Sleep Behavior */
        ui_draw_text(FONT_TITLE, 52, 392, C_TEXT_PRI, "Master LED Brightness & Quick Hotkeys");
        ui_draw_text(FONT_BODY, 52, 430, C_TEXT_SEC, "Use ◀ / ▶ to adjust brightness smoothly from 5% to 100% in real time.");

        ui_fill_rrect(52, 476, 760, 22, 11, (Color){255, 255, 255, 22});
        ui_fill_rrect(52, 476, (760 * app->rgb.brightness) / 100, 22, 11, ac1);
        char bstr[16];
        snprintf(bstr, sizeof(bstr), "%d%%", app->rgb.brightness);
        ui_draw_text(FONT_TITLE, 836, 472, C_TEXT_PRI, bstr);

        ui_fill_glass(52, 536, 440, 134, 14, (Color){12, 16, 28, 210}, C_GLASS_RIM);
        ui_draw_text(FONT_MED, 74, 556, ac1, "Hardware Hotkeys Active Everywhere");
        ui_draw_text(FONT_BODY, 74, 590, C_TEXT_SEC, "FN + L3   : Cycle through 24 RGB presets");
        ui_draw_text(FONT_BODY, 74, 622, C_TEXT_SEC, "FN + R3   : Instant LEDs On / Off toggle");

        ui_fill_glass(514, 536, 452, 134, 14, (Color){12, 16, 28, 210}, C_GLASS_RIM);
        ui_draw_text(FONT_MED, 536, 556, ac2, "Power & Sleep Integration");
        ui_draw_text(FONT_BODY, 536, 590, C_TEXT_SEC, "LEDs automatically fade dark on sleep and restore");
        ui_draw_text(FONT_BODY, 536, 622, C_TEXT_SEC, "your exact configuration when waking up.");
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
    ui_draw_text(FONT_MONO, 340, 400, C_TEXT_DIM, ts2);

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
        for (int i = 0; i < app->media.track_count; i++) {
            const MusicTrack *mt = &app->media.tracks[i];
            int ry = 454 + i * rh - (int)app->music_scroll;
            if (ry + rh < 448 || ry > 700) continue;
            bool sel = (app->music_sel == i);
            bool playing_this = (app->media.playing && app->media.cur_track == i);
            ui_fill_rrect(42, ry, 348, 40, 10,
                          sel ? (Color){ac1.r, ac1.g, ac1.b, 42} : (Color){255, 255, 255, 10});
            if (sel) ui_draw_rrect_border(42, ry, 348, 40, 10, ac1);
            ui_draw_text_clip(FONT_BODY, 54, ry + 11, 258, playing_this ? ac1 : (sel ? C_TEXT_PRI : C_TEXT_SEC), mt->title);
            if (mt->has_lrc) ui_draw_text(FONT_MONO, 346, ry + 13, C_GREEN, "LRC");
        }
        ui_clear_clip();
    }

    /* Right Synced .LRC Lyrics Stage */
    ui_fill_glass(422, 78, 578, 632, 18, C_GLASS_BG, C_GLASS_RIM);
    ui_draw_text(FONT_MONO, 448, 96, C_TEXT_DIM, "SYNCED LYRICS STAGE");
    if (app->media.bg_mode) {
        ui_fill_rrect(856, 92, 124, 22, 7, (Color){42, 228, 148, 38});
        ui_draw_text(FONT_MONO, 868, 96, C_GREEN, "BG AUDIO ON");
    }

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
    ui_draw_text(FONT_TITLE, 46, 94, C_TEXT_PRI, "DLIIIV Movie Theater (1024×768 Hardware Cinema)");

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
    for (int i = 0; i < app->media.movie_count; i++) {
        const MovieEntry *mv = &app->media.movies[i];
        int r = i / cols, c = i % cols;
        int x = x0 + c * (cw + gx), y = y0 + r * (ch + gy) - (int)app->movie_scroll;
        if (y + ch < 120 || y > 710) continue;

        bool sel = (app->movie_sel == i);
        if (sel) ui_draw_glow(x + cw / 2, y + ch / 2, 135, (Color){ac1.r, ac1.g, ac1.b, 50});
        ui_fill_glass(x, y, cw, ch, 14, sel ? C_GLASS_ALT : (Color){12, 16, 28, 224}, sel ? ac1 : C_GLASS_RIM);

        ui_fill_rrect(x + 10, y + 10, cw - 20, 174, 10, (Color){8, 12, 20, 255});
        int tw = 0, th = 0;
        SDL_Texture *thb = ui_get_image_tex(mv->thumb_path, &tw, &th);
        if (thb) ui_draw_image_cover(thb, tw, th, x + 10, y + 10, cw - 20, 174, 10, 255);
        else     ui_draw_text(FONT_HERO, x + cw / 2 - 14, y + 78, ac1, "▶");

        if (mv->has_sub) {
            ui_fill_rrect(x + 20, y + 18, 46, 20, 6, (Color){42, 228, 148, 200});
            ui_draw_text(FONT_MONO, x + 28, y + 20, (Color){8, 12, 20, 255}, "SRT");
        }
        ui_draw_text_clip(FONT_MED, x + 14, y + 198, cw - 28, sel ? C_TEXT_PRI : C_TEXT_SEC, mv->title);
    }
    ui_clear_clip();
}

/* ---------- 7. SYSTEM HUB VIEW ---------- */
static void render_system(AppState *app, Color ac1) {
    ui_fill_glass(24, 78, 976, 632, 18, C_GLASS_BG, C_GLASS_RIM);
    ui_draw_text(FONT_TITLE, 48, 96, C_TEXT_PRI, "R36 Ultra X System Hub (RK3326 • 1 GB RAM • 1024×768)");

    const char *labels[8] = {
        "Display Brightness",
        "Master Audio Volume",
        "Audio Output Route (Safe Mute-Switch)",
        "CPU Governor Profile",
        "Rescan ROMs, Ports & Media",
        "Switch Launcher (DLIIIV OS / Legacy ES)",
        "Reboot Console",
        "Power Off Console"
    };
    char vals[8][96];
    snprintf(vals[0], 96, "%d%%", app->sys.brightness_pct);
    snprintf(vals[1], 96, "%d%%", app->sys.volume_pct);
    snprintf(vals[2], 96, "%s", strcmp(app->sys.audio_path, "HP") == 0 ? "Headphones (3.5mm HP)" : "Dual Stereo Speakers (SPK)");
    snprintf(vals[3], 96, "%s", app->sys.gov_mode);
    snprintf(vals[4], 96, "%d Games • %d Tracks • %d Movies", app->lib.game_count, app->media.track_count, app->media.movie_count);
    snprintf(vals[5], 96, "%s", app->sys.use_es ? "Legacy EmulationStation" : "DLIIIV OS (Active)");
    snprintf(vals[6], 96, "Restart dArkOS Kernel");
    snprintf(vals[7], 96, "Safe Sync & Halt");

    for (int i = 0; i < 8; i++) {
        int y = 148 + i * 64;
        bool sel = (app->sys_sel == i);
        ui_fill_glass(46, y, 932, 54, 12,
                      sel ? (Color){ac1.r, ac1.g, ac1.b, 38} : (Color){12, 16, 28, 210},
                      sel ? ac1 : C_GLASS_RIM);
        ui_draw_text(FONT_MED, 68, y + 16, sel ? C_TEXT_PRI : C_TEXT_SEC, labels[i]);
        int vw = ui_text_width(FONT_MONO, vals[i]);
        Color vc = (i == 6 || i == 7) ? C_GOLD : (sel ? ac1 : C_TEXT_PRI);
        ui_draw_text(FONT_MONO, 956 - vw, y + 18, vc, vals[i]);
    }
}

void ui_render_app(AppState *app) {
    Color ac1 = rgb_accent(&app->rgb, true);
    Color ac2 = rgb_accent(&app->rgb, false);

    ui_begin_frame(8, 10, 17, ac1.r, ac1.g, ac1.b, ac2.r, ac2.g, ac2.b);
    draw_top_bar(app, ac1);

    switch (app->tab) {
        case TAB_HOME:    render_home(app, ac1, ac2); break;
        case TAB_LIBRARY: render_library(app, ac1); break;
        case TAB_PORTS:   render_ports(app, ac1); break;
        case TAB_RGB:     render_rgb_studio(app, ac1, ac2); break;
        case TAB_MUSIC:   render_music(app, ac1, ac2); break;
        case TAB_MOVIES:  render_movies(app, ac1); break;
        case TAB_SYSTEM:  render_system(app, ac1); break;
        default: break;
    }

    draw_bottom_bar(app, ac1);

    /* Confirmation Modal */
    if (app->confirm_modal) {
        ui_fill_rect(0, 0, SCREEN_W, SCREEN_H, (Color){4, 6, 12, 185});
        ui_fill_glass(262, 264, 500, 220, 20, C_GLASS_ALT, ac1);
        const char *msg = app->confirm_action == 1 ? "Switch Boot Launcher to Legacy EmulationStation?" :
                          app->confirm_action == 2 ? "Reboot R36 Ultra X Now?" :
                                                     "Safely Shut Down R36 Ultra X?";
        ui_draw_text(FONT_TITLE, 294, 304, C_TEXT_PRI, "Confirm Action");
        ui_draw_text_wrap(FONT_BODY, 294, 348, 436, 2, 24, C_TEXT_SEC, msg);
        ui_fill_rrect(294, 418, 180, 40, 10, ac1);
        ui_draw_text(FONT_MED, 342, 428, (Color){8, 12, 20, 255}, "A : Confirm");
        ui_fill_rrect(494, 418, 180, 40, 10, (Color){255, 255, 255, 24});
        ui_draw_text(FONT_MED, 542, 428, C_TEXT_PRI, "B : Cancel");
    }

    /* Floating Glass Toast */
    if (app->toast[0] && ui_ticks() < app->toast_until) {
        int tw = ui_text_width(FONT_MED, app->toast) + 44;
        int tx = (SCREEN_W - tw) / 2;
        ui_fill_glass(tx, 668, tw, 40, 12, (Color){16, 22, 38, 240}, ac1);
        ui_draw_text(FONT_MED, tx + 22, 678, C_TEXT_PRI, app->toast);
    }

    ui_end_frame();
}
