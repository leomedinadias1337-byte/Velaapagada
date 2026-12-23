/*
 * Xbox 360 libXenon backend.
 * The game core and software rasterizer are platform-independent. This file
 * reads the Xenos display-info block, blits a 320x200 RGB framebuffer to the
 * 32x32-tiled scanout buffer, and polls the standard libXenon controller API.
 */
#include "platform.h"
#include <xenos/xenos.h>
#include <ppc/cache.h>
#include <console/console.h>
#include <input/input.h>
#include <usb/usbmain.h>
#include <stdlib.h>
#include <string.h>
#include <ppc/timebase.h>
#include <xenon_soc/xenon_power.h>
#include <xenon_smc/xenon_smc.h>
#include <stdio.h>
#include "platform_threads.h"

struct xenon_display_info {
    uint32_t unknown1[4];
    uint32_t base;
    uint32_t unknown2[8];
    uint32_t width;
    uint32_t height;
} __attribute__((packed));

typedef struct {
    uint32_t *framebuffer;
    int width, height, padded_width, padded_height;
    struct controller_data_s previous;
    bool have_previous;
    bool stick_up, stick_down;
} XenonState;

static int tiled_index(int cw,int x,int y) {
    return (((y>>5)*32*cw + ((x>>5)<<10) + (x&3) + ((y&1)<<2)
            + (((x&31)>>2)<<3) + (((y&31)>>1)<<6)) ^ ((y&8)<<2));
}

static float stick_axis(int16_t value) {
    /* libXenon entrega os analogicos com sinal, centro em 0, cima positivo. */
    float v=(float)value/32767.0f;
    if(v>-0.2f && v<0.2f)return 0.0f;
    if(v>0.0f)v=(v-0.2f)/0.8f;
    else v=(v+0.2f)/0.8f;
    return sg_clampf(v,-1.0f,1.0f);
}

static bool pad_seen;
/* junta os quatro controles, qualquer um serve */
static void read_pads(struct controller_data_s *out) {
    for(int i=0;i<4;i++) {
        struct controller_data_s c;
        memset(&c,0,sizeof(c));
        if(get_controller_data(&c,i))pad_seen=true;
        if(abs(c.s1_x)>abs(out->s1_x))out->s1_x=c.s1_x;
        if(abs(c.s1_y)>abs(out->s1_y))out->s1_y=c.s1_y;
        if(abs(c.s2_x)>abs(out->s2_x))out->s2_x=c.s2_x;
        if(abs(c.s2_y)>abs(out->s2_y))out->s2_y=c.s2_y;
        if(c.lt>out->lt)out->lt=c.lt;
        if(c.rt>out->rt)out->rt=c.rt;
        out->a|=c.a; out->b|=c.b; out->x|=c.x; out->y|=c.y;
        out->start|=c.start; out->back|=c.back; out->logo|=c.logo;
        out->lb|=c.lb; out->rb|=c.rb;
        out->up|=c.up; out->down|=c.down; out->left|=c.left; out->right|=c.right;
    }
}
bool platform_has_pad(void) { return pad_seen; }
void platform_idle(void) { usb_do_poll(); }

bool platform_init(Platform *p,int width,int height) {
    if(!p)return false;
    memset(p,0,sizeof(*p));
    xenon_make_it_faster(XENON_SPEED_FULL);
    xenos_init(VIDEO_MODE_AUTO);
    console_init();
    usb_init();
    usb_do_poll();
    threads_start();

    struct xenon_display_info *di=(struct xenon_display_info*)0xec806100ULL;
    if(!di || !di->base || !di->width || !di->height) {
        printf("SETE FRAGMENTOS: Xenos display info unavailable.\n");
        return false;
    }
    XenonState *s=(XenonState*)calloc(1,sizeof(*s));
    if(!s)return false;
    s->framebuffer=(uint32_t*)(uintptr_t)(di->base|0x80000000u);
    s->width=(int)di->width;
    s->height=(int)di->height;
    s->padded_width=((s->width+31)>>5)<<5;
    s->padded_height=((s->height+31)>>5)<<5;
    p->opaque=s;p->width=width;p->height=height;p->initialized=true;
    printf("SETE FRAGMENTOS - %dx%d framebuffer\n",s->width,s->height);
    return true;
}

void platform_poll(Platform *p,InputState *in) {
    if(!p||!p->initialized||!in)return;
    XenonState *s=(XenonState*)p->opaque;
    memset(in,0,sizeof(*in));
    struct controller_data_s c;
    memset(&c,0,sizeof(c));
    for(int i=0;i<4;i++)usb_do_poll();
    read_pads(&c);
    {
        struct controller_data_s old=s->previous;
        /* Analog sticks: left moves/steers, right controls camera. */
        in->move_x=stick_axis(c.s1_x);
        in->move_y=stick_axis(c.s1_y);
        in->look_x=stick_axis(c.s2_x);
        in->look_y=-stick_axis(c.s2_y);
        in->pad_a=c.a && (!s->have_previous || !old.a);
        in->pad_b=c.b && (!s->have_previous || !old.b);
        in->pad_x=c.x && (!s->have_previous || !old.x);
        in->pad_y=c.y && (!s->have_previous || !old.y);
        in->pad_start=c.start && (!s->have_previous || !old.start);
        in->pad_guide=c.logo && (!s->have_previous || !old.logo);
        in->pad_back=c.back && (!s->have_previous || !old.back);
        in->pad_lb=c.lb;in->pad_rb=c.rb;
        in->pad_lt=c.lt>48;in->pad_rt=c.rt>48;
        in->down[KEY_UP]=c.up;in->down[KEY_DOWN]=c.down;
        in->down[KEY_LEFT]=c.left;in->down[KEY_RIGHT]=c.right;
        in->pressed[KEY_UP]=c.up && (!s->have_previous || !old.up);
        in->pressed[KEY_DOWN]=c.down && (!s->have_previous || !old.down);
        in->pressed[KEY_LEFT]=c.left && (!s->have_previous || !old.left);
        in->pressed[KEY_RIGHT]=c.right && (!s->have_previous || !old.right);
        in->down[KEY_SHIFT]=in->pad_rt;
        in->pressed[KEY_ESCAPE]=in->pad_start;
        /* o analogico tambem navega nos menus */
        bool su=in->move_y>0.6f, sd=in->move_y<-0.6f;
        if(su&&!s->stick_up)in->pressed[KEY_UP]=true;
        if(sd&&!s->stick_down)in->pressed[KEY_DOWN]=true;
        s->stick_up=su;s->stick_down=sd;
        s->previous=c;s->have_previous=true;
    }
}

static struct { XenonState *s; const uint32_t *px; int w, h; int xmap[1920]; } blit;

static void blit_job(int k) {
    XenonState *s=blit.s;
    uint32_t *fb=s->framebuffer;
    int width=s->width<1920?s->width:1920;
    /* blocos de 32 linhas: um thread nunca divide um tile com outro */
    for(int y=0;y<s->height;y++) {
        if((y>>5)%RENDER_STRIPES!=k)continue;
        const uint32_t *src=blit.px+(size_t)((long long)y*blit.h/s->height)*(size_t)blit.w;
        for(int x=0;x<width;x++) {
            uint32_t c=src[blit.xmap[x]];
            /* mesma ordem de canais do console_pset do libXenon */
            fb[tiled_index(s->padded_width,x,y)]=(c<<24)|((c&0xff00u)<<8)|((c>>8)&0xff00u);
        }
    }
}

void platform_present(Platform *p,const uint32_t *pixels,int width,int height) {
    if(!p||!p->initialized||!pixels||width<=0||height<=0)return;
    XenonState *s=(XenonState*)p->opaque;
    blit.s=s;blit.px=pixels;blit.w=width;blit.h=height;
    for(int x=0;x<s->width && x<1920;x++)blit.xmap[x]=(int)((long long)x*width/s->width);
    renderer_parallel(blit_job);
    memdcbst(s->framebuffer,(size_t)s->padded_width*(size_t)s->padded_height*4u);
}

double platform_time(void) {
    static uint64_t start;
    if(!start)start=mftb();
    return (double)tb_diff_usec(mftb(),start)/1000000.0;
}

void platform_shutdown(Platform *p) {
    if(!p||!p->initialized)return;
    free(p->opaque);
    memset(p,0,sizeof(*p));
}

void platform_reboot(void) { xenon_smc_power_reboot(); for(;;){} }
void platform_power_off(void) { xenon_smc_power_shutdown(); for(;;){} }
