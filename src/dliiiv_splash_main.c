#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <signal.h>
#include <math.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <linux/fb.h>
#endif

static volatile sig_atomic_t g_stop = 0;

static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
}

#ifndef _WIN32
#define LOGO_W 1024
#define LOGO_H 768

static double mono_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static inline void put_fb_pixel(uint8_t *fb, const struct fb_var_screeninfo *vi,
                                const struct fb_fix_screeninfo *fi,
                                int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || y < 0 || (uint32_t)x >= vi->xres || (uint32_t)y >= vi->yres) return;
    uint32_t bpp = vi->bits_per_pixel;
    uint8_t *row = fb + (size_t)y * fi->line_length;
    if (bpp == 32) {
        uint32_t pix = ((uint32_t)r << vi->red.offset) |
                       ((uint32_t)g << vi->green.offset) |
                       ((uint32_t)b << vi->blue.offset) |
                       (0xFFu << 24);
        *(uint32_t *)(row + (size_t)x * 4) = pix;
    } else if (bpp == 24) {
        uint8_t *p = row + (size_t)x * 3;
        p[0] = b; p[1] = g; p[2] = r;
    } else if (bpp == 16) {
        uint16_t pix = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        *(uint16_t *)(row + (size_t)x * 2) = pix;
    }
}

static uint8_t *load_bmp_rgb24(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t hdr[54];
    if (fread(hdr, 1, 54, f) != 54 || hdr[0] != 'B' || hdr[1] != 'M') {
        fclose(f);
        return NULL;
    }
    uint32_t off = (uint32_t)hdr[10] | ((uint32_t)hdr[11] << 8) |
                   ((uint32_t)hdr[12] << 16) | ((uint32_t)hdr[13] << 24);
    int32_t w = (int32_t)((uint32_t)hdr[18] | ((uint32_t)hdr[19] << 8) |
                          ((uint32_t)hdr[20] << 16) | ((uint32_t)hdr[21] << 24));
    int32_t h = (int32_t)((uint32_t)hdr[22] | ((uint32_t)hdr[23] << 8) |
                          ((uint32_t)hdr[24] << 16) | ((uint32_t)hdr[25] << 24));
    uint16_t bpp = (uint16_t)hdr[28] | ((uint16_t)hdr[29] << 8);
    if (w != LOGO_W || h != LOGO_H || bpp != 24) {
        fclose(f);
        return NULL;
    }
    uint8_t *img = (uint8_t *)malloc((size_t)LOGO_W * LOGO_H * 3);
    if (!img) { fclose(f); return NULL; }
    fseek(f, (long)off, SEEK_SET);
    size_t stride = (size_t)LOGO_W * 3;
    for (int y = LOGO_H - 1; y >= 0; y--) {
        if (fread(img + (size_t)y * stride, 1, stride, f) != stride) {
            free(img);
            fclose(f);
            return NULL;
        }
    }
    fclose(f);
    return img;
}
#endif

int main(void) {
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

#ifdef _WIN32
    return 0;
#else
    int fb_fd = open("/dev/fb0", O_RDWR);
    if (fb_fd < 0) return 0;

    struct fb_var_screeninfo vi;
    struct fb_fix_screeninfo fi;
    if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &vi) < 0 ||
        ioctl(fb_fd, FBIOGET_FSCREENINFO, &fi) < 0) {
        close(fb_fd);
        return 0;
    }

    size_t fb_sz = fi.smem_len;
    if (fb_sz == 0) fb_sz = (size_t)fi.line_length * vi.yres;
    uint8_t *fb = (uint8_t *)mmap(NULL, fb_sz, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb == MAP_FAILED) {
        close(fb_fd);
        return 0;
    }

    /* Blit clean obsidian glass boot logo once (~2.35 MB) */
    uint8_t *bmp = load_bmp_rgb24("/opt/dliiiv/assets/boot_logo.bmp");
    if (bmp) {
        int mw = (vi.xres < LOGO_W) ? (int)vi.xres : LOGO_W;
        int mh = (vi.yres < LOGO_H) ? (int)vi.yres : LOGO_H;
        for (int y = 0; y < mh; y++) {
            const uint8_t *src = bmp + (size_t)y * LOGO_W * 3;
            for (int x = 0; x < mw; x++) {
                put_fb_pixel(fb, &vi, &fi, x, y, src[x * 3 + 2], src[x * 3 + 1], src[x * 3 + 0]);
            }
        }
        free(bmp); /* Free immediately to stay well under 2 MB RSS */
    }

    /* 60 FPS dirty-rect animated shimmer bar matching boot_logo.bmp track (x=295..729, y=531..539) */
    const int bx0 = 295, bw = 434;
    const int by0 = 531, bh = 8;
    double t0 = mono_sec();

    while (!g_stop && access("/run/dliiiv_os_starting", F_OK) != 0) {
        double t = mono_sec() - t0;
        if (t > 22.0) break; /* Failsafe watchdog */

        float phase = (float)fmod(t * 0.85, 1.35) - 0.18f; /* sweeps across track smoothly */
        float beam_w = 0.34f;
        float glow_dot = 0.5f + 0.5f * sinf((float)(t * 5.2));

        for (int y = 0; y < bh; y++) {
            float vy = (float)y / (float)(bh - 1);
            float v_sh = 1.0f - fabsf(vy - 0.5f) * 1.1f;
            for (int x = 0; x < bw; x++) {
                float nx = (float)x / (float)bw;
                /* Soft rounded ends at left/right 4px */
                if ((x < 3 && (y == 0 || y == bh - 1)) || (x >= bw - 3 && (y == 0 || y == bh - 1))) {
                    continue;
                }
                float d = fabsf(nx - phase) / beam_w;
                float r = 16.0f, g = 22.0f, b = 36.0f;
                if (d < 1.0f) {
                    float w = 0.5f + 0.5f * cosf(d * 3.14159265f);
                    w = w * w * v_sh;
                    float grad = nx;
                    float tr = 0.0f + 168.0f * grad;
                    float tg = 229.0f - 155.0f * grad;
                    float tb = 255.0f;
                    /* Subtle bright white specular core near beam center */
                    float core = (d < 0.25f) ? (1.0f - d / 0.25f) * 0.45f : 0.0f;
                    tr += (255.0f - tr) * core;
                    tg += (255.0f - tg) * core;
                    r += (tr - r) * w;
                    g += (tg - g) * w;
                    b += (tb - b) * w;
                }
                put_fb_pixel(fb, &vi, &fi, bx0 + x, by0 + y, (uint8_t)r, (uint8_t)g, (uint8_t)b);
            }
        }

        /* 3 subtle pulsing status dots centered below caption (y=598) */
        for (int k = 0; k < 3; k++) {
            int cx = 494 + k * 18;
            int cy = 598;
            float d_wave = 0.35f + 0.65f * (0.5f + 0.5f * sinf((float)(t * 5.0 - k * 1.1)));
            float boost = (0.4f + 0.6f * glow_dot) * d_wave;
            uint8_t dr = (uint8_t)(k == 2 ? 168 * boost : 0);
            uint8_t dg = (uint8_t)((k == 0 ? 229 : (k == 1 ? 160 : 80)) * boost);
            uint8_t db = (uint8_t)(255 * boost);
            for (int dy = -2; dy <= 2; dy++) {
                for (int dx = -2; dx <= 2; dx++) {
                    if (dx * dx + dy * dy <= 5) {
                        put_fb_pixel(fb, &vi, &fi, cx + dx, cy + dy, dr, dg, db);
                    }
                }
            }
        }

        usleep(16666);
    }

    /* Do NOT clear /dev/fb0 on exit so zero black screen appears during KMSDRM handoff */
    munmap(fb, fb_sz);
    close(fb_fd);
    return 0;
#endif
}
