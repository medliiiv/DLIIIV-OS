#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <signal.h>
#include <errno.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <linux/input.h>
#endif

static volatile sig_atomic_t g_stop = 0;

static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
}

#ifndef _WIN32

#define BIT_ARR_LEN(bits) (((bits) + 7) / 8)
static inline bool test_bit(int bit, const uint8_t *arr) {
    return (bit >= 0) && ((arr[bit >> 3] & (1u << (bit & 7))) != 0);
}

static double mono_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void sleep_ms(int ms) {
    if (ms <= 0) return;
    struct timespec req = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&req, NULL);
}

static bool has_substr_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (size_t i = 0; hay[i]; i++) {
        size_t j = 0;
        while (j < nlen && hay[i + j]) {
            char a = hay[i + j], b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            j++;
        }
        if (j == nlen) return true;
    }
    return false;
}

static void ensure_rgb_env(void) {
    FILE *pf = fopen(DLIIIV_RGB_HOTKEY_PID, "w");
    if (pf) {
        fprintf(pf, "%d\n", (int)getpid());
        fclose(pf);
        chmod(DLIIIV_RGB_HOTKEY_PID, 0644);
    }

    if (access(DLIIIV_RGB_CONF, F_OK) != 0) {
        FILE *cf = fopen(DLIIIV_RGB_CONF, "w");
        if (cf) {
            fprintf(cf,
                    "RGB_STYLE=\"solid\"\nRGB_COLOR=\"00E5FF\"\nRGB_COLOR2=\"00E5FF\"\n"
                    "RGB_BRIGHTNESS=\"80\"\nRGB_NAME=\"Electric Cyan\"\n");
            fclose(cf);
        }
    }
    chmod(DLIIIV_RGB_CONF, 0666);
    chmod(DLIIIV_RGB_LEGACY, 0666);
    chmod("/dev/spidev1.0", 0666);

    RgbConfig cfg;
    rgb_load_config(&cfg);
    rgb_notify_daemon_reload(&cfg);
}

static void open_input_devices(int *out_pwr_fd, bool *out_pwr_grabbed, int *out_joy_fd) {
    if (*out_pwr_fd < 0) {
        *out_pwr_grabbed = false;
        int best_fd = -1;
        int best_score = -1;
        bool best_safe_grab = false;

        for (int i = 0; i < 16; i++) {
            char path[64];
            snprintf(path, sizeof(path), "/dev/input/event%d", i);
            int fd = open(path, O_RDONLY | O_NONBLOCK);
            if (fd < 0) continue;

            uint8_t evbits[BIT_ARR_LEN(EV_MAX + 1)];
            uint8_t keybits[BIT_ARR_LEN(KEY_MAX + 1)];
            memset(evbits, 0, sizeof(evbits));
            memset(keybits, 0, sizeof(keybits));
            if (ioctl(fd, EVIOCGBIT(0, sizeof(evbits)), evbits) < 0 ||
                !test_bit(EV_KEY, evbits) ||
                ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keybits)), keybits) < 0 ||
                !test_bit(KEY_POWER, keybits)) {
                close(fd);
                continue;
            }

            char name[128] = {0};
            if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) < 0) name[0] = '\0';

            bool has_vol = test_bit(KEY_VOLUMEUP, keybits) || test_bit(KEY_VOLUMEDOWN, keybits);
            bool has_pad = test_bit(BTN_SOUTH, keybits) || test_bit(708, keybits);
            bool safe_grab = (!has_vol && !has_pad);

            int score = 10;
            if (has_substr_ci(name, "pwrkey") || has_substr_ci(name, "rk8")) score += 50;
            else if (has_substr_ci(name, "power") || has_substr_ci(name, "pmic")) score += 30;
            if (safe_grab) score += 20;

            if (score > best_score) {
                if (best_fd >= 0) close(best_fd);
                best_fd = fd;
                best_score = score;
                best_safe_grab = safe_grab;
            } else {
                close(fd);
            }
        }

        if (best_fd >= 0) {
            if (best_safe_grab) {
                if (ioctl(best_fd, EVIOCGRAB, 1) == 0) {
                    *out_pwr_grabbed = true;
                }
            }
            *out_pwr_fd = best_fd;
        }
    }

    if (*out_joy_fd < 0) {
        const char *pref = "/dev/input/by-path/platform-odroidgo3-joypad-event-joystick";
        int fd = open(pref, O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            for (int i = 0; i < 16; i++) {
                char path[64];
                snprintf(path, sizeof(path), "/dev/input/event%d", i);
                int cfd = open(path, O_RDONLY | O_NONBLOCK);
                if (cfd < 0) continue;
                char name[128] = {0};
                if (ioctl(cfd, EVIOCGNAME(sizeof(name)), name) < 0) name[0] = '\0';
                if (has_substr_ci(name, "odroidgo") || has_substr_ci(name, "go-super") ||
                    has_substr_ci(name, "joypad") || has_substr_ci(name, "gamepad")) {
                    fd = cfd;
                    break;
                }
                close(cfd);
            }
        }
        *out_joy_fd = fd;
    }
}

static bool read_active_game_pgid(pid_t *out_pgid) {
    *out_pgid = 0;
    FILE *f = fopen(DLIIIV_ACTIVE_GAME_INFO, "r");
    if (!f) return false;
    char line[160];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "pgid=", 5) == 0) {
            long v = atol(line + 5);
            if (v > 1) *out_pgid = (pid_t)v;
        }
    }
    fclose(f);
    return (*out_pgid > 1);
}

static pid_t read_os_pid(void) {
    FILE *f = fopen(DLIIIV_OS_PID, "r");
    if (!f) return 0;
    long v = 0;
    if (fscanf(f, "%ld", &v) != 1) v = 0;
    fclose(f);
    return (v > 1) ? (pid_t)v : 0;
}

static void write_power_req(bool from_game, bool frozen) {
    FILE *f = fopen(DLIIIV_POWER_REQ, "w");
    if (f) {
        fprintf(f, "from_game=%d\nfrozen=%d\n", from_game ? 1 : 0, frozen ? 1 : 0);
        fclose(f);
        chmod(DLIIIV_POWER_REQ, 0666);
    }
}

static void flash_power_menu_leds(void) {
    uint8_t leds[8][3];
    for (int i = 0; i < 8; i++) {
        leds[i][0] = 64;
        leds[i][1] = 240;
        leds[i][2] = 255;
    }
    rgb_hw_preview_leds(leds);
    sleep_ms(130);
    rgb_hw_release_preview();
}

static void trigger_power_splash_menu(void) {
    flash_power_menu_leds();

    pid_t pgid = 0;
    if (read_active_game_pgid(&pgid)) {
        bool frozen = false;
        kill(-pgid, SIGTERM);
        for (int i = 0; i < 24; i++) {
            sleep_ms(50);
            if (kill(-pgid, 0) != 0 && errno == ESRCH) {
                pgid = 0;
                break;
            }
        }
        if (pgid > 1 && kill(-pgid, 0) == 0) {
            frozen = true;
            kill(-pgid, SIGKILL);
            sleep_ms(150);
        }
        write_power_req(true, frozen);
        return;
    }

    write_power_req(false, false);
    pid_t os_pid = read_os_pid();
    if (os_pid > 1 && kill(os_pid, 0) == 0) {
        kill(os_pid, SIGUSR1);
    }

    /* Wait up to 2.0s for running dliiiv-os to consume the request */
    for (int i = 0; i < 20; i++) {
        sleep_ms(100);
        if (access(DLIIIV_POWER_REQ, F_OK) != 0) return;
    }

    /* Fallback if user is in Legacy ES or dliiiv-os isn't currently alive */
    os_pid = read_os_pid();
    if (os_pid <= 1 || kill(os_pid, 0) != 0) {
        pid_t child = fork();
        if (child == 0) {
            setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
            setenv("SDL_AUDIODRIVER", "alsa", 1);
            setenv("ALSOFT_DRIVERS", "alsa", 1);
            char *argv[] = {"/opt/dliiiv/dliiiv-os", "--power-menu", NULL};
            execv("/opt/dliiiv/dliiiv-os", argv);
            _exit(127);
        } else if (child > 0) {
            int st = 0;
            waitpid(child, &st, 0);
        }
    } else {
        if (system("systemctl restart emulationstation >/dev/null 2>&1 &") != 0) {}
    }
}

static void trigger_freeze_rescue(void) {
    pid_t pgid = 0;
    if (!read_active_game_pgid(&pgid)) return;

    uint8_t amber[8][3];
    for (int i = 0; i < 8; i++) { amber[i][0] = 255; amber[i][1] = 176; amber[i][2] = 0; }
    rgb_hw_preview_leds(amber);

    kill(-pgid, SIGTERM);
    for (int i = 0; i < 12; i++) {
        sleep_ms(50);
        if (kill(-pgid, 0) != 0 && errno == ESRCH) {
            pgid = 0;
            break;
        }
    }
    if (pgid > 1 && kill(-pgid, 0) == 0) {
        kill(-pgid, SIGKILL);
        sleep_ms(120);
    }

    FILE *ff = fopen(DLIIIV_GAME_FROZEN_FLAG, "w");
    if (ff) {
        fputs("frozen\n", ff);
        fclose(ff);
        chmod(DLIIIV_GAME_FROZEN_FLAG, 0666);
    }
    rgb_hw_release_preview();
}

static void trigger_quick_sleep(void) {
    uint8_t zero[8][3];
    memset(zero, 0, sizeof(zero));
    rgb_hw_open();
    rgb_hw_send_8leds(zero);
    rgb_hw_close();
    if (system("/opt/dliiiv/dliiiv-rgb --off >/dev/null 2>&1") != 0) {}
    sync();

    if (system("systemctl suspend >/dev/null 2>&1 || echo mem > /sys/power/state 2>/dev/null") != 0) {}

    sleep_ms(120);
    RgbConfig cfg;
    rgb_load_config(&cfg);
    rgb_notify_daemon_reload(&cfg);
}

static bool is_fn_code(int c)    { return c == 708 || c == 316; }
static bool is_l3_code(int c)    { return c == 706 || c == 317; }
static bool is_r3_code(int c)    { return c == 707 || c == 318; }
static bool is_start_code(int c) { return c == 705 || c == 315; }

#endif /* !_WIN32 */

int main(void) {
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

#ifdef _WIN32
    return 0;
#else
    signal(SIGCHLD, SIG_IGN);
    ensure_rgb_env();

    int pwr_fd = -1;
    bool pwr_grabbed = false;
    int joy_fd = -1;

    bool pwr_held = false;
    bool pwr_triggered = false;
    double pwr_down_t = 0.0;

    bool fn_held = false;
    bool start_held = false;
    bool freeze_triggered = false;
    double fn_start_down_t = 0.0;
    double last_rgb_cycle = 0.0;
    double last_rgb_toggle = 0.0;
    double last_probe = 0.0;

    while (!g_stop) {
        double now = mono_sec();
        if ((pwr_fd < 0 || joy_fd < 0) && (now - last_probe >= 1.5 || last_probe == 0.0)) {
            last_probe = now;
            open_input_devices(&pwr_fd, &pwr_grabbed, &joy_fd);
        }

        struct pollfd pfds[2];
        int nfds = 0;
        int pwr_idx = -1, joy_idx = -1;
        if (pwr_fd >= 0) {
            pwr_idx = nfds++;
            pfds[pwr_idx].fd = pwr_fd;
            pfds[pwr_idx].events = POLLIN;
            pfds[pwr_idx].revents = 0;
        }
        if (joy_fd >= 0) {
            joy_idx = nfds++;
            pfds[joy_idx].fd = joy_fd;
            pfds[joy_idx].events = POLLIN;
            pfds[joy_idx].revents = 0;
        }

        int timeout_ms = 1500;
        if (pwr_fd >= 0 && joy_fd >= 0) timeout_ms = -1;
        if (pwr_held && !pwr_triggered) timeout_ms = 50;
        else if (fn_held && start_held && !freeze_triggered && access(DLIIIV_ACTIVE_GAME_INFO, F_OK) == 0) {
            timeout_ms = 50;
        }

        int pr = (nfds > 0) ? poll(pfds, (nfds_t)nfds, timeout_ms) : (sleep_ms(500), 0);
        if (pr < 0 && errno == EINTR) continue;

        now = mono_sec();

        if (pwr_idx >= 0 && (pfds[pwr_idx].revents & (POLLERR | POLLHUP | POLLNVAL))) {
            close(pwr_fd);
            pwr_fd = -1;
            pwr_grabbed = false;
            pwr_held = false;
        } else if (pwr_idx >= 0 && (pfds[pwr_idx].revents & POLLIN)) {
            struct input_event ev;
            while (read(pwr_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
                if (ev.type == EV_KEY && ev.code == KEY_POWER) {
                    if (ev.value == 1) {
                        if (!pwr_held) {
                            pwr_held = true;
                            pwr_triggered = false;
                            pwr_down_t = mono_sec();
                        }
                    } else if (ev.value == 0 && pwr_held) {
                        double held_s = mono_sec() - pwr_down_t;
                        bool already = pwr_triggered;
                        pwr_held = false;
                        pwr_triggered = false;
                        if (!already && held_s >= 0.05 && held_s < 1.5) {
                            trigger_quick_sleep();
                        }
                    }
                }
            }
        }

        if (joy_idx >= 0 && (pfds[joy_idx].revents & (POLLERR | POLLHUP | POLLNVAL))) {
            close(joy_fd);
            joy_fd = -1;
            fn_held = false;
            start_held = false;
        } else if (joy_idx >= 0 && (pfds[joy_idx].revents & POLLIN)) {
            struct input_event ev;
            while (read(joy_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
                if (ev.type != EV_KEY) continue;
                int c = ev.code;
                int v = ev.value;

                if (is_fn_code(c)) {
                    bool prev = fn_held;
                    fn_held = (v != 0);
                    if (fn_held && start_held && !prev) {
                        freeze_triggered = false;
                        fn_start_down_t = mono_sec();
                    } else if (!fn_held) {
                        freeze_triggered = false;
                    }
                } else if (is_start_code(c)) {
                    bool prev = start_held;
                    start_held = (v != 0);
                    if (fn_held && start_held && !prev) {
                        freeze_triggered = false;
                        fn_start_down_t = mono_sec();
                    } else if (!start_held) {
                        freeze_triggered = false;
                    }
                } else if (v == 1 && fn_held && is_l3_code(c)) {
                    double t = mono_sec();
                    if (t - last_rgb_cycle >= 0.18) {
                        last_rgb_cycle = t;
                        rgb_cycle_next();
                    }
                } else if (v == 1 && fn_held && is_r3_code(c)) {
                    double t = mono_sec();
                    if (t - last_rgb_toggle >= 0.25) {
                        last_rgb_toggle = t;
                        rgb_toggle_power();
                    }
                }
            }
        }

        now = mono_sec();
        if (pwr_held && !pwr_triggered && (now - pwr_down_t) >= 4.0) {
            pwr_triggered = true;
            trigger_power_splash_menu();
        }
        if (fn_held && start_held && !freeze_triggered && (now - fn_start_down_t) >= 2.5 &&
            access(DLIIIV_ACTIVE_GAME_INFO, F_OK) == 0) {
            freeze_triggered = true;
            trigger_freeze_rescue();
        }
    }

    if (pwr_fd >= 0) {
        if (pwr_grabbed) ioctl(pwr_fd, EVIOCGRAB, 0);
        close(pwr_fd);
    }
    if (joy_fd >= 0) close(joy_fd);
    return 0;
#endif
}
