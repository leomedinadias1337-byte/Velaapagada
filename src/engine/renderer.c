#include "engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGB(r,g,b) ((((uint32_t)(r)&255u)<<16) | (((uint32_t)(g)&255u)<<8) | ((uint32_t)(b)&255u))
#define GET_R(c) (((c)>>16)&255u)
#define GET_G(c) (((c)>>8)&255u)
#define GET_B(c) ((c)&255u)

static uint32_t mix_color(uint32_t a, uint32_t b, float t) {
    t = sg_clampf(t, 0.0f, 1.0f);
    int r = (int)sg_lerp((float)GET_R(a), (float)GET_R(b), t);
    int g = (int)sg_lerp((float)GET_G(a), (float)GET_G(b), t);
    int bl = (int)sg_lerp((float)GET_B(a), (float)GET_B(b), t);
    return RGB(r,g,bl);
}

#define MAX_TRIS 48000
typedef struct { float x[3], y[3], z[3]; int minx, maxx, miny, maxy; uint32_t color; } ScreenTri;
static ScreenTri tris[MAX_TRIS];
static int tri_count;
static Renderer *job_target;
static bool job_clear, job_red;
static float cam_cy, cam_sy, cam_cp, cam_sp;
static void run_serial(RenderJob job) { for(int k=0;k<RENDER_STRIPES;k++) job(k); }
void (*renderer_parallel)(RenderJob job) = run_serial;

bool renderer_init(Renderer *r, int width, int height) {
    if (!r || width < 64 || height < 48 || width > 1920 || height > 1080) return false;
    memset(r, 0, sizeof(*r));
    r->width = width;
    r->height = height;
    r->ss = RENDER_SS;
    r->pw = width * RENDER_SS;
    r->ph = height * RENDER_SS;
    size_t count = (size_t)r->pw * (size_t)r->ph;
    r->pixels = (uint32_t *)malloc(count * sizeof(uint32_t));
    r->depth = (float *)malloc(count * sizeof(float));
    if (!r->pixels || !r->depth) {
        renderer_destroy(r);
        return false;
    }
    return true;
}

/* troca a resolucao interna: 1 = 320x200, ate RENDER_SS (o buffer alocado) */
void renderer_set_scale(Renderer *r, int ss) {
    if (ss < 1 || ss > RENDER_SS) return;
    r->ss = ss;
    r->pw = r->width * ss;
    r->ph = r->height * ss;
}

void renderer_destroy(Renderer *r) {
    if (!r) return;
    free(r->pixels);
    free(r->depth);
    memset(r, 0, sizeof(*r));
    tri_count = 0;
    job_clear = false;
}

/* Faixas intercaladas de 8 linhas: cada uma pertence a um unico thread. */
#define OWNS(y,k) ((((y)>>3) % RENDER_STRIPES) == (k))

static void sky_rows(Renderer *r, int k) {
    uint32_t top = job_red ? RGB(21,9,12) : RGB(8,13,19);
    uint32_t horizon = job_red ? RGB(48,20,18) : RGB(23,31,35);
    for (int y = 0; y < r->ph; ++y) {
        if (!OWNS(y,k)) continue;
        float t = (float)y / (float)r->ph;
        uint32_t c = mix_color(top, horizon, sg_clampf(t * 1.7f, 0, 1));
        uint32_t *row = r->pixels + (size_t)y*r->pw;
        float *d = r->depth + (size_t)y*r->pw;
        for (int x = 0; x < r->pw; ++x) { row[x] = c; d[x] = 1.0e9f; }
    }
    /* Sparse cold stars; fixed positions avoid frame-to-frame shimmer. */
    for (int i = 0; i < 38; i += 3) {
        int x = ((i * 73 + (i*i*11)) % r->width) * r->ss;
        int y = ((i * 29 + 7) % (r->height / 3)) * r->ss;
        if (OWNS(y,k)) r->pixels[(size_t)y*r->pw+x] = RGB(83,91,93);
    }
}

static void raster_rows(Renderer *r, const ScreenTri *t, int k) {
    const float ax=t->x[0],ay=t->y[0],bx=t->x[1],by=t->y[1],cx=t->x[2],cy=t->y[2];
    float area = (cx-ax)*(by-ay) - (cy-ay)*(bx-ax);
    float inv = 1.0f/area;
    float d0x=(cy-by)*inv, d1x=(ay-cy)*inv;
    for (int y=t->miny; y<=t->maxy; ++y) {
        if (!OWNS(y,k)) continue;
        float px=(float)t->minx+0.5f, py=(float)y+0.5f;
        float w0=((px-bx)*(cy-by)-(py-by)*(cx-bx))*inv;
        float w1=((px-cx)*(ay-cy)-(py-cy)*(ax-cx))*inv;
        uint32_t *row=r->pixels+(size_t)y*r->pw;
        float *depth=r->depth+(size_t)y*r->pw;
        bool hit=false;
        for (int x=t->minx; x<=t->maxx; ++x, w0+=d0x, w1+=d1x) {
            float w2=1.0f-w0-w1;
            if (w0 < -0.0001f || w1 < -0.0001f || w2 < -0.0001f) { if(hit)break; continue; }
            hit=true;
            float z = w0*t->z[0] + w1*t->z[1] + w2*t->z[2];
            if (z < depth[x]) { depth[x]=z; row[x]=t->color; }
        }
    }
}

/* Luz por pixel: neblina pela distancia e facho redondo da lanterna. */
static void light_rows(Renderer *r, int k) {
    const float hx=(float)r->pw*0.5f, hy=(float)r->ph*0.52f;
    const float inv_r2=1.0f/((float)r->ph*(float)r->ph*0.36f);
    for (int y=0; y<r->ph; ++y) {
        if (!OWNS(y,k)) continue;
        uint32_t *row=r->pixels+(size_t)y*r->pw;
        const float *depth=r->depth+(size_t)y*r->pw;
        float dy2=((float)y-hy)*((float)y-hy);
        for (int x=0; x<r->pw; ++x) {
            float z=depth[x];
            if (z > 5.0e8f) continue;
            float light=1.0f - z*0.004f;
            if (light < 0.65f) light=0.65f;
            float beam=0.0f;
            if (r->flashlight && z < 34.0f) {
                float c=1.0f - (((float)x-hx)*((float)x-hx)+dy2)*inv_r2;
                if (c > 0.0f) { beam = c*(1.0f - z/34.0f); light += beam*1.25f; }
            }
            float fog=(z-24.0f)*(1.0f/80.0f);
            if (fog < 0.0f) fog=0.0f;
            if (fog > 0.85f) fog=0.85f;
            fog *= 1.0f - beam*0.6f;
            int f=(int)(fog*256.0f), l=(int)(light*(256-f));
            uint32_t c=row[x];
            int cr=(int)((GET_R(c)*l + 14u*f)>>8), cg=(int)((GET_G(c)*l + 20u*f)>>8), cb=(int)((GET_B(c)*l + 22u*f)>>8);
            if (cr>255) cr=255;
            if (cg>255) cg=255;
            if (cb>255) cb=255;
            row[x]=RGB(cr,cg,cb);
        }
    }
}

static void frame_job(int k) {
    Renderer *r=job_target;
    sky_rows(r,k);
    for (int i=0;i<tri_count;i++) raster_rows(r,&tris[i],k);
    light_rows(r,k);
}

void renderer_flush(Renderer *r) {
    if (!r || !r->pixels || !job_clear) return;
    job_target=r;
    renderer_parallel(frame_job);
    job_clear=false;
    tri_count=0;
}

void renderer_sky(Renderer *r, bool red_tint) {
    job_red = red_tint;
    (void)r;
}

void renderer_begin(Renderer *r, Vec3 camera, float yaw, float pitch, bool flashlight) {
    if (!r || !r->pixels) return;
    r->camera = camera;
    r->yaw = yaw;
    r->pitch = pitch;
    r->flashlight = flashlight;
    r->flash_power = flashlight ? 1.0f : 0.0f;
    cam_cy=cosf(yaw); cam_sy=sinf(yaw); cam_cp=cosf(pitch); cam_sp=sinf(pitch);
    tri_count = 0;
    job_clear = true;
    job_red = false;
}

typedef struct { float x, y, z; } CameraVertex;

static CameraVertex world_to_camera(const Renderer *r, Vec3 p) {
    float dx = p.x - r->camera.x;
    float dy = p.y - r->camera.y;
    float dz = p.z - r->camera.z;
    float lx = dx * cam_cy - dz * cam_sy;
    float lz = dx * cam_sy + dz * cam_cy;
    CameraVertex out;
    out.x = lx;
    out.y = dy * cam_cp - lz * cam_sp;
    out.z = dy * cam_sp + lz * cam_cp;
    return out;
}

static CameraVertex camera_lerp(CameraVertex a, CameraVertex b, float t) {
    CameraVertex o={sg_lerp(a.x,b.x,t),sg_lerp(a.y,b.y,t),sg_lerp(a.z,b.z,t)};
    return o;
}

static void push_triangle(Renderer *r, CameraVertex a, CameraVertex b, CameraVertex c, uint32_t color) {
    if (tri_count >= MAX_TRIS) return;
    const float focal = (float)r->ph * 0.82f;
    ScreenTri *t=&tris[tri_count];
    CameraVertex v[3]={a,b,c};
    for (int i=0;i<3;i++) {
        float iz=focal/v[i].z;
        t->x[i]=(float)r->pw*0.5f + v[i].x*iz;
        t->y[i]=(float)r->ph*0.52f - v[i].y*iz;
        t->z[i]=v[i].z;
    }
    float area=(t->x[2]-t->x[0])*(t->y[1]-t->y[0]) - (t->y[2]-t->y[0])*(t->x[1]-t->x[0]);
    if (fabsf(area) < 0.0001f) return;
    float lx=fminf(t->x[0],fminf(t->x[1],t->x[2])), hx=fmaxf(t->x[0],fmaxf(t->x[1],t->x[2]));
    float ly=fminf(t->y[0],fminf(t->y[1],t->y[2])), hy=fmaxf(t->y[0],fmaxf(t->y[1],t->y[2]));
    if (hx < 0 || hy < 0 || lx >= (float)r->pw || ly >= (float)r->ph) return;
    t->minx = lx < 0 ? 0 : (int)lx;
    t->miny = ly < 0 ? 0 : (int)ly;
    t->maxx = hx >= (float)(r->pw-1) ? r->pw-1 : (int)hx+1;
    t->maxy = hy >= (float)(r->ph-1) ? r->ph-1 : (int)hy+1;
    t->color=color;
    tri_count++;
}

void renderer_triangle(Renderer *r, Vec3 a, Vec3 b, Vec3 c, uint32_t color) {
    if(!r||!r->pixels)return;
    CameraVertex input[3]={world_to_camera(r,a),world_to_camera(r,b),world_to_camera(r,c)};
    const float near_z=0.18f;
    if(input[0].z<near_z && input[1].z<near_z && input[2].z<near_z)return;
    /* Flat shading from the world-space face normal. */
    Vec3 u = sg_v3(b.x-a.x,b.y-a.y,b.z-a.z);
    Vec3 v = sg_v3(c.x-a.x,c.y-a.y,c.z-a.z);
    Vec3 n = sg_v3(u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z, u.x*v.y-u.y*v.x);
    float nl = sqrtf(n.x*n.x+n.y*n.y+n.z*n.z);
    float diffuse = 0.0f;
    if (nl > 0.0001f) diffuse = fmaxf(0.0f, (n.x*(-0.45f) + n.y*0.80f + n.z*(-0.40f))/nl);
    float brightness = 0.50f + diffuse*0.72f;
    int sr=(int)(GET_R(color)*brightness), sg=(int)(GET_G(color)*brightness), sb=(int)(GET_B(color)*brightness);
    if(sr>255)sr=255;
    if(sg>255)sg=255;
    if(sb>255)sb=255;
    uint32_t shaded = RGB(sr,sg,sb);

    /* Near-plane clipping keeps the ground continuous. */
    CameraVertex poly[5];
    int count=0;
    for(int i=0;i<3;i++) {
        CameraVertex cur=input[i], prev=input[(i+2)%3];
        bool cur_in=cur.z>=near_z, prev_in=prev.z>=near_z;
        if(cur_in!=prev_in) {
            float t=(near_z-prev.z)/(cur.z-prev.z);
            if(count<5)poly[count++]=camera_lerp(prev,cur,t);
        }
        if(cur_in && count<5)poly[count++]=cur;
    }
    for(int i=1;i<count-1;i++) push_triangle(r,poly[0],poly[i],poly[i+1],shaded);
}

void renderer_box(Renderer *r, Vec3 c, Vec3 s, uint32_t color) {
    float x0=c.x-s.x*.5f, x1=c.x+s.x*.5f;
    float y0=c.y-s.y*.5f, y1=c.y+s.y*.5f;
    float z0=c.z-s.z*.5f, z1=c.z+s.z*.5f;
    Vec3 p[8]={
        {x0,y0,z0},{x1,y0,z0},{x1,y1,z0},{x0,y1,z0},
        {x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}
    };
    const int f[12][3]={
        {0,2,1},{0,3,2},{4,5,6},{4,6,7},
        {0,1,5},{0,5,4},{3,7,6},{3,6,2},
        {0,4,7},{0,7,3},{1,2,6},{1,6,5}
    };
    for(int i=0;i<12;i++) renderer_triangle(r,p[f[i][0]],p[f[i][1]],p[f[i][2]],color);
}

void renderer_cylinder(Renderer *r, float x, float y0, float z, float radius, float height, uint32_t color, int sides) {
    if (sides < 4) sides=4;
    if (sides>12) sides=12;
    for(int i=0;i<sides;i++) {
        float a0=(float)i*2.0f*PI_F/(float)sides, a1=(float)(i+1)*2.0f*PI_F/(float)sides;
        Vec3 b0=sg_v3(x+cosf(a0)*radius,y0,z+sinf(a0)*radius);
        Vec3 b1=sg_v3(x+cosf(a1)*radius,y0,z+sinf(a1)*radius);
        Vec3 t0=sg_v3(b0.x,y0+height,b0.z), t1=sg_v3(b1.x,y0+height,b1.z);
        renderer_triangle(r,b0,t0,t1,color);
        renderer_triangle(r,b0,t1,b1,color);
        renderer_triangle(r,sg_v3(x,y0+height,z),t1,t0,color);
    }
}

void renderer_cone(Renderer *r, float x, float y0, float z, float radius, float height, uint32_t color, int sides) {
    if (sides < 4) sides=4;
    if (sides>12) sides=12;
    Vec3 apex=sg_v3(x,y0+height,z);
    for(int i=0;i<sides;i++) {
        float a0=(float)i*2.0f*PI_F/(float)sides, a1=(float)(i+1)*2.0f*PI_F/(float)sides;
        Vec3 p0=sg_v3(x+cosf(a0)*radius,y0,z+sinf(a0)*radius);
        Vec3 p1=sg_v3(x+cosf(a1)*radius,y0,z+sinf(a1)*radius);
        renderer_triangle(r,p0,p1,apex,color);
    }
}

void renderer_line3(Renderer *r, Vec3 a, Vec3 b, float radius, uint32_t color) {
    float dx=b.x-a.x, dy=b.y-a.y, dz=b.z-a.z;
    float len=sqrtf(dx*dx+dy*dy+dz*dz);
    int steps=(int)(len*2.0f)+1;
    if(steps<1) steps=1;
    if(steps>100) steps=100;
    for(int i=0;i<=steps;i++) {
        float t=(float)i/(float)steps;
        renderer_box(r,sg_v3(sg_lerp(a.x,b.x,t),sg_lerp(a.y,b.y,t),sg_lerp(a.z,b.z,t)),sg_v3(radius*2,radius*2,radius*2),color);
    }
}

void renderer_rect(Renderer *r, int x, int y, int w, int h, uint32_t color) {
    if (!r || !r->pixels || w<=0 || h<=0) return;
    renderer_flush(r);
    int x0=x<0?0:x, y0=y<0?0:y, x1=x+w, y1=y+h;
    if(x1>r->width)x1=r->width;
    if(y1>r->height)y1=r->height;
    for(int yy=y0*r->ss;yy<y1*r->ss;yy++) {
        uint32_t *row=r->pixels+(size_t)yy*r->pw;
        for(int xx=x0*r->ss;xx<x1*r->ss;xx++) row[xx]=color;
    }
}

void renderer_line2(Renderer *r, int x0, int y0, int x1, int y1, uint32_t color) {
    int dx=abs(x1-x0), sx=x0<x1?1:-1, dy=-abs(y1-y0), sy=y0<y1?1:-1, err=dx+dy;
    for(;;) {
        renderer_rect(r,x0,y0,1,1,color);
        if(x0==x1&&y0==y1)break;
        int e2=2*err; if(e2>=dy){err+=dy;x0+=sx;} if(e2<=dx){err+=dx;y0+=sy;}
    }
}

void renderer_circle(Renderer *r, int cx, int cy, int radius, uint32_t color) {
    if(radius<1)return;
    for(int y=-radius;y<=radius;y++) {
        int x=(int)sqrtf((float)(radius*radius-y*y));
        renderer_line2(r,cx-x,cy+y,cx+x,cy+y,color);
    }
}

bool renderer_write_ppm(const Renderer *r, const char *path) {
    if(!r||!r->pixels||!path)return false;
    FILE *f=fopen(path,"wb"); if(!f)return false;
    fprintf(f,"P6\n%d %d\n255\n",r->pw,r->ph);
    for(size_t i=0,n=(size_t)r->pw*r->ph;i<n;i++) {
        unsigned char rgb[3]={(unsigned char)GET_R(r->pixels[i]),(unsigned char)GET_G(r->pixels[i]),(unsigned char)GET_B(r->pixels[i])};
        if(fwrite(rgb,1,3,f)!=3){fclose(f);return false;}
    }
    fclose(f); return true;
}
