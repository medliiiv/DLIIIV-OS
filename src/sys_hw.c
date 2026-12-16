#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#endif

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
    snprintf(st->clock_str, sizeof(st->clock_str), "%02d:%02d", tmv.tm_hour, tmv.tm_min);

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
    char cmd[192];
    snprintf(cmd, sizeof(cmd),
             "echo '%s' | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor >/dev/null 2>&1",
             gov);
    if (system(cmd) != 0) {}
#endif
    snprintf(st->gov_mode, sizeof(st->gov_mode), "%s", gov);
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
