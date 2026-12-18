#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <time.h>

#ifndef _WIN32
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif

static volatile sig_atomic_t g_quit = 0;
static volatile sig_atomic_t g_power_sig = 0;

static void on_sig(int sig) {
    (void)sig;
    g_quit = 1;
}

static void on_power_sig(int sig) {
    (void)sig;
    g_power_sig = 1;
}

static void haptic_toggle_click(const AppState *app) {
    if (!app->settings.ui_haptics) return;
    int amp = app->settings.rumble_pct > 0 ? (app->settings.rumble_pct / 2 + 15) : 40;
    if (amp > 100) amp = 100;
    ui_rumble_pulse(amp, 28);
}

static void sync_rgb_ui_fields(AppState *app) {
    app->rgb_anim_sel = (int)app->rgb.style;
    if (app->rgb.style != RGB_STYLE_OFF) {
        app->rgb_last_active_style = app->rgb.style;
    } else if (app->rgb_last_active_style == RGB_STYLE_OFF) {
        app->rgb_last_active_style = RGB_STYLE_SOLID;
    }
    app->rgb_sync_rings = (app->rgb.r1 == app->rgb.r2 && app->rgb.g1 == app->rgb.g2 && app->rgb.b1 == app->rgb.b2);
    for (int i = 0; i < G_RGB_PRESETS_COUNT; i++) {
        if (G_RGB_PRESETS[i].r1 == app->rgb.r1 && G_RGB_PRESETS[i].g1 == app->rgb.g1 && G_RGB_PRESETS[i].b1 == app->rgb.b1 &&
            G_RGB_PRESETS[i].r2 == app->rgb.r2 && G_RGB_PRESETS[i].g2 == app->rgb.g2 && G_RGB_PRESETS[i].b2 == app->rgb.b2) {
            app->rgb_preset_sel = i;
            break;
        }
    }
}

static void apply_preset(AppState *app, int idx, bool persist) {
    if (idx < 0 || idx >= G_RGB_PRESETS_COUNT) return;
    const RgbPreset *p = &G_RGB_PRESETS[idx];
    if (app->rgb.style == RGB_STYLE_OFF || app->rgb.style == RGB_STYLE_RAINBOW) {
        app->rgb.style = p->style;
    }
    app->rgb.r1 = p->r1; app->rgb.g1 = p->g1; app->rgb.b1 = p->b1;
    app->rgb.r2 = p->r2; app->rgb.g2 = p->g2; app->rgb.b2 = p->b2;
    app->rgb_sync_rings = !p->is_combo;
    app->rgb_anim_sel = (int)app->rgb.style;
    if (app->rgb.style != RGB_STYLE_OFF) app->rgb_last_active_style = app->rgb.style;
    snprintf(app->rgb.name, sizeof(app->rgb.name), "%s", p->label);
    if (persist) {
        rgb_save_config(&app->rgb);
        rgb_notify_daemon_reload(&app->rgb);
        haptic_toggle_click(app);
        ui_set_toast(app, "RGB Configuration Saved", 1800);
    } else {
        uint8_t leds[8][3];
        rgb_compute_8leds(&app->rgb, app->anim_t, 0.0f, leds);
        rgb_hw_preview_leds(leds);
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
    const GameEntry *g = &app->lib.games[game_idx];
    const SystemEntry *s = &app->lib.systems[g->sys_idx];
    ui_play_launch_anim(app, g->name, s->fullname, g->img_path);
    GameExitInfo info;
    lib_launch_game(&app->lib, game_idx, &app->rgb, &info);
    app->resume_fade = 1.0f;
    sys_refresh_status(&app->sys, true);

    if (info.power_menu_req) {
        app->power_menu = true;
        app->power_from_game = true;
        app->power_from_frozen = info.was_frozen;
        app->power_last_game_idx = game_idx;
        app->power_sel = 0;
        app->power_anim = 0.0f;
    } else if (info.had_issue) {
        app->crash_modal = true;
        app->crash_game_idx = game_idx;
        app->crash_sel = 0;
        app->crash_anim = 0.0f;
        app->crash_info = info;
    }
}

static void enter_sleep_from_menu(AppState *app) {
    app->power_menu = false;
    app->power_from_game = false;
    ui_draw_busy_overlay("ENTERING SLEEP MODE", "Tap Power button to wake up");
    sys_suspend_now();
    rgb_load_config(&app->rgb);
    sync_rgb_ui_fields(app);
    rgb_notify_daemon_reload(&app->rgb);
    sys_refresh_status(&app->sys, true);
    app->resume_fade = 1.0f;
    if (app->power_only_mode) g_quit = 1;
}

static void execute_power_menu_choice(AppState *app, int slot) {
    if (app->power_from_game) {
        if (slot == 0) {
            int gi = app->power_last_game_idx;
            app->power_menu = false;
            app->power_from_game = false;
            sys_cleanup_before_reload();
            launch_selected_game(app, gi);
        } else if (slot == 1) {
            app->power_menu = false;
            app->power_from_game = false;
            if (app->power_only_mode) g_quit = 1;
        } else if (slot == 2) {
            enter_sleep_from_menu(app);
        } else if (slot == 3) {
            app->power_menu = false;
            ui_play_power_anim(app, true);
            sys_reboot_now();
        } else if (slot == 4) {
            app->power_menu = false;
            ui_play_power_anim(app, false);
            sys_poweroff_now();
        } else if (slot == 5) {
            if (app->rgb.style == RGB_STYLE_OFF) {
                app->rgb.style = (app->rgb_last_active_style != RGB_STYLE_OFF) ? app->rgb_last_active_style : RGB_STYLE_SOLID;
            } else {
                app->rgb_last_active_style = app->rgb.style;
                app->rgb.style = RGB_STYLE_OFF;
            }
            app->rgb_anim_sel = (int)app->rgb.style;
            rgb_save_config(&app->rgb);
            rgb_notify_daemon_reload(&app->rgb);
            haptic_toggle_click(app);
            ui_set_toast(app, app->rgb.style == RGB_STYLE_OFF ? "RGB LEDs Off" : "RGB LEDs Enabled", 1500);
        }
    } else {
        if (slot == 0) {
            app->power_menu = false;
            if (app->power_only_mode) g_quit = 1;
        } else if (slot == 1) {
            enter_sleep_from_menu(app);
        } else if (slot == 2) {
            app->power_menu = false;
            ui_play_power_anim(app, true);
            sys_reboot_now();
        } else if (slot == 3) {
            app->power_menu = false;
            ui_play_power_anim(app, false);
            sys_poweroff_now();
        } else if (slot == 4) {
            if (app->rgb.style == RGB_STYLE_OFF) {
                app->rgb.style = (app->rgb_last_active_style != RGB_STYLE_OFF) ? app->rgb_last_active_style : RGB_STYLE_SOLID;
            } else {
                app->rgb_last_active_style = app->rgb.style;
                app->rgb.style = RGB_STYLE_OFF;
            }
            app->rgb_anim_sel = (int)app->rgb.style;
            rgb_save_config(&app->rgb);
            rgb_notify_daemon_reload(&app->rgb);
            haptic_toggle_click(app);
            ui_set_toast(app, app->rgb.style == RGB_STYLE_OFF ? "RGB LEDs Off" : "RGB LEDs Enabled", 1500);
        } else if (slot == 5) {
            app->power_menu = false;
            sys_switch_to_es(!app->sys.use_es);
        }
    }
}

void ui_handle_input(AppState *app, const bool held[24], const bool pressed[24], float lx, float ly, float rx, float ry) {
    app->stick_lx = lx;
    app->stick_ly = ly;
    app->stick_rx = rx;
    app->stick_ry = ry;

    /* Button Capture Mode inside Controls Remapper intercepts next raw physical button */
    if (app->ctrl_capturing) {
        int raw_b = ui_poll_captured_btn();
        if (raw_b >= 0) {
            app->ctrl_capturing = false;
            ButtonRemap *rm = (app->ctrl_scope_idx == 0) ? &app->uni_remap : &app->scope_remap;
            int idx = app->ctrl_btn_sel;
            if (idx >= 0 && idx < REMAP_BTN_COUNT) {
                int prev_phys = rm->phys_btn[idx];
                /* Swap cleanly if another action already uses raw_b so no button goes missing */
                for (int k = 0; k < REMAP_BTN_COUNT; k++) {
                    if (k != idx && rm->phys_btn[k] == raw_b) {
                        rm->phys_btn[k] = prev_phys;
                    }
                }
                rm->phys_btn[idx] = raw_b;
                const char *sid = (app->ctrl_scope_idx > 0 && app->ctrl_scope_idx <= app->lib.sys_count)
                    ? app->lib.systems[app->ctrl_scope_idx - 1].id : NULL;
                rm->overridden = (sid != NULL);
                sys_save_remap(sid, rm, &app->settings);
                if (!sid) {
                    ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                        app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
                }
                ui_rumble_pulse(app->settings.rumble_pct, 80);
                char tb[64];
                snprintf(tb, sizeof(tb), "Bound %s -> %s", sys_remap_btn_name(idx), sys_phys_btn_name(raw_b));
                ui_set_toast(app, tb, 1600);
            }
        } else if (pressed[ACT_B]) {
            ui_cancel_btn_capture();
            app->ctrl_capturing = false;
        }
        return;
    }

    if (app->power_menu) {
        if (pressed[ACT_LEFT])  { app->power_sel = (app->power_sel % 3 == 0) ? app->power_sel + 2 : app->power_sel - 1; haptic_toggle_click(app); }
        if (pressed[ACT_RIGHT]) { app->power_sel = (app->power_sel % 3 == 2) ? app->power_sel - 2 : app->power_sel + 1; haptic_toggle_click(app); }
        if (pressed[ACT_UP] || pressed[ACT_DOWN]) { app->power_sel = (app->power_sel + 3) % 6; haptic_toggle_click(app); }
        if (pressed[ACT_L1]) { sys_set_brightness(app->sys.brightness_pct - 10, &app->sys); }
        if (pressed[ACT_R1]) { sys_set_brightness(app->sys.brightness_pct + 10, &app->sys); }
        if (pressed[ACT_B] || pressed[ACT_START]) {
            app->power_menu = false;
            app->power_from_game = false;
            if (app->power_only_mode) g_quit = 1;
        } else if (pressed[ACT_A]) {
            execute_power_menu_choice(app, app->power_sel);
        }
        return;
    }

    if (app->crash_modal) {
        if (pressed[ACT_LEFT] || pressed[ACT_RIGHT]) {
            app->crash_sel = (app->crash_sel == 0) ? 1 : 0;
            haptic_toggle_click(app);
        } else if (pressed[ACT_B]) {
            app->crash_modal = false;
        } else if (pressed[ACT_A]) {
            int gi = app->crash_game_idx;
            bool reload = (app->crash_sel == 0);
            app->crash_modal = false;
            if (reload) {
                sys_cleanup_before_reload();
                launch_selected_game(app, gi);
            }
        }
        return;
    }

    /* Hardware RGB Quick Hotkeys fallback ONLY if background evdev daemon is not running */
    if (!rgb_hotkey_service_running()) {
        if (held[ACT_FN] && pressed[ACT_L3]) {
            rgb_cycle_next();
            rgb_load_config(&app->rgb);
            sync_rgb_ui_fields(app);
            char msg[80];
            snprintf(msg, sizeof(msg), "RGB: %s", app->rgb.name);
            ui_set_toast(app, msg, 1500);
            return;
        }
        if (held[ACT_FN] && pressed[ACT_R3]) {
            rgb_toggle_power();
            rgb_load_config(&app->rgb);
            sync_rgb_ui_fields(app);
            ui_set_toast(app, app->rgb.style == RGB_STYLE_OFF ? "RGB LEDs Off" : "RGB LEDs On", 1500);
            return;
        }
    }
    if (app->tool_mode && ((held[ACT_FN] && pressed[ACT_START]) ||
        (pressed[ACT_B] && app->tab != TAB_LIBRARY && app->tab != TAB_MUSIC && !(app->tab == TAB_SYSTEM && app->sys_subtab == 2)))) {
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
            else if (act == 2) { ui_play_power_anim(app, true);  sys_reboot_now(); }
            else if (act == 3) { ui_play_power_anim(app, false); sys_poweroff_now(); }
        }
        return;
    }

    /* Global Tab Navigation with smooth directional transitions */
    if (pressed[ACT_L1]) {
        if (app->tab == TAB_RGB) rgb_hw_release_preview();
        app->tab = (AppTab)((app->tab + TAB_COUNT - 1) % TAB_COUNT);
        app->tab_slide_dir = -1;
        app->tab_anim = 1.0f;
        app->sel_pulse = 1.0f;
        return;
    }
    if (pressed[ACT_R1]) {
        if (app->tab == TAB_RGB) rgb_hw_release_preview();
        app->tab = (AppTab)((app->tab + 1) % TAB_COUNT);
        app->tab_slide_dir = 1;
        app->tab_anim = 1.0f;
        app->sel_pulse = 1.0f;
        return;
    }
    if (pressed[ACT_SELECT] && app->tab != TAB_RGB) {
        app->tab_slide_dir = (TAB_RGB > app->tab) ? 1 : -1;
        app->tab = TAB_RGB;
        app->tab_anim = 1.0f;
        app->sel_pulse = 1.0f;
        return;
    }
    if (pressed[ACT_START] && app->tab != TAB_SYSTEM) {
        if (app->tab == TAB_RGB) rgb_hw_release_preview();
        app->tab_slide_dir = 1;
        app->tab = TAB_SYSTEM;
        app->tab_anim = 1.0f;
        app->sel_pulse = 1.0f;
        return;
    }

    switch (app->tab) {
        case TAB_HOME: {
            int strip_n = app->lib.recent_count > 12 ? 12 : app->lib.recent_count;
            if (pressed[ACT_DOWN] || pressed[ACT_UP]) app->sel_pulse = 1.0f;
            if (pressed[ACT_DOWN]) app->home_row = 1;
            if (pressed[ACT_UP])   app->home_row = 0;

            if (app->home_row == 0 && strip_n > 0) {
                if (pressed[ACT_LEFT] && app->home_recent_sel > 0) { app->home_recent_sel--; app->hero_anim = 1.0f; app->sel_pulse = 1.0f; }
                if (pressed[ACT_RIGHT] && app->home_recent_sel + 1 < strip_n) { app->home_recent_sel++; app->hero_anim = 1.0f; app->sel_pulse = 1.0f; }
                if (pressed[ACT_A]) launch_selected_game(app, app->lib.recents[app->home_recent_sel]);
                if (pressed[ACT_X]) {
                    lib_toggle_favorite(&app->lib, app->lib.recents[app->home_recent_sel]);
                    ui_set_toast(app, "Toggled Favorite", 1400);
                }
            } else {
                if (pressed[ACT_LEFT] && app->home_dock_sel > 0) { app->home_dock_sel--; app->sel_pulse = 1.0f; }
                if (pressed[ACT_RIGHT] && app->home_dock_sel < 3) { app->home_dock_sel++; app->sel_pulse = 1.0f; }
                if (pressed[ACT_A]) {
                    app->tab_slide_dir = 1;
                    app->tab_anim = 1.0f;
                    app->sel_pulse = 1.0f;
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
                int vn = lib_get_visible(&app->lib, app->lib_sys_sel, app->lib_fav_only);
                int *vis = app->lib.vis_idx;
                if (pressed[ACT_B]) { app->lib_focus = 0; break; }
                if (pressed[ACT_X]) { app->lib_grid_mode = !app->lib_grid_mode; haptic_toggle_click(app); break; }
                if (pressed[ACT_Y]) { app->lib_fav_only = !app->lib_fav_only; app->lib_game_sel = 0; haptic_toggle_click(app); break; }
                if (!vis || vn <= 0) break;
                if (app->lib_game_sel >= vn) app->lib_game_sel = vn - 1;

                if (app->lib_grid_mode) {
                    if (pressed[ACT_LEFT])  { app->lib_game_sel = clampi(app->lib_game_sel - 1, 0, vn - 1); app->sel_pulse = 1.0f; }
                    if (pressed[ACT_RIGHT]) { app->lib_game_sel = clampi(app->lib_game_sel + 1, 0, vn - 1); app->sel_pulse = 1.0f; }
                    if (pressed[ACT_UP])    { app->lib_game_sel = clampi(app->lib_game_sel - 3, 0, vn - 1); app->sel_pulse = 1.0f; }
                    if (pressed[ACT_DOWN])  { app->lib_game_sel = clampi(app->lib_game_sel + 3, 0, vn - 1); app->sel_pulse = 1.0f; }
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
            if (pressed[ACT_LEFT])  { app->port_sel = clampi(app->port_sel - 1, 0, pn - 1); app->sel_pulse = 1.0f; }
            if (pressed[ACT_RIGHT]) { app->port_sel = clampi(app->port_sel + 1, 0, pn - 1); app->sel_pulse = 1.0f; }
            if (pressed[ACT_UP])    { app->port_sel = clampi(app->port_sel - 3, 0, pn - 1); app->sel_pulse = 1.0f; }
            if (pressed[ACT_DOWN])  { app->port_sel = clampi(app->port_sel + 3, 0, pn - 1); app->sel_pulse = 1.0f; }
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
            if (pressed[ACT_L2]) { rgb_hw_release_preview(); app->rgb_subtab = (app->rgb_subtab + 3) % 4; break; }
            if (pressed[ACT_R2]) { rgb_hw_release_preview(); app->rgb_subtab = (app->rgb_subtab + 1) % 4; break; }
            if (pressed[ACT_X]) {
                if (app->rgb.style == RGB_STYLE_OFF) {
                    app->rgb.style = (app->rgb_last_active_style != RGB_STYLE_OFF) ? app->rgb_last_active_style : RGB_STYLE_SOLID;
                } else {
                    app->rgb_last_active_style = app->rgb.style;
                    app->rgb.style = RGB_STYLE_OFF;
                }
                app->rgb_anim_sel = (int)app->rgb.style;
                rgb_save_config(&app->rgb);
                rgb_notify_daemon_reload(&app->rgb);
                haptic_toggle_click(app);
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
                    uint8_t leds[8][3];
                    rgb_compute_8leds(&app->rgb, app->anim_t, 0.0f, leds);
                    rgb_hw_preview_leds(leds);
                    haptic_toggle_click(app);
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
                int prev_anim = app->rgb_anim_sel;
                if (pressed[ACT_LEFT])  app->rgb_anim_sel = clampi(app->rgb_anim_sel - 1, 0, 6);
                if (pressed[ACT_RIGHT]) app->rgb_anim_sel = clampi(app->rgb_anim_sel + 1, 0, 6);
                if (pressed[ACT_UP])    app->rgb_anim_sel = clampi(app->rgb_anim_sel - 2, 0, 6);
                if (pressed[ACT_DOWN])  app->rgb_anim_sel = clampi(app->rgb_anim_sel + 2, 0, 6);
                if (app->rgb_anim_sel != prev_anim) {
                    RgbConfig tmp = app->rgb;
                    tmp.style = (RgbStyle)app->rgb_anim_sel;
                    uint8_t leds[8][3];
                    rgb_compute_8leds(&tmp, app->anim_t, 0.45f, leds);
                    rgb_hw_preview_leds(leds);
                }
                if (pressed[ACT_A]) {
                    app->rgb.style = (RgbStyle)app->rgb_anim_sel;
                    if (app->rgb.style != RGB_STYLE_OFF) app->rgb_last_active_style = app->rgb.style;
                    rgb_save_config(&app->rgb);
                    rgb_notify_daemon_reload(&app->rgb);
                    haptic_toggle_click(app);
                    ui_set_toast(app, "Animation Mode Applied", 1600);
                }
            } else if (app->rgb_subtab == 2) {
                if (pressed[ACT_UP])   app->rgb_mixer_row = clampi(app->rgb_mixer_row - 1, 0, 7);
                if (pressed[ACT_DOWN]) app->rgb_mixer_row = clampi(app->rgb_mixer_row + 1, 0, 7);
                int delta = pressed[ACT_RIGHT] ? 10 : (pressed[ACT_LEFT] ? -10 : 0);
                if (app->rgb_mixer_row == 0 && (delta != 0 || pressed[ACT_A])) {
                    app->rgb_sync_rings = !app->rgb_sync_rings;
                    if (app->rgb_sync_rings) {
                        app->rgb.r2 = app->rgb.r1; app->rgb.g2 = app->rgb.g1; app->rgb.b2 = app->rgb.b1;
                    }
                    uint8_t leds[8][3];
                    rgb_compute_8leds(&app->rgb, app->anim_t, 0.0f, leds);
                    rgb_hw_preview_leds(leds);
                    haptic_toggle_click(app);
                    break;
                }
                if (delta != 0) {
                    if (app->rgb.style == RGB_STYLE_OFF || app->rgb.style == RGB_STYLE_RAINBOW) {
                        app->rgb.style = RGB_STYLE_SOLID;
                        app->rgb_anim_sel = (int)RGB_STYLE_SOLID;
                        app->rgb_last_active_style = RGB_STYLE_SOLID;
                    }
                    if (app->rgb_mixer_row <= 3) {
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
                    rgb_hw_preview_leds(leds);
                }
                if (pressed[ACT_A]) {
                    if (app->rgb.style == RGB_STYLE_OFF) {
                        app->rgb.style = RGB_STYLE_SOLID;
                        app->rgb_anim_sel = (int)RGB_STYLE_SOLID;
                    }
                    rgb_save_config(&app->rgb);
                    rgb_notify_daemon_reload(&app->rgb);
                    haptic_toggle_click(app);
                    ui_set_toast(app, "Custom RGB Saved", 1600);
                }
            } else {
                if (pressed[ACT_UP])   app->rgb_power_row = 0;
                if (pressed[ACT_DOWN]) app->rgb_power_row = 1;
                if (app->rgb_power_row == 0) {
                    if (pressed[ACT_A] || pressed[ACT_LEFT] || pressed[ACT_RIGHT]) {
                        if (app->rgb.style == RGB_STYLE_OFF) {
                            app->rgb.style = (app->rgb_last_active_style != RGB_STYLE_OFF) ? app->rgb_last_active_style : RGB_STYLE_SOLID;
                        } else {
                            app->rgb_last_active_style = app->rgb.style;
                            app->rgb.style = RGB_STYLE_OFF;
                        }
                        app->rgb_anim_sel = (int)app->rgb.style;
                        rgb_save_config(&app->rgb);
                        rgb_notify_daemon_reload(&app->rgb);
                        haptic_toggle_click(app);
                        ui_set_toast(app, app->rgb.style == RGB_STYLE_OFF ? "RGB LEDs Off" : "RGB LEDs Enabled", 1500);
                    }
                } else {
                    if (pressed[ACT_LEFT])  app->rgb.brightness = clampi(app->rgb.brightness - 5, 5, 100);
                    if (pressed[ACT_RIGHT]) app->rgb.brightness = clampi(app->rgb.brightness + 5, 5, 100);
                    if (pressed[ACT_LEFT] || pressed[ACT_RIGHT] || pressed[ACT_A]) {
                        rgb_save_config(&app->rgb);
                        rgb_notify_daemon_reload(&app->rgb);
                        if (pressed[ACT_A]) {
                            haptic_toggle_click(app);
                            ui_set_toast(app, "Brightness Saved", 1400);
                        }
                    }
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
                app->settings.bg_music = app->media.bg_mode;
                sys_save_settings(&app->settings);
                haptic_toggle_click(app);
                ui_set_toast(app, app->media.bg_mode ? "Background Music Enabled" : "Background Music Off", 1500);
            }
            if (pressed[ACT_Y]) {
                app->media.shuffle = !app->media.shuffle;
                haptic_toggle_click(app);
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
                if (app->media.movie_count > 0) {
                    app->movie_sel = clampi(app->movie_sel, 0, app->media.movie_count - 1);
                } else {
                    app->movie_sel = 0;
                }
                ui_set_toast(app, "Media Folders Rescanned", 1600);
            }
            if (app->media.movie_count <= 0) break;
            if (pressed[ACT_LEFT])  { app->movie_sel = clampi(app->movie_sel - 1, 0, app->media.movie_count - 1); app->sel_pulse = 1.0f; }
            if (pressed[ACT_RIGHT]) { app->movie_sel = clampi(app->movie_sel + 1, 0, app->media.movie_count - 1); app->sel_pulse = 1.0f; }
            if (pressed[ACT_UP])    { app->movie_sel = clampi(app->movie_sel - 3, 0, app->media.movie_count - 1); app->sel_pulse = 1.0f; }
            if (pressed[ACT_DOWN])  { app->movie_sel = clampi(app->movie_sel + 3, 0, app->media.movie_count - 1); app->sel_pulse = 1.0f; }
            if (pressed[ACT_A]) {
                const MovieEntry *mv = &app->media.movies[app->movie_sel];
                ui_play_launch_anim(app, mv->title, "DLIIIV Cinema  •  1024x768", mv->thumb_path);
                bool pwr = media_launch_movie(&app->media, app->movie_sel, &app->rgb);
                app->resume_fade = 1.0f;
                sys_refresh_status(&app->sys, true);
                if (pwr) {
                    app->power_menu = true;
                    app->power_from_game = false;
                    app->power_from_frozen = false;
                    app->power_sel = 0;
                    app->power_anim = 0.0f;
                }
            }
            break;
        }

        case TAB_SYSTEM: {
            if (pressed[ACT_L2]) { app->sys_subtab = (app->sys_subtab + 2) % 3; break; }
            if (pressed[ACT_R2]) { app->sys_subtab = (app->sys_subtab + 1) % 3; break; }

            if (app->sys_subtab == 1) {
                /* Sub-Tab 1: Live Performance & Network Monitor */
                int dir = pressed[ACT_RIGHT] ? 1 : (pressed[ACT_LEFT] ? -1 : 0);
                if (dir != 0) {
                    app->settings.ui_fps_mode = (app->settings.ui_fps_mode + (dir < 0 ? 2 : 1)) % 3;
                    sys_save_settings(&app->settings);
                    sys_sync_retroarch(&app->settings, &app->uni_remap);
                }
                if (pressed[ACT_X]) {
                    const char *ng = (strcmp(app->sys.gov_mode, "performance") == 0) ? "ondemand" : "performance";
                    sys_set_governor(ng, &app->sys);
                    ui_set_toast(app, app->sys.gov_mode, 1400);
                }
                if (pressed[ACT_Y]) {
                    app->settings.show_fps = !app->settings.show_fps;
                    sys_save_settings(&app->settings);
                    sys_sync_retroarch(&app->settings, &app->uni_remap);
                    ui_set_toast(app, app->settings.show_fps ? "FPS Overlay ON" : "FPS Overlay OFF", 1400);
                }
                break;
            }

            if (app->sys_subtab == 2) {
                /* Sub-Tab 2: Controls, Sensitivity, Vibration & Universal / Per-System Button Remap */
                if (pressed[ACT_B]) {
                    app->ctrl_focus = app->ctrl_focus ? 0 : 1;
                    break;
                }
                if (app->ctrl_focus == 0) {
                    if (pressed[ACT_UP])   app->ctrl_tune_sel = clampi(app->ctrl_tune_sel - 1, 0, 4);
                    if (pressed[ACT_DOWN]) app->ctrl_tune_sel = clampi(app->ctrl_tune_sel + 1, 0, 4);
                    if (pressed[ACT_A]) { app->ctrl_focus = 1; break; }
                    if (pressed[ACT_X]) {
                        ui_rumble_pulse(app->settings.rumble_pct > 0 ? app->settings.rumble_pct : 80, 180);
                        ui_set_toast(app, "Vibration Test Pulse", 1100);
                        break;
                    }
                    int dir = pressed[ACT_RIGHT] ? 1 : (pressed[ACT_LEFT] ? -1 : 0);
                    if (dir != 0) {
                        if (app->ctrl_tune_sel == 0) {
                            int max_sc = app->lib.sys_count;
                            app->ctrl_scope_idx = (app->ctrl_scope_idx + (dir < 0 ? max_sc : 1)) % (max_sc + 1);
                            if (app->ctrl_scope_idx > 0) {
                                sys_load_remap(app->lib.systems[app->ctrl_scope_idx - 1].id, &app->scope_remap);
                            }
                        } else if (app->ctrl_tune_sel == 1) {
                            app->settings.rumble_pct = clampi(app->settings.rumble_pct + dir * 25, 0, 100);
                            sys_save_settings(&app->settings);
                            sys_sync_retroarch(&app->settings, &app->uni_remap);
                            ui_rumble_pulse(app->settings.rumble_pct, 120);
                        } else if (app->ctrl_tune_sel == 2) {
                            app->settings.deadzone_pct = clampi(app->settings.deadzone_pct + dir * 5, 5, 45);
                            sys_save_settings(&app->settings);
                            sys_sync_retroarch(&app->settings, &app->uni_remap);
                            ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                                app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
                        } else if (app->ctrl_tune_sel == 3) {
                            app->settings.stick_sens_pct = clampi(app->settings.stick_sens_pct + dir * 10, 50, 200);
                            sys_save_settings(&app->settings);
                            sys_sync_retroarch(&app->settings, &app->uni_remap);
                            ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                                app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
                        } else if (app->ctrl_tune_sel == 4) {
                            app->settings.btn_repeat_spd = (app->settings.btn_repeat_spd + (dir < 0 ? 2 : 1)) % 3;
                            sys_save_settings(&app->settings);
                            ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                                app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
                        }
                    }
                    if (pressed[ACT_Y] && app->ctrl_scope_idx > 0) {
                        sys_clear_system_remap(app->lib.systems[app->ctrl_scope_idx - 1].id);
                        sys_load_remap(app->lib.systems[app->ctrl_scope_idx - 1].id, &app->scope_remap);
                        ui_set_toast(app, "Cleared System Override (Using Universal)", 1600);
                    }
                } else {
                    if (pressed[ACT_LEFT])  app->ctrl_btn_sel = clampi(app->ctrl_btn_sel - 1, 0, REMAP_BTN_COUNT - 1);
                    if (pressed[ACT_RIGHT]) app->ctrl_btn_sel = clampi(app->ctrl_btn_sel + 1, 0, REMAP_BTN_COUNT - 1);
                    if (pressed[ACT_UP])    app->ctrl_btn_sel = clampi(app->ctrl_btn_sel - 2, 0, REMAP_BTN_COUNT - 1);
                    if (pressed[ACT_DOWN])  app->ctrl_btn_sel = clampi(app->ctrl_btn_sel + 2, 0, REMAP_BTN_COUNT - 1);
                    if (pressed[ACT_A]) {
                        app->ctrl_capturing = true;
                        ui_start_btn_capture();
                    } else if (pressed[ACT_X]) {
                        /* Quick Swap A<->B and X<->Y (Nintendo <-> Xbox layout) */
                        ButtonRemap *rm = (app->ctrl_scope_idx == 0) ? &app->uni_remap : &app->scope_remap;
                        int t0 = rm->phys_btn[0]; rm->phys_btn[0] = rm->phys_btn[1]; rm->phys_btn[1] = t0;
                        int t2 = rm->phys_btn[2]; rm->phys_btn[2] = rm->phys_btn[3]; rm->phys_btn[3] = t2;
                        const char *sid = (app->ctrl_scope_idx > 0 && app->ctrl_scope_idx <= app->lib.sys_count)
                            ? app->lib.systems[app->ctrl_scope_idx - 1].id : NULL;
                        rm->overridden = (sid != NULL);
                        sys_save_remap(sid, rm, &app->settings);
                        if (!sid) {
                            ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                                app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
                        }
                        ui_rumble_pulse(app->settings.rumble_pct, 90);
                        ui_set_toast(app, "Swapped A/B & X/Y Layout", 1500);
                    } else if (pressed[ACT_Y]) {
                        if (app->ctrl_scope_idx == 0) {
                            sys_remap_default(&app->uni_remap);
                            sys_save_remap(NULL, &app->uni_remap, &app->settings);
                            ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                                app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
                            ui_set_toast(app, "Universal Controls Reset to Default", 1600);
                        } else {
                            sys_clear_system_remap(app->lib.systems[app->ctrl_scope_idx - 1].id);
                            sys_load_remap(app->lib.systems[app->ctrl_scope_idx - 1].id, &app->scope_remap);
                            ui_set_toast(app, "Reset to Universal Remap", 1600);
                        }
                    }
                }
                break;
            }

            /* Sub-Tab 0: 34 Categorized Settings */
            if (pressed[ACT_UP])   app->sys_sel = clampi(app->sys_sel - 1, 0, SYS_SETTING_COUNT - 1);
            if (pressed[ACT_DOWN]) app->sys_sel = clampi(app->sys_sel + 1, 0, SYS_SETTING_COUNT - 1);
            if (pressed[ACT_X]) {
                sys_refresh_status(&app->sys, true);
                ui_set_toast(app, "Hardware Telemetry Refreshed", 1400);
            }
            int dir = pressed[ACT_RIGHT] ? 1 : (pressed[ACT_LEFT] ? -1 : 0);
            bool chg = (dir != 0 || pressed[ACT_A]);
            int s = app->sys_sel;
            if (s == 0 && pressed[ACT_A]) {
                ui_draw_busy_overlay("SCANNING WI-FI", "Searching rk915 2.4GHz networks...");
                app->wifi_count = sys_wifi_scan(app->wifi_nets);
                app->wifi_sel = 0;
                app->wifi_scroll = 0.0f;
                app->wifi_modal = 1;
            } else if (s == 1 && chg) {
                app->settings.ssh_enabled = !app->sys.ssh_active;
                sys_set_ssh(app->settings.ssh_enabled, &app->sys);
                sys_save_settings(&app->settings);
                haptic_toggle_click(app);
                ui_set_toast(app, app->sys.ssh_active ? "SSH Server Enabled" : "SSH Server Disabled", 1600);
            } else if (s == 2 && pressed[ACT_A]) {
                char msg[96];
                ui_draw_busy_overlay("SYNCING SYSTEM CLOCK", "Contacting NTP servers...");
                sys_sync_time_ntp(&app->sys, msg, sizeof(msg));
                ui_set_toast(app, msg, 1800);
            } else if (s == 3 && chg) {
                sys_set_brightness(app->sys.brightness_pct + (dir ? dir * 10 : 10), &app->sys);
            } else if (s == 4 && chg) {
                static const int dims[4] = {0, 2, 5, 10};
                int di = 0;
                for (int k = 0; k < 4; k++) if (dims[k] == app->settings.dim_timer_min) { di = k; break; }
                di = (di + (dir < 0 ? 3 : 1)) % 4;
                app->settings.dim_timer_min = dims[di];
                sys_save_settings(&app->settings);
            } else if (s == 5 && chg) {
                app->settings.glow_level = (app->settings.glow_level + (dir < 0 ? 2 : 1)) % 3;
                ui_set_glow_level(app->settings.glow_level);
                sys_save_settings(&app->settings);
            } else if (s == 6 && chg) {
                int cstate = !app->settings.show_clock ? 2 : (app->settings.clock_24h ? 0 : 1);
                cstate = (cstate + (dir < 0 ? 2 : 1)) % 3;
                app->settings.show_clock = (cstate != 2);
                app->settings.clock_24h = (cstate == 0);
                app->sys.clock_24h = app->settings.clock_24h;
                sys_refresh_status(&app->sys, false);
                sys_save_settings(&app->settings);
            } else if (s == 7 && chg) {
                app->settings.show_battery = !app->settings.show_battery;
                sys_save_settings(&app->settings);
                haptic_toggle_click(app);
            } else if (s == 8 && chg) {
                static const int tabs_ring[4] = {TAB_HOME, TAB_LIBRARY, TAB_PORTS, TAB_MUSIC};
                int idx = 0;
                for (int k = 0; k < 4; k++) if (tabs_ring[k] == app->settings.startup_tab) { idx = k; break; }
                idx = (idx + (dir < 0 ? 3 : 1)) % 4;
                app->settings.startup_tab = tabs_ring[idx];
                sys_save_settings(&app->settings);
            } else if (s == 9 && chg) {
                sys_set_volume(app->sys.volume_pct + (dir ? dir * 5 : 5), &app->sys);
            } else if (s == 10 && chg) {
                sys_toggle_audio_path(&app->sys);
                ui_set_toast(app, "Audio Route Updated Safely", 1400);
            } else if (s == 11 && chg) {
                app->settings.bg_music = !app->settings.bg_music;
                app->media.bg_mode = app->settings.bg_music;
                sys_save_settings(&app->settings);
                haptic_toggle_click(app);
            } else if (s == 12 && chg) {
                app->settings.rumble_pct = clampi(app->settings.rumble_pct + (dir ? dir * 25 : 25), 0, 100);
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
                ui_rumble_pulse(app->settings.rumble_pct, 120);
            } else if (s == 13 && chg) {
                app->settings.ui_haptics = !app->settings.ui_haptics;
                sys_save_settings(&app->settings);
                haptic_toggle_click(app);
            } else if (s == 14 && chg) {
                app->settings.deadzone_pct = clampi(app->settings.deadzone_pct + (dir ? dir * 5 : 5), 5, 45);
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
                ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                    app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
            } else if (s == 15 && chg) {
                app->settings.stick_sens_pct = clampi(app->settings.stick_sens_pct + (dir ? dir * 10 : 10), 50, 200);
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
                ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                    app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
            } else if (s == 16 && chg) {
                app->settings.btn_repeat_spd = (app->settings.btn_repeat_spd + (dir < 0 ? 2 : 1)) % 3;
                sys_save_settings(&app->settings);
                ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                                    app->settings.btn_repeat_spd, app->uni_remap.phys_btn);
            } else if (s == 17 && pressed[ACT_A]) {
                app->sys_subtab = 2;
                app->ctrl_focus = 1;
            } else if (s == 18 && chg) {
                app->settings.ui_fps_mode = (app->settings.ui_fps_mode + (dir < 0 ? 2 : 1)) % 3;
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
            } else if (s == 19 && chg) {
                app->settings.show_fps = !app->settings.show_fps;
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
                haptic_toggle_click(app);
            } else if (s == 20 && chg) {
                app->settings.ff_speed = (app->settings.ff_speed + (dir < 0 ? 3 : 1)) % 4;
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
            } else if (s == 21 && chg) {
                app->settings.quick_mode = !app->settings.quick_mode;
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
                haptic_toggle_click(app);
                ui_set_toast(app, app->settings.quick_mode ? "Quick Mode ON (Auto Save & Load)" : "Quick Mode OFF", 1600);
            } else if (s == 22 && chg) {
                app->settings.rewind_enabled = !app->settings.rewind_enabled;
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
                haptic_toggle_click(app);
            } else if (s == 23 && chg) {
                app->settings.aspect_mode = (app->settings.aspect_mode + (dir < 0 ? 3 : 1)) % 4;
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
            } else if (s == 24 && chg) {
                app->settings.shader_mode = (app->settings.shader_mode + (dir < 0 ? 2 : 1)) % 3;
                app->settings.ra_shader = (app->settings.shader_mode == 0);
                sys_save_settings(&app->settings);
                sys_sync_retroarch(&app->settings, &app->uni_remap);
            } else if (s == 25 && chg) {
                static const char *govs[3] = {"performance", "ondemand", "powersave"};
                int idx = 0;
                for (int k = 0; k < 3; k++) if (strcmp(app->sys.gov_mode, govs[k]) == 0) { idx = k; break; }
                idx = (idx + (dir < 0 ? 2 : 1)) % 3;
                sys_set_governor(govs[idx], &app->sys);
                ui_set_toast(app, app->sys.gov_mode, 1400);
            } else if (s == 26 && chg) {
                app->settings.gpu_perf = !app->settings.gpu_perf;
                sys_set_gpu_perf(app->settings.gpu_perf, &app->sys);
                sys_save_settings(&app->settings);
                haptic_toggle_click(app);
            } else if (s == 27 && chg) {
                app->settings.sort_fav_first = !app->settings.sort_fav_first;
                app->lib.sort_fav_first = app->settings.sort_fav_first;
                sys_save_settings(&app->settings);
                lib_scan_all(&app->lib);
                if (app->ctrl_scope_idx > app->lib.sys_count) app->ctrl_scope_idx = 0;
                if (app->home_recent_sel >= app->lib.recent_count) app->home_recent_sel = 0;
                ui_set_toast(app, app->settings.sort_fav_first ? "Sorted: Favorites First" : "Sorted: Alphabetical", 1500);
            } else if (s == 28 && chg) {
                app->settings.default_grid = !app->settings.default_grid;
                app->lib_grid_mode = app->settings.default_grid;
                sys_save_settings(&app->settings);
            } else if (s == 29 && pressed[ACT_A]) {
                ui_draw_busy_overlay("RESCANNING CONSOLE...", "Scanning ROMs, Ports, Music & Movies");
                lib_invalidate_cache();
                lib_scan_all(&app->lib);
                media_scan(&app->media);
                if (app->ctrl_scope_idx > app->lib.sys_count) app->ctrl_scope_idx = 0;
                if (app->home_recent_sel >= app->lib.recent_count) app->home_recent_sel = 0;
                if (app->lib.sys_count > 0 && app->lib_sys_sel >= app->lib.sys_count) app->lib_sys_sel = app->lib.sys_count - 1;
                if (app->media.track_count > 0 && app->music_sel >= app->media.track_count) app->music_sel = app->media.track_count - 1;
                if (app->media.movie_count > 0 && app->movie_sel >= app->media.movie_count) app->movie_sel = app->media.movie_count - 1;
                ui_set_toast(app, "All Libraries & Media Rescanned", 1800);
            } else if (s == 30 && pressed[ACT_A]) {
                sys_clear_thumb_cache();
                for (int mi = 0; mi < app->media.movie_count; mi++) app->media.movies[mi].thumb_path[0] = '\0';
                ui_set_toast(app, "Thumbnail Cache Cleared", 1500);
            } else if (s == 31 && pressed[ACT_A]) {
                app->confirm_modal = true;
                app->confirm_action = 1;
            } else if (s == 32 && pressed[ACT_A]) {
                app->confirm_modal = true;
                app->confirm_action = 2;
            } else if (s == 33 && pressed[ACT_A]) {
                app->confirm_modal = true;
                app->confirm_action = 3;
            }
            break;
        }
        default: break;
    }
}

#ifndef _WIN32
typedef struct {
    AppState *app;
    volatile int done;
} BootScanCtx;

static void *boot_scan_thread_fn(void *arg) {
    BootScanCtx *ctx = (BootScanCtx *)arg;
    if (!lib_load_cache(&ctx->app->lib)) {
        lib_scan_all(&ctx->app->lib);
    }
    ctx->app->lib.scan_progress = 93;
    snprintf(ctx->app->lib.scan_stage, sizeof(ctx->app->lib.scan_stage), "Loading Music & Cinema...");
    if (!media_load_cache(&ctx->app->media)) {
        media_scan(&ctx->app->media);
    }
    ctx->app->lib.scan_progress = 100;
    snprintf(ctx->app->lib.scan_stage, sizeof(ctx->app->lib.scan_stage), "Console Ready");
    ctx->done = 1;
    return NULL;
}
#endif

int main(int argc, char **argv) {
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
#ifndef _WIN32
    signal(SIGUSR1, on_power_sig);
#endif
    srand((unsigned int)time(NULL));

    AppState *app = (AppState *)calloc(1, sizeof(AppState));
    if (!app) return 1;

    sys_load_settings(&app->settings);
    sys_load_remap(NULL, &app->uni_remap);
    sys_remap_default(&app->scope_remap);
    app->tab = (AppTab)app->settings.startup_tab;
    if (app->tab < 0 || app->tab >= TAB_COUNT) app->tab = TAB_HOME;
    app->sys.clock_24h = app->settings.clock_24h;
    app->lib_grid_mode = app->settings.default_grid;
    app->rgb_sync_rings = true;
    app->media.bg_mode = app->settings.bg_music;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--power-menu") == 0) {
            app->power_menu = true;
            app->power_only_mode = true;
            app->tool_mode = true;
            app->power_sel = 0;
            app->power_anim = 1.0f;
        } else if (strcmp(argv[i], "--tab") == 0 && i + 1 < argc) {
            app->tool_mode = true;
            if (strcmp(argv[i + 1], "rgb") == 0)     app->tab = TAB_RGB;
            if (strcmp(argv[i + 1], "music") == 0)   app->tab = TAB_MUSIC;
            if (strcmp(argv[i + 1], "movies") == 0)  app->tab = TAB_MOVIES;
            if (strcmp(argv[i + 1], "ports") == 0)   app->tab = TAB_PORTS;
            if (strcmp(argv[i + 1], "library") == 0) app->tab = TAB_LIBRARY;
            if (strcmp(argv[i + 1], "system") == 0)  app->tab = TAB_SYSTEM;
            i++;
        }
    }

#ifndef _WIN32
    if (!app->power_only_mode) {
        FILE *pf = fopen(DLIIIV_OS_PID, "w");
        if (pf) {
            fprintf(pf, "%d\n", (int)getpid());
            fclose(pf);
            chmod(DLIIIV_OS_PID, 0666);
        }
    }
#endif

    sys_bg_start();

    rgb_load_config(&app->rgb);
    sync_rgb_ui_fields(app);
    rgb_notify_daemon_reload(&app->rgb);
    long rgb_mt = 0, rgb_ns = 0, rgb_sz = 0;
    rgb_config_changed_since(&rgb_mt, &rgb_ns, &rgb_sz);

#ifndef _WIN32
    /* Signal early framebuffer splash daemon that DLIIIV OS is taking DRM master */
    {
        int sfd = open("/run/dliiiv_os_starting", O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (sfd >= 0) close(sfd);
    }
#endif

    if (!ui_init()) {
        fprintf(stderr, "[dliiiv-os] Failed to initialize SDL2 KMSDRM video.\n");
        sys_bg_stop();
        free(app);
        return 1;
    }
    ui_set_glow_level(app->settings.glow_level);
    ui_set_input_tuning(app->settings.deadzone_pct, app->settings.stick_sens_pct,
                        app->settings.btn_repeat_spd, app->uni_remap.phys_btn);

    sys_refresh_status(&app->sys, true);
    lib_init(&app->lib);
    app->lib.sort_fav_first = app->settings.sort_fav_first;
    media_init(&app->media);

#ifndef _WIN32
    BootScanCtx scan_ctx = {app, 0};
    pthread_t scan_th;
    bool scan_threaded = (pthread_create(&scan_th, NULL, boot_scan_thread_fn, &scan_ctx) == 0);
    if (!scan_threaded) {
        lib_scan_all(&app->lib);
        media_scan(&app->media);
        scan_ctx.done = 1;
    }
    uint32_t load_t0 = ui_ticks();
    Color lac1 = (app->rgb.style == RGB_STYLE_OFF || (app->rgb.r1 < 40 && app->rgb.g1 < 40 && app->rgb.b1 < 40))
        ? (Color){0, 212, 255, 255} : (Color){app->rgb.r1, app->rgb.g1, app->rgb.b1, 255};
    Color lac2 = (app->rgb.style == RGB_STYLE_OFF || (app->rgb.r2 < 40 && app->rgb.g2 < 40 && app->rgb.b2 < 40))
        ? (Color){168, 64, 255, 255} : (Color){app->rgb.r2, app->rgb.g2, app->rgb.b2, 255};
    while (!scan_ctx.done) {
        double lt = (ui_ticks() - load_t0) / 1000.0;
        ui_render_loading_frame(lt, app->lib.scan_progress, app->lib.scan_stage, lac1, lac2);
        if (!ui_has_vsync()) ui_sleep_ms(16);
    }
    if (scan_threaded) pthread_join(scan_th, NULL);
#else
    lib_scan_all(&app->lib);
    media_scan(&app->media);
#endif

    if (!app->tool_mode) {
        ui_play_welcome_screen(app);
    }

    bool held[24] = {0}, pressed[24] = {0};
    uint32_t last_t = ui_ticks();
    uint32_t last_hw = last_t;
    uint32_t last_rgb_watch = last_t;
    uint32_t last_pwr_watch = last_t;
    bool was_synth_live = false;
    app->last_input_ms = last_t;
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

        bool any_act = (fabsf(lx) > 0.1f || fabsf(ly) > 0.1f || fabsf(rx) > 0.1f || fabsf(ry) > 0.1f);
        for (int i = 0; i < 20 && !any_act; i++) if (pressed[i] || held[i]) any_act = true;
        if (any_act) {
            app->last_input_ms = now;
            if (app->screen_dimmed) {
                app->screen_dimmed = false;
                sys_set_brightness_raw_temp(app->sys.brightness_pct);
            }
        } else if (app->settings.dim_timer_min > 0 && !app->screen_dimmed) {
            uint32_t idle_ms = (uint32_t)app->settings.dim_timer_min * 60000u;
            if (now - app->last_input_ms >= idle_ms) {
                app->screen_dimmed = true;
                sys_set_brightness_raw_temp(12);
            }
        }

        ui_handle_input(app, held, pressed, lx, ly, rx, ry);

#ifndef _WIN32
        /* Instant Power Splash Menu activation via SIGUSR1 or /run/dliiiv_power_menu.req */
        if (g_power_sig || (now - last_pwr_watch >= 120u)) {
            last_pwr_watch = now;
            if (g_power_sig || access(DLIIIV_POWER_REQ, F_OK) == 0) {
                g_power_sig = 0;
                if (access(DLIIIV_POWER_REQ, F_OK) == 0) unlink(DLIIIV_POWER_REQ);
                if (!app->power_menu) {
                    sys_refresh_status(&app->sys, false);
                    app->power_menu = true;
                    app->power_from_game = false;
                    app->power_from_frozen = false;
                    app->power_sel = 0;
                    app->power_anim = 0.0f;
                }
            }
        }
#endif

        /* Sync UI when external hotkey daemon (FN+L3 / FN+R3) updates /etc/r36ux_rgb.conf */
        if (now - last_rgb_watch >= 200u) {
            last_rgb_watch = now;
            if (rgb_config_changed_since(&rgb_mt, &rgb_ns, &rgb_sz)) {
                RgbConfig disk_cfg;
                if (rgb_load_config(&disk_cfg) == 0) {
                    bool changed = (disk_cfg.style != app->rgb.style ||
                                    disk_cfg.r1 != app->rgb.r1 || disk_cfg.g1 != app->rgb.g1 || disk_cfg.b1 != app->rgb.b1 ||
                                    disk_cfg.r2 != app->rgb.r2 || disk_cfg.g2 != app->rgb.g2 || disk_cfg.b2 != app->rgb.b2 ||
                                    disk_cfg.brightness != app->rgb.brightness ||
                                    strcmp(disk_cfg.name, app->rgb.name) != 0);
                    if (changed) {
                        app->rgb = disk_cfg;
                        sync_rgb_ui_fields(app);
                        char msg[80];
                        snprintf(msg, sizeof(msg), "RGB: %s", app->rgb.name);
                        ui_set_toast(app, msg, 1500);
                    }
                }
            }
        }

        if (app->media.playing) {
            if (app->tab == TAB_MUSIC || app->media.bg_mode) {
                media_tick(&app->media, dt);
            }
        }

        sys_perf_sample(&app->perf, &app->sys, dt);
        if (now - last_hw > 1000) {
            sys_refresh_status(&app->sys, false);
            last_hw = now;
        }

        /* Live Synth/Reactive hardware push without colliding with background daemon */
        if (app->rgb.style == RGB_STYLE_SYNTH) {
            if (app->anim_t - last_rgb_tx >= 0.033) {
                last_rgb_tx = app->anim_t;
                float e = 0.0f;
                for (int b = 0; b < 12; b++) e += app->media.spectrum[b];
                e /= 12.0f;
                rgb_publish_audio_energy(e);
                uint8_t leds[8][3];
                rgb_compute_8leds(&app->rgb, app->anim_t, e, leds);
                rgb_hw_preview_leds(leds);
                was_synth_live = true;
            }
        } else if (was_synth_live) {
            was_synth_live = false;
            rgb_hw_release_preview();
        }

        if (app->tab == TAB_MOVIES) {
            media_ensure_next_movie_thumb(&app->media);
        }

        ui_render_app(app);

        uint32_t spent = ui_ticks() - now;
        if (app->settings.ui_fps_mode == 1) {
            if (spent < 33u) ui_sleep_ms(33u - spent);
        } else if (app->settings.ui_fps_mode == 0 && !ui_has_vsync()) {
            if (spent < 16u) ui_sleep_ms(16u - spent);
        }
    }

    rgb_hw_release_preview();
#ifndef _WIN32
    if (!app->power_only_mode) unlink(DLIIIV_OS_PID);
#endif
    media_shutdown(&app->media);
    lib_free(&app->lib);
    ui_shutdown();
    sys_bg_stop();
    rgb_hw_close();
    free(app);
    return 0;
}
