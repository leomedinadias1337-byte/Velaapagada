/* Cobrinha - Xbox 360 RGH/JTAG (libxenon) */
#include <stdio.h>
#include <stdlib.h>
#include <xenos/xenos.h>
#include <console/console.h>
#include <input/input.h>
#include <usb/usbmain.h>
#include <ppc/timebase.h>
#include <xenon_soc/xenon_power.h>

#define W 30
#define H 18
#define MAX (W*H)

/* sx/sy: corpo da cobra, a cabeca fica no indice 0 */
static int sx[MAX], sy[MAX], len, dx, dy, ndx, ndy, fx, fy, score, best, alive;

/* so redesenha o que muda: o console do libxenon e lento para limpar a tela */
static void put(int x, int y, char c) {
    console_set_cursor(x, y);
    console_putch(c);
}

static void text(int x, int y, const char *s) {
    console_set_cursor(x, y);
    while (*s) console_putch(*s++);
}

static void cell(int x, int y, char c) { put(x + 1, y + 3, c); }

static void hud(void) {
    char s[48];
    snprintf(s, sizeof s, "COBRINHA   Pontos: %d   Recorde: %d", score, best);
    text(1, 1, s);
}

static int on_snake(int x, int y, int n) {
    int i;
    for (i = 0; i < n; i++) if (sx[i] == x && sy[i] == y) return 1;
    return 0;
}

static void food(void) {
    do { fx = rand() % W; fy = rand() % H; } while (on_snake(fx, fy, len));
    cell(fx, fy, '*');
}

static void start(void) {
    int i, x, y;
    console_clrscr();
    for (x = 0; x < W + 2; x++) { put(x, 2, '#'); put(x, H + 3, '#'); }
    for (y = 0; y < H; y++) { put(0, y + 3, '#'); put(W + 1, y + 3, '#'); }
    len = 3; dx = ndx = 1; dy = ndy = 0; score = 0; alive = 1;
    for (i = 0; i < len; i++) {
        sx[i] = W/2 - i; sy[i] = H/2;
        cell(sx[i], sy[i], i ? 'o' : '@');
    }
    food();
    hud();
}

static void turn(int x, int y) {
    /* nao deixa voltar para cima do proprio pescoco */
    if (x != -dx || y != -dy) { ndx = x; ndy = y; }
}

static void step(void) {
    int i, x, y, eat;
    dx = ndx; dy = ndy;
    x = sx[0] + dx; y = sy[0] + dy;
    eat = (x == fx && y == fy);
    /* a ponta da cauda sai do lugar quando nao come */
    if (x < 0 || y < 0 || x >= W || y >= H || on_snake(x, y, eat ? len : len - 1)) {
        alive = 0;
        text(1, H + 5, "FIM DE JOGO! Aperte START.");
        return;
    }
    if (!eat) cell(sx[len-1], sy[len-1], ' ');
    else if (len < MAX) len++;
    for (i = len - 1; i > 0; i--) { sx[i] = sx[i-1]; sy[i] = sy[i-1]; }
    sx[0] = x; sy[0] = y;
    cell(sx[1], sy[1], 'o');
    cell(x, y, '@');
    if (eat) {
        score++;
        if (score > best) best = score;
        hud();
        if (len < MAX) food();
        else { alive = 0; text(1, H + 5, "VOCE VENCEU! Aperte START."); }
    }
}

int main(void) {
    struct controller_data_s pad = {0};
    uint64_t last = 0, now;

    xenon_make_it_faster(XENON_SPEED_FULL);
    xenos_init(VIDEO_MODE_AUTO);
    console_init();
    usb_init();
    console_clrscr();
    text(1, 1, "COBRINHA - coma os * e nao bata. Aperte START.");

    for (;;) {
        usb_do_poll();
        get_controller_data(&pad, 0);
        now = mftb();
        if (!alive) {
            if (pad.start) { srand((unsigned)now); start(); last = now; }
            continue;
        }
        if (pad.left  || pad.s1_x < -16000) turn(-1, 0);
        else if (pad.right || pad.s1_x > 16000) turn(1, 0);
        else if (pad.up    || pad.s1_y > 16000) turn(0, -1);
        else if (pad.down  || pad.s1_y < -16000) turn(0, 1);
        if (tb_diff_msec(now, last) >= (unsigned long)(score < 20 ? 160 - score * 4 : 80)) {
            step();
            last = now;
        }
    }
    return 0;
}
