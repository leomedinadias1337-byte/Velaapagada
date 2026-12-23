#include "platform.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

typedef struct {
    Display *display;
    int screen;
    Window window;
    GC gc;
    XImage *image;
    Atom wm_delete;
    bool keys[KEY_COUNT];
    int out_w, out_h;
    bool running;
} X11State;

static Key map_key(KeySym s) {
    switch(s) {
        case XK_w: case XK_W: return KEY_W;
        case XK_a: case XK_A: return KEY_A;
        case XK_s: case XK_S: return KEY_S;
        case XK_d: case XK_D: return KEY_D;
        case XK_e: case XK_E: return KEY_E;
        case XK_f: case XK_F: return KEY_F;
        case XK_m: case XK_M: return KEY_M;
        case XK_j: case XK_J: return KEY_J;
        case XK_q: case XK_Q: return KEY_Q;
        case XK_r: case XK_R: return KEY_R;
        case XK_Up: return KEY_UP;
        case XK_Down: return KEY_DOWN;
        case XK_Left: return KEY_LEFT;
        case XK_Right: return KEY_RIGHT;
        case XK_Shift_L: case XK_Shift_R: return KEY_SHIFT;
        case XK_Control_L: case XK_Control_R: return KEY_CTRL;
        case XK_Return: case XK_KP_Enter: return KEY_ENTER;
        case XK_Escape: return KEY_ESCAPE;
        case XK_space: return KEY_SPACE;
        default: return KEY_NONE;
    }
}

static unsigned long map_pixel(Visual *v, uint32_t c) {
    unsigned int rr=(c>>16)&255u, gg=(c>>8)&255u, bb=c&255u;
    unsigned long p=0;
    if(v->red_mask) {
        int shift=0; unsigned long mask=v->red_mask; while((mask&1ul)==0ul){shift++;mask>>=1;}
        p |= ((unsigned long)rr << shift) & v->red_mask;
    }
    if(v->green_mask) {
        int shift=0; unsigned long mask=v->green_mask; while((mask&1ul)==0ul){shift++;mask>>=1;}
        p |= ((unsigned long)gg << shift) & v->green_mask;
    }
    if(v->blue_mask) {
        int shift=0; unsigned long mask=v->blue_mask; while((mask&1ul)==0ul){shift++;mask>>=1;}
        p |= ((unsigned long)bb << shift) & v->blue_mask;
    }
    return p;
}

bool platform_init(Platform *p,int width,int height) {
    if(!p)return false;
    memset(p,0,sizeof(*p));
    X11State *s=(X11State*)calloc(1,sizeof(*s));
    if(!s)return false;
    s->display=XOpenDisplay(NULL);
    if(!s->display) {
        fprintf(stderr,"Nao foi possivel abrir o display X11. Use --snapshot ou --self-test em modo sem janela.\n");
        free(s); return false;
    }
    s->screen=DefaultScreen(s->display);
    s->out_w=width*3; s->out_h=height*3;
    s->window=XCreateSimpleWindow(s->display,RootWindow(s->display,s->screen),
                                  30,30,(unsigned int)s->out_w,(unsigned int)s->out_h,0,
                                  BlackPixel(s->display,s->screen),BlackPixel(s->display,s->screen));
    XStoreName(s->display,s->window,"SETE FRAGMENTOS - PS1 SURVIVAL HORROR");
    XSelectInput(s->display,s->window,ExposureMask|KeyPressMask|KeyReleaseMask|StructureNotifyMask|PointerMotionMask);
    s->wm_delete=XInternAtom(s->display,"WM_DELETE_WINDOW",False);
    XSetWMProtocols(s->display,s->window,&s->wm_delete,1);
    s->gc=XCreateGC(s->display,s->window,0,NULL);
    XMapWindow(s->display,s->window);
    XFlush(s->display);
    Visual *visual=DefaultVisual(s->display,s->screen);
    int depth=DefaultDepth(s->display,s->screen);
    s->image=XCreateImage(s->display,visual,(unsigned int)depth,ZPixmap,0,NULL,
                          (unsigned int)s->out_w,(unsigned int)s->out_h,32,0);
    if(!s->image) {
        XDestroyWindow(s->display,s->window);XCloseDisplay(s->display);free(s);return false;
    }
    size_t bytes=(size_t)s->image->bytes_per_line*(size_t)s->out_h;
    s->image->data=(char*)calloc(1,bytes);
    if(!s->image->data) {
        XDestroyImage(s->image);XDestroyWindow(s->display,s->window);XCloseDisplay(s->display);free(s);return false;
    }
    s->running=true;
    p->opaque=s;p->width=width;p->height=height;p->initialized=true;
    return true;
}

void platform_poll(Platform *p,InputState *in) {
    if(!p||!p->initialized||!in)return;
    X11State *s=(X11State*)p->opaque;
    memset(in,0,sizeof(*in));
    while(XPending(s->display)) {
        XEvent e;XNextEvent(s->display,&e);
        if(e.type==ClientMessage && (Atom)e.xclient.data.l[0]==s->wm_delete) {
            in->quit=true;s->running=false;
        } else if(e.type==KeyPress || e.type==KeyRelease) {
            KeySym sym=XLookupKeysym(&e.xkey,0);
            Key k=map_key(sym);
            if(k!=KEY_NONE) {
                if(e.type==KeyPress) {
                    if(!s->keys[k])in->pressed[k]=true;
                    s->keys[k]=true;
                } else {
                    s->keys[k]=false;in->released[k]=true;
                }
            }
        } else if(e.type==MotionNotify) {
            static int last_x=-1,last_y=-1;
            if(last_x>=0) {
                in->mouse_dx+=(float)(e.xmotion.x-last_x);
                in->mouse_dy+=(float)(e.xmotion.y-last_y);
            }
            last_x=e.xmotion.x;last_y=e.xmotion.y;
        }
    }
    for(int i=0;i<KEY_COUNT;i++)in->down[i]=s->keys[i];
    in->quit=in->quit||!s->running;
}

void platform_present(Platform *p,const uint32_t *pixels,int width,int height) {
    if(!p||!p->initialized||!pixels)return;
    X11State *s=(X11State*)p->opaque;
    if(!s->running)return;
    Visual *visual=DefaultVisual(s->display,s->screen);
    int bpp=s->image->bits_per_pixel;
    if(bpp==32) {
        for(int y=0;y<s->out_h;y++) {
            int sy=(int)((long long)y*height/s->out_h);
            uint32_t *dst=(uint32_t*)(s->image->data+(size_t)y*s->image->bytes_per_line);
            for(int x=0;x<s->out_w;x++) {
                int sx=(int)((long long)x*width/s->out_w);
                dst[x]=(uint32_t)map_pixel(visual,pixels[(size_t)sy*width+sx]);
            }
        }
    } else {
        for(int y=0;y<s->out_h;y++)for(int x=0;x<s->out_w;x++) {
            int sx=(int)((long long)x*width/s->out_w), sy=(int)((long long)y*height/s->out_h);
            XPutPixel(s->image,x,y,map_pixel(visual,pixels[(size_t)sy*width+sx]));
        }
    }
    XPutImage(s->display,s->window,s->gc,s->image,0,0,0,0,(unsigned int)s->out_w,(unsigned int)s->out_h);
    XFlush(s->display);
}

double platform_time(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (double)ts.tv_sec+(double)ts.tv_nsec/1000000000.0;
}

void platform_shutdown(Platform *p) {
    if(!p||!p->initialized)return;
    X11State *s=(X11State*)p->opaque;
    if(s) {
        if(s->image)XDestroyImage(s->image);
        if(s->gc)XFreeGC(s->display,s->gc);
        if(s->window)XDestroyWindow(s->display,s->window);
        if(s->display)XCloseDisplay(s->display);
        free(s);
    }
    memset(p,0,sizeof(*p));
}
