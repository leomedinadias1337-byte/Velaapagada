#include "engine.h"
#include <ctype.h>

/* Compact 5x7 bitmap alphabet; deliberately chunky for the PS1-era HUD. */
static const unsigned char glyphs[][7] = {
    {14,17,17,31,17,17,17}, /* A */
    {30,17,17,30,17,17,30}, /* B */
    {14,17,16,16,16,17,14}, /* C */
    {30,17,17,17,17,17,30}, /* D */
    {31,16,16,30,16,16,31}, /* E */
    {31,16,16,30,16,16,16}, /* F */
    {14,17,16,23,17,17,15}, /* G */
    {17,17,17,31,17,17,17}, /* H */
    {14,4,4,4,4,4,14},       /* I */
    {7,2,2,2,18,18,12},      /* J */
    {17,18,20,24,20,18,17},  /* K */
    {16,16,16,16,16,16,31},  /* L */
    {17,27,21,21,17,17,17}, /* M */
    {17,25,21,19,17,17,17}, /* N */
    {14,17,17,17,17,17,14}, /* O */
    {30,17,17,30,16,16,16}, /* P */
    {14,17,17,17,21,18,13}, /* Q */
    {30,17,17,30,20,18,17}, /* R */
    {15,16,16,14,1,1,30},   /* S */
    {31,4,4,4,4,4,4},       /* T */
    {17,17,17,17,17,17,14}, /* U */
    {17,17,17,17,17,10,4},  /* V */
    {17,17,17,21,21,21,10}, /* W */
    {17,17,10,4,10,17,17},  /* X */
    {17,17,10,4,4,4,4},     /* Y */
    {31,1,2,4,8,16,31},     /* Z */
    {14,17,19,21,25,17,14},/* 0 */
    {4,12,4,4,4,4,14},      /* 1 */
    {14,17,1,2,4,8,31},     /* 2 */
    {30,1,1,14,1,1,30},     /* 3 */
    {2,6,10,18,31,2,2},     /* 4 */
    {31,16,16,30,1,1,30},   /* 5 */
    {14,16,16,30,17,17,14}, /* 6 */
    {31,1,2,4,8,8,8},       /* 7 */
    {14,17,17,14,17,17,14}, /* 8 */
    {14,17,17,15,1,1,14},   /* 9 */
    {0,0,0,0,0,12,12},      /* . */
    {0,0,0,31,0,0,0},        /* - */
    {0,0,0,0,0,4,8},         /* , */
    {0,4,4,0,4,4,0},         /* : */
    {0,4,4,0,4,4,8},         /* ; */
    {2,4,8,16,8,4,2},        /* < */
    {0,0,31,0,31,0,0},       /* = */
    {8,4,2,1,2,4,8},         /* > */
    {14,17,1,2,4,0,4},       /* ? */
    {14,17,23,21,23,16,14}, /* @ */
    {1,2,2,4,8,8,16},        /* / */
    {25,2,4,8,16,19,0},      /* % */
    {0,0,0,0,0,0,0}          /* space */
};

static int glyph_index(char c) {
    c = (char)toupper((unsigned char)c);
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '0' && c <= '9') return 26 + c - '0';
    switch (c) {
        case '.': return 36;
        case '-': return 37;
        case ',': return 38;
        case ':': return 39;
        case ';': return 40;
        case '<': return 41;
        case '=': return 42;
        case '>': return 43;
        case '?': return 44;
        case '@': return 45;
        case '/': return 46;
        case '%': return 47;
        case ' ': return 48;
        default: return 44;
    }
}

void renderer_text(Renderer *r, int x, int y, const char *text, uint32_t color, int scale) {
    if (!r || !r->pixels || !text) return;
    if (scale < 1) scale = 1;
    for (const char *p = text; *p; ++p) {
        if (*p == '\n') { y += 9 * scale; x = 0; continue; }
        int gi = glyph_index(*p);
        const unsigned char *g = glyphs[gi];
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (!(g[row] & (1u << (4 - col)))) continue;
                int px = x + col * scale;
                int py = y + row * scale;
                renderer_rect(r, px, py, scale, scale, color);
            }
        }
        x += 6 * scale;
    }
}

void renderer_text_center(Renderer *r, int y, const char *text, uint32_t color, int scale) {
    int len = 0;
    if (text) for (const char *p = text; *p; ++p) ++len;
    int width = len * 6 * scale - scale;
    renderer_text(r, (r->width - width) / 2, y, text, color, scale);
}
