#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <time.h>

static volatile sig_atomic_t g_quit = 0;

static void on_sig(int sig) {
    (void)sig;
    g_quit = 1;
}

static void apply_preset(AppState *app, int idx, bool persist) {
    if (idx < 0 || idx >= G_RGB_PRESETS_COUNT) return;
    const RgbPreset *p = &G_RGB_PRESETS[idx];
    if (app->rgb.style == RGB_STYLE_OFF) app->rgb.style = p->style;
    app->rgb.r1 = p->r1; app->rgb.g1 = p->g1; app->rgb.b1 = p->b1;
    app->rgb.r2 = p->r2; app->rgb.g2 = p->g2; app->rgb.b2 = p->b2;
    app->rgb_sync_rings = !p->is_combo;
    snprintf(app->rgb.name, sizeof(app->rgb.name), "%s", p->label);
    if (persist) {
        rgb_save_config(&app->rgb);
        rgb_notify_daemon_reload(&app->rgb);
        ui_set_toast(app, "RGB Configuration Saved", 1800);
    } else {
        uint8_t leds[8][3];
        rgb_compute_8leds(&app->rgb, app->anim_t, 0.0f, leds);
        rgb_hw_send_8leds(leds);
    }
}

static int clampi(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void launch_selected_game(AppState *app, int game_idx) {
    if (game_idx < 0 || game_idx >= app->lib.game_count) return;
    media_stop_music(&app->media);
    lib_launch_game(&app->lib, game_idx, &app->rgb);
    sys_refresh_status(&app->sys, true);
}

void ui_handle_input(AppState *app, const bool held[24], const bool pressed[24], float lx, float ly, float rx, float ry) {
    (void)lx; (void)ly; (void)rx; (void)ry;

    /* Hardware RGB Quick Hotkeys inside DLIIIV OS too */
    if (held[ACT_FN] && pressed[ACT_L3]) {
        rgb_cycle_next();
        rgb_load_config(&app->rgb);
        char msg[80];
        snprintf(msg, sizeof(msg), "RGB: %s", app->rgb.name);
        ui_set_toast(app, msg, 1500);
        return;
    }
    if (held[ACT_FN] && pressed[ACT_R3]) {
        rgb_toggle_power();
        rgb_load_config(&app->rgb);
        ui_set_toast(app, app->rgb.style == RGB_STYLE_OFF ? "RGB LEDs Off" : "RGB LEDs On", 1500);
        return;
    }
    if (app->tool_mode && ((held[ACT_FN] && pressed[ACT_START]) ||
        (pressed[ACT_B] && app->tab != TAB_LIBRARY && app->tab != TAB_MUSIC))) {
        g_quit = 1;
        return;
    }

    if (app->wifi_modal == 1) {
        if (pressed[ACT_B] || pressed[ACT_START]) {
            app->wifi_modal = 0;
        } else if (pressed[ACT_X]) {
            ui_draw_busy_overlay("SCANNING WI-FI", "Searching rk915 2.4GHz networks...");
            app->wifi_count = sys_wifi_scan(app->wifi_nets);
            app->wifi_sel = 0;
            app->wifi_scroll = 0.0f;
            ui_set_toast(app, app->wifi_count > 0 ? "Wi-Fi Scan Complete" : "No Wi-Fi Networks Found", 1500);
        } else if (pressed[ACT_Y]) {
            sys_wifi_disconnect(&app->sys);
            app->wifi_count = sys_wifi_scan(app->wifi_nets);
            ui_set_toast(app, "Wi-Fi Disconnected", 1500);
        } else if (app->wifi_count > 0) {
            if (pressed[ACT_UP])   app->wifi_sel = clampi(app->wifi_sel - 1, 0, app->wifi_count - 1);
            if (pressed[ACT_DOWN]) app->wifi_sel = clampi(app->wifi_sel + 1, 0, app->wifi_count - 1);
            if (pressed[ACT_A]) {
                const WifiNet *wn = &app->wifi_nets[app->wifi_sel];
                bool is_open = (wn->sec[0] == '\0' || strcmp(wn->sec, "--") == 0 || strcasecmp(wn->sec, "OPEN") == 0);
                if (is_open) {
                    char msg[96];
                    ui_draw_busy_overlay("CONNECTING TO WI-FI", wn->ssid);
                    bool ok = sys_wifi_connect(wn->ssid, "", msg, sizeof(msg));
                    sys_refresh_status(&app->sys, true);
                    ui_set_toast(app, msg, 2400);
                    if (ok) app->wifi_modal = 0;
                } else {
                    app->wifi_pass[0] = '\0';
                    app->wifi_pass_show = false;
                    app->kb_shift = false;
                    app->kb_row = 1;
                    app->kb_col = 0;
                    app->wifi_modal = 2;
                }
            }
        }
        return;
    }

    if (app->wifi_modal == 2) {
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
        if (pressed[ACT_UP]) {
            app->kb_row = (app->kb_row + 4) % 5;
            if (app->kb_row == 4 && app->kb_col > 5) app->kb_col = 4;
        }
        if (pressed[ACT_DOWN]) {
            app->kb_row = (app->kb_row + 1) % 5;
            if (app->kb_row == 4 && app->kb_col > 5) app->kb_col = 4;
        }
        int max_c = (app->kb_row == 4) ? 5 : 11;
        if (pressed[ACT_LEFT])  app->kb_col = (app->kb_col + max_c) % (max_c + 1);
        if (pressed[ACT_RIGHT]) app->kb_col = (app->kb_col + 1) % (max_c + 1);
        if (pressed[ACT_Y]) app->kb_shift = !app->kb_shift;
        if (pressed[ACT_SELECT]) app->wifi_pass_show = !app->wifi_pass_show;
        if (pressed[ACT_X]) {
            size_t len = strlen(app->wifi_pass);
            if (len < sizeof(app->wifi_pass) - 2) { app->wifi_pass[len] = ' '; app->wifi_pass[len + 1] = '\0'; }
        }
        if (pressed[ACT_B]) {
            size_t len = strlen(app->wifi_pass);
            if (len > 0) app->wifi_pass[len - 1] = '\0';
            else app->wifi_modal = 1;
        }
        bool do_connect = pressed[ACT_START];
        if (pressed[ACT_A]) {
            if (app->kb_row < 4) {
                const char *rstr = app->kb_shift ? rows_hi[app->kb_row] : rows_lo[app->kb_row];
                size_t len = strlen(app->wifi_pass);
                if (len < sizeof(app->wifi_pass) - 2) {
                    app->wifi_pass[len] = rstr[app->kb_col];
                    app->wifi_pass[len + 1] = '\0';
                }
            } else {
                if (app->kb_col == 0) app->kb_shift = !app->kb_shift;
                else if (app->kb_col == 1) {
                    size_t len = strlen(app->wifi_pass);
                    if (len < sizeof(app->wifi_pass) - 2) { app->wifi_pass[len] = ' '; app->wifi_pass[len + 1] = '\0'; }
                } else if (app->kb_col == 2) {
                    size_t len = strlen(app->wifi_pass);
                    if (len > 0) app->wifi_pass[len - 1] = '\0';
                } else if (app->kb_col == 3) {
                    app->wifi_pass_show = !app->wifi_pass_show;
                } else if (app->kb_col == 4) {
                    do_connect = true;
                } else if (app->kb_col == 5) {
                    app->wifi_modal = 1;
                }
            }
        }
        if (do_connect && app->wifi_sel >= 0 && app->wifi_sel < app->wifi_count) {
            const char *ssid = app->wifi_nets[app->wifi_sel].ssid;
            char msg[96];
            ui_draw_busy_overlay("CONNECTING TO WI-FI", ssid);
            bool ok = sys_wifi_connect(ssid, app->wifi_pass, msg, sizeof(msg));
            sys_refresh_status(&app->sys, true);
            ui_set_toast(app, msg, 2600);
            if (ok) app->wifi_modal = 0;
        }
        return;
    }

    if (app->confirm_modal) {
        if (pressed[ACT_B] || pressed[ACT_START]) {
            app->confirm_modal = false;
        } else if (pressed[ACT_A]) {
            int act = app->confirm_action;
            app->confirm_modal = false;
            if (act == 1) sys_switch_to_es(!app->sys.use_es);
            else if (act == 2) sys_reboot_now();
            else if (act == 3) sys_poweroff_now();
        }
        return;
    }

    /* Global Tab Navigation */
    if (pressed[ACT_L1]) {
        app->tab = (AppTab)((app->tab + TAB_COUNT - 1) % TAB_COUNT);
        return;
    }
    if (pressed[ACT_R1]) {
        app->tab = (AppTab)((app->tab + 1) % TAB_COUNT);
        return;
    }
    if (pressed[ACT_SELECT] && app->tab != TAB_RGB) {
        app->tab = TAB_RGB;
        return;
    }
    if (pressed[ACT_START] && app->tab != TAB_SYSTEM) {
        app->tab = TAB_SYSTEM;
        return;
    }

    switch (app->tab) {
        case TAB_HOME: {
            int strip_n = app->lib.recent_count > 12 ? 12 : app->lib.recent_count;
            if (pressed[ACT_DOWN]) app->home_row = 1;
            if (pressed[ACT_UP])   app->home_row = 0;

            if (app->home_row == 0 && strip_n > 0) {
                if (pressed[ACT_LEFT] && app->home_recent_sel > 0) app->home_recent_sel--;
                if (pressed[ACT_RIGHT] && app->home_recent_sel + 1 < strip_n) app->home_recent_sel++;
                if (pressed[ACT_A]) launch_selected_game(app, app->lib.recents[app->home_recent_sel]);
                if (pressed[ACT_X]) {
                    lib_toggle_favorite(&app->lib, app->lib.recents[app->home_recent_sel]);
                    ui_set_toast(app, "Toggled Favorite", 1400);
                }
            } else {
                if (pressed[ACT_LEFT] && app->home_dock_sel > 0) app->home_dock_sel--;
                if (pressed[ACT_RIGHT] && app->home_dock_sel < 3) app->home_dock_sel++;
                if (pressed[ACT_A]) {
                    if (app->home_dock_sel == 0) app->tab = TAB_LIBRARY;
                    else if (app->home_dock_sel == 1) app->tab = TAB_RGB;
                    else if (app->home_dock_sel == 2) app->tab = TAB_MUSIC;
                    else if (app->home_dock_sel == 3) app->tab = TAB_MOVIES;
                }
            }
            break;
        }

        case TAB_LIBRARY: {
            if (app->lib.sys_count <= 0) break;
            if (app->lib_focus == 0) {
                if (pressed[ACT_UP])   app->lib_sys_sel = clampi(app->lib_sys_sel - 1, 0, app->lib.sys_count - 1);
                if (pressed[ACT_DOWN]) app->lib_sys_sel = clampi(app->lib_sys_sel + 1, 0, app->lib.sys_count - 1);
                if (pressed[ACT_UP] || pressed[ACT_DOWN]) app->lib_game_sel = 0;
                if (pressed[ACT_A] || pressed[ACT_RIGHT]) app->lib_focus = 1;
            } else {
                const SystemEntry *cs = &app->lib.systems[app->lib_sys_sel];
                int *vis = app->lib.vis_idx;
                int vn = 0;
                if (vis) {
                    for (int i = 0; i < cs->game_count && vn < MAX_GAMES; i++) {
                        int gi = cs->first_game + i;
                        if (app->lib_fav_only && !app->lib.games[gi].favorite) continue;
                        vis[vn++] = gi;
                    }
                }
                if (pressed[ACT_B]) { app->lib_focus = 0; break; }
                if (pressed[ACT_X]) { app->lib_grid_mode = !app->lib_grid_mode; break; }
                if (pressed[ACT_Y]) { app->lib_fav_only = !app->lib_fav_only; app->lib_game_sel = 0; break; }
                if (vn <= 0) break;

                if (app->lib_grid_mode) {
                    if (pressed[ACT_LEFT])  app->lib_game_sel = clampi(app->lib_game_sel - 1, 0, vn - 1);
                    if (pressed[ACT_RIGHT]) app->lib_game_sel = clampi(app->lib_game_sel + 1, 0, vn - 1);
                    if (pressed[ACT_UP])    app->lib_game_sel = clampi(app->lib_game_sel - 3, 0, vn - 1);
                    if (pressed[ACT_DOWN])  app->lib_game_sel = clampi(app->lib_game_sel + 3, 0, vn - 1);
                } else {
                    if (pressed[ACT_UP])   app->lib_game_sel = clampi(app->lib_game_sel - 1, 0, vn - 1);
                    if (pressed[ACT_DOWN]) app->lib_game_sel = clampi(app->lib_game_sel + 1, 0, vn - 1);
                    if (pressed[ACT_LEFT]) { app->lib_focus = 0; break; }
                }
                if (pressed[ACT_L2]) {
                    app->lib_game_sel = clampi(app->lib_game_sel - 12, 0, vn - 1);
                    char jb[96];
                    snprintf(jb, sizeof(jb), "%.26s (%d/%d)", app->lib.games[vis[app->lib_game_sel]].name, app->lib_game_sel + 1, vn);
                    ui_set_toast(app, jb, 1100);
                }
                if (pressed[ACT_R2]) {
                    app->lib_game_sel = clampi(app->lib_game_sel + 12, 0, vn - 1);
                    char jb[96];
                    snprintf(jb, sizeof(jb), "%.26s (%d/%d)", app->lib.games[vis[app->lib_game_sel]].name, app->lib_game_sel + 1, vn);
                    ui_set_toast(app, jb, 1100);
                }
                if (pressed[ACT_A]) launch_selected_game(app, vis[app->lib_game_sel]);
            }
            break;
        }

        case TAB_PORTS: {
            if (app->lib.port_sys_idx < 0) break;
            const SystemEntry *ps = &app->lib.systems[app->lib.port_sys_idx];
            int pn = ps->game_count;
            if (pn <= 0) break;
            if (pressed[ACT_LEFT])  app->port_sel = clampi(app->port_sel - 1, 0, pn - 1);
            if (pressed[ACT_RIGHT]) app->port_sel = clampi(app->port_sel + 1, 0, pn - 1);
            if (pressed[ACT_UP])    app->port_sel = clampi(app->port_sel - 3, 0, pn - 1);
            if (pressed[ACT_DOWN])  app->port_sel = clampi(app->port_sel + 3, 0, pn - 1);
            if (pressed[ACT_L2])    app->port_sel = clampi(app->port_sel - 6, 0, pn - 1);
            if (pressed[ACT_R2])    app->port_sel = clampi(app->port_sel + 6, 0, pn - 1);
            if (pressed[ACT_X]) {
                lib_toggle_favorite(&app->lib, ps->first_game + app->port_sel);
                ui_set_toast(app, "Toggled Port Favorite", 1400);
            }
            if (pressed[ACT_A]) launch_selected_game(app, ps->first_game + app->port_sel);
            break;
        }

        case TAB_RGB: {
            if (pressed[ACT_L2]) { app->rgb_subtab = (app->rgb_subtab + 3) % 4; break; }
            if (pressed[ACT_R2]) { app->rgb_subtab = (app->rgb_subtab + 1) % 4; break; }
            if (pressed[ACT_X]) {
                app->rgb.style = (app->rgb.style == RGB_STYLE_OFF) ? RGB_STYLE_SOLID : RGB_STYLE_OFF;
                rgb_save_config(&app->rgb);
                rgb_notify_daemon_reload(&app->rgb);
                ui_set_toast(app, app->rgb.style == RGB_STYLE_OFF ? "RGB LEDs Off" : "RGB LEDs Enabled", 1500);
                break;
            }
            if (pressed[ACT_Y]) {
                if (app->rgb_subtab == 0) {
                    int page = app->rgb_preset_sel / 18;
                    int next_page = (page == 0) ? 1 : 0;
                    app->rgb_preset_sel = next_page * 18 + (app->rgb_preset_sel % 18);
                    if (app->rgb_preset_sel >= G_RGB_PRESETS_COUNT) app->rgb_preset_sel = G_RGB_PRESETS_COUNT - 1;
                    apply_preset(app, app->rgb_preset_sel, false);
                } else {
                    app->rgb_sync_rings = !app->rgb_sync_rings;
                    if (app->rgb_sync_rings) {
                        app->rgb.r2 = app->rgb.r1; app->rgb.g2 = app->rgb.g1; app->rgb.b2 = app->rgb.b1;
                    }
                }
            }

            if (app->rgb_subtab == 0) {
                if (pressed[ACT_LEFT])  app->rgb_preset_sel = clampi(app->rgb_preset_sel - 1, 0, G_RGB_PRESETS_COUNT - 1);
                if (pressed[ACT_RIGHT]) app->rgb_preset_sel = clampi(app->rgb_preset_sel + 1, 0, G_RGB_PRESETS_COUNT - 1);
                if (pressed[ACT_UP])    app->rgb_preset_sel = clampi(app->rgb_preset_sel - 6, 0, G_RGB_PRESETS_COUNT - 1);
                if (pressed[ACT_DOWN])  app->rgb_preset_sel = clampi(app->rgb_preset_sel + 6, 0, G_RGB_PRESETS_COUNT - 1);
                if (pressed[ACT_LEFT] || pressed[ACT_RIGHT] || pressed[ACT_UP] || pressed[ACT_DOWN]) {
                    apply_preset(app, app->rgb_preset_sel, false);
                }
                if (pressed[ACT_A]) apply_preset(app, app->rgb_preset_sel, true);
            } else if (app->rgb_subtab == 1) {
                if (pressed[ACT_LEFT])  app->rgb_anim_sel = clampi(app->rgb_anim_sel - 1, 0, 6);
                if (pressed[ACT_RIGHT]) app->rgb_anim_sel = clampi(app->rgb_anim_sel + 1, 0, 6);
                if (pressed[ACT_UP])    app->rgb_anim_sel = clampi(app->rgb_anim_sel - 2, 0, 6);
                if (pressed[ACT_DOWN])  app->rgb_anim_sel = clampi(app->rgb_anim_sel + 2, 0, 6);
                if (pressed[ACT_A]) {
                    app->rgb.style = (RgbStyle)app->rgb_anim_sel;
                    rgb_save_config(&app->rgb);
                    rgb_notify_daemon_reload(&app->rgb);
                    ui_set_toast(app, "Animation Mode Applied", 1600);
                }
            } else if (app->rgb_subtab == 2) {
                if (pressed[ACT_UP])   app->rgb_mixer_row = clampi(app->rgb_mixer_row - 1, 0, 7);
                if (pressed[ACT_DOWN]) app->rgb_mixer_row = clampi(app->rgb_mixer_row + 1, 0, 7);
                int delta = pressed[ACT_RIGHT] ? 10 : (pressed[ACT_LEFT] ? -10 : 0);
                if (delta != 0) {
                    if (app->rgb_mixer_row == 0) {
                        app->rgb_sync_rings = !app->rgb_sync_rings;
                    } else if (app->rgb_mixer_row <= 3) {
                        if (app->rgb_mixer_row == 1) app->rgb.r1 = (uint8_t)clampi((int)app->rgb.r1 + delta, 0, 255);
                        if (app->rgb_mixer_row == 2) app->rgb.g1 = (uint8_t)clampi((int)app->rgb.g1 + delta, 0, 255);
                        if (app->rgb_mixer_row == 3) app->rgb.b1 = (uint8_t)clampi((int)app->rgb.b1 + delta, 0, 255);
                        if (app->rgb_sync_rings) {
                            app->rgb.r2 = app->rgb.r1; app->rgb.g2 = app->rgb.g1; app->rgb.b2 = app->rgb.b1;
                        }
                    } else if (app->rgb_mixer_row <= 6) {
                        if (app->rgb_mixer_row == 4) app->rgb.r2 = (uint8_t)clampi((int)app->rgb.r2 + delta, 0, 255);
                        if (app->rgb_mixer_row == 5) app->rgb.g2 = (uint8_t)clampi((int)app->rgb.g2 + delta, 0, 255);
                        if (app->rgb_mixer_row == 6) app->rgb.b2 = (uint8_t)clampi((int)app->rgb.b2 + delta, 0, 255);
                        app->rgb_sync_rings = false;
                    } else {
                        app->rgb.brightness = clampi(app->rgb.brightness + (delta > 0 ? 5 : -5), 5, 100);
                    }
                    snprintf(app->rgb.name, sizeof(app->rgb.name), "Custom Mix");
                    uint8_t leds[8][3];
                    rgb_compute_8leds(&app->rgb, app->anim_t, 0.0f, leds);
                    rgb_hw_send_8leds(leds);
                }
                if (pressed[ACT_A]) {
                    rgb_save_config(&app->rgb);
                    rgb_notify_daemon_reload(&app->rgb);
                    ui_set_toast(app, "Custom RGB Saved", 1600);
                }
            } else {
                if (pressed[ACT_LEFT])  app->rgb.brightness = clampi(app->rgb.brightness - 5, 5, 100);
                if (pressed[ACT_RIGHT]) app->rgb.brightness = clampi(app->rgb.brightness + 5, 5, 100);
                if (pressed[ACT_LEFT] || pressed[ACT_RIGHT] || pressed[ACT_A]) {
                    rgb_save_config(&app->rgb);
                    rgb_notify_daemon_reload(&app->rgb);
                    if (pressed[ACT_A]) ui_set_toast(app, "Brightness Saved", 1400);
                }
            }
            break;
        }

        case TAB_MUSIC: {
            if (pressed[ACT_UP])   app->music_sel = clampi(app->music_sel - 1, 0, app->media.track_count - 1);
            if (pressed[ACT_DOWN]) app->music_sel = clampi(app->music_sel + 1, 0, app->media.track_count - 1);
            if (pressed[ACT_A] && app->media.track_count > 0) {
                if (app->media.playing && app->media.cur_track == app->music_sel) {
                    media_toggle_pause(&app->media);
                } else {
                    media_play_track(&app->media, app->music_sel);
                }
            }
            if (pressed[ACT_B]) media_stop_music(&app->media);
            if (pressed[ACT_X]) {
                app->media.bg_mode = !app->media.bg_mode;
                ui_set_toast(app, app->media.bg_mode ? "Background Music Enabled" : "Background Music Off", 1500);
            }
            if (pressed[ACT_Y]) {
                app->media.shuffle = !app->media.shuffle;
                ui_set_toast(app, app->media.shuffle ? "Shuffle On" : "Shuffle Off", 1400);
            }
            if (pressed[ACT_L2]) media_seek_rel(&app->media, -10.0);
            if (pressed[ACT_R2]) media_seek_rel(&app->media, 10.0);
            if (pressed[ACT_LEFT])  media_next_track(&app->media, -1);
            if (pressed[ACT_RIGHT]) media_next_track(&app->media, +1);
            break;
        }

        case TAB_MOVIES: {
            if (pressed[ACT_X]) {
                media_scan(&app->media);
                ui_set_toast(app, "Media Folders Rescanned", 1600);
            }
            if (app->media.movie_count <= 0) break;
            if (pressed[ACT_LEFT])  app->movie_sel = clampi(app->movie_sel - 1, 0, app->media.movie_count - 1);
            if (pressed[ACT_RIGHT]) app->movie_sel = clampi(app->movie_sel + 1, 0, app->media.movie_count - 1);
            if (pressed[ACT_UP])    app->movie_sel = clampi(app->movie_sel - 3, 0, app->media.movie_count - 1);
            if (pressed[ACT_DOWN])  app->movie_sel = clampi(app->movie_sel + 3, 0, app->media.movie_count - 1);
            if (pressed[ACT_A]) {
                media_launch_movie(&app->media, app->movie_sel, &app->rgb);
                sys_refresh_status(&app->sys, true);
            }
            break;
        }

        case TAB_SYSTEM: {
            if (pressed[ACT_UP])   app->sys_sel = clampi(app->sys_sel - 1, 0, SYS_SETTING_COUNT - 1);
            if (pressed[ACT_DOWN]) app->sys_sel = clampi(app->sys_sel + 1, 0, SYS_SETTING_COUNT - 1);
            if (pressed[ACT_X]) {
                sys_refresh_status(&app->sys, true);
                ui_set_toast(app, "Hardware Telemetry Refreshed", 1400);
            }
            int dir = pressed[ACT_RIGHT] ? 1 : (pressed[ACT_LEFT] ? -1 : 0);
            int s = app->sys_sel;
            if (s == 0 && pressed[ACT_A]) {
                ui_draw_busy_overlay("SCANNING WI-FI", "Searching rk915 2.4GHz networks...");
                app->wifi_count = sys_wifi_scan(app->wifi_nets);
                app->wifi_sel = 0;
                app->wifi_scroll = 0.0f;
                app->wifi_modal = 1;
            } else if (s == 1 && (dir != 0 || pressed[ACT_A])) {
                app->settings.ssh_enabled = !app->sys.ssh_active;
                sys_set_ssh(app->settings.ssh_enabled, &app->sys);
                sys_save_settings(&app->settings);
                ui_set_toast(app, app->sys.ssh_active ? "SSH Server Enabled" : "SSH Server Disabled", 1600);
            } else if (s == 2 && pressed[ACT_A]) {
                char msg[96];
                ui_draw_busy_overlay("SYNCING SYSTEM CLOCK", "Contacting NTP servers...");
                sys_sync_time_ntp(&app->sys, msg, sizeof(msg));
                ui_set_toast(app, msg, 1800);
            } else if (s == 3 && (dir != 0 || pressed[ACT_A])) {
                sys_set_brightness(app->sys.brightness_pct + (dir ? dir * 10 : 10), &app->sys);
            } else if (s == 4 && (dir != 0 || pressed[ACT_A])) {
                app->settings.glow_level = (app->settings.glow_level + (dir < 0 ? 2 : 1)) % 3;
                ui_set_glow_level(app->settings.glow_level);
                sys_save_settings(&app->settings);
            } else if (s == 5 && (dir != 0 || pressed[ACT_A])) {
                app->settings.clock_24h = !app->settings.clock_24h;
                app->sys.clock_24h = app->settings.clock_24h;
                sys_refresh_status(&app->sys, false);
                sys_save_settings(&app->settings);
            } else if (s == 6 && (dir != 0 || pressed[ACT_A])) {
                static const int tabs_ring[4] = {TAB_HOME, TAB_LIBRARY, TAB_PORTS, TAB_MUSIC};
                int idx = 0;
                for (int k = 0; k < 4; k++) if (tabs_ring[k] == app->settings.startup_tab) { idx = k; break; }
                idx = (idx + (dir < 0 ? 3 : 1)) % 4;
                app->settings.startup_tab = tabs_ring[idx];
                sys_save_settings(&app->settings);
            } else if (s == 7 && (dir != 0 || pressed[ACT_A])) {
                sys_set_volume(app->sys.volume_pct + (dir ? dir * 5 : 5), &app->sys);
            } else if (s == 8 && (dir != 0 || pressed[ACT_A])) {
                sys_toggle_audio_path(&app->sys);
                ui_set_toast(app, "Audio Route Updated Safely", 1400);
            } else if (s == 9 && (dir != 0 || pressed[ACT_A])) {
                app->settings.bg_music = !app->settings.bg_music;
                app->media.bg_mode = app->settings.bg_music;
                sys_save_settings(&app->settings);
            } else if (s == 10 && (dir != 0 || pressed[ACT_A])) {
                static const char *govs[3] = {"performance", "ondemand", "powersave"};
                int idx = 0;
                for (int k = 0; k < 3; k++) if (strcmp(app->sys.gov_mode, govs[k]) == 0) { idx = k; break; }
                idx = (idx + (dir < 0 ? 2 : 1)) % 3;
                sys_set_governor(govs[idx], &app->sys);
                ui_set_toast(app, app->sys.gov_mode, 1400);
            } else if (s == 11 && (dir != 0 || pressed[ACT_A])) {
                app->settings.gpu_perf = !app->settings.gpu_perf;
                sys_set_gpu_perf(app->settings.gpu_perf, &app->sys);
                sys_save_settings(&app->settings);
            } else if (s == 12 && (dir != 0 || pressed[ACT_A])) {
                app->settings.ra_shader = !app->settings.ra_shader;
                sys_set_ra_shader(app->settings.ra_shader);
                sys_save_settings(&app->settings);
                ui_set_toast(app, app->settings.ra_shader ? "2D Sharp-Bilinear Enabled" : "Raw Pixels Enabled", 1500);
            } else if (s == 13 && pressed[ACT_A]) {
                ui_draw_busy_overlay("RESCANNING CONSOLE...", "Scanning ROMs, Ports, Music & Movies");
                lib_scan_all(&app->lib);
                media_scan(&app->media);
                ui_set_toast(app, "All Libraries & Media Rescanned", 1800);
            } else if (s == 14 && pressed[ACT_A]) {
                sys_clear_thumb_cache();
                ui_set_toast(app, "Thumbnail Cache Cleared", 1500);
            } else if (s == 15 && pressed[ACT_A]) {
                app->confirm_modal = true;
                app->confirm_action = 1;
            } else if (s == 16 && pressed[ACT_A]) {
                app->confirm_modal = true;
                app->confirm_action = 2;
            } else if (s == 17 && pressed[ACT_A]) {
                app->confirm_modal = true;
                app->confirm_action = 3;
            }
            break;
        }
        default: break;
    }
}

int main(int argc, char **argv) {
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    srand((unsigned int)time(NULL));

    AppState *app = (AppState *)calloc(1, sizeof(AppState));
    if (!app) return 1;

    sys_load_settings(&app->settings);
    app->tab = (AppTab)app->settings.startup_tab;
    if (app->tab < 0 || app->tab >= TAB_COUNT) app->tab = TAB_HOME;
    app->sys.clock_24h = app->settings.clock_24h;
    app->lib_grid_mode = true;
    app->rgb_sync_rings = true;
    app->media.bg_mode = app->settings.bg_music;

    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--tab") == 0) {
            app->tool_mode = true;
            if (strcmp(argv[i + 1], "rgb") == 0)     app->tab = TAB_RGB;
            if (strcmp(argv[i + 1], "music") == 0)   app->tab = TAB_MUSIC;
            if (strcmp(argv[i + 1], "movies") == 0)  app->tab = TAB_MOVIES;
            if (strcmp(argv[i + 1], "ports") == 0)   app->tab = TAB_PORTS;
            if (strcmp(argv[i + 1], "library") == 0) app->tab = TAB_LIBRARY;
            if (strcmp(argv[i + 1], "system") == 0)  app->tab = TAB_SYSTEM;
        }
    }

    rgb_load_config(&app->rgb);
    rgb_notify_daemon_reload(&app->rgb);

    if (!ui_init()) {
        fprintf(stderr, "[dliiiv-os] Failed to initialize SDL2 KMSDRM video.\n");
        free(app);
        return 1;
    }
    ui_set_glow_level(app->settings.glow_level);

    ui_draw_splash("Loading Console Libraries & Media...");
    sys_refresh_status(&app->sys, true);
    lib_init(&app->lib);
    lib_scan_all(&app->lib);
    media_init(&app->media);
    media_scan(&app->media);

    bool held[24] = {0}, pressed[24] = {0};
    uint32_t last_t = ui_ticks();
    uint32_t last_hw = last_t;
    double last_rgb_tx = 0.0;

    while (!g_quit) {
        uint32_t now = ui_ticks();
        double dt = (now - last_t) / 1000.0;
        if (dt < 0.001) dt = 0.016;
        if (dt > 0.1) dt = 0.1;
        last_t = now;
        app->anim_t += dt;

        bool quit_req = false;
        float lx = 0, ly = 0, rx = 0, ry = 0;
        ui_poll_inputs(held, pressed, &lx, &ly, &rx, &ry, &quit_req);
        if (quit_req) break;

        ui_handle_input(app, held, pressed, lx, ly, rx, ry);

        if (app->media.playing) {
            /* Keep playing inside Music tab, or anywhere while bg_mode is active */
            if (app->tab == TAB_MUSIC || app->media.bg_mode) {
                media_tick(&app->media, dt);
            }
        }

        if (now - last_hw > 1000) {
            sys_refresh_status(&app->sys, false);
            last_hw = now;
        }

        /* Live Synth/Reactive hardware push inside RGB/Music views */
        if (app->rgb.style == RGB_STYLE_SYNTH && app->anim_t - last_rgb_tx >= 0.033) {
            last_rgb_tx = app->anim_t;
            float e = 0.0f;
            for (int b = 0; b < 12; b++) e += app->media.spectrum[b];
            e /= 12.0f;
            uint8_t leds[8][3];
            rgb_compute_8leds(&app->rgb, app->anim_t, e, leds);
            rgb_hw_send_8leds(leds);
        }

        if (app->tab == TAB_MOVIES) {
            media_ensure_next_movie_thumb(&app->media);
        }

        ui_render_app(app);

        uint32_t spent = ui_ticks() - now;
        if (spent < 16) ui_sleep_ms(16 - spent);
    }

    media_shutdown(&app->media);
    lib_free(&app->lib);
    ui_shutdown();
    rgb_hw_close();
    free(app);
    return 0;
}
