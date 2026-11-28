/*
 * drivers/fbcon.c — GOP 帧缓冲文字控制台
 *
 * 把 boot_info 里的帧缓冲变成 8x16 字符终端：
 *   - 字模来自 drivers/font8x16.h
 *   - 光标、换行、回车、退格、滚动
 *
 * 重要：
 *   1. 帧缓冲必须用 volatile 指针，否则编译器可能优化掉写入
 *   2. 每行步长用 fb_pitch / 4，不能用宽度（帧缓冲行尾可能有填充）
 */
#include "fbcon.h"
#include "font8x16.h"

#define FONT_W 8
#define FONT_H 16

static volatile uint32_t *fb;
static uint32_t stride;          /* 每行像素数 = fb_pitch / 4 */
static uint32_t width;           /* 屏幕像素宽 */
static uint32_t height;          /* 屏幕像素高 */
static uint32_t cols;            /* 文本列数 = width / FONT_W */
static uint32_t rows;            /* 文本行数 = height / FONT_H */
static uint32_t cx;              /* 光标列（字符单位） */
static uint32_t cy;              /* 光标行（字符单位） */
static uint32_t fg;
static uint32_t bg;
static int ready;
static int g_bgrx;

/*
 * 把 0xRRGGBB 转成帧缓冲里的 32 位值。
 * BGRX：内存字节 B,G,R,X → 值 0x00RRGGBB
 * RGBX：内存字节 R,G,B,X → 值 0x00BBGGRR
 * 黑白两色两种格式结果相同，但保留这个函数方便以后加颜色。
 */
static uint32_t fmt_pixel(uint32_t rgb)
{
    uint32_t r = (rgb >> 16) & 0xFF;
    uint32_t g = (rgb >> 8) & 0xFF;
    uint32_t b = rgb & 0xFF;

    if (g_bgrx) {
        return (r << 16) | (g << 8) | b;
    }
    return (b << 16) | (g << 8) | r;
}

/* 画一个字符到像素坐标 (px, py) */
static void draw_char(char c, uint32_t px, uint32_t py)
{
    unsigned char uc = (unsigned char)c;

    if (uc < 32 || uc > 126) {
        uc = '?';
    }

    const uint8_t *glyph = font8x16[uc - 32];

    for (uint32_t row = 0; row < FONT_H; row++) {
        if (py + row >= height) {
            break;
        }

        volatile uint32_t *line = fb + (py + row) * stride + px;
        uint8_t bits = glyph[row];

        for (uint32_t col = 0; col < FONT_W; col++) {
            if (px + col >= width) {
                break;
            }
            line[col] = (bits & (0x80 >> col)) ? fg : bg;
        }
    }
}

/* 屏幕满了：整体上移 FONT_H 行，清空最后一行 */
static void scroll(void)
{
    for (uint32_t y = 0; y < height - FONT_H; y++) {
        volatile uint32_t *dst = fb + y * stride;
        volatile uint32_t *src = fb + (y + FONT_H) * stride;

        for (uint32_t x = 0; x < stride; x++) {
            dst[x] = src[x];
        }
    }

    for (uint32_t y = height - FONT_H; y < height; y++) {
        volatile uint32_t *line = fb + y * stride;

        for (uint32_t x = 0; x < stride; x++) {
            line[x] = bg;
        }
    }

    cy = rows - 1;
}

void fbcon_clear(void)
{
    if (!ready) {
        return;
    }

    for (uint32_t y = 0; y < height; y++) {
        volatile uint32_t *line = fb + y * stride;

        for (uint32_t x = 0; x < stride; x++) {
            line[x] = bg;
        }
    }

    cx = 0;
    cy = 0;
}

void fbcon_init(const struct boot_info *bi)
{
    if (bi == 0 || bi->fb_addr == 0) {
        return;
    }
    if (bi->fb_width == 0 || bi->fb_height == 0) {
        return;
    }
    if (bi->fb_width < FONT_W || bi->fb_height < FONT_H) {
        return;
    }
    if (bi->fb_bpp != 32 || bi->fb_pitch == 0) {
        return;
    }

    fb     = (volatile uint32_t *)(uintptr_t)bi->fb_addr;
    width  = bi->fb_width;
    height = bi->fb_height;
    stride = (uint32_t)(bi->fb_pitch / 4);
    cols   = width / FONT_W;
    rows   = height / FONT_H;

    g_bgrx = (bi->fb_format == 0);

    fg = fmt_pixel(0xFFFFFF);   /* 白 */
    bg = fmt_pixel(0x000000);   /* 黑 */

    cx = 0;
    cy = 0;
    ready = 1;

    fbcon_clear();
}

void fbcon_putc(char c)
{
    if (!ready) {
        return;
    }

    switch (c) {
    case '\n':
        cx = 0;
        cy++;
        break;

    case '\r':
        cx = 0;
        break;

    case '\b':
        if (cx > 0) {
            cx--;
            draw_char(' ', cx * FONT_W, cy * FONT_H);
        } else if (cy > 0) {
            cy--;
            cx = cols - 1;
            draw_char(' ', cx * FONT_W, cy * FONT_H);
        }
        break;

    default:
        draw_char(c, cx * FONT_W, cy * FONT_H);
        cx++;
        if (cx >= cols) {
            cx = 0;
            cy++;
        }
        break;
    }

    if (cy >= rows) {
        scroll();
    }
}

int fbcon_ready(void)
{
    return ready;
}
