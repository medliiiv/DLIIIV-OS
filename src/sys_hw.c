#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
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
    st->startup_tab = 0;
    st->glow_level = 1;
    st->ra_shader = true;
    st->gpu_perf = true;
    st->ssh_enabled = false;
    st->bg_music = true;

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
        if (strcmp(k, "clock_24h") == 0)   st->clock_24h = (atoi(v) != 0);
        if (strcmp(k, "startup_tab") == 0) st->startup_tab = atoi(v);
        if (strcmp(k, "glow_level") == 0)  st->glow_level = atoi(v);
        if (strcmp(k, "ra_shader") == 0)   st->ra_shader = (atoi(v) != 0);
        if (strcmp(k, "gpu_perf") == 0)    st->gpu_perf = (atoi(v) != 0);
        if (strcmp(k, "ssh_enabled") == 0) st->ssh_enabled = (atoi(v) != 0);
        if (strcmp(k, "bg_music") == 0)    st->bg_music = (atoi(v) != 0);
    }
    fclose(f);
    if (st->glow_level < 0 || st->glow_level > 2) st->glow_level = 1;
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
    fprintf(f, "startup_tab=%d\n", st->startup_tab);
    fprintf(f, "glow_level=%d\n", st->glow_level);
    fprintf(f, "ra_shader=%d\n", st->ra_shader ? 1 : 0);
    fprintf(f, "gpu_perf=%d\n", st->gpu_perf ? 1 : 0);
    fprintf(f, "ssh_enabled=%d\n", st->ssh_enabled ? 1 : 0);
    fprintf(f, "bg_music=%d\n", st->bg_music ? 1 : 0);
    fclose(f);
#else
    (void)st;
#endif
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

static void run_cmd_capture(const char *cmd, char *out, size_t cap) {
    out[0] = '\0';
#ifndef _WIN32
    FILE *p = popen(cmd, "r");
    if (!p) return;
    if (fgets(out, (int)cap, p)) {
        char *nl = strpbrk(out, "\r\n");
        if (nl) *nl = '\0';
    }
    pclose(p);
#else
    (void)cmd; (void)cap;
#endif
}

void sys_refresh_status(SysStatus *st, bool force_net) {
    static time_t s_last_fast = 0;
    static time_t s_last_slow = 0;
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

    if (now - s_last_fast >= 1 || force_net) {
        s_last_fast = now;
        /* Battery capacity & status */
        int cap = read_int_file("/sys/class/power_supply/battery/capacity", -1);
        if (cap < 0) cap = read_int_file("/sys/class/power_supply/rk817-battery/capacity", 85);
        st->battery_pct = cap < 0 ? 0 : (cap > 100 ? 100 : cap);

        char bstat[32];
        read_str_file("/sys/class/power_supply/battery/status", bstat, sizeof(bstat), "");
        if (!bstat[0]) read_str_file("/sys/class/power_supply/rk817-battery/status", bstat, sizeof(bstat), "Discharging");
        st->battery_charging = (strstr(bstat, "Charging") != NULL || strcmp(bstat, "Full") == 0);

        /* Thermal zone0 (millidegrees C) */
        int mc = read_int_file("/sys/class/thermal/thermal_zone0/temp", 42000);
        st->cpu_temp_c = mc > 1000 ? mc / 1000 : mc;

        /* Backlight brightness */
        int maxb = read_int_file("/sys/class/backlight/backlight/max_brightness", 255);
        int curb = read_int_file("/sys/class/backlight/backlight/brightness", maxb / 2);
        if (maxb <= 0) maxb = 255;
        st->brightness_pct = (curb * 100 + maxb / 2) / maxb;
        if (st->brightness_pct < 5) st->brightness_pct = 5;
        if (st->brightness_pct > 100) st->brightness_pct = 100;

        read_str_file("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor",
                      st->gov_mode, sizeof(st->gov_mode), "performance");

#ifndef _WIN32
        st->use_es = (access(DLIIIV_USE_ES_FLAG, F_OK) == 0);
#endif
    }

    if (now - s_last_slow >= 5 || force_net) {
        s_last_slow = now;
        char buf[128];
        /* Volume percentage via RK817 amixer */
        run_cmd_capture("amixer get 'Playback' 2>/dev/null | grep -oE '\\[[0-9]+%\\]' | head -n1 | tr -dc '0-9'", buf, sizeof(buf));
        st->volume_pct = buf[0] ? atoi(buf) : 70;

        /* Playback Path (SPK / HP) */
        run_cmd_capture("amixer get 'Playback Path' 2>/dev/null | grep -oE \"Item0: '[A-Z_]+'\" | head -n1 | cut -d\"'\" -f2", buf, sizeof(buf));
        snprintf(st->audio_path, sizeof(st->audio_path), "%s", buf[0] ? buf : "SPK");
        st->hp_connected = (strcmp(st->audio_path, "HP") == 0);

        /* Wi-Fi status */
        run_cmd_capture("nmcli -t -f active,ssid dev wifi 2>/dev/null | grep '^yes:' | head -n1 | cut -d: -f2-", buf, sizeof(buf));
        if (buf[0]) {
            st->wifi_up = true;
            snprintf(st->wifi_ssid, sizeof(st->wifi_ssid), "%s", buf);
            run_cmd_capture("ip -4 -o addr show wlan0 2>/dev/null | awk '{print $4}' | cut -d/ -f1 | head -n1", st->wifi_ip, sizeof(st->wifi_ip));
        } else {
            st->wifi_up = false;
            snprintf(st->wifi_ssid, sizeof(st->wifi_ssid), "Offline");
            st->wifi_ip[0] = '\0';
        }

        /* SSH daemon status */
        run_cmd_capture("systemctl is-active ssh 2>/dev/null || systemctl is-active sshd 2>/dev/null", buf, sizeof(buf));
        st->ssh_active = (strcmp(buf, "active") == 0);
    }
}

void sys_set_brightness(int pct, SysStatus *st) {
    if (pct < 8) pct = 8;
    if (pct > 100) pct = 100;
#ifndef _WIN32
    int maxb = read_int_file("/sys/class/backlight/backlight/max_brightness", 255);
    if (maxb <= 0) maxb = 255;
    int raw = (pct * maxb) / 100;
    if (raw < 8) raw = 8;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "echo %d | sudo tee /sys/class/backlight/backlight/brightness >/dev/null 2>&1", raw);
    if (system(cmd) != 0) {}
#endif
    st->brightness_pct = pct;
}

void sys_set_volume(int pct, SysStatus *st) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
#ifndef _WIN32
    /* Safe speaker cap when on SPK to prevent RK817 distortion */
    int safe = (strcmp(st->audio_path, "SPK") == 0 && pct > 88) ? 88 : pct;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "amixer -q set 'Playback' %d%% 2>/dev/null; sudo alsactl store >/dev/null 2>&1", safe);
    if (system(cmd) != 0) {}
    st->volume_pct = safe;
#else
    st->volume_pct = pct;
#endif
}

void sys_toggle_audio_path(SysStatus *st) {
#ifndef _WIN32
    /* Mute before switching to prevent RK817 amp pop! */
    const char *next = (strcmp(st->audio_path, "HP") == 0) ? "SPK" : "HP";
    int restore = st->volume_pct;
    if (strcmp(next, "SPK") == 0 && restore > 78) restore = 78;
    char cmd[256];
    snprintf(cmd, sizeof(cmd),
             "amixer -q set 'Playback' 0 2>/dev/null; "
             "amixer -q set 'Playback Path' '%s' 2>/dev/null; "
             "sleep 0.15; "
             "amixer -q set 'Playback' %d%% 2>/dev/null; "
             "sudo alsactl store >/dev/null 2>&1",
             next, restore);
    if (system(cmd) != 0) {}
    snprintf(st->audio_path, sizeof(st->audio_path), "%s", next);
    st->hp_connected = (strcmp(next, "HP") == 0);
    st->volume_pct = restore;
#else
    (void)st;
#endif
}

void sys_set_governor(const char *gov, SysStatus *st) {
#ifndef _WIN32
    char cmd[256];
    const char *fmin = (strcmp(gov, "powersave") == 0) ? "408000" : "1296000";
    snprintf(cmd, sizeof(cmd),
             "for c in /sys/devices/system/cpu/cpu*/cpufreq; do "
             "echo '%s' | sudo tee \"$c/scaling_governor\" >/dev/null 2>&1; "
             "echo '%s' | sudo tee \"$c/scaling_min_freq\" >/dev/null 2>&1; done",
             gov, fmin);
    if (system(cmd) != 0) {}
#endif
    snprintf(st->gov_mode, sizeof(st->gov_mode), "%s", gov);
}

void sys_set_gpu_perf(bool locked, SysStatus *st) {
#ifndef _WIN32
    const char *gov = locked ? "performance" : "simple_ondemand";
    const char *minf = locked ? "520000000" : "200000000";
    char cmd[256];
    snprintf(cmd, sizeof(cmd),
             "for g in /sys/class/devfreq/*gpu*; do "
             "echo '%s' | sudo tee \"$g/governor\" >/dev/null 2>&1 || true; "
             "echo '%s' | sudo tee \"$g/min_freq\" >/dev/null 2>&1 || true; done",
             gov, minf);
    if (system(cmd) != 0) {}
#endif
    (void)st;
}

void sys_set_ssh(bool enable, SysStatus *st) {
#ifndef _WIN32
    const char *cmd = enable
        ? "sudo systemctl unmask ssh sshd >/dev/null 2>&1; sudo systemctl enable --now ssh >/dev/null 2>&1 || sudo systemctl enable --now sshd >/dev/null 2>&1"
        : "sudo systemctl stop ssh sshd >/dev/null 2>&1; sudo systemctl disable ssh sshd >/dev/null 2>&1";
    if (system(cmd) != 0) {}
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
    if (system(cmd) != 0) {}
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
    if (system("rm -f /home/ark/.config/dliiiv/thumbs/*.png /home/ark/.config/dliiiv/thumbs/*.jpg 2>/dev/null") != 0) {}
#endif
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
