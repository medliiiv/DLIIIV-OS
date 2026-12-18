#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#include <sys/stat.h>
#endif

static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_reload = 0;

static void on_term(int sig) {
    (void)sig;
    g_stop = 1;
}

static void on_hup(int sig) {
    (void)sig;
    g_reload = 1;
}

static double now_monotonic(void) {
#ifndef _WIN32
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
#else
    return 0.0;
#endif
}

static bool live_preview_active(void) {
#ifndef _WIN32
    struct stat st;
    if (stat(DLIIIV_RGB_LIVE_LOCK, &st) == 0) {
        time_t now = time(NULL);
        if (now - st.st_mtime <= 1) return true;
    }
#endif
    return false;
}

static float read_audio_energy(void) {
#ifndef _WIN32
    struct stat st;
    if (stat(DLIIIV_RGB_ENERGY, &st) == 0 && (time(NULL) - st.st_mtime) <= 1) {
        FILE *f = fopen(DLIIIV_RGB_ENERGY, "r");
        if (f) {
            float e = 0.0f;
            if (fscanf(f, "%f", &e) == 1) {
                fclose(f);
                if (e < 0.0f) e = 0.0f;
                if (e > 1.0f) e = 1.0f;
                return e;
            }
            fclose(f);
        }
    }
#endif
    return 0.0f;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--cycle") == 0) {
        rgb_cycle_next();
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--toggle") == 0) {
        rgb_toggle_power();
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--off") == 0) {
        uint8_t zero[8][3];
        memset(zero, 0, sizeof(zero));
        rgb_hw_open();
        rgb_hw_send_8leds(zero);
        rgb_hw_close();
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--status") == 0) {
        RgbConfig cfg;
        rgb_load_config(&cfg);
        printf("style=%s c1=%02X%02X%02X c2=%02X%02X%02X bright=%d name=%s\n",
               rgb_style_name(cfg.style), cfg.r1, cfg.g1, cfg.b1,
               cfg.r2, cfg.g2, cfg.b2, cfg.brightness, cfg.name);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "--apply") == 0) {
        RgbConfig cfg;
        rgb_load_config(&cfg);
        rgb_notify_daemon_reload(&cfg);
        return 0;
    }

    bool is_daemon = (argc >= 2 && strcmp(argv[1], "--daemon") == 0);

    /* Default or --daemon */
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
#ifndef _WIN32
    signal(SIGHUP, on_hup);

    const char *pid_written = NULL;
    if (is_daemon) {
        FILE *pf = fopen(DLIIIV_RGB_PID, "w");
        if (pf) {
            fprintf(pf, "%d\n", (int)getpid());
            fclose(pf);
            chmod(DLIIIV_RGB_PID, 0666);
            pid_written = DLIIIV_RGB_PID;
        } else {
            pf = fopen(DLIIIV_RGB_PID_FALLBACK, "w");
            if (pf) {
                fprintf(pf, "%d\n", (int)getpid());
                fclose(pf);
                chmod(DLIIIV_RGB_PID_FALLBACK, 0666);
                pid_written = DLIIIV_RGB_PID_FALLBACK;
            }
        }
    }
#endif

    RgbConfig cfg;
    rgb_load_config(&cfg);
    rgb_hw_open();

    long last_mt = 0, last_ns = 0, last_sz = 0;
    rgb_config_changed_since(&last_mt, &last_ns, &last_sz);

    double t0 = now_monotonic();
    while (!g_stop) {
        if (g_reload || rgb_config_changed_since(&last_mt, &last_ns, &last_sz)) {
            g_reload = 0;
            rgb_load_config(&cfg);
            t0 = now_monotonic();
        }

        if (!live_preview_active()) {
            float e = (cfg.style == RGB_STYLE_SYNTH) ? read_audio_energy() : 0.0f;
            uint8_t leds[8][3];
            rgb_compute_8leds(&cfg, now_monotonic() - t0, e, leds);
            rgb_hw_send_8leds(leds);
            if (cfg.style == RGB_STYLE_SOLID || cfg.style == RGB_STYLE_OFF) {
#ifndef _WIN32
                usleep(2000);
                rgb_hw_send_8leds(leds);
#endif
            }
        }

        if (cfg.style == RGB_STYLE_SOLID || cfg.style == RGB_STYLE_OFF) {
#ifndef _WIN32
            if (!is_daemon) break;
            /* Low-CPU wait that wakes on SIGHUP OR within 100ms of /etc/r36ux_rgb.conf edit */
            while (!g_stop && !g_reload) {
                usleep(100000);
                if (rgb_config_changed_since(&last_mt, &last_ns, &last_sz)) {
                    g_reload = 1;
                    break;
                }
            }
#else
            break;
#endif
        } else {
#ifndef _WIN32
            if (!is_daemon) break;
            usleep(30000); /* ~33 Hz ultra-smooth low-CPU animation */
#else
            break;
#endif
        }
    }

    rgb_hw_close();
#ifndef _WIN32
    if (pid_written) unlink(pid_written);
#endif
    return 0;
}
