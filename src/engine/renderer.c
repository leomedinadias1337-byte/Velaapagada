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

bool renderer_init(Renderer *r, int width, int height) {
    if (!r || width < 64 || height < 48 || width > 1920 || height > 1080) return false;
    memset(r, 0, sizeof(*r));
    r->width = width;
    r->height = height;
    size_t count = (size_t)width * (size_t)height;
    r->pixels = (uint32_t *)malloc(count * sizeof(uint32_t));
    r->depth = (float *)malloc(count * sizeof(float));
    if (!r->pixels || !r->depth) {
        renderer_destroy(r);
        return false;
    }
    return true;
}

void renderer_destroy(Renderer *r) {
    if (!r) return;
    free(r->pixels);
    free(r->depth);
    memset(r, 0, sizeof(*r));
}

void renderer_sky(Renderer *r, bool red_tint) {
    uint32_t top = red_tint ? RGB(21,9,12) : RGB(8,13,19);
    uint32_t horizon = red_tint ? RGB(48,20,18) : RGB(23,31,35);
    for (int y = 0; y < r->height; ++y) {
        float t = (float)y / (float)r->height;
        uint32_t c = mix_color(top, horizon, sg_clampf(t * 1.7f, 0, 1));
        for (int x = 0; x < r->width; ++x) r->pixels[y*r->width+x] = c;
    }
    /* Sparse cold stars; fixed positions avoid frame-to-frame shimmer. */
    for (int i = 0; i < 38; ++i) {
        int x = (i * 73 + (i*i*11)) % r->width;
        int y = (i * 29 + 7) % (r->height / 3);
        if ((i % 3) == 0) renderer_rect(r, x, y, 1, 1, RGB(83,91,93));
    }
}

void renderer_begin(Renderer *r, Vec3 camera, float yaw, float pitch, bool flashlight) {
    if (!r || !r->pixels) return;
    r->camera = camera;
    r->yaw = yaw;
    r->pitch = pitch;
    r->flashlight = flashlight;
    r->flash_power = flashlight ? 1.0f : 0.0f;
    renderer_sky(r, false);
    size_t n = (size_t)r->width * (size_t)r->height;
    for (size_t i = 0; i < n; ++i) r->depth[i] = 1.0e9f;
}

typedef struct { float x, y, z; } CameraVertex;

static inline float edgef(float ax,float ay,float bx,float by,float px,float py) {
    return (px-ax)*(by-ay) - (py-ay)*(bx-ax);
}

static CameraVertex world_to_camera(const Renderer *r, Vec3 p) {
    float dx = p.x - r->camera.x;
    float dy = p.y - r->camera.y;
    float dz = p.z - r->camera.z;
    float cy = cosf(r->yaw), syaw = sinf(r->yaw);
    float lx = dx * cy - dz * syaw;
    float lz = dx * syaw + dz * cy;
    float cp = cosf(r->pitch), sp = sinf(r->pitch);
    CameraVertex out;
    out.x = lx;
    out.y = dy * cp - lz * sp;
    out.z = dy * sp + lz * cp;
    return out;
}

static CameraVertex camera_lerp(CameraVertex a, CameraVertex b, float t) {
    CameraVertex o={sg_lerp(a.x,b.x,t),sg_lerp(a.y,b.y,t),sg_lerp(a.z,b.z,t)};
    return o;
}

static void raster_screen_triangle(Renderer *r,
                                   float ax,float ay,float az,
                                   float bx,float by,float bz,
                                   float cx,float cy,float cz,
                                   uint32_t color) {
    float area = edgef(ax,ay,bx,by,cx,cy);
    if (fabsf(area) < 0.0001f) return;
    int minx = (int)floorf(fminf(ax, fminf(bx,cx)));
    int maxx = (int)ceilf(fmaxf(ax, fmaxf(bx,cx)));
    int miny = (int)floorf(fminf(ay, fminf(by,cy)));
    int maxy = (int)ceilf(fmaxf(ay, fmaxf(by,cy)));
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= r->width) maxx = r->width-1;
    if (maxy >= r->height) maxy = r->height-1;
    if (minx > maxx || miny > maxy) return;
    float inv_area = 1.0f/area;
    for (int y=miny; y<=maxy; ++y) {
        for (int x=minx; x<=maxx; ++x) {
            float px=(float)x+0.5f, py=(float)y+0.5f;
            float w0=edgef(bx,by,cx,cy,px,py)*inv_area;
            float w1=edgef(cx,cy,ax,ay,px,py)*inv_area;
            float w2=1.0f-w0-w1;
            if (w0 < -0.0001f || w1 < -0.0001f || w2 < -0.0001f) continue;
            float z = w0*az + w1*bz + w2*cz;
            size_t idx=(size_t)y*(size_t)r->width+(size_t)x;
            if (z < r->depth[idx]) {
                r->depth[idx]=z;
                r->pixels[idx]=color;
            }
        }
    }
}

static void project_camera(const Renderer *r, CameraVertex p, float *sx, float *sy) {
    const float focal = (float)r->height * 0.82f;
    *sx = (float)r->width * 0.5f + (p.x / p.z) * focal;
    *sy = (float)r->height * 0.52f - (p.y / p.z) * focal;
}

void renderer_triangle(Renderer *r, Vec3 a, Vec3 b, Vec3 c, uint32_t color) {
    if(!r||!r->pixels)return;
    /* Flat shading from world-space face normal and the flashlight cone. */
    Vec3 u = sg_v3(b.x-a.x,b.y-a.y,b.z-a.z);
    Vec3 v = sg_v3(c.x-a.x,c.y-a.y,c.z-a.z);
    Vec3 n = sg_v3(u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z, u.x*v.y-u.y*v.x);
    float nl = sqrtf(n.x*n.x+n.y*n.y+n.z*n.z);
    float diffuse = 0.0f;
    if (nl > 0.0001f) {
        n.x/=nl; n.y/=nl; n.z/=nl;
        diffuse = fmaxf(0.0f, n.x*(-0.28f) + n.y*0.86f + n.z*(-0.42f));
    }
    float cxw=(a.x+b.x+c.x)/3.0f, cyw=(a.y+b.y+c.y)/3.0f, czw=(a.z+b.z+c.z)/3.0f;
    float dx=cxw-r->camera.x, dy=cyw-r->camera.y, dz=czw-r->camera.z;
    float dist=sqrtf(dx*dx+dy*dy+dz*dz);
    float invd = dist > 0.001f ? 1.0f/dist : 0.0f;
    float forward = (dx*sinf(r->yaw) + dz*cosf(r->yaw)) * invd;
    float flash = 0.0f;
    if (r->flashlight && forward > 0.70f && dist < 34.0f) {
        float cone = sg_clampf((forward-0.70f)/0.30f,0,1);
        float range = 1.0f - dist/34.0f;
        flash = cone * range * 1.15f;
    }
    float brightness = 0.44f + diffuse*0.43f + flash;
    if (brightness > 1.45f) brightness = 1.45f;
    if (dist > 65.0f && flash < 0.01f) brightness *= 0.85f;
    int sr=(int)(GET_R(color)*brightness), sg=(int)(GET_G(color)*brightness), sb=(int)(GET_B(color)*brightness);
    if(sr>255)sr=255;
    if(sg>255)sg=255;
    if(sb>255)sb=255;
    uint32_t shaded = RGB(sr,sg,sb);
    float fog = sg_clampf((dist - 32.0f)/105.0f, 0.0f, 0.78f);
    if (flash > 0.2f) fog *= 0.48f;
    shaded = mix_color(shaded, RGB(14,20,22), fog);

    /* Near-plane clipping: never discard an entire terrain polygon just
       because one corner crosses the camera. This keeps the ground continuous. */
    CameraVertex input[3]={world_to_camera(r,a),world_to_camera(r,b),world_to_camera(r,c)};
    CameraVertex poly[5];
    int count=0;
    const float near_z=0.18f;
    for(int i=0;i<3;i++) {
        CameraVertex cur=input[i], prev=input[(i+2)%3];
        bool cur_in=cur.z>=near_z, prev_in=prev.z>=near_z;
        if(cur_in!=prev_in) {
            float t=(near_z-prev.z)/(cur.z-prev.z);
            if(count<5)poly[count++]=camera_lerp(prev,cur,t);
        }
        if(cur_in && count<5)poly[count++]=cur;
    }
    if(count<3)return;
    for(int i=1;i<count-1;i++) {
        CameraVertex p0=poly[0],p1=poly[i],p2=poly[i+1];
        float ax,ay,bx,by,cx,cy;
        project_camera(r,p0,&ax,&ay);
        project_camera(r,p1,&bx,&by);
        project_camera(r,p2,&cx,&cy);
        raster_screen_triangle(r,ax,ay,p0.z,bx,by,p1.z,cx,cy,p2.z,shaded);
    }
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
    int x0=x<0?0:x, y0=y<0?0:y, x1=x+w, y1=y+h;
    if(x1>r->width)x1=r->width;
    if(y1>r->height)y1=r->height;
    for(int yy=y0;yy<y1;yy++) {
        uint32_t *row=r->pixels+(size_t)yy*r->width;
        for(int xx=x0;xx<x1;xx++) row[xx]=color;
    }
}

void renderer_line2(Renderer *r, int x0, int y0, int x1, int y1, uint32_t color) {
    int dx=abs(x1-x0), sx=x0<x1?1:-1, dy=-abs(y1-y0), sy=y0<y1?1:-1, err=dx+dy;
    for(;;) {
        if(x0>=0&&x0<r->width&&y0>=0&&y0<r->height) r->pixels[(size_t)y0*r->width+x0]=color;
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
    fprintf(f,"P6\n%d %d\n255\n",r->width,r->height);
    for(size_t i=0,n=(size_t)r->width*r->height;i<n;i++) {
        unsigned char rgb[3]={(unsigned char)GET_R(r->pixels[i]),(unsigned char)GET_G(r->pixels[i]),(unsigned char)GET_B(r->pixels[i])};
        if(fwrite(rgb,1,3,f)!=3){fclose(f);return false;}
    }
    fclose(f); return true;
}
