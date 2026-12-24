#include "engine.h"
#include <math.h>
#include <stdlib.h>

#define C(r,g,b) ((((uint32_t)(r)&255u)<<16) | (((uint32_t)(g)&255u)<<8) | ((uint32_t)(b)&255u))

static const FragmentSite sites[FRAGMENT_COUNT] = {
    {  34.0f, -18.0f, "ACAMPAMENTO", "Uma fogueira apagada e marcas de passos que terminam no nada." },
    { -44.0f, -27.0f, "PONTE DO RIACHO", "A agua passa por baixo da ponte. Ha um simbolo riscado na madeira." },
    {  70.0f,  54.0f, "TORRE DE VIGIA", "Do alto, a floresta parece repetir o mesmo caminho." },
    { -78.0f,  41.0f, "PEDREIRA", "As pedras foram empilhadas formando uma seta para o norte." },
    {  49.0f, 111.0f, "LAGO ESCURO", "O reflexo mostra uma figura que nao esta na margem." },
    {  -8.0f, -88.0f, "POSTO FLORESTAL", "O mapa de evacuacao foi arrancado da parede." },
    { 101.0f, -25.0f, "AREA DE CORTE", "Alguem marcou a rota de saida sobre um tronco." }
};

static Tree trees[MAX_TREES];
static int tree_count = 0;
static bool trees_ready = false;

const FragmentSite *world_fragment_sites(void) { return sites; }

float world_height(float x, float z) {
    float h = 1.45f*sinf(x*0.035f) + 1.85f*cosf(z*0.027f) + 0.95f*sinf((x+z)*0.052f);
    h += 0.55f*cosf((x-z)*0.081f);
    /* A low, shallow drainage channel meanders through the western forest. */
    float creek_x = -43.0f + 5.5f*sinf(z*0.025f);
    float d = fabsf(x-creek_x);
    if (d < 7.0f) h -= (1.0f-d/7.0f)*0.72f;
    /* Slightly raised natural banks around the lake. */
    float lake_d = sqrtf(sg_sq(x-49.0f)+sg_sq(z-111.0f));
    if(lake_d<19.0f) h -= (1.0f-lake_d/19.0f)*0.22f;
    return h;
}

static unsigned int rng_state = 0x51E7F00Du;
static unsigned int next_u32(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}
static float randf(float a, float b) {
    float t=(float)(next_u32() & 0x00ffffffu)/16777215.0f;
    return a+(b-a)*t;
}

static float dist_segment_sq(float px,float pz,float ax,float az,float bx,float bz) {
    float dx=bx-ax,dz=bz-az;
    float l=dx*dx+dz*dz;
    if(l<0.0001f)return sg_dist2(px,pz,ax,az);
    float t=((px-ax)*dx+(pz-az)*dz)/l;
    t=sg_clampf(t,0,1);
    return sg_dist2(px,pz,ax+dx*t,az+dz*t);
}

static void build_trees(void) {
    if(trees_ready)return;
    rng_state=0x51E7F00Du;
    tree_count=0;
    int attempts=0;
    while(tree_count<MAX_TREES && attempts<MAX_TREES*9) {
        attempts++;
        float x=randf(-137.0f,137.0f), z=randf(-132.0f,170.0f);
        bool safe=false;
        /* Give the cabin, landmarks and trails enough breathing room. */
        if(sg_dist2(x,z,0,0)<225.0f) safe=true;
        if(sg_dist2(x,z,0,18)<100.0f) safe=true;
        if(sg_dist2(x,z,0,158)<180.0f) safe=true;
        for(int i=0;i<FRAGMENT_COUNT;i++) if(sg_dist2(x,z,sites[i].x,sites[i].z)<145.0f) safe=true;
        if(dist_segment_sq(x,z,0,8,34,-18)<18.0f) safe=true;
        if(dist_segment_sq(x,z,0,8,-44,-27)<18.0f) safe=true;
        if(dist_segment_sq(x,z,0,8,70,54)<20.0f) safe=true;
        if(dist_segment_sq(x,z,0,8,-78,41)<20.0f) safe=true;
        if(dist_segment_sq(x,z,0,8,49,111)<22.0f) safe=true;
        if(dist_segment_sq(x,z,0,8,-8,-88)<18.0f) safe=true;
        if(dist_segment_sq(x,z,0,8,101,-25)<20.0f) safe=true;
        if(safe)continue;
        Tree *t=&trees[tree_count++];
        t->x=x; t->z=z;
        t->height=randf(6.0f,11.0f);
        t->radius=randf(1.25f,2.35f);
        t->seed=next_u32();
    }
    trees_ready=true;
}

static void quad(Renderer *r, Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint32_t color) {
    renderer_triangle(r,a,b,c,color);
    renderer_triangle(r,a,c,d,color);
}

static void beam(Renderer *r, Vec3 a, Vec3 b, float thickness, uint32_t color) {
    renderer_line3(r,a,b,thickness*0.5f,color);
}

static void render_terrain(Renderer *r) {
    const int nx=38, nz=40;
    const float minx=-145.0f,maxx=145.0f,minz=-145.0f,maxz=180.0f;
    for(int iz=0;iz<nz;iz++) {
        float z0=minz+(maxz-minz)*(float)iz/(float)nz;
        float z1=minz+(maxz-minz)*(float)(iz+1)/(float)nz;
        for(int ix=0;ix<nx;ix++) {
            float x0=minx+(maxx-minx)*(float)ix/(float)nx;
            float x1=minx+(maxx-minx)*(float)(ix+1)/(float)nx;
            Vec3 a=sg_v3(x0,world_height(x0,z0),z0);
            Vec3 b=sg_v3(x1,world_height(x1,z0),z0);
            Vec3 c=sg_v3(x1,world_height(x1,z1),z1);
            Vec3 d=sg_v3(x0,world_height(x0,z1),z1);
            float variation=sinf((x0+x1+z0+z1)*0.071f) + 0.45f*cosf((x0-z0)*0.093f);
            int green=(int)(46.0f+variation*8.0f);
            int red=(int)(22.0f+variation*2.0f);
            int blue=(int)(25.0f+variation*3.0f);
            uint32_t col=C(red,green,blue);
            quad(r,a,b,c,d,col);
        }
    }
}

static void render_road_segment(Renderer *r,float ax,float az,float bx,float bz,float width) {
    float dx=bx-ax,dz=bz-az;
    float len=sqrtf(dx*dx+dz*dz); if(len<0.1f)return;
    float px=-dz/len*width*0.5f,pz=dx/len*width*0.5f;
    Vec3 a=sg_v3(ax+px,world_height(ax+px,az+pz)+0.10f,az+pz);
    Vec3 b=sg_v3(ax-px,world_height(ax-px,az-pz)+0.10f,az-pz);
    Vec3 c=sg_v3(bx-px,world_height(bx-px,bz-pz)+0.10f,bz-pz);
    Vec3 d=sg_v3(bx+px,world_height(bx+px,bz+pz)+0.10f,bz+pz);
    quad(r,a,b,c,d,C(82,73,57));
    /* A broken, darker center line adds readable trail wear. */
    Vec3 m0=sg_v3(sg_lerp(ax,bx,0.42f),world_height(sg_lerp(ax,bx,0.42f),sg_lerp(az,bz,0.42f))+0.12f,sg_lerp(az,bz,0.42f));
    Vec3 m1=sg_v3(sg_lerp(ax,bx,0.58f),world_height(sg_lerp(ax,bx,0.58f),sg_lerp(az,bz,0.58f))+0.12f,sg_lerp(az,bz,0.58f));
    beam(r,m0,m1,0.055f,C(35,33,29));
}

static void render_trails(Renderer *r) {
    /* Branching trails, intentionally curved and asymmetrical. */
    render_road_segment(r,0,8,8,1,3.8f);
    render_road_segment(r,8,1,22,-10,3.6f);
    render_road_segment(r,22,-10,34,-18,3.5f);
    render_road_segment(r,0,8,-12,1,3.8f);
    render_road_segment(r,-12,1,-31,-15,3.5f);
    render_road_segment(r,-31,-15,-44,-27,3.4f);
    render_road_segment(r,0,8,20,18,3.8f);
    render_road_segment(r,20,18,48,39,3.7f);
    render_road_segment(r,48,39,70,54,3.5f);
    render_road_segment(r,0,8,-28,20,3.7f);
    render_road_segment(r,-28,20,-56,31,3.6f);
    render_road_segment(r,-56,31,-78,41,3.5f);
    render_road_segment(r,0,8,17,40,3.6f);
    render_road_segment(r,17,40,37,77,3.5f);
    render_road_segment(r,37,77,49,111,3.6f);
    render_road_segment(r,0,8,-7,-31,3.6f);
    render_road_segment(r,-7,-31,-8,-88,3.5f);
    render_road_segment(r,0,8,37,-5,3.6f);
    render_road_segment(r,37,-5,72,-15,3.5f);
    render_road_segment(r,72,-15,101,-25,3.4f);
    render_road_segment(r,0,8,0,40,4.0f);
    /* a estrada termina na varanda da cabana */
    render_road_segment(r,0,8,0,5.6f,4.0f);
    render_road_segment(r,0,40,-3,91,3.5f);
    render_road_segment(r,-3,91,0,158,4.2f);
}

static void render_creek(Renderer *r) {
    /* Meandering, shallow water ribbon in the west. */
    for(int i=0;i<18;i++) {
        float z0=-110.0f+i*9.2f, z1=z0+9.4f;
        float x0=-43.0f+5.5f*sinf(z0*0.025f), x1=-43.0f+5.5f*sinf(z1*0.025f);
        float w=2.0f;
        Vec3 a=sg_v3(x0-w,world_height(x0-w,z0)+0.11f,z0);
        Vec3 b=sg_v3(x0+w,world_height(x0+w,z0)+0.11f,z0);
        Vec3 c=sg_v3(x1+w,world_height(x1+w,z1)+0.11f,z1);
        Vec3 d=sg_v3(x1-w,world_height(x1-w,z1)+0.11f,z1);
        quad(r,a,b,c,d,C(25,53,62));
    }
    /* Lake surface is a broad, low polygonal oval. */
    float cx=49.0f,cz=111.0f,rx=15.0f,rz=10.0f;
    Vec3 center=sg_v3(cx,world_height(cx,cz)+0.15f,cz);
    for(int i=0;i<12;i++) {
        float a0=(float)i*2*PI_F/12, a1=(float)(i+1)*2*PI_F/12;
        Vec3 p0=sg_v3(cx+cosf(a0)*rx,center.y+0.03f,cz+sinf(a0)*rz);
        Vec3 p1=sg_v3(cx+cosf(a1)*rx,center.y+0.03f,cz+sinf(a1)*rz);
        renderer_triangle(r,center,p0,p1,C(22,48,58));
    }
}

static void render_tree(Renderer *r,const Tree *t,float d2) {
    int sides=d2<20.0f*20.0f?9:(d2<40.0f*40.0f?6:4);
    float ground=world_height(t->x,t->z);
    float h=t->height, rad=t->radius;
    uint32_t bark=(t->seed&1u)?C(52,38,29):C(61,43,32);
    uint32_t leaf=(t->seed&2u)?C(24,48,31):C(29,55,34);
    uint32_t leaf2=(t->seed&4u)?C(34,63,39):C(21,43,31);
    renderer_cylinder(r,t->x,ground,t->z,rad*0.20f,h*0.35f,bark,sides);
    renderer_cone(r,t->x,ground+h*0.16f,t->z,rad,h*0.51f,leaf,sides);
    renderer_cone(r,t->x,ground+h*0.39f,t->z,rad*0.78f,h*0.45f,leaf2,sides);
    renderer_cone(r,t->x,ground+h*0.60f,t->z,rad*0.52f,h*0.39f,leaf,sides);
}

static void render_underbrush(Renderer *r) {
    for(int i=0;i<tree_count;i++) {
        const Tree *t=&trees[i];
        if((t->seed%3u)!=0u)continue;
        if(sg_dist2(t->x,t->z,r->camera.x,r->camera.z)>52.0f*52.0f)continue;
        float y=world_height(t->x,t->z);
        float ox=((float)((t->seed>>8)&255u)/255.0f-0.5f)*2.2f;
        float oz=((float)((t->seed>>16)&255u)/255.0f-0.5f)*2.2f;
        float scale=0.45f+(float)(t->seed%5u)*0.12f;
        uint32_t leaf=(t->seed&8u)?C(33,61,36):C(26,52,32);
        renderer_cone(r,t->x+ox,y,t->z+oz,scale,0.8f+scale*0.45f,leaf,5);
        if((t->seed&16u)!=0u)
            renderer_cone(r,t->x-ox*0.6f,y,t->z+oz*0.7f,scale*0.65f,0.65f, C(38,67,39),5);
    }
}

static void render_cabin(Renderer *r,const Game *g) {
    float x=0,z=0,y=world_height(0,0);
    uint32_t timber=C(75,48,35), dark=C(38,28,24), roof=C(42,35,31), trim=C(106,72,48);
    /* Floor and interior objects. */
    renderer_box(r,sg_v3(x,y+0.12f,z),sg_v3(13.8f,0.25f,9.8f),C(69,49,35));
    renderer_box(r,sg_v3(2.4f,y+0.65f,0.7f),sg_v3(3.0f,1.0f,1.4f),C(57,43,34));
    renderer_box(r,sg_v3(2.4f,y+1.18f,0.7f),sg_v3(3.2f,0.12f,1.6f),C(91,66,43));
    renderer_box(r,sg_v3(-3.8f,y+0.48f,1.5f),sg_v3(2.0f,0.9f,1.2f),C(65,50,39));
    renderer_box(r,sg_v3(-3.8f,y+0.98f,1.5f),sg_v3(2.1f,0.12f,1.3f),C(91,67,47));
    /* Living-room rug, coffee table, radio and wall fireplace. */
    renderer_box(r,sg_v3(-0.5f,y+0.285f,1.1f),sg_v3(4.7f,0.06f,3.1f),C(55,48,38));
    renderer_box(r,sg_v3(-0.5f,y+0.54f,1.1f),sg_v3(1.9f,0.48f,1.0f),C(79,57,40));
    renderer_box(r,sg_v3(-0.5f,y+0.80f,1.1f),sg_v3(2.0f,0.08f,1.1f),C(104,75,48));
    renderer_box(r,sg_v3(-5.4f,y+1.05f,-4.35f),sg_v3(2.1f,2.0f,0.45f),C(40,31,28));
    renderer_box(r,sg_v3(-5.4f,y+0.72f,-4.08f),sg_v3(1.2f,0.85f,0.12f),C(9,10,10));
    renderer_box(r,sg_v3(-2.9f,y+1.12f,-2.35f),sg_v3(0.9f,0.42f,0.55f),C(47,43,35));
    renderer_box(r,sg_v3(-2.9f,y+1.37f,-2.35f),sg_v3(0.75f,0.08f,0.48f),C(80,73,57));
    /* Back and side walls. */
    renderer_box(r,sg_v3(0,y+1.55f,-4.85f),sg_v3(13.8f,3.0f,0.35f),timber);
    renderer_box(r,sg_v3(-6.8f,y+1.55f,0),sg_v3(0.35f,3.0f,9.8f),timber);
    renderer_box(r,sg_v3(6.8f,y+1.55f,0),sg_v3(0.35f,3.0f,9.8f),timber);
    /* Interior partitions define living room, kitchen, bedroom and bathroom. */
    renderer_box(r,sg_v3(-5.35f,y+1.38f,-1.50f),sg_v3(2.5f,2.65f,0.18f),timber);
    renderer_box(r,sg_v3(0.0f,y+1.38f,-1.50f),sg_v3(3.9f,2.65f,0.18f),timber);
    renderer_box(r,sg_v3(5.35f,y+1.38f,-1.50f),sg_v3(2.5f,2.65f,0.18f),timber);
    renderer_box(r,sg_v3(0.0f,y+1.35f,-2.10f),sg_v3(0.18f,2.6f,1.2f),timber);
    renderer_box(r,sg_v3(0.0f,y+1.35f,-4.05f),sg_v3(0.18f,2.6f,1.2f),timber);
    renderer_box(r,sg_v3(-4.70f,y+1.35f,-2.10f),sg_v3(0.16f,2.6f,1.2f),timber);
    renderer_box(r,sg_v3(-4.70f,y+1.35f,-4.12f),sg_v3(0.16f,2.6f,1.05f),timber);
    /* Front wall leaves a real doorway, not a sealed box. */
    renderer_box(r,sg_v3(-4.1f,y+1.55f,4.85f),sg_v3(5.6f,3.0f,0.35f),timber);
    renderer_box(r,sg_v3(4.1f,y+1.55f,4.85f),sg_v3(5.6f,3.0f,0.35f),timber);
    renderer_box(r,sg_v3(0,y+2.77f,4.85f),sg_v3(2.7f,0.56f,0.35f),timber);
    if(g->door_open) {
        renderer_box(r,sg_v3(-2.0f,y+1.25f,5.05f),sg_v3(0.12f,2.45f,2.2f),dark);
    } else {
        renderer_box(r,sg_v3(0,y+1.25f,5.02f),sg_v3(2.35f,2.45f,0.16f),C(54,35,28));
        renderer_box(r,sg_v3(0.72f,y+1.25f,5.12f),sg_v3(0.08f,0.12f,0.08f),C(174,130,64));
    }
    /* Window frames and dull glass. */
    renderer_box(r,sg_v3(-4.0f,y+1.95f,5.04f),sg_v3(1.55f,1.0f,0.07f),C(24,38,42));
    renderer_box(r,sg_v3(4.0f,y+1.95f,5.04f),sg_v3(1.55f,1.0f,0.07f),C(24,38,42));
    renderer_box(r,sg_v3(-4.0f,y+1.95f,5.12f),sg_v3(0.06f,1.0f,0.04f),trim);
    renderer_box(r,sg_v3(4.0f,y+1.95f,5.12f),sg_v3(0.06f,1.0f,0.04f),trim);
    /* Telhado fechado: duas aguas sobre o topo das paredes, com empenas nas pontas. */
    {
        const float eave=3.05f, ridge_y=4.45f, zf=5.3f, zb=-5.3f, xe=7.3f;
        Vec3 rb=sg_v3(0,y+ridge_y,zb), rf=sg_v3(0,y+ridge_y,zf);
        quad(r,sg_v3(-xe,y+eave,zb),rb,rf,sg_v3(-xe,y+eave,zf),roof);
        quad(r,sg_v3(xe,y+eave,zb),sg_v3(xe,y+eave,zf),rf,rb,roof);
        renderer_triangle(r,sg_v3(-xe,y+eave,zf),sg_v3(xe,y+eave,zf),rf,dark);
        renderer_triangle(r,sg_v3(-xe,y+eave,zb),rb,sg_v3(xe,y+eave,zb),dark);
    }
    /* Porch steps and railing. */
    renderer_box(r,sg_v3(0,y+0.22f,6.05f),sg_v3(4.0f,0.35f,1.9f),C(68,48,34));
    beam(r,sg_v3(-2.3f,y+0.6f,6.7f),sg_v3(-2.3f,y+1.0f,6.7f),0.14f,trim);
    beam(r,sg_v3(2.3f,y+0.6f,6.7f),sg_v3(2.3f,y+1.0f,6.7f),0.14f,trim);
    beam(r,sg_v3(-2.3f,y+1.0f,6.7f),sg_v3(2.3f,y+1.0f,6.7f),0.12f,trim);
    /* The clue desk and paper remain visible inside. */
    renderer_box(r,sg_v3(2.3f,y+1.36f,0.7f),sg_v3(1.25f,0.035f,0.84f),C(184,166,126));
    renderer_box(r,sg_v3(2.3f,y+1.39f,0.7f),sg_v3(0.52f,0.025f,0.68f),C(202,192,158));
    /* Kitchen: counter, sink, stove, fridge and hanging cupboards. */
    renderer_box(r,sg_v3(-3.1f,y+0.72f,-3.45f),sg_v3(2.8f,1.25f,1.0f),C(66,49,36));
    renderer_box(r,sg_v3(-3.1f,y+1.38f,-3.45f),sg_v3(3.0f,0.12f,1.1f),C(129,111,82));
    renderer_box(r,sg_v3(-3.75f,y+1.48f,-3.45f),sg_v3(0.78f,0.035f,0.58f),C(28,43,45));
    renderer_box(r,sg_v3(-2.25f,y+1.48f,-3.45f),sg_v3(0.78f,0.035f,0.58f),C(19,20,19));
    renderer_box(r,sg_v3(-5.95f,y+1.35f,-2.35f),sg_v3(0.9f,2.6f,1.25f),C(71,75,70));
    renderer_box(r,sg_v3(-3.2f,y+2.35f,-4.35f),sg_v3(2.6f,0.75f,0.25f),C(77,55,39));
    /* Bedroom: bed, mattress, pillow, nightstand and wardrobe. */
    renderer_box(r,sg_v3(3.75f,y+0.48f,-3.15f),sg_v3(3.2f,0.45f,2.5f),C(67,48,34));
    renderer_box(r,sg_v3(3.75f,y+0.76f,-3.15f),sg_v3(3.05f,0.24f,2.35f),C(132,125,105));
    renderer_box(r,sg_v3(3.75f,y+0.92f,-4.0f),sg_v3(1.0f,0.22f,0.68f),C(183,175,148));
    renderer_box(r,sg_v3(5.9f,y+1.25f,-2.1f),sg_v3(0.85f,2.4f,1.2f),C(66,47,34));
    renderer_box(r,sg_v3(5.9f,y+2.5f,-2.1f),sg_v3(0.95f,0.16f,1.3f),C(91,65,43));
    renderer_box(r,sg_v3(5.75f,y+0.65f,-4.1f),sg_v3(0.8f,0.9f,0.7f),C(77,57,42));
    /* Bathroom: bath, basin and toilet in the partitioned nook. */
    renderer_box(r,sg_v3(-5.65f,y+0.38f,-3.55f),sg_v3(1.5f,0.55f,2.0f),C(103,112,107));
    renderer_box(r,sg_v3(-5.65f,y+0.72f,-3.55f),sg_v3(1.35f,0.12f,1.8f),C(161,164,148));
    renderer_box(r,sg_v3(-5.35f,y+0.45f,-2.05f),sg_v3(0.65f,0.55f,0.75f),C(149,148,131));
    /* A framed portrait and a dangling ceiling lamp complete the lived-in look. */
    renderer_box(r,sg_v3(4.7f,y+2.2f,4.63f),sg_v3(0.95f,0.85f,0.045f),C(91,68,47));
    renderer_box(r,sg_v3(4.7f,y+2.2f,4.59f),sg_v3(0.72f,0.62f,0.035f),C(40,46,42));
    beam(r,sg_v3(-0.2f,y+3.0f,1.0f),sg_v3(-0.2f,y+2.15f,1.0f),0.035f,C(39,35,29));
    renderer_box(r,sg_v3(-0.2f,y+2.05f,1.0f),sg_v3(0.38f,0.18f,0.38f),C(151,132,82));
}

static void render_site(Renderer *r,int i) {
    const FragmentSite *s=&sites[i];
    float x=s->x,z=s->z,y=world_height(x,z);
    switch(i) {
        case 0: /* campsite */
            renderer_box(r,sg_v3(x,y+0.2f,z),sg_v3(2.6f,0.4f,2.2f),C(57,43,31));
            /* Tent: two triangular sides and a dark entrance. */
            renderer_triangle(r,sg_v3(x-3,y+0.1f,z+2),sg_v3(x,y+2.8f,z+2),sg_v3(x+3,y+0.1f,z+2),C(76,64,48));
            renderer_triangle(r,sg_v3(x-3,y+0.1f,z-2),sg_v3(x+3,y+0.1f,z-2),sg_v3(x,y+2.8f,z-2),C(65,54,42));
            renderer_box(r,sg_v3(x,y+0.45f,z),sg_v3(5.5f,0.15f,0.15f),C(65,43,29));
            renderer_box(r,sg_v3(x+0.8f,y+0.22f,z+2.3f),sg_v3(0.8f,0.35f,0.8f),C(41,35,29));
            break;
        case 1: /* creek bridge */
            renderer_box(r,sg_v3(x,y+0.35f,z),sg_v3(7.4f,0.35f,3.1f),C(86,62,39));
            for(int k=0;k<5;k++) renderer_box(r,sg_v3(x-2.8f+k*1.4f,y+0.56f,z),sg_v3(1.25f,0.08f,3.0f),C(113,78,45));
            beam(r,sg_v3(x-3.4f,y+1.0f,z-1.2f),sg_v3(x+3.4f,y+1.0f,z-1.2f),0.16f,C(63,48,34));
            beam(r,sg_v3(x-3.4f,y+1.0f,z+1.2f),sg_v3(x+3.4f,y+1.0f,z+1.2f),0.16f,C(63,48,34));
            break;
        case 2: /* watch tower */
            for(int sx=-1;sx<=1;sx+=2) for(int sz=-1;sz<=1;sz+=2) {
                Vec3 a=sg_v3(x+sx*1.5f,y,z+sz*1.5f), b=sg_v3(x+sx*0.9f,y+8.0f,z+sz*0.9f);
                beam(r,a,b,0.18f,C(78,55,37));
            }
            renderer_box(r,sg_v3(x,y+7.7f,z),sg_v3(4.1f,0.35f,4.1f),C(90,66,43));
            for(int k=-1;k<=1;k+=2) {
                beam(r,sg_v3(x-1.9f,y+9.1f,z+k*1.85f),sg_v3(x+1.9f,y+9.1f,z+k*1.85f),0.12f,C(89,66,45));
                beam(r,sg_v3(x+k*1.85f,y+9.1f,z-1.9f),sg_v3(x+k*1.85f,y+9.1f,z+1.9f),0.12f,C(89,66,45));
            }
            renderer_box(r,sg_v3(x,y+9.8f,z),sg_v3(2.4f,0.12f,2.4f),C(65,49,36));
            break;
        case 3: /* quarry */
            for(int k=0;k<9;k++) {
                float ox=(float)((k*7)%5)-2.0f, oz=(float)((k*11)%5)-2.0f;
                float sc=0.9f+(float)(k%3)*0.35f;
                renderer_box(r,sg_v3(x+ox,y+0.5f*sc,z+oz),sg_v3(1.8f*sc,1.2f*sc,1.5f*sc),C(65+k%3*4,67+k%2*5,62));
            }
            beam(r,sg_v3(x-5,y+0.3f,z-4),sg_v3(x+5,y+0.3f,z-4),0.12f,C(78,58,39));
            break;
        case 4: /* lake pier */
            for(int k=0;k<5;k++) renderer_box(r,sg_v3(x,y+0.35f,z-10.0f+k*1.7f),sg_v3(2.2f,0.2f,1.5f),C(91,68,45));
            for(int sx=-1;sx<=1;sx+=2) renderer_box(r,sg_v3(x+sx*0.8f,y+0.15f,z-7.0f),sg_v3(0.18f,0.8f,0.18f),C(72,53,36));
            break;
        case 5: /* ranger station */
            renderer_box(r,sg_v3(x,y+1.25f,z),sg_v3(8.0f,2.5f,6.5f),C(69,49,36));
            renderer_box(r,sg_v3(x,y+2.8f,z),sg_v3(8.8f,0.25f,7.2f),C(45,37,31));
            renderer_box(r,sg_v3(x,y+0.9f,z-3.28f),sg_v3(1.4f,1.8f,0.12f),C(35,29,25));
            renderer_box(r,sg_v3(x-2.2f,y+1.65f,z-3.31f),sg_v3(1.1f,0.9f,0.08f),C(22,37,42));
            break;
        case 6: /* logging area */
            for(int k=0;k<5;k++) {
                float zz=z-2.0f+k*0.9f;
                renderer_cylinder(r,x-1.4f,y+0.15f,zz,0.38f,3.8f,C(89,64,42),6);
                renderer_cylinder(r,x+1.4f,y+0.15f,zz+0.2f,0.34f,3.4f,C(77,55,38),6);
            }
            renderer_box(r,sg_v3(x+4.5f,y+0.6f,z),sg_v3(3.0f,1.2f,2.2f),C(66,57,42));
            break;
    }
}

static void render_fragment(Renderer *r,const Game *g,int i) {
    if(g->fragment_mask & (1u<<i))return;
    const FragmentSite *s=&sites[i];
    float y=world_height(s->x,s->z);
    renderer_box(r,sg_v3(s->x,y+0.58f,s->z),sg_v3(0.72f,0.88f,0.72f),C(53,47,37));
    renderer_box(r,sg_v3(s->x,y+1.05f,s->z),sg_v3(0.54f,0.045f,0.72f),C(193,184,151));
    renderer_line3(r,sg_v3(s->x-0.2f,y+1.08f,s->z-0.12f),sg_v3(s->x+0.19f,y+1.08f,s->z+0.12f),0.015f,C(86,77,61));
}

/* Caixa orientada pelo yaw do carro: lx/lz sao deslocamentos locais (lz = frente). */
static void car_box(Renderer *r,float x,float y,float z,float lx,float ly,float lz,
                    float sx,float sy,float sz,float yaw,uint32_t col) {
    float c=cosf(yaw), s=sinf(yaw);
    Vec3 p[8];
    for(int i=0;i<8;i++) {
        float dx=((i&1)?0.5f:-0.5f)*sx, dy=((i&2)?0.5f:-0.5f)*sy, dz=((i&4)?0.5f:-0.5f)*sz;
        float ux=lx+dx, uz=lz+dz;
        p[i]=sg_v3(x+ux*c+uz*s, y+ly+dy, z-ux*s+uz*c);
    }
    quad(r,p[0],p[1],p[3],p[2],col);
    quad(r,p[4],p[5],p[7],p[6],col);
    quad(r,p[0],p[2],p[6],p[4],col);
    quad(r,p[1],p[3],p[7],p[5],col);
    quad(r,p[0],p[1],p[5],p[4],col);
    quad(r,p[2],p[3],p[7],p[6],col);
}

static void render_crash_car(Renderer *r,const Game *g) {
    float x=g->car_x,z=g->car_z,y=world_height(x,z),yaw=g->car_yaw;
    car_box(r,x,y,z,0,0.72f,0,4.1f,1.0f,6.2f,yaw,C(53,58,57));
    car_box(r,x,y,z,0,1.42f,-0.25f,3.15f,0.95f,2.8f,yaw,C(27,41,45));
    car_box(r,x,y,z,0,1.18f,1.85f,4.2f,0.35f,1.1f,yaw,C(72,73,67));
    car_box(r,x,y,z,-2.0f,0.45f,-1.9f,0.45f,0.8f,0.7f,yaw,C(17,17,17));
    car_box(r,x,y,z,2.0f,0.45f,-1.9f,0.45f,0.8f,0.7f,yaw,C(17,17,17));
    car_box(r,x,y,z,-2.0f,0.45f,1.9f,0.45f,0.8f,0.7f,yaw,C(17,17,17));
    car_box(r,x,y,z,2.0f,0.45f,1.9f,0.45f,0.8f,0.7f,yaw,C(17,17,17));
}

static void render_exit(Renderer *r) {
    float z=158.0f,y=world_height(0,z);
    renderer_box(r,sg_v3(0,y+0.25f,z),sg_v3(7.0f,0.5f,3.0f),C(59,49,36));
    beam(r,sg_v3(-4,y+3.3f,z),sg_v3(4,y+3.3f,z),0.25f,C(78,58,40));
    beam(r,sg_v3(-4,y+0.2f,z),sg_v3(-4,y+3.3f,z),0.25f,C(78,58,40));
    beam(r,sg_v3(4,y+0.2f,z),sg_v3(4,y+3.3f,z),0.25f,C(78,58,40));
    renderer_box(r,sg_v3(0,y+2.45f,z-0.1f),sg_v3(5.0f,0.8f,0.2f),C(27,36,31));
}

void world_render(Renderer *r,const Game *g) {
    build_trees();
    render_terrain(r);
    render_creek(r);
    render_trails(r);
    render_exit(r);
    for(int i=0;i<FRAGMENT_COUNT;i++) render_site(r,i);
    render_cabin(r,g);
    /* Draw nearby trees only; the far forest dissolves naturally into fog. */
    float sy=sinf(r->yaw), cy=cosf(r->yaw);
    for(int i=0;i<tree_count;i++) {
        const Tree *t=&trees[i];
        float dx=t->x-r->camera.x, dz=t->z-r->camera.z, d2=dx*dx+dz*dz;
        float ahead=dx*sy+dz*cy, side=dx*cy-dz*sy;
        /* ignora o que esta atras ou fora da tela */
        if(d2<68.0f*68.0f && ahead>-3.0f && fabsf(side)<ahead*1.15f+5.0f) render_tree(r,t,d2);
    }
    render_underbrush(r);
    for(int i=0;i<FRAGMENT_COUNT;i++) render_fragment(r,g,i);
    render_crash_car(r,g);
}
