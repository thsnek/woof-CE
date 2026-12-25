/*
 * velqi-bootsplash: Lightweight early-boot Linux framebuffer splash for Velqi OS.
 * Renders the minimalist Velqi folded geometric V-mark and subtle progress indicator
 * directly onto /dev/fb0 on neutral charcoal. Zero X11/Qt/GPU dependencies.
 */
#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

typedef struct {
    uint8_t *mem;
    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    int fd;
    size_t screensize;
} fb_ctx_t;

static inline void put_pixel_blend(fb_ctx_t *fb, int x, int y, uint8_t r, uint8_t g, uint8_t b, float alpha) {
    if (x < 0 || y < 0 || x >= (int)fb->vinfo.xres || y >= (int)fb->vinfo.yres)
        return;
    if (alpha <= 0.0f) return;
    if (alpha > 1.0f) alpha = 1.0f;

    long loc = (long)(x + fb->vinfo.xoffset) * (fb->vinfo.bits_per_pixel / 8)
             + (long)(y + fb->vinfo.yoffset) * fb->finfo.line_length;

    if (fb->vinfo.bits_per_pixel == 32) {
        uint8_t *p = fb->mem + loc;
        uint8_t ob = p[0], og = p[1], or_ = p[2];
        p[0] = (uint8_t)(b * alpha + ob * (1.0f - alpha));
        p[1] = (uint8_t)(g * alpha + og * (1.0f - alpha));
        p[2] = (uint8_t)(r * alpha + or_ * (1.0f - alpha));
        p[3] = 255;
    } else if (fb->vinfo.bits_per_pixel == 24) {
        uint8_t *p = fb->mem + loc;
        p[0] = (uint8_t)(b * alpha + p[0] * (1.0f - alpha));
        p[1] = (uint8_t)(g * alpha + p[1] * (1.0f - alpha));
        p[2] = (uint8_t)(r * alpha + p[2] * (1.0f - alpha));
    } else if (fb->vinfo.bits_per_pixel == 16) {
        uint16_t *p = (uint16_t *)(fb->mem + loc);
        uint16_t c = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
        *p = c;
    }
}

static int point_in_quad(float px, float py, const float qx[4], const float qy[4]) {
    int pos = 0, neg = 0;
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        float cross = (qx[j] - qx[i]) * (py - qy[i]) - (qy[j] - qy[i]) * (px - qx[i]);
        if (cross > 0.0f) pos++;
        else if (cross < 0.0f) neg++;
    }
    return (pos == 0 || neg == 0);
}

static void fill_quad_aa(fb_ctx_t *fb, const float qx[4], const float qy[4],
                         uint8_t r, uint8_t g, uint8_t b) {
    float minx = qx[0], maxx = qx[0], miny = qy[0], maxy = qy[0];
    for (int i = 1; i < 4; ++i) {
        if (qx[i] < minx) minx = qx[i];
        if (qx[i] > maxx) maxx = qx[i];
        if (qy[i] < miny) miny = qy[i];
        if (qy[i] > maxy) maxy = qy[i];
    }
    for (int y = (int)floorf(miny) - 1; y <= (int)ceilf(maxy) + 1; ++y) {
        for (int x = (int)floorf(minx) - 1; x <= (int)ceilf(maxx) + 1; ++x) {
            int hits = 0;
            for (int sy = 0; sy < 3; ++sy) {
                for (int sx = 0; sx < 3; ++sx) {
                    float px = (float)x + (sx + 0.5f) / 3.0f;
                    float py = (float)y + (sy + 0.5f) / 3.0f;
                    if (point_in_quad(px, py, qx, qy)) hits++;
                }
            }
            if (hits > 0) {
                put_pixel_blend(fb, x, y, r, g, b, (float)hits / 9.0f);
            }
        }
    }
}

static void draw_rounded_bar(fb_ctx_t *fb, int x, int y, int w, int h,
                             uint8_t r, uint8_t g, uint8_t b) {
    int rad = h / 2;
    for (int py = y; py < y + h; ++py) {
        for (int px = x; px < x + w; ++px) {
            float a = 1.0f;
            if (px < x + rad) {
                float dx = (float)(x + rad - px);
                float dy = (float)(py - (y + rad));
                float d = sqrtf(dx * dx + dy * dy);
                if (d > rad + 0.5f) continue;
                if (d > rad - 0.5f) a = rad + 0.5f - d;
            } else if (px >= x + w - rad) {
                float dx = (float)(px - (x + w - rad - 1));
                float dy = (float)(py - (y + rad));
                float d = sqrtf(dx * dx + dy * dy);
                if (d > rad + 0.5f) continue;
                if (d > rad - 0.5f) a = rad + 0.5f - d;
            }
            put_pixel_blend(fb, px, py, r, g, b, a);
        }
    }
}

int main(int argc, char **argv) {
    int progress = 50;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--progress") == 0 && i + 1 < argc) {
            progress = atoi(argv[++i]);
        }
    }
    if (progress < 0) progress = 0;
    if (progress > 100) progress = 100;

    fb_ctx_t fb;
    memset(&fb, 0, sizeof(fb));
    fb.fd = open("/dev/fb0", O_RDWR);
    if (fb.fd < 0) return 0;
    if (ioctl(fb.fd, FBIOGET_FSCREENINFO, &fb.finfo) < 0 ||
        ioctl(fb.fd, FBIOGET_VSCREENINFO, &fb.vinfo) < 0) {
        close(fb.fd);
        return 0;
    }

    fb.screensize = (size_t)fb.finfo.line_length * fb.vinfo.yres;
    fb.mem = mmap(NULL, fb.screensize, PROT_READ | PROT_WRITE, MAP_SHARED, fb.fd, 0);
    if (fb.mem == MAP_FAILED) {
        close(fb.fd);
        return 0;
    }

    int W = (int)fb.vinfo.xres;
    int H = (int)fb.vinfo.yres;

    /* Fast scanline fill of neutral charcoal canvas (#141518) */
    if (fb.vinfo.bits_per_pixel == 32) {
        const uint32_t bg32 = (255u << 24) | (20u << 16) | (21u << 8) | 24u;
        for (int y = 0; y < H; ++y) {
            uint32_t *row = (uint32_t *)(fb.mem + (long)(y + fb.vinfo.yoffset) * fb.finfo.line_length) + fb.vinfo.xoffset;
            for (int x = 0; x < W; ++x) row[x] = bg32;
        }
    } else if (fb.vinfo.bits_per_pixel == 16) {
        const uint16_t bg16 = ((20 >> 3) << 11) | ((21 >> 2) << 5) | (24 >> 3);
        for (int y = 0; y < H; ++y) {
            uint16_t *row = (uint16_t *)(fb.mem + (long)(y + fb.vinfo.yoffset) * fb.finfo.line_length) + fb.vinfo.xoffset;
            for (int x = 0; x < W; ++x) row[x] = bg16;
        }
    } else {
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                put_pixel_blend(&fb, x, y, 20, 21, 24, 1.0f);
            }
        }
    }

    float cx = (float)W * 0.5f;
    float cy = (float)H * 0.44f;
    float s = (H < 600) ? 0.82f : 1.05f;

    /* Velqi minimalist faceted geometric V-mark:
     * Left primary blade (soft off-white #EAECEF) + Right folded accent blade (sage #7BA88C) */
    const float lx[4] = { cx - 34.0f*s, cx - 18.0f*s, cx + 4.0f*s,  cx - 8.0f*s };
    const float ly[4] = { cy - 28.0f*s, cy - 28.0f*s, cy + 28.0f*s, cy + 28.0f*s };
    const float rx[4] = { cx + 18.0f*s, cx + 34.0f*s, cx + 12.0f*s, cx - 1.0f*s };
    const float ry[4] = { cy - 28.0f*s, cy - 28.0f*s, cy + 16.0f*s, cy + 16.0f*s };

    fill_quad_aa(&fb, rx, ry, 123, 168, 140);
    fill_quad_aa(&fb, lx, ly, 234, 236, 239);

    /* Minimalist progress track & fill */
    int bar_w = (int)(180.0f * s);
    int bar_h = 4;
    int bar_x = (W - bar_w) / 2;
    int bar_y = (int)(cy + 62.0f * s);

    draw_rounded_bar(&fb, bar_x, bar_y, bar_w, bar_h, 42, 44, 50);
    int fill_w = (bar_w * progress) / 100;
    if (fill_w > bar_h) {
        draw_rounded_bar(&fb, bar_x, bar_y, fill_w, bar_h, 123, 168, 140);
    }

    munmap(fb.mem, fb.screensize);
    close(fb.fd);
    return 0;
}
