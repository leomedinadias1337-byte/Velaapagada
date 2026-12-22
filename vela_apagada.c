/* Vela Apagada - versao Xbox 360 (libxenon) */
#include <stdio.h>
#include <stdlib.h>
#include <xenos/xenos.h>
#include <console/console.h>
#include <input/input.h>
#include <usb/usbmain.h>
#include <time/time.h>
#include <ppc/timebase.h>
#include <xenon_soc/xenon_power.h>

#define N 15
static int map[N][N], px, py, mx, my, got, state, kx[3], ky[3];
static const int DX[4] = {1,-1,0,0}, DY[4] = {0,0,1,-1};

static void carve(int x, int y) {
    int d[4] = {0,1,2,3}, i, j, t, a, b;
    map[y][x] = 0;
    for (i = 3; i > 0; i--) { j = rand() % (i+1); t = d[i]; d[i] = d[j]; d[j] = t; }
    for (i = 0; i < 4; i++) {
        a = x + DX[d[i]]*2; b = y + DY[d[i]]*2;
        if (a > 0 && b > 0 && a < N-1 && b < N-1 && map[b][a]) {
            map[y+DY[d[i]]][x+DX[d[i]]] = 0;
            carve(a, b);
        }
    }
}

static void build(void) {
    int x, y, i;
    for (y = 0; y < N; y++) for (x = 0; x < N; x++) map[y][x] = 1;
    carve(1, 1);
    for (i = 0; i < 22; ) {
        x = 1 + rand() % (N-2); y = 1 + rand() % (N-2);
        if ((x+y) % 2) { map[y][x] = 0; i++; }
    }
    px = py = 1; mx = my = 13; got = 0; state = 1;
    kx[0] = 1; ky[0] = 13; kx[1] = 7; ky[1] = 7; kx[2] = 13; ky[2] = 9;
}

/* busca em largura a partir do jogador: o monstro anda um passo ate ele */
static void chase(void) {
    int q[N*N], seen[N*N] = {0}, h = 0, t = 0, i;
    q[t++] = py*N + px; seen[py*N+px] = 1;
    while (h < t) {
        int c = q[h++], x = c % N, y = c / N;
        for (i = 0; i < 4; i++) {
            int a = x+DX[i], b = y+DY[i];
            if (map[b][a] || seen[b*N+a]) continue;
            if (a == mx && b == my) { mx = x; my = y; return; }
            seen[b*N+a] = 1; q[t++] = b*N + a;
        }
    }
}

static void draw(void) {
    int x, y, i;
    console_clrscr();
    printf("\n   VELA APAGADA     Chaves: %d de 3\n\n", got);
    for (y = 0; y < N; y++) {
        printf("        ");
        for (x = 0; x < N; x++) {
            char c = map[y][x] ? '#' : '.';
            if (x == 13 && y == 1) c = 'P';
            for (i = 0; i < 3; i++) if (x == kx[i] && y == ky[i]) c = 'K';
            if (x == mx && y == my) c = 'M';
            if (abs(x-px) + abs(y-py) > 4) c = ' ';
            if (x == px && y == py) c = '@';
            printf("%c ", c);
        }
        printf("\n");
    }
    if (abs(mx-px) + abs(my-py) < 7) printf("\n   Voce ouve passos...\n");
    if (state == 0) printf("\n   ELE PEGOU VOCE. Aperte START.\n");
    if (state == 2) printf("\n   VOCE ESCAPOU. Aperte START.\n");
}

int main(void) {
    struct controller_data_s pad;
    uint64_t tp = 0, tm = 0, now;
    const int speed[4] = {600, 500, 420, 350};
    int i;

    xenon_make_it_faster(XENON_SPEED_FULL);
    xenos_init(VIDEO_MODE_AUTO);
    console_init();
    usb_init();
    srand((unsigned)mftb());
    printf("\n   VELA APAGADA\n   Pegue 3 chaves (K) e ache a porta (P).\n   Aperte START.\n");

    for (;;) {
        usb_do_poll();
        if (!get_controller_data(&pad, 0)) { /* mantem o ultimo estado */ }
        now = mftb();
        if (state != 1) {
            if (pad.start) { srand((unsigned)now); build(); draw(); tm = now; tp = now; }
            continue;
        }
        if (tb_diff_msec(now, tp) > 180) {
            int dx = pad.right - pad.left, dy = dx ? 0 : pad.down - pad.up;
            if ((dx || dy) && !map[py+dy][px+dx]) {
                px += dx; py += dy; tp = now;
                for (i = 0; i < 3; i++) if (px == kx[i] && py == ky[i]) { kx[i] = -1; got++; }
                if (px == mx && py == my) state = 0;
                else if (got == 3 && px == 13 && py == 1) state = 2;
                draw();
            }
        }
        if (state == 1 && tb_diff_msec(now, tm) > speed[got]) {
            chase(); tm = now;
            if (px == mx && py == my) state = 0;
            draw();
        }
    }
    return 0;
}
