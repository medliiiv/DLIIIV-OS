#define _GNU_SOURCE
#include "dliiiv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <dirent.h>
#include <errno.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const RgbPreset G_RGB_PRESETS[] = {
    /* 18 Solid Colors */
    {"cyan",      "Electric Cyan",     RGB_STYLE_SOLID,   0, 229, 255,   0, 229, 255, false},
    {"blue",      "Royal Blue",        RGB_STYLE_SOLID,  24, 118, 255,  24, 118, 255, false},
    {"indigo",    "Deep Indigo",       RGB_STYLE_SOLID,  92,  76, 255,  92,  76, 255, false},
    {"violet",    "Neon Violet",       RGB_STYLE_SOLID, 168,  64, 255, 168,  64, 255, false},
    {"magenta",   "Hyper Magenta",     RGB_STYLE_SOLID, 255,  28, 200, 255,  28, 200, false},
    {"pink",      "Sakura Rose",       RGB_STYLE_SOLID, 255,  96, 168, 255,  96, 168, false},
    {"crimson",   "Crimson Red",       RGB_STYLE_SOLID, 255,  28,  52, 255,  28,  52, false},
    {"coral",     "Sunset Coral",      RGB_STYLE_SOLID, 255,  88,  48, 255,  88,  48, false},
    {"amber",     "Solar Amber",       RGB_STYLE_SOLID, 255, 164,  12, 255, 164,  12, false},
    {"gold",      "Warm Gold",         RGB_STYLE_SOLID, 255, 210,  64, 255, 210,  64, false},
    {"lime",      "Acid Lime",         RGB_STYLE_SOLID, 178, 255,  24, 178, 255,  24, false},
    {"emerald",   "Emerald Mint",      RGB_STYLE_SOLID,  16, 232, 132,  16, 232, 132, false},
    {"teal",      "Glacier Teal",      RGB_STYLE_SOLID,   0, 214, 178,   0, 214, 178, false},
    {"ice",       "Glacier Ice",       RGB_STYLE_SOLID, 130, 224, 255, 130, 224, 255, false},
    {"white",     "Pure Studio White", RGB_STYLE_SOLID, 245, 248, 255, 245, 248, 255, false},
    {"warmwhite", "Warm Filament",     RGB_STYLE_SOLID, 255, 214, 170, 255, 214, 170, false},
    {"crimson2",  "Blood Ruby",        RGB_STYLE_SOLID, 210,   0,  36, 210,   0,  36, false},
    {"cobalt",    "Arctic Cobalt",     RGB_STYLE_SOLID,   0, 160, 255,   0, 160, 255, false},

    /* 18 Signature Dual-Ring Combos (Left Stick R1G1B1 / Right Stick R2G2B2) */
    {"cyberpunk",     "Cyberpunk Duo",   RGB_STYLE_SOLID, 255,  24, 168,   0, 232, 255, true},
    {"fire_ice",      "Fire & Ice",      RGB_STYLE_SOLID, 255,  80,  20,   0, 188, 255, true},
    {"synthwave",     "Synthwave Neon",  RGB_STYLE_SOLID, 180,  42, 255, 255, 148,  32, true},
    {"toxic",         "Venom Violet",    RGB_STYLE_SOLID, 118, 255,  40, 172,  48, 255, true},
    {"matrix",        "Matrix Dual",     RGB_STYLE_SOLID,   0, 255, 120,   0, 200, 255, true},
    {"aurora",        "Aurora Duo",      RGB_STYLE_SOLID,  24, 235, 180, 124,  76, 255, true},
    {"miami",         "Miami Vice",      RGB_STYLE_SOLID, 255,  72, 176,  36, 240, 226, true},
    {"bloodmoon",     "Blood & Void",    RGB_STYLE_SOLID, 255,  16,  48,  92,  24, 255, true},
    {"joker",         "Joker Neon",      RGB_STYLE_SOLID, 158,  40, 255,  38, 255,  90, true},
    {"lava_gold",     "Molten Gold",     RGB_STYLE_SOLID, 255,  59,  31, 255, 212,  59, true},
    {"ocean_deep",    "Pacific Abyss",   RGB_STYLE_SOLID,   0, 114, 255,   0, 255, 200, true},
    {"cotton_candy",  "Cotton Candy",    RGB_STYLE_SOLID, 255, 120, 206, 110, 214, 255, true},
    {"emerald_cyber", "Emerald Cyber",   RGB_STYLE_SOLID,   0, 255, 150, 216,  40, 255, true},
    {"royal_gold",    "Crimson Gold",    RGB_STYLE_SOLID, 230,  30,  77, 255, 200,  60, true},
    {"ultraviolet",   "Ultraviolet",     RGB_STYLE_SOLID, 123,  44, 255, 255,  46, 196, true},
    {"solar_eclipse", "Solar Eclipse",   RGB_STYLE_SOLID, 255, 140,  26,  66, 135, 255, true},
    {"frost_mint",    "Frost & Mint",    RGB_STYLE_SOLID, 142, 232, 255,  46, 255, 168, true},
    {"triforce",      "Hyrule Duo",      RGB_STYLE_SOLID,  36, 230, 100, 255, 210,  50, true},
};
const int G_RGB_PRESETS_COUNT = (int)(sizeof(G_RGB_PRESETS) / sizeof(G_RGB_PRESETS[0]));

const char *rgb_style_name(RgbStyle st) {
    switch (st) {
        case RGB_STYLE_SOLID:   return "solid";
        case RGB_STYLE_BREATH:  return "breath";
        case RGB_STYLE_PULSE:   return "pulse";
        case RGB_STYLE_CHASE:   return "chase";
        case RGB_STYLE_RAINBOW: return "rainbow";
        case RGB_STYLE_SYNTH:   return "synth";
        case RGB_STYLE_OFF:     return "off";
        default:                return "solid";
    }
}

RgbStyle rgb_parse_style(const char *s) {
    if (!s) return RGB_STYLE_SOLID;
    if (strcasecmp(s, "off") == 0)     return RGB_STYLE_OFF;
    if (strcasecmp(s, "breath") == 0)  return RGB_STYLE_BREATH;
    if (strcasecmp(s, "pulse") == 0)   return RGB_STYLE_PULSE;
    if (strcasecmp(s, "chase") == 0)   return RGB_STYLE_CHASE;
    if (strcasecmp(s, "rainbow") == 0) return RGB_STYLE_RAINBOW;
    if (strcasecmp(s, "synth") == 0)   return RGB_STYLE_SYNTH;
    return RGB_STYLE_SOLID;
}

static uint8_t clamp_u8(double v) {
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return (uint8_t)(v + 0.5);
}

static void parse_hex6(const char *s, uint8_t *r, uint8_t *g, uint8_t *b) {
    char clean[8];
    int n = 0;
    for (int i = 0; s && s[i] && n < 6; i++) {
        if (isxdigit((unsigned char)s[i])) clean[n++] = s[i];
    }
    if (n != 6) return;
    clean[6] = '\0';
    unsigned int val = (unsigned int)strtoul(clean, NULL, 16);
    *r = (uint8_t)((val >> 16) & 0xFF);
    *g = (uint8_t)((val >> 8) & 0xFF);
    *b = (uint8_t)(val & 0xFF);
}

void rgb_default_config(RgbConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->style = RGB_STYLE_SOLID;
    cfg->r1 = 0;   cfg->g1 = 229; cfg->b1 = 255;
    cfg->r2 = 0;   cfg->g2 = 229; cfg->b2 = 255;
    cfg->brightness = 80;
    snprintf(cfg->name, sizeof(cfg->name), "Electric Cyan");
}

static void strip_quotes_trim(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t'))
        s[--len] = '\0';
    char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"' || *p == '\'') p++;
    len = strlen(p);
    if (len > 0 && (p[len - 1] == '"' || p[len - 1] == '\'')) p[--len] = '\0';
    if (p != s) memmove(s, p, len + 1);
}

int rgb_load_config(RgbConfig *cfg) {
    rgb_default_config(cfg);
    FILE *f = fopen(DLIIIV_RGB_CONF, "r");
    if (!f) {
        FILE *lf = fopen(DLIIIV_RGB_LEGACY, "r");
        if (!lf) return -1;
        char buf[128] = {0};
        if (fgets(buf, sizeof(buf), lf)) {
            strip_quotes_trim(buf);
            if (strcasecmp(buf, "off") == 0) {
                cfg->style = RGB_STYLE_OFF;
                snprintf(cfg->name, sizeof(cfg->name), "Lights Off");
            }
        }
        fclose(lf);
        return 0;
    }

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char key[64], val[192];
        snprintf(key, sizeof(key), "%s", line);
        snprintf(val, sizeof(val), "%s", eq + 1);
        strip_quotes_trim(key);
        strip_quotes_trim(val);
        if (strcmp(key, "RGB_STYLE") == 0) {
            cfg->style = rgb_parse_style(val);
        } else if (strcmp(key, "RGB_COLOR") == 0) {
            parse_hex6(val, &cfg->r1, &cfg->g1, &cfg->b1);
        } else if (strcmp(key, "RGB_COLOR2") == 0) {
            parse_hex6(val, &cfg->r2, &cfg->g2, &cfg->b2);
        } else if (strcmp(key, "RGB_BRIGHTNESS") == 0) {
            int b = atoi(val);
            if (b < 5) b = 5;
            if (b > 100) b = 100;
            cfg->brightness = b;
        } else if (strcmp(key, "RGB_NAME") == 0) {
            if (val[0]) snprintf(cfg->name, sizeof(cfg->name), "%s", val);
        }
    }
    fclose(f);
    return 0;
}

static int write_all_fd(int fd, const char *buf, size_t len) {
#ifndef _WIN32
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, buf + off, len - off);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -1;
        }
        off += (size_t)n;
    }
    return 0;
#else
    (void)fd; (void)buf; (void)len;
    return -1;
#endif
}

int rgb_save_config(const RgbConfig *cfg) {
#ifdef _WIN32
    (void)cfg;
    (void)write_all_fd;
    return 0;
#else
    char buf[384];
    int blen = snprintf(buf, sizeof(buf),
                        "RGB_STYLE=\"%s\"\n"
                        "RGB_COLOR=\"%02X%02X%02X\"\n"
                        "RGB_COLOR2=\"%02X%02X%02X\"\n"
                        "RGB_BRIGHTNESS=\"%d\"\n"
                        "RGB_NAME=\"%s\"\n",
                        rgb_style_name(cfg->style),
                        cfg->r1, cfg->g1, cfg->b1,
                        cfg->r2, cfg->g2, cfg->b2,
                        cfg->brightness,
                        cfg->name[0] ? cfg->name : "Custom");
    if (blen <= 0) return -1;
    size_t len = (size_t)blen;
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;

    bool saved = false;
    /* 1. Try atomic temp + rename inside /etc */
    const char *etc_tmp = DLIIIV_RGB_CONF ".tmp";
    int fd = open(etc_tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        if (write_all_fd(fd, buf, len) == 0) {
            fchmod(fd, 0666);
            close(fd);
            if (rename(etc_tmp, DLIIIV_RGB_CONF) == 0) {
                saved = true;
            }
        } else {
            close(fd);
        }
        if (!saved) unlink(etc_tmp);
    }

    /* 2. Direct single write when file is 0666 (e.g. user ark cannot create in /etc) */
    if (!saved) {
        fd = open(DLIIIV_RGB_CONF, O_WRONLY | O_TRUNC);
        if (fd >= 0) {
            if (write_all_fd(fd, buf, len) == 0) saved = true;
            close(fd);
        }
    }

    /* 3. Sudo fallback if root permissions are required */
    if (!saved) {
        const char *tmp_save = "/tmp/dliiiv_rgb_save.tmp";
        int tfd = open(tmp_save, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (tfd >= 0) {
            if (write_all_fd(tfd, buf, len) == 0) {
                close(tfd);
                char scmd[256];
                snprintf(scmd, sizeof(scmd),
                         "sudo sh -c 'cat %s > %s && chmod 666 %s' >/dev/null 2>&1",
                         tmp_save, DLIIIV_RGB_CONF, DLIIIV_RGB_CONF);
                if (system(scmd) == 0) saved = true;
            } else {
                close(tfd);
            }
        }
    }

    /* Legacy one-line hint */
    char lbuf[64];
    int llen = snprintf(lbuf, sizeof(lbuf), "%s:%02X%02X%02X:%d\n",
                        rgb_style_name(cfg->style), cfg->r1, cfg->g1, cfg->b1, cfg->brightness);
    if (llen > 0) {
        int lfd = open(DLIIIV_RGB_LEGACY, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (lfd >= 0) {
            if (write_all_fd(lfd, lbuf, (size_t)llen) < 0) {}
            fchmod(lfd, 0666);
            close(lfd);
        }
    }
    return saved ? 0 : -1;
#endif
}

void rgb_hsv_to_rgb(float h_deg, float s, float v, uint8_t *r, uint8_t *g, uint8_t *b) {
    while (h_deg < 0.0f) h_deg += 360.0f;
    while (h_deg >= 360.0f) h_deg -= 360.0f;
    if (s < 0.0f) s = 0.0f;
    if (s > 1.0f) s = 1.0f;
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;

    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h_deg / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float rf = 0, gf = 0, bf = 0;
    int seg = (int)(h_deg / 60.0f);
    switch (seg) {
        case 0: rf = c; gf = x; bf = 0; break;
        case 1: rf = x; gf = c; bf = 0; break;
        case 2: rf = 0; gf = c; bf = x; break;
        case 3: rf = 0; gf = x; bf = c; break;
        case 4: rf = x; gf = 0; bf = c; break;
        default: rf = c; gf = 0; bf = x; break;
    }
    *r = clamp_u8((rf + m) * 255.0f);
    *g = clamp_u8((gf + m) * 255.0f);
    *b = clamp_u8((bf + m) * 255.0f);
}

void rgb_rgb_to_hsv(uint8_t r, uint8_t g, uint8_t b, float *h_deg, float *s, float *v) {
    float rf = r / 255.0f, gf = g / 255.0f, bf = b / 255.0f;
    float mx = rf > gf ? (rf > bf ? rf : bf) : (gf > bf ? gf : bf);
    float mn = rf < gf ? (rf < bf ? rf : bf) : (gf < bf ? gf : bf);
    float d = mx - mn;
    *v = mx;
    *s = (mx > 0.0001f) ? (d / mx) : 0.0f;
    if (d < 0.0001f) {
        *h_deg = 0.0f;
        return;
    }
    float h = 0.0f;
    if (mx == rf)      h = 60.0f * fmodf((gf - bf) / d, 6.0f);
    else if (mx == gf) h = 60.0f * (((bf - rf) / d) + 2.0f);
    else               h = 60.0f * (((rf - gf) / d) + 4.0f);
    if (h < 0.0f) h += 360.0f;
    *h_deg = h;
}

void rgb_compute_8leds(const RgbConfig *cfg, double t_sec, float audio_energy, uint8_t out_rgb[8][3]) {
    double bright = (cfg->style == RGB_STYLE_OFF) ? 0.0 : (cfg->brightness / 100.0);
    if (bright < 0.0) bright = 0.0;
    if (bright > 1.0) bright = 1.0;

    if (cfg->style == RGB_STYLE_OFF || bright <= 0.01) {
        memset(out_rgb, 0, 24);
        return;
    }

    switch (cfg->style) {
        case RGB_STYLE_SOLID: {
            for (int i = 0; i < 4; i++) {
                out_rgb[i][0] = clamp_u8(cfg->r1 * bright);
                out_rgb[i][1] = clamp_u8(cfg->g1 * bright);
                out_rgb[i][2] = clamp_u8(cfg->b1 * bright);
                out_rgb[4 + i][0] = clamp_u8(cfg->r2 * bright);
                out_rgb[4 + i][1] = clamp_u8(cfg->g2 * bright);
                out_rgb[4 + i][2] = clamp_u8(cfg->b2 * bright);
            }
            break;
        }
        case RGB_STYLE_BREATH: {
            double wave = 0.08 + 0.92 * (0.5 - 0.5 * cos(t_sec * 2.1));
            double f = bright * wave;
            for (int i = 0; i < 4; i++) {
                out_rgb[i][0] = clamp_u8(cfg->r1 * f);
                out_rgb[i][1] = clamp_u8(cfg->g1 * f);
                out_rgb[i][2] = clamp_u8(cfg->b1 * f);
                out_rgb[4 + i][0] = clamp_u8(cfg->r2 * f);
                out_rgb[4 + i][1] = clamp_u8(cfg->g2 * f);
                out_rgb[4 + i][2] = clamp_u8(cfg->b2 * f);
            }
            break;
        }
        case RGB_STYLE_PULSE: {
            double w1 = 0.14 + 0.86 * (0.5 + 0.5 * sin(t_sec * 2.4));
            double w2 = 0.14 + 0.86 * (0.5 - 0.5 * sin(t_sec * 2.4));
            for (int i = 0; i < 4; i++) {
                out_rgb[i][0] = clamp_u8(cfg->r1 * bright * w1);
                out_rgb[i][1] = clamp_u8(cfg->g1 * bright * w1);
                out_rgb[i][2] = clamp_u8(cfg->b1 * bright * w1);
                out_rgb[4 + i][0] = clamp_u8(cfg->r2 * bright * w2);
                out_rgb[4 + i][1] = clamp_u8(cfg->g2 * bright * w2);
                out_rgb[4 + i][2] = clamp_u8(cfg->b2 * bright * w2);
            }
            break;
        }
        case RGB_STYLE_CHASE: {
            double pos = fmod(t_sec * 5.2, 4.0);
            for (int i = 0; i < 4; i++) {
                double d1 = fmod(pos - i + 4.0, 4.0);
                double d2 = fmod(i - pos + 4.0, 4.0);
                double d = d1 < d2 ? d1 : d2;
                double w = 1.0 - d * 0.58;
                if (w < 0.10) w = 0.10;
                out_rgb[i][0] = clamp_u8(cfg->r1 * bright * w);
                out_rgb[i][1] = clamp_u8(cfg->g1 * bright * w);
                out_rgb[i][2] = clamp_u8(cfg->b1 * bright * w);
                out_rgb[4 + i][0] = clamp_u8(cfg->r2 * bright * w);
                out_rgb[4 + i][1] = clamp_u8(cfg->g2 * bright * w);
                out_rgb[4 + i][2] = clamp_u8(cfg->b2 * bright * w);
            }
            break;
        }
        case RGB_STYLE_RAINBOW: {
            for (int i = 0; i < 8; i++) {
                float hue = fmodf((float)(t_sec * 95.0 + i * 45.0), 360.0f);
                rgb_hsv_to_rgb(hue, 1.0f, (float)bright, &out_rgb[i][0], &out_rgb[i][1], &out_rgb[i][2]);
            }
            break;
        }
        case RGB_STYLE_SYNTH: {
            double e = audio_energy;
            if (e < 0.0) e = 0.0;
            if (e > 1.0) e = 1.0;
            double mod = 0.35 + 0.65 * (0.5 + 0.5 * sin(t_sec * 3.1));
            double f = bright * (e > 0.02 ? (0.28 + 0.72 * e) : mod);
            for (int i = 0; i < 4; i++) {
                out_rgb[i][0] = clamp_u8(cfg->r1 * f);
                out_rgb[i][1] = clamp_u8(cfg->g1 * f);
                out_rgb[i][2] = clamp_u8(cfg->b1 * f);
                out_rgb[4 + i][0] = clamp_u8(cfg->r2 * f);
                out_rgb[4 + i][1] = clamp_u8(cfg->g2 * f);
                out_rgb[4 + i][2] = clamp_u8(cfg->b2 * f);
            }
            break;
        }
        default:
            memset(out_rgb, 0, 24);
            break;
    }
}

/* ---------- Hardware SPI (/dev/spidev1.0) + GPIO2 Fallback ---------- */
#ifndef _WIN32

struct spi_ioc_transfer_raw {
    uint64_t tx_buf;
    uint64_t rx_buf;
    uint32_t len;
    uint32_t speed_hz;
    uint16_t delay_usecs;
    uint8_t  bits_per_word;
    uint8_t  cs_change;
    uint8_t  tx_nbits;
    uint8_t  rx_nbits;
    uint16_t pad;
};

#define DL_SPI_IOC_WR_MODE          0x40016b01U
#define DL_SPI_IOC_WR_BITS_PER_WORD 0x40016b03U
#define DL_SPI_IOC_WR_MAX_SPEED_HZ  0x40046b04U
#define DL_SPI_IOC_MESSAGE_1        0x40206b00U

static int g_spi_fd = -1;
static int g_gpio_base = -1;

static int detect_gpio2_base(void) {
    if (g_gpio_base >= 0) return g_gpio_base;
    g_gpio_base = 64;
    DIR *dir = opendir("/sys/class/gpio");
    if (!dir) return g_gpio_base;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strncmp(de->d_name, "gpiochip", 8) != 0) continue;
        char lbl_path[128], lbl[64] = {0};
        snprintf(lbl_path, sizeof(lbl_path), "/sys/class/gpio/%s/label", de->d_name);
        FILE *f = fopen(lbl_path, "r");
        if (f) {
            if (fgets(lbl, sizeof(lbl), f)) {
                char *nl = strpbrk(lbl, "\r\n");
                if (nl) *nl = '\0';
            }
            fclose(f);
        }
        char dev_path[128], real_dev[256] = {0};
        snprintf(dev_path, sizeof(dev_path), "/sys/class/gpio/%s/device", de->d_name);
        ssize_t r = readlink(dev_path, real_dev, sizeof(real_dev) - 1);
        if (r > 0) real_dev[r] = '\0';
        if (strcmp(lbl, "gpio2") == 0 || strstr(real_dev, "ff260000") != NULL) {
            char base_path[128];
            snprintf(base_path, sizeof(base_path), "/sys/class/gpio/%s/base", de->d_name);
            FILE *bf = fopen(base_path, "r");
            if (bf) {
                int bv = 64;
                if (fscanf(bf, "%d", &bv) == 1) g_gpio_base = bv;
                fclose(bf);
            }
            break;
        }
    }
    closedir(dir);
    return g_gpio_base;
}

static void gpio_write_pin(int pin, int val) {
    char dirp[96], valp[96];
    struct stat st;
    snprintf(dirp, sizeof(dirp), "/sys/class/gpio/gpio%d", pin);
    if (stat(dirp, &st) != 0) {
        int efd = open("/sys/class/gpio/export", O_WRONLY);
        if (efd >= 0) {
            char pbuf[16];
            int n = snprintf(pbuf, sizeof(pbuf), "%d", pin);
            if (write(efd, pbuf, (size_t)n) < 0) {}
            close(efd);
        }
    }
    snprintf(valp, sizeof(valp), "/sys/class/gpio/gpio%d/direction", pin);
    int dfd = open(valp, O_WRONLY);
    if (dfd >= 0) {
        if (write(dfd, "out", 3) < 0) {}
        close(dfd);
    }
    snprintf(valp, sizeof(valp), "/sys/class/gpio/gpio%d/value", pin);
    int vfd = open(valp, O_WRONLY);
    if (vfd >= 0) {
        if (write(vfd, val ? "1" : "0", 1) < 0) {}
        close(vfd);
    }
}

int rgb_hw_open(void) {
    if (g_spi_fd >= 0) return g_spi_fd;
    g_spi_fd = open("/dev/spidev1.0", O_RDWR);
    if (g_spi_fd >= 0) {
        uint8_t mode = 0;
        uint8_t bpw = 8;
        uint32_t spd = 8000000;
        ioctl(g_spi_fd, DL_SPI_IOC_WR_MODE, &mode);
        ioctl(g_spi_fd, DL_SPI_IOC_WR_BITS_PER_WORD, &bpw);
        ioctl(g_spi_fd, DL_SPI_IOC_WR_MAX_SPEED_HZ, &spd);
    }
    return g_spi_fd;
}

void rgb_hw_close(void) {
    if (g_spi_fd >= 0) {
        close(g_spi_fd);
        g_spi_fd = -1;
    }
}

int rgb_hw_send_8leds(const uint8_t rgb[8][3]) {
    if (g_spi_fd < 0) rgb_hw_open();
    if (g_spi_fd >= 0) {
        uint8_t tx[8 * 24 + 1];
        int idx = 0;
        for (int i = 0; i < 8; i++) {
            /* WS2812B channel order: G, R, B */
            uint8_t ch[3] = {rgb[i][1], rgb[i][0], rgb[i][2]};
            for (int c = 0; c < 3; c++) {
                uint8_t byte = ch[c];
                for (int bit = 7; bit >= 0; bit--) {
                    tx[idx++] = ((byte >> bit) & 1) ? 0xFC : 0xC0;
                }
            }
        }
        tx[idx] = 0x00;

        struct spi_ioc_transfer_raw tr;
        memset(&tr, 0, sizeof(tr));
        tr.tx_buf = (uint64_t)(uintptr_t)tx;
        tr.len = 8 * 24;
        tr.speed_hz = 8000000;
        tr.delay_usecs = 50;
        tr.bits_per_word = 8;
        if (ioctl(g_spi_fd, DL_SPI_IOC_MESSAGE_1, &tr) >= 0) return 0;
    }

    /* Fallback: GPIO2 pins (Blue=+0, Green=+1, Red=+2) */
    int base = detect_gpio2_base();
    uint16_t sr = 0, sg = 0, sb = 0;
    for (int i = 0; i < 8; i++) { sr += rgb[i][0]; sg += rgb[i][1]; sb += rgb[i][2]; }
    gpio_write_pin(base + 2, sr >= 320 ? 1 : 0);
    gpio_write_pin(base + 1, sg >= 320 ? 1 : 0);
    gpio_write_pin(base + 0, sb >= 320 ? 1 : 0);
    return 0;
}

int rgb_hw_preview_leds(const uint8_t rgb[8][3]) {
    int fd = open(DLIIIV_RGB_LIVE_LOCK, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        char ts[32];
        int n = snprintf(ts, sizeof(ts), "%ld\n", (long)time(NULL));
        if (n > 0) write_all_fd(fd, ts, (size_t)n);
        fchmod(fd, 0666);
        close(fd);
    }
    return rgb_hw_send_8leds(rgb);
}

void rgb_hw_release_preview(void) {
    unlink(DLIIIV_RGB_LIVE_LOCK);
}

void rgb_publish_audio_energy(float energy) {
    if (energy < 0.0f) energy = 0.0f;
    if (energy > 1.0f) energy = 1.0f;
    int fd = open(DLIIIV_RGB_ENERGY, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "%.3f\n", energy);
        if (n > 0) write_all_fd(fd, buf, (size_t)n);
        fchmod(fd, 0666);
        close(fd);
    }
}

void rgb_hw_apply_now(const RgbConfig *cfg) {
    uint8_t leds[8][3];
    rgb_compute_8leds(cfg, 0.0, 0.0f, leds);
    rgb_hw_send_8leds(leds);
    usleep(1200);
    rgb_hw_send_8leds(leds);
}

static pid_t read_live_pid_file(const char *path, bool *out_alive) {
    *out_alive = false;
    FILE *pf = fopen(path, "r");
    pid_t pid = 0;
    if (!pf) return 0;
    if (fscanf(pf, "%d", &pid) != 1) pid = 0;
    fclose(pf);
    if (pid > 1) {
        int kr = kill(pid, 0);
        if (kr == 0 || errno == EPERM) {
            *out_alive = true;
            return pid;
        }
    }
    return 0;
}

bool rgb_hotkey_service_running(void) {
    bool alive = false;
    read_live_pid_file(DLIIIV_RGB_HOTKEY_PID, &alive);
    return alive;
}

bool rgb_config_changed_since(long *io_mtime, long *io_nsec, long *io_size) {
    struct stat st;
    if (stat(DLIIIV_RGB_CONF, &st) != 0) return false;
    long mt = (long)st.st_mtime;
    long ns = (long)st.st_mtim.tv_nsec;
    long sz = (long)st.st_size;
    if (mt != *io_mtime || ns != *io_nsec || sz != *io_size) {
        *io_mtime = mt;
        *io_nsec = ns;
        *io_size = sz;
        return true;
    }
    return false;
}

void rgb_notify_daemon_reload(const RgbConfig *cfg) {
    rgb_hw_release_preview();
    if (cfg && (cfg->style == RGB_STYLE_SOLID || cfg->style == RGB_STYLE_OFF)) {
        rgb_hw_apply_now(cfg);
    }

    bool alive = false;
    pid_t pid = read_live_pid_file(DLIIIV_RGB_PID, &alive);
    if (!alive) pid = read_live_pid_file(DLIIIV_RGB_PID_FALLBACK, &alive);

    if (alive && pid > 1) {
        if (kill(pid, SIGHUP) != 0 && errno == EPERM) {
            /* Non-blocking SIGHUP via double-forked sudo fallback; daemon also polls config mtime every 100ms */
            pid_t sc = fork();
            if (sc == 0) {
                if (fork() == 0) {
                    int dn = open("/dev/null", O_RDWR);
                    if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); close(dn); }
                    char pbuf[16];
                    snprintf(pbuf, sizeof(pbuf), "%d", (int)pid);
                    execlp("sudo", "sudo", "-n", "kill", "-HUP", pbuf, (char *)NULL);
                    _exit(127);
                }
                _exit(0);
            } else if (sc > 0) {
                waitpid(sc, NULL, 0);
            }
        }
        return;
    }

    /* Always keep ONE persistent daemon alive via double-fork so no zombie is left */
    pid_t child = fork();
    if (child == 0) {
        if (fork() == 0) {
            setsid();
            int dn = open("/dev/null", O_RDWR);
            if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); close(dn); }
            execl("/opt/dliiiv/dliiiv-rgb", "dliiiv-rgb", "--daemon", (char *)NULL);
            _exit(127);
        }
        _exit(0);
    } else if (child > 0) {
        waitpid(child, NULL, 0);
    }
}

void rgb_cycle_next(void) {
    RgbConfig cfg;
    rgb_load_config(&cfg);
    int cur = -1;
    for (int i = 0; i < G_RGB_PRESETS_COUNT; i++) {
        if (G_RGB_PRESETS[i].r1 == cfg.r1 && G_RGB_PRESETS[i].g1 == cfg.g1 && G_RGB_PRESETS[i].b1 == cfg.b1 &&
            G_RGB_PRESETS[i].r2 == cfg.r2 && G_RGB_PRESETS[i].g2 == cfg.g2 && G_RGB_PRESETS[i].b2 == cfg.b2) {
            cur = i;
            break;
        }
    }
    if (cfg.style == RGB_STYLE_OFF) cur = -1;
    int next = (cur + 1);
    if (next >= G_RGB_PRESETS_COUNT) {
        cfg.style = RGB_STYLE_OFF;
        snprintf(cfg.name, sizeof(cfg.name), "Lights Off");
    } else {
        const RgbPreset *p = &G_RGB_PRESETS[next];
        cfg.style = p->style;
        cfg.r1 = p->r1; cfg.g1 = p->g1; cfg.b1 = p->b1;
        cfg.r2 = p->r2; cfg.g2 = p->g2; cfg.b2 = p->b2;
        if (cfg.brightness < 15) cfg.brightness = 80;
        snprintf(cfg.name, sizeof(cfg.name), "%s", p->label);
    }
    rgb_save_config(&cfg);
    rgb_notify_daemon_reload(&cfg);
}

void rgb_toggle_power(void) {
    RgbConfig cfg;
    rgb_load_config(&cfg);
    if (cfg.style == RGB_STYLE_OFF) {
        cfg.style = RGB_STYLE_SOLID;
        if (cfg.r1 == 0 && cfg.g1 == 0 && cfg.b1 == 0) {
            cfg.r1 = 0; cfg.g1 = 229; cfg.b1 = 255;
            cfg.r2 = 0; cfg.g2 = 229; cfg.b2 = 255;
        }
        if (cfg.brightness < 15) cfg.brightness = 80;
        snprintf(cfg.name, sizeof(cfg.name), "Active Glow");
    } else {
        cfg.style = RGB_STYLE_OFF;
        snprintf(cfg.name, sizeof(cfg.name), "Lights Off");
    }
    rgb_save_config(&cfg);
    rgb_notify_daemon_reload(&cfg);
}

#else
/* Windows host test stubs */
int rgb_hw_open(void) { return 0; }
void rgb_hw_close(void) {}
int rgb_hw_send_8leds(const uint8_t rgb[8][3]) { (void)rgb; return 0; }
int rgb_hw_preview_leds(const uint8_t rgb[8][3]) { (void)rgb; return 0; }
void rgb_hw_release_preview(void) {}
void rgb_publish_audio_energy(float energy) { (void)energy; }
void rgb_hw_apply_now(const RgbConfig *cfg) { (void)cfg; }
void rgb_notify_daemon_reload(const RgbConfig *cfg) { (void)cfg; }
bool rgb_hotkey_service_running(void) { return false; }
bool rgb_config_changed_since(long *io_mtime, long *io_nsec, long *io_size) {
    (void)io_mtime; (void)io_nsec; (void)io_size;
    return false;
}
void rgb_cycle_next(void) {}
void rgb_toggle_power(void) {}
#endif
