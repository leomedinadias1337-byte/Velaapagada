#include "engine.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define C(r,g,b) ((((uint32_t)(r)&255u)<<16) | (((uint32_t)(g)&255u)<<8) | ((uint32_t)(b)&255u))

static bool key_pressed(const InputState *in, Key k) { return in->pressed[k]; }
static bool key_down(const InputState *in, Key k) { return in->down[k]; }
static bool interact_pressed(const InputState *in) { return key_pressed(in,KEY_E) || in->pad_a; }
static bool cancel_pressed(const InputState *in) { return key_pressed(in,KEY_ESCAPE) || in->pad_b; }
static bool map_pressed(const InputState *in) { return key_pressed(in,KEY_M) || in->pad_y; }
static bool journal_pressed(const InputState *in) { return key_pressed(in,KEY_J) || in->pad_back; }
static bool pause_pressed(const InputState *in) { return key_pressed(in,KEY_ESCAPE) || in->pad_start; }
static bool flashlight_pressed(const InputState *in) { return key_pressed(in,KEY_F) || in->pad_x; }

static void set_message(Game *g,const char *s,float seconds) {
    if(!g||!s)return;
    snprintf(g->message,sizeof(g->message),"%s",s);
    g->message_timer=seconds;
}

void game_init(Game *g) {
    if(!g)return;
    memset(g,0,sizeof(*g));
    g->scene=SCENE_MENU;
    g->stamina=100.0f;
    g->flashlight_charge=100.0f;
    g->flashlight_on=true;
    g->show_controls=true;
    snprintf(g->message,sizeof(g->message),"APERTE A PARA INICIAR");
    g->message_timer=0;
}

void game_start(Game *g) {
    if(!g)return;
    memset(g,0,sizeof(*g));
    g->scene=SCENE_DRIVING;
    /* o carro comeca longe, na estrada do alto da serra, e desce ate a cabana */
    g->car_x=-1.6f; g->car_z=122.0f; g->car_yaw=PI_F;
    g->player_x=-1.6f; g->player_z=122.0f; g->player_yaw=PI_F;
    g->stamina=100.0f;
    g->flashlight_charge=100.0f;
    g->flashlight_on=true;
    g->show_controls=true;
    set_message(g,"ESTRADA DA SERRA - DIRIJA ATE A CABANA",5.0f);
}

bool game_has_all_fragments(const Game *g) {
    return g && (g->fragment_mask & ((1u<<FRAGMENT_COUNT)-1u)) == ((1u<<FRAGMENT_COUNT)-1u);
}

bool game_can_collect(const Game *g,int index) {
    if(!g||index<0||index>=FRAGMENT_COUNT)return false;
    if(!g->note_found)return false;
    if(g->fragment_mask & (1u<<index))return false;
    const FragmentSite *sites=world_fragment_sites();
    return sg_dist2(g->player_x,g->player_z,sites[index].x,sites[index].z)<2.8f*2.8f;
}

void game_collect_fragment(Game *g,int index) {
    if(!g||index<0||index>=FRAGMENT_COUNT)return;
    unsigned int bit=1u<<(unsigned int)index;
    if(g->fragment_mask&bit)return;
    g->fragment_mask|=bit;
    g->fragments++;
    const FragmentSite *sites=world_fragment_sites();
    char msg[160];
    snprintf(msg,sizeof(msg),"FRAGMENTO %d/7 - %s",g->fragments,sites[index].name);
    set_message(g,msg,4.0f);
    g->enemy_cooldown=0.0f;
    if(game_has_all_fragments(g)) {
        set_message(g,"MAPA COMPLETO. ENCONTRE A ESTRADA AO NORTE.",7.0f);
        g->enemy_cooldown=0.0f;
    }
}

static bool crosses_plane(float a,float b,float plane) {
    return (a<plane && b>=plane)||(a>plane && b<=plane);
}

static float plane_cross_value(float a0,float b0,float a1,float b1,float plane) {
    float den=b1-b0;
    if(fabsf(den)<0.00001f)return a0;
    float t=(plane-b0)/den;
    return a0+(a1-a0)*t;
}

static bool cabin_crossing_blocked(const Game *g,float ox,float oz,float nx,float nz) {
    const float left=-6.55f,right=6.55f,front=4.65f,back=-4.65f;
    /* Cabin interior is the rectangle between the front and rear wall planes. */
    bool old_in=(ox>left&&ox<right&&oz<front&&oz>back);
    bool new_in=(nx>left&&nx<right&&nz<front&&nz>back);
    if(old_in!=new_in) {
        if(!old_in&&new_in) {
            if(oz>=front && nz<front) {
                float cx=plane_cross_value(ox,oz,nx,nz,front);
                return !g->door_open || fabsf(cx)>1.25f;
            }
            return true; /* side and rear walls cannot be walked through */
        }
        if(old_in&&!new_in) {
            if(oz<=front && nz>front) {
                float cx=plane_cross_value(ox,oz,nx,nz,front);
                return !g->door_open || fabsf(cx)>1.25f;
            }
            return true;
        }
    }
    if(!old_in||!new_in)return false;

    /* Interior partition at the back of the living room; two open doorways. */
    if(crosses_plane(oz,nz,-1.50f)) {
        float cx=plane_cross_value(ox,oz,nx,nz,-1.50f);
        bool kitchen_door=(cx>-4.20f&&cx<-2.15f);
        bool bedroom_door=(cx>2.15f&&cx<4.20f);
        if(!kitchen_door&&!bedroom_door)return true;
    }
    /* A short divider separates kitchen and bedroom, with a connecting door. */
    if((ox<0.0f&&nx>=0.0f) || (ox>0.0f&&nx<=0.0f)) {
        if(oz<-1.50f&&oz>back && nz<-1.50f&&nz>back) {
            float cz=plane_cross_value(oz,ox,nz,nx,0.0f);
            if(cz<-2.40f||cz>-3.65f)return true;
        }
    }
    /* Small bathroom partition and narrow doorway. */
    if(crosses_plane(ox,nx,-4.70f) && oz<-1.50f && oz>back && nz<-1.50f && nz>back) {
        float cz=plane_cross_value(oz,ox,nz,nx,-4.70f);
        if(cz<-3.85f||cz>-2.70f)return true;
    }
    return false;
}

static void update_drive(Game *g,const InputState *in,float dt) {
    float throttle=(key_down(in,KEY_W)||key_down(in,KEY_UP)||in->pad_rt||in->move_y>0.3f)?1.0f:0.0f;
    float brake=(key_down(in,KEY_S)||key_down(in,KEY_DOWN)||in->pad_lt||in->move_y<-0.3f)?1.0f:0.0f;
    float steer=0.0f;
    if(key_down(in,KEY_A)||key_down(in,KEY_LEFT))steer-=1.0f;
    if(key_down(in,KEY_D)||key_down(in,KEY_RIGHT))steer+=1.0f;
    steer += in->move_x;
    steer = sg_clampf(steer,-1.0f,1.0f);
    g->car_speed += throttle*4.5f*dt;
    g->car_speed -= brake*9.5f*dt;
    g->car_speed -= (throttle<0.1f?2.0f:0.42f)*dt;
    g->car_speed=sg_clampf(g->car_speed,0.0f,9.5f);
    g->car_yaw += steer*g->car_speed*0.055f*dt;
    g->car_x += sinf(g->car_yaw)*g->car_speed*dt;
    g->car_z += cosf(g->car_yaw)*g->car_speed*dt;
    g->player_x=g->car_x; g->player_z=g->car_z; g->player_yaw=g->car_yaw;
    if(g->scene_time>0.8f && g->car_z<11.8f) {
        g->scene=SCENE_CRASHED;
        g->scene_time=0;
        g->car_speed=0;
        set_message(g,"O MOTOR MORREU. APERTE A PARA SAIR",8.0f);
    }
    if(g->scene_time>70.0f) {
        g->scene=SCENE_CRASHED;
        g->scene_time=0;
        g->car_speed=0;
        set_message(g,"O CARRO PERDEU O CONTROLE. APERTE A",8.0f);
    }
}

static void update_exploration(Game *g,const InputState *in,float dt) {
    float turn=(float)in->mouse_dx*0.0036f + in->look_x*dt*2.0f;
    if(key_down(in,KEY_LEFT)||key_down(in,KEY_Q))turn-=1.8f*dt;
    if(key_down(in,KEY_RIGHT))turn+=1.8f*dt;
    g->player_yaw += turn;
    g->player_yaw=fmodf(g->player_yaw,2.0f*PI_F);

    g->player_pitch=sg_clampf(g->player_pitch-in->look_y*dt*1.4f,-0.55f,0.55f);

    float forward=0.0f,strafe=0.0f;
    if(key_down(in,KEY_W)||key_down(in,KEY_UP))forward+=1.0f;
    if(key_down(in,KEY_S)||key_down(in,KEY_DOWN))forward-=1.0f;
    if(key_down(in,KEY_A))strafe-=1.0f;
    if(key_down(in,KEY_D))strafe+=1.0f;
    forward += in->move_y;
    strafe += in->move_x;
    float move_len=sqrtf(forward*forward+strafe*strafe);
    if(move_len>1.0f){forward/=move_len;strafe/=move_len;}

    bool sprint=(key_down(in,KEY_SHIFT)||in->pad_rt) && forward>0.1f && g->stamina>1.0f;
    float speed=g->crouched?1.65f:(sprint?5.6f:3.15f);
    if(sprint)g->stamina=sg_clampf(g->stamina-27.0f*dt,0,100);
    else g->stamina=sg_clampf(g->stamina+17.0f*dt,0,100);
    g->camera_bob += dt*(move_len>0.1f?(sprint?12.0f:8.0f):1.0f);
    float fwdx=sinf(g->player_yaw), fwdz=cosf(g->player_yaw);
    float sidex=cosf(g->player_yaw), sidez=-sinf(g->player_yaw);
    float nx=g->player_x+(fwdx*forward+sidex*strafe)*speed*dt;
    float nz=g->player_z+(fwdz*forward+sidez*strafe)*speed*dt;
    if(nx<-137.0f)nx=-137.0f;
    if(nx>137.0f)nx=137.0f;
    if(nz<-137.0f)nz=-137.0f;
    if(nz>172.0f)nz=172.0f;
    if(!cabin_crossing_blocked(g,g->player_x,g->player_z,nx,nz)) {
        g->player_x=nx; g->player_z=nz;
    }

    if(flashlight_pressed(in)) {
        if(g->flashlight_charge>0.5f) g->flashlight_on=!g->flashlight_on;
        else set_message(g,"A LANTERNA ESTA SEM BATERIA.",2.5f);
    }
    if(g->flashlight_on) {
        g->flashlight_charge=sg_clampf(g->flashlight_charge-0.11f*dt,0,100);
        if(g->flashlight_charge<=0.01f){g->flashlight_on=false;set_message(g,"A LANTERNA APAGOU.",3.0f);}
    }
    if(key_pressed(in,KEY_CTRL)||in->pad_b)g->crouched=!g->crouched;

    const float door_x=0.0f,door_z=5.0f;
    if(interact_pressed(in)) {
        if(sg_dist2(g->player_x,g->player_z,door_x,door_z)<3.7f*3.7f) {
            g->door_open=!g->door_open;
            set_message(g,g->door_open?"A PORTA CEDE COM UM GEMIDO.":"VOCE FECHOU A PORTA.",3.0f);
        } else if(g->door_open && sg_dist2(g->player_x,g->player_z,2.3f,0.7f)<3.4f*3.4f && !g->note_found) {
            g->note_found=true;
            g->journal_seen=true;
            g->enemy_active=true;
            g->enemy_cooldown=14.0f;
            g->note_time=g->elapsed;
            g->last_cabin_event_time=g->elapsed;
            g->cabin_event_step=0;
            set_message(g,"DIARIO: SETE FRAGMENTOS FORMAM O MAPA DE SAIDA.",7.0f);
        } else {
            const FragmentSite *sites=world_fragment_sites();
            bool found=false;
            for(int i=0;i<FRAGMENT_COUNT;i++) {
                if(game_can_collect(g,i)) { game_collect_fragment(g,i); found=true; break; }
            }
            if(!found && sg_dist2(g->player_x,g->player_z,0,158)<7.0f*7.0f && game_has_all_fragments(g)) {
                g->scene=SCENE_FINISHED;
                g->scene_time=0;
                set_message(g,"VOCE ENCONTROU A ESTRADA. A FLORESTA FICOU PARA TRAS.",10.0f);
            } else if(!found) {
                (void)sites;
                set_message(g,"NADA ALCANCAVEL. EXPLORE E OBSERVE O AMBIENTE.",2.0f);
            }
        }
    }
    /* A short, authored sequence makes the cabin's haunting escalate naturally. */
    bool near_cabin=sg_dist2(g->player_x,g->player_z,0.0f,0.0f)<42.0f*42.0f;
    if(g->note_found&&near_cabin) {
        float since_event=g->elapsed-g->last_cabin_event_time;
        if(g->cabin_event_step==0 && g->elapsed-g->note_time>4.5f && since_event>4.5f) {
            g->door_open=false;
            g->flicker_timer=1.7f;
            set_message(g,"A PORTA BATEU SOZINHA ATRAS DE VOCE.",4.0f);
            g->cabin_event_step=1;
            g->last_cabin_event_time=g->elapsed;
        } else if(g->cabin_event_step==1 && since_event>4.0f) {
            g->flicker_timer=2.7f;
            set_message(g,"O RADIO SUSSURRA: NAO OLHE PARA AS ARVORES.",5.0f);
            g->cabin_event_step=2;
            g->last_cabin_event_time=g->elapsed;
        } else if(g->cabin_event_step==2 && since_event>4.0f) {
            g->enemy_has_appeared=true;
            /* First reveal is in the living room, visible from the entrance. */
            g->enemy_x=-1.2f; g->enemy_z=0.1f;
            g->enemy_reveal_timer=2.8f;
            set_message(g,"UMA FIGURA ALTA ESTA PARADA NO ESCURO.",5.0f);
            g->cabin_event_step=3;
            g->last_cabin_event_time=g->elapsed;
        }
    }

    if(map_pressed(in)) { g->scene=SCENE_MAP; g->scene_time=0; }
    else if(journal_pressed(in)) { g->scene=SCENE_JOURNAL; g->scene_time=0; }
}

static void update_enemy(Game *g,float dt) {
    if(!g->enemy_active||!g->enemy_has_appeared)return;
    if(g->enemy_reveal_timer>0.0f)g->enemy_reveal_timer-=dt;
    float dx=g->player_x-g->enemy_x, dz=g->player_z-g->enemy_z;
    float dist=sqrtf(dx*dx+dz*dz);
    g->enemy_distance=dist;
    float inv=dist>0.001f?1.0f/dist:0.0f;
    float lookdot=(dx* sinf(g->player_yaw)+dz*cosf(g->player_yaw))*inv;
    bool in_view=(dist<52.0f && lookdot>0.70f);
    g->enemy_visible=in_view && g->enemy_reveal_timer<=0.0f;
    g->scare_intensity=sg_clampf((24.0f-dist)/24.0f,0,1);

    g->enemy_cooldown-=dt;
    if(!in_view) {
        float urgency=1.0f+(float)g->fragments*0.28f;
        if(dist>2.0f) {
            float step=(1.15f+0.30f*g->fragments)*dt;
            g->enemy_x += dx*inv*step;
            g->enemy_z += dz*inv*step;
        }
        if(dist<7.0f && g->enemy_cooldown<=0.0f) {
            /* Teleport to a new, valid point behind the player's view cone. */
            float a=g->player_yaw+PI_F+0.72f;
            float radius=19.0f+urgency*2.2f;
            g->enemy_x=g->player_x+sinf(a)*radius;
            g->enemy_z=g->player_z+cosf(a)*radius;
            g->enemy_cooldown=5.5f-sg_clampf((float)g->fragments*0.35f,0,2.0f);
        }
    } else {
        /* Looking at it buys a moment, but the presence distorts the scene. */
        g->enemy_cooldown=sg_clampf(g->enemy_cooldown,0.0f,2.0f);
    }
    if(dist<1.85f && g->enemy_reveal_timer<=0.0f) {
        g->scene=SCENE_DEAD;
        g->scene_time=0;
        set_message(g,"ELE ENCONTROU VOCE.",8.0f);
    }
}

void game_update(Game *g,const InputState *in,float dt) {
    if(!g||!in)return;
    if(dt<0)dt=0;
    if(dt>0.08f)dt=0.08f;
    g->elapsed+=dt;
    g->scene_time+=dt;
    if(g->message_timer>0)g->message_timer-=dt;
    if(g->flicker_timer>0)g->flicker_timer=sg_clampf(g->flicker_timer-dt,0,10);

    if(g->scene==SCENE_MENU) {
        if(key_pressed(in,KEY_UP))g->menu_selection=(g->menu_selection+4)%5;
        if(key_pressed(in,KEY_DOWN))g->menu_selection=(g->menu_selection+1)%5;
        if(key_pressed(in,KEY_ENTER)||in->pad_a||in->pad_start) {
            if(g->menu_selection==0)game_start(g);
            else if(g->menu_selection==1) set_message(g,"AINDA NAO HA UM ARQUIVO DE SALVAMENTO.",3.0f);
            else if(g->menu_selection==2) set_message(g,"OPCOES: X LANTERNA, RT CORRER.",4.0f);
            else if(g->menu_selection==3) { g->show_controls=!g->show_controls; }
            else set_message(g,"SETE FRAGMENTOS - PROJETO INDEPENDENTE.",3.0f);
        }
        return;
    }
    if(g->scene==SCENE_DRIVING) {
        update_drive(g,in,dt);
        return;
    }
    if(g->scene==SCENE_CRASHED) {
        if(interact_pressed(in)) {
            g->scene=SCENE_EXPLORING;
            g->scene_time=0;
            g->player_x=g->car_x+3.4f;
            g->player_z=g->car_z+1.0f;
            g->player_yaw=PI_F;
            set_message(g,"A CABANA ESTA A FRENTE. INVESTIGUE O INTERIOR.",5.5f);
        }
        return;
    }
    if(g->scene==SCENE_MAP||g->scene==SCENE_JOURNAL) {
        if(cancel_pressed(in)||map_pressed(in)||journal_pressed(in)) {
            g->scene=SCENE_EXPLORING;
            g->scene_time=0;
        }
        return;
    }
    if(g->scene==SCENE_DEAD) {
        if(key_pressed(in,KEY_ENTER)||interact_pressed(in))game_start(g);
        if(cancel_pressed(in))g->scene=SCENE_MENU;
        return;
    }
    if(g->scene==SCENE_FINISHED) {
        if(key_pressed(in,KEY_ENTER)||interact_pressed(in))g->scene=SCENE_MENU;
        return;
    }
    if(g->scene==SCENE_EXPLORING) {
        if(pause_pressed(in)) { g->paused=!g->paused; return; }
        if(g->paused) {
            if(interact_pressed(in))g->paused=false;
            return;
        }
        update_exploration(g,in,dt);
        update_enemy(g,dt);
        if(g->scene==SCENE_EXPLORING && game_has_all_fragments(g) && sg_dist2(g->player_x,g->player_z,0,158)<7.0f*7.0f) {
            g->scene=SCENE_FINISHED; g->scene_time=0;
            set_message(g,"VOCE ENCONTROU A ESTRADA. VOCE ESTA LIVRE.",10.0f);
        }
    }
}

static void render_slender(Renderer *r,const Game *g) {
    if(!g->enemy_has_appeared)return;
    float x=g->enemy_x,z=g->enemy_z,y=world_height(x,z);
    float dist=sqrtf(sg_dist2(x,z,g->player_x,g->player_z));
    if(dist>65.0f)return;
    uint32_t suit=C(8,10,11), white=C(173,178,170), limb=C(12,14,15);
    /* Tall, unnaturally narrow silhouette with a blank pale face. */
    renderer_box(r,sg_v3(x,y+2.05f,z),sg_v3(0.70f,1.55f,0.34f),suit);
    renderer_box(r,sg_v3(x,y+3.0f,z),sg_v3(0.48f,0.62f,0.43f),white);
    renderer_box(r,sg_v3(x,y+1.55f,z+0.19f),sg_v3(0.10f,0.75f,0.035f),C(80,17,22));
    renderer_line3(r,sg_v3(x-0.32f,y+2.70f,z),sg_v3(x-0.63f,y+1.15f,z-0.05f),0.095f,limb);
    renderer_line3(r,sg_v3(x+0.32f,y+2.70f,z),sg_v3(x+0.65f,y+1.12f,z+0.05f),0.095f,limb);
    renderer_line3(r,sg_v3(x-0.16f,y+1.30f,z),sg_v3(x-0.20f,y+0.08f,z-0.08f),0.12f,limb);
    renderer_line3(r,sg_v3(x+0.16f,y+1.30f,z),sg_v3(x+0.21f,y+0.08f,z+0.08f),0.12f,limb);
}

/* Minimapa no canto inferior esquerdo: estrada, cabana e o carro, centrado em voce. */
static void render_minimap(Renderer *r,const Game *g) {
    const int mx0=6, my0=110, mw=92, mh=64;
    const float k=0.24f;               /* pixels por metro */
    const float cx=g->player_x, cz=g->player_z;
    renderer_rect(r,mx0-1,my0-1,mw+2,mh+2,C(92,98,86));
    renderer_rect(r,mx0,my0,mw,mh,C(13,19,19));
    int n; const RoadSeg *rs=world_roads(&n);
    for(int i=0;i<n;i++) {
        float ax=mx0+mw*0.5f+(rs[i].ax-cx)*k, ay=my0+mh*0.5f-(rs[i].az-cz)*k;
        float bx=mx0+mw*0.5f+(rs[i].bx-cx)*k, by=my0+mh*0.5f-(rs[i].bz-cz)*k;
        float steps=fabsf(bx-ax)+fabsf(by-ay); if(steps<1.0f) steps=1.0f;
        for(int s=0;s<=(int)steps;s++) {
            float t=(float)s/steps;
            int px=(int)(ax+(bx-ax)*t), py=(int)(ay+(by-ay)*t);
            if(px>=mx0 && px<mx0+mw && py>=my0 && py<my0+mh)
                renderer_rect(r,px,py,2,2,C(132,116,84));
        }
    }
    /* cabana */
    int hx=mx0+(int)(mw*0.5f-cx*k), hy=my0+(int)(mh*0.5f+cz*k);
    if(hx>=mx0 && hx<mx0+mw-2 && hy>=my0 && hy<my0+mh-2)
        renderer_rect(r,hx-1,hy-1,4,4,C(196,118,70));
    /* voce / carro, com a direcao que aponta */
    int ox=mx0+mw/2, oy=my0+mh/2;
    float dirx=sinf(g->player_yaw), diry=-cosf(g->player_yaw);
    for(int s=2;s<=7;s++) renderer_rect(r,ox+(int)(dirx*s),oy+(int)(diry*s),1,1,C(242,228,180));
    renderer_rect(r,ox-2,oy-2,5,5,C(242,228,180));
}

static void render_map(Renderer *r,const Game *g) {
    renderer_rect(r,0,0,r->width,r->height,C(8,12,13));
    renderer_rect(r,14,12,r->width-28,r->height-24,C(25,31,29));
    renderer_text_center(r,19,"MAPA DE EVACUACAO",C(215,213,190),1);
    renderer_text(r,21,31,"FRAGMENTOS COLETADOS",C(142,159,143),1);
    char counter[32];snprintf(counter,sizeof(counter),"%d / 7",g->fragments);
    renderer_text(r,270,31,counter,C(222,204,154),1);
    int x0=33,y0=48,w=254,h=119;
    renderer_rect(r,x0,y0,w,h,C(41,49,39));
    /* Topographic contour hints make the paper feel like a field map. */
    for(int k=0;k<4;k++) {
        int ox=12+k*13, oy=14+k*9;
        renderer_line2(r,x0+ox,y0+oy,x0+ox+35,y0+oy-7,C(54,65,48));
        renderer_line2(r,x0+ox+35,y0+oy-7,x0+ox+62,y0+oy+9,C(54,65,48));
    }
    /* Estrada e cabana no mapa completo, na mesma escala dos fragmentos. */
    int nr; const RoadSeg *rs=world_roads(&nr);
    for(int i=0;i<nr;i++) {
        int ax=x0+(int)((rs[i].ax+140.0f)/280.0f*w), ay=y0+(int)((180.0f-rs[i].az)/325.0f*h);
        int bx=x0+(int)((rs[i].bx+140.0f)/280.0f*w), by=y0+(int)((180.0f-rs[i].bz)/325.0f*h);
        renderer_line2(r,ax,ay,bx,by,C(132,116,84));
        renderer_line2(r,ax+1,ay,bx+1,by,C(132,116,84));
    }
    int hx=x0+(int)((0.0f+140.0f)/280.0f*w), hy=y0+(int)((180.0f-0.0f)/325.0f*h);
    renderer_rect(r,hx-2,hy-2,5,5,C(196,118,70));
    renderer_text(r,hx+5,hy-2,"CABANA",C(196,118,70),1);
    int cxp=x0+(int)((g->car_x+140.0f)/280.0f*w), cyp=y0+(int)((180.0f-g->car_z)/325.0f*h);
    renderer_rect(r,cxp-1,cyp-1,3,3,C(170,190,200));
    const FragmentSite *sites=world_fragment_sites();
    /* The route is a jigsaw: each map fragment reveals one connecting segment. */
    static const int path_site[FRAGMENT_COUNT]={0,1,3,5,2,4,6};
    int path_x[FRAGMENT_COUNT+1],path_y[FRAGMENT_COUNT+1];
    for(int i=0;i<FRAGMENT_COUNT;i++) {
        const FragmentSite *s=&sites[path_site[i]];
        path_x[i]=x0+(int)((s->x+140.0f)/280.0f*w);
        path_y[i]=y0+(int)((180.0f-s->z)/325.0f*h);
    }
    path_x[FRAGMENT_COUNT]=x0+(int)((0.0f+140.0f)/280.0f*w);
    path_y[FRAGMENT_COUNT]=y0+(int)((180.0f-158.0f)/325.0f*h);
    for(int fragment=0;fragment<FRAGMENT_COUNT;fragment++) {
        if(!(g->fragment_mask&(1u<<fragment)))continue;
        int route_index=0;
        while(route_index<FRAGMENT_COUNT&&path_site[route_index]!=fragment)route_index++;
        if(route_index>=FRAGMENT_COUNT)continue;
        renderer_line2(r,path_x[route_index],path_y[route_index],
                       path_x[route_index+1],path_y[route_index+1],C(151,127,85));
        renderer_circle(r,
            x0+(int)((sites[fragment].x+140.0f)/280.0f*w),
            y0+(int)((180.0f-sites[fragment].z)/325.0f*h),3,C(225,204,137));
    }
    int pxx=x0+(int)((g->player_x+140.0f)/280.0f*w);
    int pyy=y0+(int)((180.0f-g->player_z)/325.0f*h);
    renderer_circle(r,pxx,pyy,3,C(242,228,180));
    if(game_has_all_fragments(g)) {
        renderer_circle(r,path_x[FRAGMENT_COUNT],path_y[FRAGMENT_COUNT],4,C(190,82,65));
        renderer_text(r,20,174,"ROTA RECONSTRUIDA: SIGA AO NORTE",C(211,187,141),1);
    } else {
        renderer_text(r,20,174,"MAPA INCOMPLETO - CADA PECA REVELA UMA ROTA",C(181,184,165),1);
    }
    renderer_text(r,20,185,"B / Y: VOLTAR",C(155,164,151),1);
}

static void render_journal(Renderer *r,const Game *g) {
    renderer_rect(r,0,0,r->width,r->height,C(10,12,12));
    renderer_rect(r,26,14,r->width-52,r->height-28,C(48,39,29));
    renderer_rect(r,31,19,r->width-62,r->height-38,C(183,166,126));
    renderer_text_center(r,29,"DIARIO ENCONTRADO NA CABANA",C(51,43,31),1);
    renderer_line2(r,47,42,r->width-47,42,C(106,88,61));
    renderer_text(r,48,54,"SE VOCE ESTA LENDO ISTO, NAO SIGA AS LUZES.",C(48,43,33),1);
    renderer_text(r,48,70,"A FLORESTA MUDA QUANDO ELE SE APROXIMA.",C(48,43,33),1);
    renderer_text(r,48,86,"ENCONTRE OS SETE FRAGMENTOS DO MAPA.",C(48,43,33),1);
    renderer_text(r,48,102,"JUNTOS, ELES MOSTRAM A ESTRADA DE VOLTA.",C(48,43,33),1);
    renderer_text(r,48,126,"NAO OLHE PARA ELE POR MUITO TEMPO.",C(62,36,32),1);
    renderer_text(r,48,150,"A CABANA NAO E UM ABRIGO.",C(62,36,32),1);
    char count[48];snprintf(count,sizeof(count),"FRAGMENTOS: %d / 7",g->fragments);
    renderer_text(r,48,169,count,C(51,43,31),1);
    renderer_text_center(r,185,"BACK / B: FECHAR",C(51,43,31),1);
}

static void render_menu(Renderer *r,const Game *g) {
    renderer_rect(r,0,0,r->width,r->height,C(5,8,10));
    /* A dark vignette-like title plate, not a flat bright front end. */
    renderer_rect(r,20,15,280,170,C(15,21,21));
    renderer_text_center(r,33,"SETE",C(185,190,171),2);
    renderer_text_center(r,53,"FRAGMENTOS",C(203,197,169),2);
    renderer_text_center(r,78,"UMA FLORESTA. UMA PRESENCA. SETE PECAS.",C(112,131,118),1);
    const char *items[5]={"NOVO JOGO","CONTINUAR","OPCOES","CONTROLES","CREDITOS"};
    for(int i=0;i<5;i++) {
        uint32_t c=i==g->menu_selection?C(231,215,170):C(118,132,120);
        if(i==g->menu_selection)renderer_text(r,87,99+i*13,">",C(183,80,68),1);
        renderer_text(r,100,99+i*13,items[i],c,1);
    }
    renderer_text_center(r,176,"ANALOGICOS  -  A INTERAGIR  -  X LANTERNA",C(91,105,97),1);
    if(g->show_controls) {
        renderer_rect(r,35,138,250,32,C(25,32,29));
        renderer_text_center(r,143,"RT CORRER  Y MAPA  BACK DIARIO",C(157,167,149),1);
        renderer_text_center(r,156,"START PAUSA  RB QUALIDADE",C(157,167,149),1);
    }
}

static void render_hud(Renderer *r,const Game *g) {
    char line[64];
    if(g->scene==SCENE_DRIVING) {
        renderer_rect(r,6,6,176,22,C(8,11,12));
        renderer_text(r,12,13,"DIRIJA ATE A CABANA",C(210,205,178),1);
        renderer_text(r,100,r->height-42,"ANALOGICO OU RT: ACELERAR",C(184,189,171),1);
        renderer_text(r,100,r->height-30,"LT: FREAR",C(184,189,171),1);
        return;
    }
    if(g->scene==SCENE_CRASHED) {
        renderer_rect(r,0,r->height-39,r->width,39,C(8,10,10));
        renderer_text_center(r,r->height-29,"O CARRO FOI DESTRUIDO.",C(219,203,173),1);
        renderer_text_center(r,r->height-17,"APERTE A PARA SAIR",C(202,181,144),1);
        return;
    }
    renderer_rect(r,5,5,112,21,C(7,10,10));
    snprintf(line,sizeof(line),"MAPA %d / 7",g->fragments);
    renderer_text(r,11,12,line,C(210,205,178),1);
    renderer_rect(r,r->width-89,5,84,21,C(7,10,10));
    snprintf(line,sizeof(line),"LUZ %d%%",(int)g->flashlight_charge);
    renderer_text(r,r->width-83,12,line,g->flashlight_charge<20?C(200,107,83):C(182,194,170),1);
    /* Minimal center reticle. */
    int cx=r->width/2,cy=r->height/2;
    renderer_line2(r,cx-3,cy,cx-1,cy,C(162,170,153));
    renderer_line2(r,cx+1,cy,cx+3,cy,C(162,170,153));
    renderer_line2(r,cx,cy-3,cx,cy-1,C(162,170,153));
    renderer_line2(r,cx,cy+1,cx,cy+3,C(162,170,153));
    if(g->stamina<99.0f) {
        renderer_rect(r,8,r->height-11,64,4,C(22,25,23));
        renderer_rect(r,9,r->height-10,(int)(62.0f*g->stamina/100.0f),2,C(164,171,132));
    }
    if(g->enemy_has_appeared) {
        float s=g->scare_intensity;
        if(s>0.05f) {
            int w=(int)(r->width*s*0.22f);
            renderer_rect(r,0,0,w,2,C(92,23,25));
            renderer_rect(r,r->width-w,0,w,2,C(92,23,25));
        }
    }
    if(g->message_timer>0.0f) {
        int len=(int)strlen(g->message);
        int w=len*6+12; if(w>r->width-10)w=r->width-10;
        renderer_rect(r,(r->width-w)/2,r->height-31,w,16,C(8,11,11));
        renderer_text_center(r,r->height-26,g->message,C(212,207,185),1);
    }
    if(g->note_found && g->fragments<FRAGMENT_COUNT) {
        renderer_text(r,8,31,"ENCONTRE OS SETE FRAGMENTOS NA FLORESTA",C(144,160,143),1);
    } else if(game_has_all_fragments(g)) {
        renderer_text(r,8,31,"MAPA COMPLETO: SIGA PARA O NORTE",C(212,191,142),1);
    } else if(!g->note_found) {
        renderer_text(r,8,31,"INVESTIGUE A CABANA",C(144,160,143),1);
    }
}

void game_render(Renderer *r,const Game *g) {
    if(!r||!g)return;
    Vec3 cam;
    float yaw=g->player_yaw;
    bool flash=g->flashlight_on;
    if(g->scene==SCENE_DRIVING||g->scene==SCENE_CRASHED) {
        /* camera de perseguicao: atras e acima do carro, olhando para a frente */
        float fx=sinf(g->car_yaw), fz=cosf(g->car_yaw);
        float cx=g->car_x-fx*7.0f, cz=g->car_z-fz*7.0f;
        cam=sg_v3(cx,world_height(cx,cz)+3.0f,cz);
        yaw=g->car_yaw;
        flash=(g->scene==SCENE_DRIVING);
    } else {
        float bob=(g->scene==SCENE_EXPLORING)?sinf(g->camera_bob)*0.035f:0.0f;
        cam=sg_v3(g->player_x,world_height(g->player_x,g->player_z)+(g->crouched?0.95f:1.65f)+bob,g->player_z);
    }
    float pitch=g->scene==SCENE_EXPLORING?g->player_pitch:0.0f;
    renderer_begin(r,cam,yaw,pitch,flash);
    /* telas cheias nao precisam desenhar o mundo por baixo */
    if(g->scene==SCENE_DRIVING||g->scene==SCENE_CRASHED||g->scene==SCENE_EXPLORING) {
        world_render(r,g);
        render_slender(r,g);
    }
    if(g->scene==SCENE_EXPLORING && g->flicker_timer>0.0f && fmodf(g->elapsed*8.0f,1.0f)<0.17f)
        renderer_rect(r,0,0,r->width,r->height,C(4,5,6));

    if(g->scene==SCENE_EXPLORING||g->scene==SCENE_DRIVING||g->scene==SCENE_CRASHED) render_minimap(r,g);
    if(g->scene==SCENE_MENU) {
        render_menu(r,g);
    } else if(g->scene==SCENE_MAP) {
        render_map(r,g);
    } else if(g->scene==SCENE_JOURNAL) {
        render_journal(r,g);
    } else if(g->scene==SCENE_DEAD) {
        renderer_rect(r,0,0,r->width,r->height,C(9,5,7));
        renderer_text_center(r,62,"VOCE FOI ENCONTRADO",C(177,83,76),2);
        renderer_text_center(r,101,"A FLORESTA FICOU EM SILENCIO.",C(152,142,129),1);
        renderer_text_center(r,132,"A: TENTAR NOVAMENTE",C(204,193,164),1);
        renderer_text_center(r,148,"B: MENU",C(125,133,122),1);
    } else if(g->scene==SCENE_FINISHED) {
        renderer_rect(r,0,0,r->width,r->height,C(6,11,11));
        renderer_text_center(r,49,"A ESTRADA DE VOLTA",C(197,207,183),2);
        renderer_text_center(r,84,"OS SETE FRAGMENTOS FORMARAM O CAMINHO.",C(172,181,161),1);
        renderer_text_center(r,103,"VOCE NAO OLHOU PARA TRAS.",C(172,181,161),1);
        renderer_text_center(r,142,"A: MENU PRINCIPAL",C(204,192,160),1);
    } else {
        render_hud(r,g);
        if(g->paused) {
            renderer_rect(r,55,55,210,88,C(8,12,12));
            renderer_text_center(r,69,"PAUSADO",C(211,209,187),2);
            renderer_text_center(r,100,"A OU START: CONTINUAR",C(183,189,169),1);
            renderer_text_center(r,116,"BOTAO CENTRAL: MENU",C(138,153,140),1);
        }
    }
}

bool game_self_test(void) {
    Game g;
    game_init(&g);
    if(g.scene!=SCENE_MENU)return false;
    game_start(&g);
    if(g.scene!=SCENE_DRIVING)return false;
    if(game_has_all_fragments(&g)||g.fragments!=0)return false;
    game_collect_fragment(&g,0);
    if(g.fragments!=1||!(g.fragment_mask&1u))return false;
    game_collect_fragment(&g,0);
    if(g.fragments!=1)return false;
    for(int i=1;i<FRAGMENT_COUNT;i++)game_collect_fragment(&g,i);
    if(g.fragments!=FRAGMENT_COUNT||!game_has_all_fragments(&g))return false;
    for(int i=0;i<FRAGMENT_COUNT;i++) if(!(g.fragment_mask&(1u<<i)))return false;
    if(game_can_collect(&g,0))return false;
    /* Verify crash -> exit transition and the clue gate. */
    g.scene=SCENE_CRASHED;
    InputState in; memset(&in,0,sizeof(in)); in.pressed[KEY_E]=true;
    game_update(&g,&in,1.0f/30.0f);
    if(g.scene!=SCENE_EXPLORING)return false;
    if(g.note_found)return false;
    return true;
}
