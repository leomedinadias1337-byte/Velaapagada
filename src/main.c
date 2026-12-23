#include "engine/engine.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SETE_XENON
#include <ppc/timebase.h>
#endif

static void print_help(const char *exe) {
    printf("SETE FRAGMENTOS - prototype 0.1\n\n");
    printf("Uso: %s [opcao]\n",exe);
    printf("  (sem opcao)       abre o jogo\n");
    printf("  --self-test       executa testes de progressao\n");
    printf("  --snapshot ARQ    gera uma imagem PPM da cabana\n");
    printf("  --snapshot-forest ARQ gera uma imagem PPM da floresta\n");
    printf("  --help            mostra esta ajuda\n\n");
    printf("Controles PC: WASD, mouse/setas, E interagir, F lanterna, SHIFT correr, M mapa, J diario, ESC pausa.\n");
}

static bool make_snapshot(const char *path,bool forest) {
    Renderer r;
    if(!renderer_init(&r,GAME_W,GAME_H))return false;
    Game g;game_init(&g);game_start(&g);
    g.scene=SCENE_EXPLORING;
    if(forest) {
        /* Art-review view into a natural, tree-dense section of the world. */
        g.player_x=-92.0f;g.player_z=-65.0f;g.player_yaw=0.0f;
        g.note_found=true;
    } else {
        /* Art-review view of the cabin entrance and its first apparition. */
        g.player_x=0.0f;g.player_z=11.0f;g.player_yaw=PI_F;
        g.door_open=true;g.note_found=true;g.enemy_active=true;
        g.enemy_has_appeared=true;g.enemy_x=-1.2f;g.enemy_z=0.1f;
    }
    g.message_timer=0;
    game_render(&r,&g);
    renderer_flush(&r);
    bool ok=renderer_write_ppm(&r,path);
    renderer_destroy(&r);
    return ok;
}

int main(int argc,char **argv) {
    if(argc>1 && strcmp(argv[1],"--help")==0){print_help(argv[0]);return 0;}
    if(argc>1 && strcmp(argv[1],"--self-test")==0) {
        bool ok=game_self_test();
        printf("Game progression tests: %s\n",ok?"PASS":"FAIL");
        return ok?0:1;
    }
    if(argc>1 && (strcmp(argv[1],"--snapshot")==0 || strcmp(argv[1],"--snapshot-forest")==0)) {
        bool forest=strcmp(argv[1],"--snapshot-forest")==0;
        const char *path=argc>2?argv[2]:(forest?"forest-preview.ppm":"cabin-preview.ppm");
        bool ok=make_snapshot(path,forest);
        printf("Snapshot: %s (%s)\n",path,ok?"OK":"FAILED");
        return ok?0:1;
    }

    Renderer renderer;
    if(!renderer_init(&renderer,GAME_W,GAME_H)) {
        fprintf(stderr,"Falha ao alocar framebuffer.\n");return 1;
    }
    Platform platform;
    if(!platform_init(&platform,GAME_W,GAME_H)) {
        renderer_destroy(&renderer);
        fprintf(stderr,"Falha ao iniciar plataforma desktop.\n");
        return 2;
    }
    Game game;game_init(&game);
    double previous=platform_time();
    bool running=true;
#ifdef SETE_XENON
    bool guide_menu=false;
    bool rb_before=false;
#endif
    while(running) {
        InputState input;platform_poll(&platform,&input);
        if(input.quit)running=false;
        double now=platform_time();
        float dt=(float)(now-previous);previous=now;
        if(dt>0.08f)dt=0.08f;
#ifdef SETE_XENON
        /* RB alterna entre imagem nitida (640x400) e rapida (320x200) */
        if(input.pad_rb&&!rb_before)renderer_set_scale(&renderer,renderer.ss==2?1:2);
        rb_before=input.pad_rb;
        if(guide_menu) {
            if(input.pad_a||input.pad_b||input.pad_guide)guide_menu=false;
            else if(input.pad_x)platform_reboot();
            else if(input.pad_y)platform_power_off();
        } else if(input.pad_guide)guide_menu=true;
        else game_update(&game,&input,dt);
#else
        game_update(&game,&input,dt);
#endif
        game_render(&renderer,&game);
#ifdef SETE_XENON
        /* mostra o FPS medido e limita a 30 */
        char fps[16];
        snprintf(fps,sizeof(fps),"FPS %d %s",dt>0.001f?(int)(1.0f/dt+0.5f):0,renderer.ss==2?"HD":"SD");
        renderer_text(&renderer,2,2,fps,0x00FFFF00u,1);
        if(guide_menu) {
            renderer_rect(&renderer,60,60,200,80,0x00000000u);
            renderer_text_center(&renderer,70,"MENU",0x00FFFFFFu,2);
            renderer_text_center(&renderer,96,"A - CONTINUAR",0x00FFFFFFu,1);
            renderer_text_center(&renderer,110,"X - REINICIAR CONSOLE",0x00FFFFFFu,1);
            renderer_text_center(&renderer,124,"Y - DESLIGAR",0x00FFFFFFu,1);
        }
        if(!platform_has_pad())renderer_text(&renderer,70,2,"SEM CONTROLE - LIGUE E APERTE UM BOTAO",0x00FF5050u,1);
#endif
        renderer_flush(&renderer);
        platform_present(&platform,renderer.pixels,renderer.pw,renderer.ph);
#ifdef SETE_XENON
        while(platform_time()-now<1.0/30.0)platform_idle();
#endif
    }
    platform_shutdown(&platform);
    renderer_destroy(&renderer);
    return 0;
}
