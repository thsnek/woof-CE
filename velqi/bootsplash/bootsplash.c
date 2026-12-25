/*
 * velqi-bootsplash: Lightweight early-boot Linux framebuffer splash for Velqi OS 0.2.1.
 * Renders the minimalist Velqi folded geometric V-mark, real boot stage status text,
 * optional error banner, and subtle progress bar directly onto /dev/fb0.
 * Zero X11/Qt/GPU dependencies. Honors Esc/verbose boot mode via /run/velqi-verbose-boot.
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

/* Compact 5x7 uppercase/lowercase/digit/punctuation bitmap glyphs */
typedef struct { char ch; uint8_t rows[7]; } glyph_t;
static const glyph_t FONT[] = {
    {' ',{0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
    {'.',{0x00,0x00,0x00,0x00,0x00,0x06,0x06}},
    {',',{0x00,0x00,0x00,0x00,0x06,0x04,0x08}},
    {'-',{0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
    {':',{0x00,0x06,0x06,0x00,0x06,0x06,0x00}},
    {'/',{0x01,0x02,0x04,0x08,0x10,0x00,0x00}},
    {'!',{0x04,0x04,0x04,0x04,0x04,0x00,0x04}},
    {'(',{0x02,0x04,0x08,0x08,0x08,0x04,0x02}},
    {')',{0x08,0x04,0x02,0x02,0x02,0x04,0x08}},
    {'0',{0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}},
    {'1',{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
    {'2',{0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}},
    {'3',{0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}},
    {'4',{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}},
    {'5',{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
    {'6',{0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}},
    {'7',{0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
    {'8',{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}},
    {'9',{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
    {'A',{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'B',{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
    {'C',{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
    {'D',{0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}},
    {'E',{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
    {'F',{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
    {'G',{0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}},
    {'H',{0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'I',{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}},
    {'J',{0x07,0x02,0x02,0x02,0x02,0x12,0x0C}},
    {'K',{0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
    {'L',{0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
    {'M',{0x11,0x1B,0x15,0x15,0x11,0x11,0x11}},
    {'N',{0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'O',{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'P',{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'Q',{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}},
    {'R',{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
    {'S',{0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}},
    {'T',{0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'U',{0x11,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'V',{0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
    {'W',{0x11,0x11,0x11,0x15,0x15,0x1B,0x11}},
    {'X',{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
    {'Y',{0x11,0x11,0x0A,0x04,0x04,0x04,0x04}},
    {'Z',{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
};

static const uint8_t *find_glyph(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (size_t i = 0; i < sizeof(FONT) / sizeof(FONT[0]); ++i) {
        if (FONT[i].ch == c) return FONT[i].rows;
    }
    return FONT[0].rows;
}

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

static void draw_text_centered(fb_ctx_t *fb, int cx, int y, const char *text, int scale,
                               uint8_t r, uint8_t g, uint8_t b) {
    if (!text || !text[0]) return;
    int len = (int)strlen(text);
    int char_w = 6 * scale;
    int total_w = len * char_w - scale;
    int x0 = cx - total_w / 2;
    for (int i = 0; i < len; ++i) {
        const uint8_t *rows = find_glyph(text[i]);
        for (int ry = 0; ry < 7; ++ry) {
            for (int rx = 0; rx < 5; ++rx) {
                if (rows[ry] & (1 << (4 - rx))) {
                    for (int sy = 0; sy < scale; ++sy)
                        for (int sx = 0; sx < scale; ++sx)
                            put_pixel_blend(fb, x0 + i * char_w + rx * scale + sx, y + ry * scale + sy, r, g, b, 1.0f);
                }
            }
        }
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

static int verbose_requested(void) {
    if (access("/run/velqi-verbose-boot", F_OK) == 0) return 1;
    FILE *f = fopen("/proc/cmdline", "r");
    if (f) {
        char buf[512] = {0};
        if (fgets(buf, sizeof(buf) - 1, f)) {
            if (strstr(buf, "loglevel=7") || strstr(buf, "velqi.verbose")) {
                fclose(f);
                return 1;
            }
        }
        fclose(f);
    }
    return 0;
}

int main(int argc, char **argv) {
    int progress = 50;
    const char *status = NULL;
    const char *err_msg = NULL;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--progress") == 0 && i + 1 < argc) {
            progress = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--status") == 0 && i + 1 < argc) {
            status = argv[++i];
        } else if (strcmp(argv[i], "--error") == 0 && i + 1 < argc) {
            err_msg = argv[++i];
        }
    }
    if (!err_msg && verbose_requested()) return 0;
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
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                put_pixel_blend(&fb, x, y, 20, 21, 24, 1.0f);
    }

    float cx = (float)W * 0.5f;
    float cy = (float)H * 0.40f;
    float s = (H < 600) ? 0.85f : 1.08f;

    /* Velqi minimalist faceted geometric V-mark */
    const float lx[4] = { cx - 34.0f*s, cx - 18.0f*s, cx + 4.0f*s,  cx - 8.0f*s };
    const float ly[4] = { cy - 28.0f*s, cy - 28.0f*s, cy + 28.0f*s, cy + 28.0f*s };
    const float rx[4] = { cx + 18.0f*s, cx + 34.0f*s, cx + 12.0f*s, cx - 1.0f*s };
    const float ry[4] = { cy - 28.0f*s, cy - 28.0f*s, cy + 16.0f*s, cy + 16.0f*s };

    fill_quad_aa(&fb, rx, ry, 123, 168, 140);
    fill_quad_aa(&fb, lx, ly, 234, 236, 239);

    draw_text_centered(&fb, (int)cx, (int)(cy + 46.0f * s), "VELQI OS 0.2.1", 2, 234, 236, 239);

    int bar_w = (int)(210.0f * s);
    int bar_h = 4;
    int bar_x = (W - bar_w) / 2;
    int bar_y = (int)(cy + 78.0f * s);

    draw_rounded_bar(&fb, bar_x, bar_y, bar_w, bar_h, 42, 44, 50);
    int fill_w = (bar_w * progress) / 100;
    if (fill_w > bar_h) {
        if (err_msg)
            draw_rounded_bar(&fb, bar_x, bar_y, bar_w, bar_h, 214, 92, 92);
        else
            draw_rounded_bar(&fb, bar_x, bar_y, fill_w, bar_h, 123, 168, 140);
    }

    if (err_msg) {
        draw_text_centered(&fb, (int)cx, bar_y + 22, err_msg, 2, 236, 120, 120);
        draw_text_centered(&fb, (int)cx, bar_y + 46, "BOOT LOGS SAVED IN /TMP/VELQI-BOOT.LOG", 1, 160, 165, 175);
    } else if (status) {
        draw_text_centered(&fb, (int)cx, bar_y + 22, status, 1, 168, 174, 184);
    }

    draw_text_centered(&fb, (int)cx, H - 36, "PRESS ESC FOR BOOT LOGS", 1, 108, 112, 122);

    munmap(fb.mem, fb.screensize);
    close(fb.fd);
    return 0;
}
