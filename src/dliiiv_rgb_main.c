#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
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

    /* Default or --daemon */
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
#ifndef _WIN32
    signal(SIGHUP, on_hup);

    FILE *pf = fopen(DLIIIV_RGB_PID, "w");
    if (pf) {
        fprintf(pf, "%d\n", (int)getpid());
        fclose(pf);
    }
#endif

    RgbConfig cfg;
    rgb_load_config(&cfg);
    rgb_hw_open();

    double t0 = now_monotonic();
    while (!g_stop) {
        if (g_reload) {
            g_reload = 0;
            rgb_load_config(&cfg);
            t0 = now_monotonic();
        }
        uint8_t leds[8][3];
        rgb_compute_8leds(&cfg, now_monotonic() - t0, 0.0f, leds);
        rgb_hw_send_8leds(leds);

        if (cfg.style == RGB_STYLE_SOLID || cfg.style == RGB_STYLE_OFF) {
#ifndef _WIN32
            usleep(2000);
            rgb_hw_send_8leds(leds);
            /* Stay dormant with zero CPU until SIGHUP or SIGTERM if --daemon, or exit if one-shot */
            if (argc >= 2 && strcmp(argv[1], "--daemon") == 0) {
                while (!g_stop && !g_reload) pause();
            } else {
                break;
            }
#else
            break;
#endif
        } else {
#ifndef _WIN32
            usleep(30000); /* ~33 Hz ultra-smooth low-CPU animation */
#else
            break;
#endif
        }
    }

    rgb_hw_close();
#ifndef _WIN32
    unlink(DLIIIV_RGB_PID);
#endif
    return 0;
}
