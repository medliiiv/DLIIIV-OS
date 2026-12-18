#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#endif

static void shell_quote_single(const char *src, char *dst, size_t cap) {
    size_t o = 0;
    if (o + 1 < cap) dst[o++] = '\'';
    for (size_t i = 0; src && src[i]; i++) {
        if (src[i] == '\'') {
            if (o + 4 >= cap) break;
            memcpy(dst + o, "'\\''", 4);
            o += 4;
        } else {
            if (o + 1 >= cap) break;
            dst[o++] = src[i];
        }
    }
    if (o + 1 < cap) dst[o++] = '\'';
    dst[o] = '\0';
}

void sys_load_settings(AppSettings *st) {
    memset(st, 0, sizeof(*st));
    st->clock_24h = true;
    st->show_clock = true;
    st->show_battery = true;
    st->startup_tab = 0;
    st->glow_level = 1;
    st->sort_fav_first = false;
    st->default_grid = true;
    st->dim_timer_min = 0;
    st->ra_shader = true;
    st->shader_mode = 0;
    st->gpu_perf = true;
    st->ssh_enabled = false;
    st->bg_music = true;
    st->ui_fps_mode = 0;
    st->show_fps = false;
    st->ff_speed = 0;
    st->quick_mode = false;
    st->rewind_enabled = false;
    st->aspect_mode = 0;
    st->rumble_pct = 80;
    st->deadzone_pct = 20;
    st->stick_sens_pct = 100;
    st->btn_repeat_spd = 1;
    st->ui_haptics = true;

#ifndef _WIN32
    char path[256];
    snprintf(path, sizeof(path), "%s/settings.conf", DLIIIV_CONF_DIR);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line, *v = eq + 1;
        char *nl = strpbrk(v, "\r\n");
        if (nl) *nl = '\0';
        int iv = atoi(v);
        if (strcmp(k, "clock_24h") == 0)      st->clock_24h = (iv != 0);
        if (strcmp(k, "show_clock") == 0)     st->show_clock = (iv != 0);
        if (strcmp(k, "show_battery") == 0)   st->show_battery = (iv != 0);
        if (strcmp(k, "startup_tab") == 0)    st->startup_tab = iv;
        if (strcmp(k, "glow_level") == 0)     st->glow_level = iv;
        if (strcmp(k, "sort_fav_first") == 0) st->sort_fav_first = (iv != 0);
        if (strcmp(k, "default_grid") == 0)   st->default_grid = (iv != 0);
        if (strcmp(k, "dim_timer_min") == 0)  st->dim_timer_min = iv;
        if (strcmp(k, "shader_mode") == 0)    { st->shader_mode = iv; st->ra_shader = (iv == 0); }
        if (strcmp(k, "ra_shader") == 0)      st->ra_shader = (iv != 0);
        if (strcmp(k, "gpu_perf") == 0)       st->gpu_perf = (iv != 0);
        if (strcmp(k, "ssh_enabled") == 0)    st->ssh_enabled = (iv != 0);
        if (strcmp(k, "bg_music") == 0)       st->bg_music = (iv != 0);
        if (strcmp(k, "ui_fps_mode") == 0)    st->ui_fps_mode = iv;
        if (strcmp(k, "show_fps") == 0)       st->show_fps = (iv != 0);
        if (strcmp(k, "ff_speed") == 0)       st->ff_speed = iv;
        if (strcmp(k, "quick_mode") == 0)     st->quick_mode = (iv != 0);
        if (strcmp(k, "rewind_enabled") == 0) st->rewind_enabled = (iv != 0);
        if (strcmp(k, "aspect_mode") == 0)    st->aspect_mode = iv;
        if (strcmp(k, "rumble_pct") == 0)     st->rumble_pct = iv;
        if (strcmp(k, "deadzone_pct") == 0)   st->deadzone_pct = iv;
        if (strcmp(k, "stick_sens_pct") == 0) st->stick_sens_pct = iv;
        if (strcmp(k, "btn_repeat_spd") == 0) st->btn_repeat_spd = iv;
        if (strcmp(k, "ui_haptics") == 0)     st->ui_haptics = (iv != 0);
    }
    fclose(f);
    if (st->glow_level < 0 || st->glow_level > 2) st->glow_level = 1;
    if (st->shader_mode < 0 || st->shader_mode > 2) st->shader_mode = 0;
    if (st->ui_fps_mode < 0 || st->ui_fps_mode > 2) st->ui_fps_mode = 0;
    if (st->rumble_pct < 0 || st->rumble_pct > 100) st->rumble_pct = 80;
    if (st->deadzone_pct < 5 || st->deadzone_pct > 45) st->deadzone_pct = 20;
    if (st->stick_sens_pct < 50 || st->stick_sens_pct > 200) st->stick_sens_pct = 100;
    if (st->btn_repeat_spd < 0 || st->btn_repeat_spd > 2) st->btn_repeat_spd = 1;
#endif
}

void sys_save_settings(const AppSettings *st) {
#ifndef _WIN32
    mkdir("/home/ark/.config", 0755);
    mkdir(DLIIIV_CONF_DIR, 0755);
    char path[256];
    snprintf(path, sizeof(path), "%s/settings.conf", DLIIIV_CONF_DIR);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "clock_24h=%d\n", st->clock_24h ? 1 : 0);
    fprintf(f, "show_clock=%d\n", st->show_clock ? 1 : 0);
    fprintf(f, "show_battery=%d\n", st->show_battery ? 1 : 0);
    fprintf(f, "startup_tab=%d\n", st->startup_tab);
    fprintf(f, "glow_level=%d\n", st->glow_level);
    fprintf(f, "sort_fav_first=%d\n", st->sort_fav_first ? 1 : 0);
    fprintf(f, "default_grid=%d\n", st->default_grid ? 1 : 0);
    fprintf(f, "dim_timer_min=%d\n", st->dim_timer_min);
    fprintf(f, "shader_mode=%d\n", st->shader_mode);
    fprintf(f, "ra_shader=%d\n", st->shader_mode == 0 ? 1 : 0);
    fprintf(f, "gpu_perf=%d\n", st->gpu_perf ? 1 : 0);
    fprintf(f, "ssh_enabled=%d\n", st->ssh_enabled ? 1 : 0);
    fprintf(f, "bg_music=%d\n", st->bg_music ? 1 : 0);
    fprintf(f, "ui_fps_mode=%d\n", st->ui_fps_mode);
    fprintf(f, "show_fps=%d\n", st->show_fps ? 1 : 0);
    fprintf(f, "ff_speed=%d\n", st->ff_speed);
    fprintf(f, "quick_mode=%d\n", st->quick_mode ? 1 : 0);
    fprintf(f, "rewind_enabled=%d\n", st->rewind_enabled ? 1 : 0);
    fprintf(f, "aspect_mode=%d\n", st->aspect_mode);
    fprintf(f, "rumble_pct=%d\n", st->rumble_pct);
    fprintf(f, "deadzone_pct=%d\n", st->deadzone_pct);
    fprintf(f, "stick_sens_pct=%d\n", st->stick_sens_pct);
    fprintf(f, "btn_repeat_spd=%d\n", st->btn_repeat_spd);
    fprintf(f, "ui_haptics=%d\n", st->ui_haptics ? 1 : 0);
    fclose(f);
#else
    (void)st;
#endif
}

static const int G_DEF_PHYS[REMAP_BTN_COUNT] = {1, 0, 2, 3, 4, 5, 6, 7, 12, 13, 14, 15};
static const char *G_RA_BTN_KEYS[REMAP_BTN_COUNT] = {
    "input_player1_a_btn", "input_player1_b_btn", "input_player1_x_btn", "input_player1_y_btn",
    "input_player1_l_btn", "input_player1_r_btn", "input_player1_l2_btn", "input_player1_r2_btn",
    "input_player1_select_btn", "input_player1_start_btn", "input_player1_l3_btn", "input_player1_r3_btn"
};

void sys_remap_default(ButtonRemap *rm) {
    for (int i = 0; i < REMAP_BTN_COUNT; i++) rm->phys_btn[i] = G_DEF_PHYS[i];
    rm->overridden = false;
}

const char *sys_remap_btn_name(int idx) {
    static const char *names[REMAP_BTN_COUNT] = {
        "A (Confirm)", "B (Back)", "X (Action)", "Y (Special)",
        "L1 Bumper", "R1 Bumper", "L2 Trigger", "R2 Trigger",
        "Select", "Start", "L3 Click", "R3 Click"
    };
    if (idx < 0 || idx >= REMAP_BTN_COUNT) return "?";
    return names[idx];
}

const char *sys_phys_btn_name(int raw_id) {
    switch (raw_id) {
        case 0:  return "Btn B (#0)";
        case 1:  return "Btn A (#1)";
        case 2:  return "Btn X (#2)";
        case 3:  return "Btn Y (#3)";
        case 4:  return "Btn L1 (#4)";
        case 5:  return "Btn R1 (#5)";
        case 6:  return "Btn L2 (#6)";
        case 7:  return "Btn R2 (#7)";
        case 12: return "Select (#12)";
        case 13: return "Start (#13)";
        case 14: return "L3 Stick (#14)";
        case 15: return "R3 Stick (#15)";
        default: {
            static char buf[24];
            snprintf(buf, sizeof(buf), "Raw #%d", raw_id);
            return buf;
        }
    }
}

void sys_load_remap(const char *sys_id_or_null, ButtonRemap *out) {
    sys_remap_default(out);
    char path[256];
    if (!sys_id_or_null || !sys_id_or_null[0] || strcmp(sys_id_or_null, "global") == 0) {
        snprintf(path, sizeof(path), "%s/remap_global.cfg", DLIIIV_CONF_DIR);
    } else {
        snprintf(path, sizeof(path), "%s/remap_%s.cfg", DLIIIV_CONF_DIR, sys_id_or_null);
    }
    FILE *f = fopen(path, "r");
    if (!f && sys_id_or_null && sys_id_or_null[0] && strcmp(sys_id_or_null, "global") != 0) {
        /* Inherit global remap cleanly when no system override file exists */
        sys_load_remap(NULL, out);
        out->overridden = false;
        return;
    }
    if (!f) return;
    out->overridden = (sys_id_or_null && sys_id_or_null[0] && strcmp(sys_id_or_null, "global") != 0);
    char line[160];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char key[64] = {0}, val[64] = {0};
        sscanf(line, " %63s", key);
        const char *vp = eq + 1;
        while (*vp == ' ' || *vp == '\t' || *vp == '"') vp++;
        size_t o = 0;
        while (*vp && *vp != '"' && *vp != '\r' && *vp != '\n' && o + 1 < sizeof(val)) val[o++] = *vp++;
        val[o] = '\0';
        for (int i = 0; i < REMAP_BTN_COUNT; i++) {
            if (strcmp(key, G_RA_BTN_KEYS[i]) == 0 && val[0]) out->phys_btn[i] = atoi(val);
        }
    }
    fclose(f);
}

static int read_int_file(const char *path, int fallback) {
    FILE *f = fopen(path, "r");
    if (!f) return fallback;
    int v = fallback;
    if (fscanf(f, "%d", &v) != 1) v = fallback;
    fclose(f);
    return v;
}

static void read_str_file(const char *path, char *out, size_t cap, const char *fallback) {
    snprintf(out, cap, "%s", fallback);
    FILE *f = fopen(path, "r");
    if (!f) return;
    if (fgets(out, (int)cap, f)) {
        char *nl = strpbrk(out, "\r\n");
        if (nl) *nl = '\0';
    }
    fclose(f);
}

#ifndef _WIN32
static bool write_str_file_direct(const char *path, const char *val) {
    FILE *f = fopen(path, "w");
    if (!f) return false;
    bool ok = (fputs(val, f) >= 0);
    if (fclose(f) != 0) ok = false;
    return ok;
}

static void run_cmd_capture(const char *cmd, char *out, size_t cap) {
    out[0] = '\0';
    FILE *p = popen(cmd, "r");
    if (!p) return;
    if (fgets(out, (int)cap, p)) {
        char *nl = strpbrk(out, "\r\n");
        if (nl) *nl = '\0';
    }
    pclose(p);
}

/* ---------- Asynchronous Hardware Command Queue & Telemetry Workers ---------- */
#define CMD_Q_CAP 16
static pthread_mutex_t g_cmd_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cmd_cond = PTHREAD_COND_INITIALIZER;
static pthread_cond_t  g_cmd_done_cond = PTHREAD_COND_INITIALIZER;
static pthread_t       g_cmd_thread;
static bool            g_cmd_started = false;
static bool            g_bg_stop = false;
static bool            g_cmd_busy = false;
static bool            g_has_vol = false;
static int             g_pending_vol = 70;
static bool            g_has_ra = false;
static AppSettings     g_pending_st;
static ButtonRemap     g_pending_rm;
static char            g_cmd_q[CMD_Q_CAP][384];
static int             g_cmd_head = 0, g_cmd_tail = 0, g_cmd_cnt = 0;

static void enqueue_shell_cmd(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    if (!g_cmd_started) {
        if (system(cmd) != 0) {}
        return;
    }
    pthread_mutex_lock(&g_cmd_mtx);
    if (g_cmd_cnt < CMD_Q_CAP) {
        snprintf(g_cmd_q[g_cmd_tail], sizeof(g_cmd_q[0]), "%s", cmd);
        g_cmd_tail = (g_cmd_tail + 1) % CMD_Q_CAP;
        g_cmd_cnt++;
        pthread_cond_signal(&g_cmd_cond);
    }
    pthread_mutex_unlock(&g_cmd_mtx);
}

static void update_kv_cfg_file(const char *path, const char *const keys[], const char *const vals[], int count) {
    FILE *in = fopen(path, "r");
    if (!in) return;
    char tmp_path[300];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    FILE *out = fopen(tmp_path, "w");
    if (!out) { fclose(in); return; }

    bool seen[32] = {0};
    char line[512];
    while (fgets(line, sizeof(line), in)) {
        char key_buf[64] = {0};
        sscanf(line, " %63[^= \t\r\n]", key_buf);
        int hit = -1;
        for (int i = 0; i < count && i < 32; i++) {
            if (strcmp(key_buf, keys[i]) == 0) { hit = i; break; }
        }
        if (hit >= 0) {
            if (!seen[hit]) {
                fprintf(out, "%s = \"%s\"\n", keys[hit], vals[hit]);
                seen[hit] = true;
            }
        } else {
            fputs(line, out);
        }
    }
    for (int i = 0; i < count && i < 32; i++) {
        if (!seen[i]) fprintf(out, "%s = \"%s\"\n", keys[i], vals[i]);
    }
    fclose(in);
    fclose(out);
    rename(tmp_path, path);
}

static void write_retroarch_sync_now(const AppSettings *st, const ButtonRemap *uni_rm) {
    char dz_s[16], sn_s[16], rb_s[16], ff_s[16], asp_s[8], lat_s[8];
    snprintf(dz_s, sizeof(dz_s), "%.2f0000", st->deadzone_pct / 100.0);
    snprintf(sn_s, sizeof(sn_s), "%.2f0000", st->stick_sens_pct / 100.0);
    snprintf(rb_s, sizeof(rb_s), "%d", st->rumble_pct);
    const char *ffv = (st->ff_speed == 1) ? "2.000000" : (st->ff_speed == 2 ? "3.000000" : (st->ff_speed == 3 ? "4.000000" : "0.000000"));
    snprintf(ff_s, sizeof(ff_s), "%s", ffv);
    snprintf(asp_s, sizeof(asp_s), "%s", (st->aspect_mode == 1) ? "0" : (st->aspect_mode == 2 ? "1" : "22"));
    snprintf(lat_s, sizeof(lat_s), "%s", (st->ui_fps_mode == 2) ? "2" : "1");

    char bvals[REMAP_BTN_COUNT][12];
    for (int i = 0; i < REMAP_BTN_COUNT; i++) snprintf(bvals[i], 12, "%d", uni_rm->phys_btn[i]);

    const char *keys[26] = {
        "input_rumble_gain", "input_analog_deadzone", "input_analog_sensitivity",
        "fps_show", "fastforward_ratio", "video_vsync", "video_max_frame_latency",
        "savestate_auto_save", "savestate_auto_load", "rewind_enable",
        "video_scale_integer", "aspect_ratio_index",
        "video_shader_enable", "video_smooth",
        G_RA_BTN_KEYS[0], G_RA_BTN_KEYS[1], G_RA_BTN_KEYS[2], G_RA_BTN_KEYS[3],
        G_RA_BTN_KEYS[4], G_RA_BTN_KEYS[5], G_RA_BTN_KEYS[6], G_RA_BTN_KEYS[7],
        G_RA_BTN_KEYS[8], G_RA_BTN_KEYS[9], G_RA_BTN_KEYS[10], G_RA_BTN_KEYS[11]
    };
    const char *vals[26] = {
        rb_s, dz_s, sn_s,
        st->show_fps ? "true" : "false", ff_s,
        (st->ui_fps_mode == 2) ? "false" : "true", lat_s,
        st->quick_mode ? "true" : "false", st->quick_mode ? "true" : "false",
        st->rewind_enabled ? "true" : "false",
        (st->aspect_mode == 3) ? "true" : "false", asp_s,
        (st->shader_mode == 0) ? "true" : "false", (st->shader_mode == 1) ? "true" : "false",
        bvals[0], bvals[1], bvals[2], bvals[3], bvals[4], bvals[5],
        bvals[6], bvals[7], bvals[8], bvals[9], bvals[10], bvals[11]
    };
    update_kv_cfg_file("/home/ark/.config/retroarch/retroarch.cfg", keys, vals, 26);
    update_kv_cfg_file("/home/ark/.config/retroarch32/retroarch.cfg", keys, vals, 26);

    char psp_cmd[256];
    snprintf(psp_cmd, sizeof(psp_cmd),
             "[ -f /home/ark/.config/ppsspp/PSP/SYSTEM/ppsspp.ini ] && "
             "sed -i 's/^ShowFPSCounter = .*/ShowFPSCounter = %d/' /home/ark/.config/ppsspp/PSP/SYSTEM/ppsspp.ini 2>/dev/null || true",
             st->show_fps ? 1 : 0);
    if (system(psp_cmd) != 0) {}
}

static void *sys_cmd_thread_fn(void *arg) {
    (void)arg;
    for (;;) {
        bool do_vol = false, do_ra = false, do_shell = false;
        int vol = 70;
        AppSettings ra_st;
        ButtonRemap ra_rm;
        char sh[384] = {0};

        pthread_mutex_lock(&g_cmd_mtx);
        while (!g_bg_stop && !g_has_vol && !g_has_ra && g_cmd_cnt == 0) {
            g_cmd_busy = false;
            pthread_cond_broadcast(&g_cmd_done_cond);
            pthread_cond_wait(&g_cmd_cond, &g_cmd_mtx);
        }
        if (g_bg_stop && !g_has_vol && !g_has_ra && g_cmd_cnt == 0) {
            g_cmd_busy = false;
            pthread_cond_broadcast(&g_cmd_done_cond);
            pthread_mutex_unlock(&g_cmd_mtx);
            return NULL;
        }
        g_cmd_busy = true;
        if (g_cmd_cnt > 0) {
            snprintf(sh, sizeof(sh), "%s", g_cmd_q[g_cmd_head]);
            g_cmd_head = (g_cmd_head + 1) % CMD_Q_CAP;
            g_cmd_cnt--;
            do_shell = true;
        } else if (g_has_vol) {
            vol = g_pending_vol;
            g_has_vol = false;
            do_vol = true;
        } else if (g_has_ra) {
            ra_st = g_pending_st;
            ra_rm = g_pending_rm;
            g_has_ra = false;
            do_ra = true;
        }
        pthread_mutex_unlock(&g_cmd_mtx);

        if (do_shell) {
            if (system(sh) != 0) {}
        } else if (do_vol) {
            char vcmd[128];
            snprintf(vcmd, sizeof(vcmd), "amixer -q set 'Playback' %d%% 2>/dev/null; sudo alsactl store >/dev/null 2>&1", vol);
            if (system(vcmd) != 0) {}
        } else if (do_ra) {
            write_retroarch_sync_now(&ra_st, &ra_rm);
        }
    }
}

static pthread_mutex_t g_tel_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_tel_cond = PTHREAD_COND_INITIALIZER;
static pthread_t       g_tel_thread;
static bool            g_tel_started = false;
static bool            g_tel_force_net = true;
static SysStatus       g_tel_sys;
static PerfTelemetry   g_tel_perf;
static bool            g_tel_have_perf = false;
static time_t          g_ovr_bright = 0, g_ovr_vol = 0, g_ovr_path = 0, g_ovr_gov = 0, g_ovr_ssh = 0;

static void sample_fast_hw_now(SysStatus *st, PerfTelemetry *pt, double elapsed) {
    int cap = read_int_file("/sys/class/power_supply/battery/capacity", -1);
    if (cap < 0) cap = read_int_file("/sys/class/power_supply/rk817-battery/capacity", 85);
    st->battery_pct = cap < 0 ? 0 : (cap > 100 ? 100 : cap);

    char bstat[32];
    read_str_file("/sys/class/power_supply/battery/status", bstat, sizeof(bstat), "");
    if (!bstat[0]) read_str_file("/sys/class/power_supply/rk817-battery/status", bstat, sizeof(bstat), "Discharging");
    st->battery_charging = (strstr(bstat, "Charging") != NULL || strcmp(bstat, "Full") == 0);

    int mc = read_int_file("/sys/class/thermal/thermal_zone0/temp", 42000);
    st->cpu_temp_c = mc > 1000 ? mc / 1000 : mc;

    int maxb = read_int_file("/sys/class/backlight/backlight/max_brightness", 255);
    int curb = read_int_file("/sys/class/backlight/backlight/brightness", maxb / 2);
    if (maxb <= 0) maxb = 255;
    st->brightness_pct = (curb * 100 + maxb / 2) / maxb;
    if (st->brightness_pct < 5) st->brightness_pct = 5;
    if (st->brightness_pct > 100) st->brightness_pct = 100;

    read_str_file("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor",
                  st->gov_mode, sizeof(st->gov_mode), "performance");
    st->use_es = (access(DLIIIV_USE_ES_FLAG, F_OK) == 0);

    /* CPU Load % (/proc/stat) & Clock MHz */
    static uint64_t prev_tot = 0, prev_idle = 0;
    FILE *fs = fopen("/proc/stat", "r");
    if (fs) {
        char tag[16];
        unsigned long long u=0, n=0, s=0, id=0, io=0, iq=0, si=0, st_v=0;
        if (fscanf(fs, "%15s %llu %llu %llu %llu %llu %llu %llu %llu", tag, &u, &n, &s, &id, &io, &iq, &si, &st_v) >= 5) {
            uint64_t tot = (uint64_t)(u + n + s + id + io + iq + si + st_v);
            uint64_t idle_all = (uint64_t)(id + io);
            if (prev_tot > 0 && tot > prev_tot) {
                uint64_t dt_tot = tot - prev_tot;
                uint64_t dt_idl = idle_all - prev_idle;
                int pct = (int)(((dt_tot - dt_idl) * 100) / dt_tot);
                pt->cpu_pct = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
            }
            prev_tot = tot;
            prev_idle = idle_all;
        }
        fclose(fs);
    }
    int ckhz = read_int_file("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", 1296000);
    pt->cpu_mhz = ckhz / 1000;

    pt->gpu_mhz = 520;
    pt->gpu_load_pct = 0;
    DIR *dd = opendir("/sys/class/devfreq");
    if (dd) {
        struct dirent *de;
        while ((de = readdir(dd)) != NULL) {
            if (strstr(de->d_name, "gpu") != NULL) {
                char p[192];
                snprintf(p, sizeof(p), "/sys/class/devfreq/%s/cur_freq", de->d_name);
                long hz = (long)read_int_file(p, 520000000);
                pt->gpu_mhz = (int)(hz / 1000000L);
                snprintf(p, sizeof(p), "/sys/class/devfreq/%s/load", de->d_name);
                char lbuf[64];
                read_str_file(p, lbuf, sizeof(lbuf), "0@520000000");
                pt->gpu_load_pct = atoi(lbuf);
                break;
            }
        }
        closedir(dd);
    }

    FILE *fm = fopen("/proc/meminfo", "r");
    if (fm) {
        unsigned long mem_tot = 0, mem_avail = 0, sw_tot = 0, sw_free = 0;
        char line[128];
        while (fgets(line, sizeof(line), fm)) {
            if (strncmp(line, "MemTotal:", 9) == 0)      sscanf(line + 9, "%lu", &mem_tot);
            if (strncmp(line, "MemAvailable:", 13) == 0) sscanf(line + 13, "%lu", &mem_avail);
            if (strncmp(line, "SwapTotal:", 10) == 0)    sscanf(line + 10, "%lu", &sw_tot);
            if (strncmp(line, "SwapFree:", 9) == 0)      sscanf(line + 9, "%lu", &sw_free);
        }
        fclose(fm);
        if (mem_tot > 0) {
            pt->ram_total_mb = (int)(mem_tot / 1024);
            pt->ram_used_mb  = (int)((mem_tot > mem_avail ? mem_tot - mem_avail : 0) / 1024);
            pt->ram_pct = (pt->ram_used_mb * 100) / pt->ram_total_mb;
            pt->swap_used_mb = (int)((sw_tot > sw_free ? sw_tot - sw_free : 0) / 1024);
        }
    }

    pt->wifi_sig_pct = 0;
    pt->wifi_dbm = -95;
    FILE *fw = fopen("/proc/net/wireless", "r");
    if (fw) {
        char line[256];
        while (fgets(line, sizeof(line), fw)) {
            char *wl = strstr(line, "wlan");
            if (wl) {
                char iface[32]; int fst = 0; float link = 0, level = -70, noise = -95;
                if (sscanf(wl, "%31[^:]: %d %f %f %f", iface, &fst, &link, &level, &noise) >= 4) {
                    int pct = (int)((link * 100.0f) / 70.0f);
                    if (pct > 100) pct = 100;
                    if (pct <= 0 && level < 0) {
                        pct = (int)(2 * (level + 100));
                        if (pct < 0) pct = 0;
                        if (pct > 100) pct = 100;
                    }
                    pt->wifi_sig_pct = pct;
                    pt->wifi_dbm = (int)level;
                }
            }
        }
        fclose(fw);
    }

    static uint64_t prev_rx = 0, prev_tx = 0;
    FILE *fn = fopen("/proc/net/dev", "r");
    if (fn) {
        char line[256];
        while (fgets(line, sizeof(line), fn)) {
            char *wl = strstr(line, "wlan0:");
            if (wl) {
                unsigned long long rx_b=0, rx_p=0, d1=0, d2=0, d3=0, d4=0, d5=0, d6=0, tx_b=0;
                if (sscanf(wl + 6, "%llu %llu %llu %llu %llu %llu %llu %llu %llu",
                           &rx_b, &rx_p, &d1, &d2, &d3, &d4, &d5, &d6, &tx_b) >= 9) {
                    if (prev_rx > 0 && elapsed > 0.1) {
                        pt->net_rx_kbps = (float)((rx_b >= prev_rx ? rx_b - prev_rx : 0) / 1024.0 / elapsed);
                        pt->net_tx_kbps = (float)((tx_b >= prev_tx ? tx_b - prev_tx : 0) / 1024.0 / elapsed);
                    }
                    prev_rx = rx_b; prev_tx = tx_b;
                }
                break;
            }
        }
        fclose(fn);
    }
}

static void *sys_tel_thread_fn(void *arg) {
    (void)arg;
    int slow_tick = 0;
    for (;;) {
        bool do_slow = false;
        pthread_mutex_lock(&g_tel_mtx);
        if (g_bg_stop) {
            pthread_mutex_unlock(&g_tel_mtx);
            return NULL;
        }
        if (g_tel_force_net) {
            do_slow = true;
            g_tel_force_net = false;
            slow_tick = 0;
        } else if (slow_tick <= 0) {
            do_slow = true;
            slow_tick = 6;
        } else {
            slow_tick--;
        }
        pthread_mutex_unlock(&g_tel_mtx);

        SysStatus loc_s;
        PerfTelemetry loc_p;
        pthread_mutex_lock(&g_tel_mtx);
        loc_s = g_tel_sys;
        loc_p = g_tel_perf;
        pthread_mutex_unlock(&g_tel_mtx);

        sample_fast_hw_now(&loc_s, &loc_p, 1.0);

        if (do_slow) {
            char buf[128];
            run_cmd_capture("amixer get 'Playback' 2>/dev/null | grep -oE '\\[[0-9]+%\\]' | head -n1 | tr -dc '0-9'", buf, sizeof(buf));
            if (buf[0]) loc_s.volume_pct = atoi(buf);

            run_cmd_capture("amixer get 'Playback Path' 2>/dev/null | grep -oE \"Item0: '[A-Z_]+'\" | head -n1 | cut -d\"'\" -f2", buf, sizeof(buf));
            if (buf[0]) snprintf(loc_s.audio_path, sizeof(loc_s.audio_path), "%s", buf);
            loc_s.hp_connected = (strcmp(loc_s.audio_path, "HP") == 0);

            run_cmd_capture("nmcli -t -f active,ssid dev wifi 2>/dev/null | grep '^yes:' | head -n1 | cut -d: -f2-", buf, sizeof(buf));
            if (buf[0]) {
                loc_s.wifi_up = true;
                snprintf(loc_s.wifi_ssid, sizeof(loc_s.wifi_ssid), "%s", buf);
                run_cmd_capture("ip -4 -o addr show wlan0 2>/dev/null | awk '{print $4}' | cut -d/ -f1 | head -n1", loc_s.wifi_ip, sizeof(loc_s.wifi_ip));
            } else {
                loc_s.wifi_up = false;
                snprintf(loc_s.wifi_ssid, sizeof(loc_s.wifi_ssid), "Offline");
                loc_s.wifi_ip[0] = '\0';
            }

            run_cmd_capture("systemctl is-active ssh 2>/dev/null || systemctl is-active sshd 2>/dev/null", buf, sizeof(buf));
            loc_s.ssh_active = (strcmp(buf, "active") == 0);
        }

        if (loc_s.wifi_up && loc_p.wifi_sig_pct == 0) loc_p.wifi_sig_pct = 75;

        pthread_mutex_lock(&g_tel_mtx);
        g_tel_sys = loc_s;
        g_tel_perf = loc_p;
        g_tel_have_perf = true;
        if (g_bg_stop) {
            pthread_mutex_unlock(&g_tel_mtx);
            return NULL;
        }
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;
        pthread_cond_timedwait(&g_tel_cond, &g_tel_mtx, &ts);
        pthread_mutex_unlock(&g_tel_mtx);
    }
}
#endif

void sys_bg_start(void) {
#ifndef _WIN32
    pthread_mutex_lock(&g_tel_mtx);
    if (!g_tel_started) {
        memset(&g_tel_sys, 0, sizeof(g_tel_sys));
        g_tel_sys.battery_pct = 85;
        g_tel_sys.brightness_pct = 80;
        g_tel_sys.volume_pct = 70;
        snprintf(g_tel_sys.audio_path, sizeof(g_tel_sys.audio_path), "SPK");
        snprintf(g_tel_sys.wifi_ssid, sizeof(g_tel_sys.wifi_ssid), "Offline");
        snprintf(g_tel_sys.gov_mode, sizeof(g_tel_sys.gov_mode), "performance");
        g_tel_force_net = true;
        g_bg_stop = false;
        if (pthread_create(&g_tel_thread, NULL, sys_tel_thread_fn, NULL) == 0) {
            g_tel_started = true;
        }
    }
    pthread_mutex_unlock(&g_tel_mtx);

    pthread_mutex_lock(&g_cmd_mtx);
    if (!g_cmd_started) {
        g_bg_stop = false;
        if (pthread_create(&g_cmd_thread, NULL, sys_cmd_thread_fn, NULL) == 0) {
            g_cmd_started = true;
        }
    }
    pthread_mutex_unlock(&g_cmd_mtx);
#endif
}

void sys_bg_flush(void) {
#ifndef _WIN32
    if (!g_cmd_started) return;
    pthread_mutex_lock(&g_cmd_mtx);
    while (g_has_vol || g_has_ra || g_cmd_cnt > 0 || g_cmd_busy) {
        pthread_cond_wait(&g_cmd_done_cond, &g_cmd_mtx);
    }
    pthread_mutex_unlock(&g_cmd_mtx);
#endif
}

void sys_bg_stop(void) {
#ifndef _WIN32
    sys_bg_flush();
    pthread_mutex_lock(&g_tel_mtx);
    g_bg_stop = true;
    pthread_cond_broadcast(&g_tel_cond);
    pthread_mutex_unlock(&g_tel_mtx);

    pthread_mutex_lock(&g_cmd_mtx);
    g_bg_stop = true;
    pthread_cond_broadcast(&g_cmd_cond);
    pthread_mutex_unlock(&g_cmd_mtx);

    if (g_tel_started) {
        pthread_join(g_tel_thread, NULL);
        g_tel_started = false;
    }
    if (g_cmd_started) {
        pthread_join(g_cmd_thread, NULL);
        g_cmd_started = false;
    }
#endif
}

void sys_sync_retroarch(const AppSettings *st, const ButtonRemap *uni_rm) {
#ifndef _WIN32
    if (g_cmd_started) {
        pthread_mutex_lock(&g_cmd_mtx);
        g_pending_st = *st;
        g_pending_rm = *uni_rm;
        g_has_ra = true;
        pthread_cond_signal(&g_cmd_cond);
        pthread_mutex_unlock(&g_cmd_mtx);
    } else {
        write_retroarch_sync_now(st, uni_rm);
    }
#else
    (void)st; (void)uni_rm;
#endif
}

void sys_save_remap(const char *sys_id_or_null, const ButtonRemap *rm, const AppSettings *st) {
#ifndef _WIN32
    mkdir("/home/ark/.config", 0755);
    mkdir(DLIIIV_CONF_DIR, 0755);
    bool is_uni = (!sys_id_or_null || !sys_id_or_null[0] || strcmp(sys_id_or_null, "global") == 0);
    char path[256];
    if (is_uni) snprintf(path, sizeof(path), "%s/remap_global.cfg", DLIIIV_CONF_DIR);
    else        snprintf(path, sizeof(path), "%s/remap_%s.cfg", DLIIIV_CONF_DIR, sys_id_or_null);

    FILE *f = fopen(path, "w");
    if (f) {
        for (int i = 0; i < REMAP_BTN_COUNT; i++) {
            fprintf(f, "%s = \"%d\"\n", G_RA_BTN_KEYS[i], rm->phys_btn[i]);
        }
        fclose(f);
    }
    if (is_uni && st) sys_sync_retroarch(st, rm);
#else
    (void)sys_id_or_null; (void)rm; (void)st;
#endif
}

void sys_clear_system_remap(const char *sys_id) {
#ifndef _WIN32
    if (!sys_id || !sys_id[0] || strcmp(sys_id, "global") == 0) return;
    char path[256];
    snprintf(path, sizeof(path), "%s/remap_%s.cfg", DLIIIV_CONF_DIR, sys_id);
    unlink(path);
#else
    (void)sys_id;
#endif
}

void sys_refresh_status(SysStatus *st, bool force_net) {
    time_t now = time(NULL);

    /* Clock always updates fast */
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    if (st->clock_24h) {
        snprintf(st->clock_str, sizeof(st->clock_str), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    } else {
        int h12 = tmv.tm_hour % 12;
        if (h12 == 0) h12 = 12;
        snprintf(st->clock_str, sizeof(st->clock_str), "%d:%02d%s", h12, tmv.tm_min, tmv.tm_hour >= 12 ? "P" : "A");
    }

#ifndef _WIN32
    if (g_tel_started) {
        pthread_mutex_lock(&g_tel_mtx);
        st->battery_pct = g_tel_sys.battery_pct;
        st->battery_charging = g_tel_sys.battery_charging;
        st->cpu_temp_c = g_tel_sys.cpu_temp_c;
        st->use_es = g_tel_sys.use_es;
        if (now >= g_ovr_bright) st->brightness_pct = g_tel_sys.brightness_pct;
        if (now >= g_ovr_vol)    st->volume_pct = g_tel_sys.volume_pct;
        if (now >= g_ovr_path) {
            snprintf(st->audio_path, sizeof(st->audio_path), "%s", g_tel_sys.audio_path);
            st->hp_connected = g_tel_sys.hp_connected;
        }
        if (now >= g_ovr_gov) snprintf(st->gov_mode, sizeof(st->gov_mode), "%s", g_tel_sys.gov_mode);
        if (now >= g_ovr_ssh) st->ssh_active = g_tel_sys.ssh_active;
        st->wifi_up = g_tel_sys.wifi_up;
        snprintf(st->wifi_ssid, sizeof(st->wifi_ssid), "%s", g_tel_sys.wifi_ssid);
        snprintf(st->wifi_ip, sizeof(st->wifi_ip), "%s", g_tel_sys.wifi_ip);
        if (force_net) {
            g_tel_force_net = true;
            pthread_cond_signal(&g_tel_cond);
        }
        pthread_mutex_unlock(&g_tel_mtx);
    }
#else
    (void)force_net;
#endif
}

void sys_set_brightness_raw_temp(int pct) {
    if (pct < 8) pct = 8;
    if (pct > 100) pct = 100;
#ifndef _WIN32
    int maxb = read_int_file("/sys/class/backlight/backlight/max_brightness", 255);
    if (maxb <= 0) maxb = 255;
    int raw = (pct * maxb) / 100;
    if (raw < 8) raw = 8;
    char vbuf[16];
    snprintf(vbuf, sizeof(vbuf), "%d\n", raw);
    if (!write_str_file_direct("/sys/class/backlight/backlight/brightness", vbuf)) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "echo %d | sudo tee /sys/class/backlight/backlight/brightness >/dev/null 2>&1", raw);
        enqueue_shell_cmd(cmd);
    }
#else
    (void)pct;
#endif
}

void sys_perf_sample(PerfTelemetry *pt, const SysStatus *sys, double dt_sec) {
    if (dt_sec > 0.001 && dt_sec < 0.5) {
        float inst_fps = (float)(1.0 / dt_sec);
        float inst_ms = (float)(dt_sec * 1000.0);
        pt->ui_fps = (pt->ui_fps <= 1.0f) ? inst_fps : (pt->ui_fps * 0.85f + inst_fps * 0.15f);
        pt->frame_ms = (pt->frame_ms <= 0.1f) ? inst_ms : (pt->frame_ms * 0.85f + inst_ms * 0.15f);
    }

    static double s_accum = 0.5;
    s_accum += dt_sec;
    if (s_accum < 0.5) return;
    double elapsed = s_accum;
    s_accum = 0.0;

#ifndef _WIN32
    bool copied = false;
    if (g_tel_started) {
        pthread_mutex_lock(&g_tel_mtx);
        if (g_tel_have_perf) {
            pt->cpu_pct      = g_tel_perf.cpu_pct;
            pt->cpu_mhz      = g_tel_perf.cpu_mhz;
            pt->gpu_mhz      = g_tel_perf.gpu_mhz;
            pt->gpu_load_pct = g_tel_perf.gpu_load_pct;
            pt->ram_total_mb = g_tel_perf.ram_total_mb;
            pt->ram_used_mb  = g_tel_perf.ram_used_mb;
            pt->ram_pct      = g_tel_perf.ram_pct;
            pt->swap_used_mb = g_tel_perf.swap_used_mb;
            pt->wifi_sig_pct = g_tel_perf.wifi_sig_pct;
            pt->wifi_dbm     = g_tel_perf.wifi_dbm;
            pt->net_rx_kbps  = g_tel_perf.net_rx_kbps;
            pt->net_tx_kbps  = g_tel_perf.net_tx_kbps;
            copied = true;
        }
        pthread_mutex_unlock(&g_tel_mtx);
    }
    if (!copied) {
        SysStatus tmp_s;
        memset(&tmp_s, 0, sizeof(tmp_s));
        sample_fast_hw_now(&tmp_s, pt, elapsed);
    }
    if (sys && sys->wifi_up && pt->wifi_sig_pct == 0) pt->wifi_sig_pct = 75;
#else
    (void)elapsed;
    (void)sys;
    pt->cpu_pct = 18;
    pt->cpu_mhz = 1296;
    pt->gpu_mhz = 520;
    pt->gpu_load_pct = 12;
    pt->ram_total_mb = 960;
    pt->ram_used_mb = 284;
    pt->ram_pct = 29;
    pt->swap_used_mb = 16;
    pt->wifi_sig_pct = 86;
    pt->wifi_dbm = -54;
    pt->net_rx_kbps = 14.2f;
    pt->net_tx_kbps = 2.1f;
#endif

    float tot_net = pt->net_rx_kbps + pt->net_tx_kbps;
    if (tot_net > pt->net_peak_kbps) pt->net_peak_kbps = tot_net;
    if (pt->net_peak_kbps < 50.0f) pt->net_peak_kbps = 50.0f;

    int idx = pt->hist_head;
    pt->hist_cpu[idx]  = (float)pt->cpu_pct;
    pt->hist_ram[idx]  = (float)pt->ram_pct;
    pt->hist_fps[idx]  = pt->ui_fps;
    pt->hist_rx[idx]   = pt->net_rx_kbps;
    pt->hist_tx[idx]   = pt->net_tx_kbps;
    pt->hist_wifi[idx] = (float)pt->wifi_sig_pct;
    pt->hist_head = (idx + 1) % PERF_HIST_LEN;
}

void sys_set_brightness(int pct, SysStatus *st) {
    if (pct < 8) pct = 8;
    if (pct > 100) pct = 100;
#ifndef _WIN32
    g_ovr_bright = time(NULL) + 3;
    sys_set_brightness_raw_temp(pct);
#endif
    st->brightness_pct = pct;
}

void sys_set_volume(int pct, SysStatus *st) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
#ifndef _WIN32
    int safe = (strcmp(st->audio_path, "SPK") == 0 && pct > 88) ? 88 : pct;
    g_ovr_vol = time(NULL) + 3;
    st->volume_pct = safe;
    if (g_cmd_started) {
        pthread_mutex_lock(&g_cmd_mtx);
        g_pending_vol = safe;
        g_has_vol = true;
        pthread_cond_signal(&g_cmd_cond);
        pthread_mutex_unlock(&g_cmd_mtx);
    } else {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "amixer -q set 'Playback' %d%% 2>/dev/null; sudo alsactl store >/dev/null 2>&1", safe);
        if (system(cmd) != 0) {}
    }
#else
    st->volume_pct = pct;
#endif
}

void sys_toggle_audio_path(SysStatus *st) {
#ifndef _WIN32
    const char *next = (strcmp(st->audio_path, "HP") == 0) ? "SPK" : "HP";
    int restore = st->volume_pct;
    if (strcmp(next, "SPK") == 0 && restore > 78) restore = 78;
    g_ovr_path = time(NULL) + 3;
    g_ovr_vol = time(NULL) + 3;
    char cmd[256];
    snprintf(cmd, sizeof(cmd),
             "amixer -q set 'Playback' 0 2>/dev/null; "
             "amixer -q set 'Playback Path' '%s' 2>/dev/null; "
             "sleep 0.15; "
             "amixer -q set 'Playback' %d%% 2>/dev/null; "
             "sudo alsactl store >/dev/null 2>&1",
             next, restore);
    enqueue_shell_cmd(cmd);
    snprintf(st->audio_path, sizeof(st->audio_path), "%s", next);
    st->hp_connected = (strcmp(next, "HP") == 0);
    st->volume_pct = restore;
#else
    (void)st;
#endif
}

void sys_set_governor(const char *gov, SysStatus *st) {
#ifndef _WIN32
    g_ovr_gov = time(NULL) + 3;
    const char *fmin = (strcmp(gov, "powersave") == 0) ? "408000" : "1296000";
    bool direct_ok = true;
    for (int cpu = 0; cpu < 4; cpu++) {
        char p1[96], p2[96];
        snprintf(p1, sizeof(p1), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_governor", cpu);
        snprintf(p2, sizeof(p2), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_min_freq", cpu);
        if (!write_str_file_direct(p1, gov) || !write_str_file_direct(p2, fmin)) {
            direct_ok = false;
        }
    }
    if (!direct_ok) {
        char cmd[256];
        snprintf(cmd, sizeof(cmd),
                 "for c in /sys/devices/system/cpu/cpu*/cpufreq; do "
                 "echo '%s' | sudo tee \"$c/scaling_governor\" >/dev/null 2>&1; "
                 "echo '%s' | sudo tee \"$c/scaling_min_freq\" >/dev/null 2>&1; done",
                 gov, fmin);
        enqueue_shell_cmd(cmd);
    }
#endif
    snprintf(st->gov_mode, sizeof(st->gov_mode), "%s", gov);
}

void sys_set_gpu_perf(bool locked, SysStatus *st) {
#ifndef _WIN32
    const char *gov = locked ? "performance" : "simple_ondemand";
    const char *minf = locked ? "520000000" : "200000000";
    bool direct_ok = false;
    DIR *dd = opendir("/sys/class/devfreq");
    if (dd) {
        struct dirent *de;
        while ((de = readdir(dd)) != NULL) {
            if (strstr(de->d_name, "gpu") != NULL) {
                char p1[192], p2[192];
                snprintf(p1, sizeof(p1), "/sys/class/devfreq/%s/governor", de->d_name);
                snprintf(p2, sizeof(p2), "/sys/class/devfreq/%s/min_freq", de->d_name);
                if (write_str_file_direct(p1, gov) && write_str_file_direct(p2, minf)) {
                    direct_ok = true;
                }
            }
        }
        closedir(dd);
    }
    if (!direct_ok) {
        char cmd[256];
        snprintf(cmd, sizeof(cmd),
                 "for g in /sys/class/devfreq/*gpu*; do "
                 "echo '%s' | sudo tee \"$g/governor\" >/dev/null 2>&1 || true; "
                 "echo '%s' | sudo tee \"$g/min_freq\" >/dev/null 2>&1 || true; done",
                 gov, minf);
        enqueue_shell_cmd(cmd);
    }
#else
    (void)locked;
#endif
    (void)st;
}

void sys_set_ssh(bool enable, SysStatus *st) {
#ifndef _WIN32
    g_ovr_ssh = time(NULL) + 4;
    const char *cmd = enable
        ? "sudo systemctl unmask ssh sshd >/dev/null 2>&1; sudo systemctl enable --now ssh >/dev/null 2>&1 || sudo systemctl enable --now sshd >/dev/null 2>&1"
        : "sudo systemctl stop ssh sshd >/dev/null 2>&1; sudo systemctl disable ssh sshd >/dev/null 2>&1";
    enqueue_shell_cmd(cmd);
#endif
    if (st) st->ssh_active = enable;
}

void sys_set_ra_shader(bool enable) {
#ifndef _WIN32
    const char *val = enable ? "true" : "false";
    char cmd[320];
    snprintf(cmd, sizeof(cmd),
             "for f in /home/ark/.config/retroarch/retroarch.cfg /home/ark/.config/retroarch32/retroarch.cfg; do "
             "[ -f \"$f\" ] && sed -i 's/^video_shader_enable.*/video_shader_enable = \"%s\"/' \"$f\" 2>/dev/null || true; done",
             val);
    enqueue_shell_cmd(cmd);
#else
    (void)enable;
#endif
}

void sys_sync_time_ntp(SysStatus *st, char *out_msg, size_t cap) {
#ifndef _WIN32
    int rc = system("sudo timedatectl set-ntp true >/dev/null 2>&1; sudo systemctl restart systemd-timesyncd >/dev/null 2>&1; sleep 1");
    (void)rc;
    sys_refresh_status(st, true);
    snprintf(out_msg, cap, "Clock synced: %s", st->clock_str);
#else
    (void)st;
    snprintf(out_msg, cap, "NTP sync ready on device");
#endif
}

void sys_clear_thumb_cache(void) {
#ifndef _WIN32
    enqueue_shell_cmd("rm -rf /home/ark/.config/dliiiv/thumbs/* /roms/movies/.thumbs /roms2/movies/.thumbs /roms/videos/.thumbs /roms/mplayer/.thumbs 2>/dev/null");
#endif
    ui_clear_image_cache();
}

int sys_wifi_scan(WifiNet out[MAX_WIFI_NETS]) {
    int count = 0;
#ifndef _WIN32
    if (system("sudo nmcli radio wifi on >/dev/null 2>&1; sudo nmcli dev wifi rescan >/dev/null 2>&1") != 0) {}
    FILE *p = popen("nmcli -t -f ACTIVE,SSID,SIGNAL,SECURITY dev wifi list 2>/dev/null", "r");
    if (!p) return 0;
    char line[256];
    while (fgets(line, sizeof(line), p) && count < MAX_WIFI_NETS) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        /* Format: yes|no:SSID:SIGNAL:SEC (nmcli escapes literal ':' in SSID as '\:') */
        char *c1 = strchr(line, ':');
        if (!c1) continue;
        *c1 = '\0';
        bool active = (strcmp(line, "yes") == 0);
        char *rest = c1 + 1;
        /* Parse last two colons safely from end */
        char *c_sec = strrchr(rest, ':');
        if (!c_sec) continue;
        *c_sec = '\0';
        char *c_sig = strrchr(rest, ':');
        if (!c_sig) continue;
        *c_sig = '\0';

        char ssid_clean[64];
        size_t o = 0;
        for (size_t i = 0; rest[i] && o + 1 < sizeof(ssid_clean); i++) {
            if (rest[i] == '\\' && rest[i + 1]) i++;
            ssid_clean[o++] = rest[i];
        }
        ssid_clean[o] = '\0';
        if (!ssid_clean[0]) continue;

        int sig = atoi(c_sig + 1);
        const char *sec = (c_sec[1]) ? (c_sec + 1) : "OPEN";

        /* Deduplicate BSSIDs of same SSID, keeping strongest or active */
        int dup = -1;
        for (int i = 0; i < count; i++) {
            if (strcmp(out[i].ssid, ssid_clean) == 0) { dup = i; break; }
        }
        if (dup >= 0) {
            if (active || sig > out[dup].signal) {
                out[dup].active |= active;
                if (sig > out[dup].signal) out[dup].signal = sig;
            }
            continue;
        }

        memset(&out[count], 0, sizeof(WifiNet));
        snprintf(out[count].ssid, sizeof(out[count].ssid), "%s", ssid_clean);
        out[count].signal = sig;
        snprintf(out[count].sec, sizeof(out[count].sec), "%s", sec);
        out[count].active = active;
        count++;
    }
    pclose(p);

    /* Sort: active first, then strongest signal */
    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            bool swap = (!out[i].active && out[j].active) ||
                        (out[i].active == out[j].active && out[j].signal > out[i].signal);
            if (swap) {
                WifiNet tmp = out[i];
                out[i] = out[j];
                out[j] = tmp;
            }
        }
    }
#else
    (void)out;
#endif
    return count;
}

bool sys_wifi_connect(const char *ssid, const char *pass, char *err_out, size_t cap) {
    if (err_out && cap > 0) err_out[0] = '\0';
#ifndef _WIN32
    char q_ssid[160], q_pass[200], cmd[512];
    shell_quote_single(ssid, q_ssid, sizeof(q_ssid));
    if (pass && pass[0]) {
        shell_quote_single(pass, q_pass, sizeof(q_pass));
        snprintf(cmd, sizeof(cmd),
                 "sudo nmcli dev wifi connect %s password %s 2>&1", q_ssid, q_pass);
    } else {
        snprintf(cmd, sizeof(cmd),
                 "sudo nmcli dev wifi connect %s 2>&1", q_ssid);
    }
    FILE *p = popen(cmd, "r");
    char msg[192] = {0};
    if (p) {
        char line[192];
        while (fgets(line, sizeof(line), p)) {
            char *nl = strpbrk(line, "\r\n");
            if (nl) *nl = '\0';
            if (line[0]) snprintf(msg, sizeof(msg), "%s", line);
        }
        int st = pclose(p);
        if (st == 0 || strstr(msg, "successfully activated") != NULL) {
            if (err_out && cap > 0) snprintf(err_out, cap, "Connected to %s", ssid);
            return true;
        }
    }
    if (err_out && cap > 0) snprintf(err_out, cap, "%s", msg[0] ? msg : "Connection failed");
    return false;
#else
    (void)ssid; (void)pass;
    if (err_out && cap > 0) snprintf(err_out, cap, "OK");
    return true;
#endif
}

bool sys_wifi_disconnect(SysStatus *st) {
#ifndef _WIN32
    int rc = system("sudo nmcli dev disconnect wlan0 >/dev/null 2>&1");
    (void)rc;
    if (st) {
        st->wifi_up = false;
        snprintf(st->wifi_ssid, sizeof(st->wifi_ssid), "Offline");
        st->wifi_ip[0] = '\0';
    }
    sys_refresh_status(st, true);
    return true;
#else
    (void)st;
    return true;
#endif
}

void sys_switch_to_es(bool enable) {
#ifndef _WIN32
    if (enable) {
        if (system("sudo touch " DLIIIV_USE_ES_FLAG "; sudo systemctl restart emulationstation &") != 0) {}
    } else {
        if (system("sudo rm -f " DLIIIV_USE_ES_FLAG "; sudo systemctl restart emulationstation &") != 0) {}
    }
#else
    (void)enable;
#endif
}

void sys_reboot_now(void) {
#ifndef _WIN32
    if (system("/opt/dliiiv/dliiiv-rgb --off 2>/dev/null; sync; sudo reboot") != 0) {}
#endif
}

void sys_poweroff_now(void) {
#ifndef _WIN32
    if (system("/opt/dliiiv/dliiiv-rgb --off 2>/dev/null; sync; sudo poweroff") != 0) {}
#endif
}

void sys_suspend_now(void) {
#ifndef _WIN32
    sys_bg_flush();
    rgb_hw_release_preview();
    if (system("/opt/dliiiv/dliiiv-rgb --off 2>/dev/null; sync; sudo systemctl suspend 2>/dev/null || (echo mem | sudo tee /sys/power/state >/dev/null 2>&1)") != 0) {}
#endif
}

void sys_cleanup_before_reload(void) {
#ifndef _WIN32
    if (system("sudo pkill -9 -f gptokeyb 2>/dev/null || true; sync; echo 1 | sudo tee /proc/sys/vm/drop_caches >/dev/null 2>&1 || true") != 0) {}
#endif
}

void sys_classify_game_exit(const char *sys_id, int raw_exit_code, int term_sig,
                            double elapsed_sec, bool frozen_flag, bool power_req,
                            const char *err_snippet, GameExitInfo *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->exit_code = raw_exit_code;
    out->term_sig = term_sig;
    out->elapsed_sec = elapsed_sec;
    out->was_frozen = frozen_flag;
    out->power_menu_req = power_req;

    if (power_req) {
        snprintf(out->reason, sizeof(out->reason), "Paused by Power Menu");
        return;
    }

    if (frozen_flag) {
        out->had_issue = true;
        snprintf(out->reason, sizeof(out->reason), "Game stopped responding and was safely recovered");
    } else {
        int sig = term_sig;
        if (sig == 0 && raw_exit_code >= 129 && raw_exit_code <= 160) {
            sig = raw_exit_code - 128;
        }
        if (sig > 0 && sig != 2 && sig != 15) {
            out->had_issue = true;
            out->term_sig = sig;
            if (sig == 11) {
                snprintf(out->reason, sizeof(out->reason), "Game crashed unexpectedly (memory error)");
            } else if (sig == 9) {
                snprintf(out->reason, sizeof(out->reason), "Game ran out of memory or was force-stopped");
            } else if (sig == 6) {
                snprintf(out->reason, sizeof(out->reason), "Game crashed unexpectedly (abort)");
            } else if (sig == 4 || sig == 7 || sig == 8) {
                snprintf(out->reason, sizeof(out->reason), "Game crashed (system fault)");
            } else {
                snprintf(out->reason, sizeof(out->reason), "Game terminated unexpectedly (signal %d)", sig);
            }
        } else if (raw_exit_code != 0 && raw_exit_code != 130 && raw_exit_code != 143) {
            out->had_issue = true;
            if (raw_exit_code == 127) {
                snprintf(out->reason, sizeof(out->reason), "Missing emulator, library, or launch file");
            } else {
                snprintf(out->reason, sizeof(out->reason), "Game closed with error code %d", raw_exit_code);
            }
        } else if (elapsed_sec >= 0.0 && elapsed_sec < 2.5 && (!sys_id || strcmp(sys_id, "tools") != 0)) {
            out->had_issue = true;
            snprintf(out->reason, sizeof(out->reason), "Game closed immediately (%.1fs) - possible launch issue", elapsed_sec);
        } else {
            snprintf(out->reason, sizeof(out->reason), "Closed normally");
        }
    }

    if (err_snippet && err_snippet[0]) {
        const char *p = err_snippet;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        snprintf(out->detail, sizeof(out->detail), "%s", p);
        size_t n = strlen(out->detail);
        while (n > 0 && (out->detail[n - 1] == '\r' || out->detail[n - 1] == '\n' ||
                         out->detail[n - 1] == ' ' || out->detail[n - 1] == '\t')) {
            out->detail[--n] = '\0';
        }
    }
}
