#include "engine/engine.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL linha %d: %s\n",__LINE__,#x);return 1;} } while(0)

int main(void) {
    Game g;
    game_init(&g);
    CHECK(g.scene==SCENE_MENU);
    game_start(&g);
    CHECK(g.scene==SCENE_DRIVING);
    CHECK(g.fragments==0);
    CHECK(!game_has_all_fragments(&g));

    /* Seven unique pieces, with duplicate collection prevented. */
    for(int i=0;i<FRAGMENT_COUNT;i++) {
        game_collect_fragment(&g,i);
        CHECK(g.fragments==i+1);
        CHECK((g.fragment_mask&(1u<<i))!=0);
    }
    CHECK(game_has_all_fragments(&g));
    CHECK(g.fragments==7);
    game_collect_fragment(&g,3);
    CHECK(g.fragments==7);
    CHECK(!game_can_collect(&g,3));
    CHECK(!game_can_collect(&g,-1));
    CHECK(!game_can_collect(&g,FRAGMENT_COUNT));

    /* Reset progression before testing the in-world collection path. */
    game_start(&g);

    /* The driving introduction reaches the scripted crash with throttle input. */
    game_start(&g);
    InputState drive;
    memset(&drive,0,sizeof(drive)); drive.down[KEY_W]=true;
    for(int i=0;i<4000 && g.scene==SCENE_DRIVING;i++)game_update(&g,&drive,0.016f);
    CHECK(g.scene==SCENE_CRASHED);
    CHECK(g.car_z<12.0f);

    /* A complete story interaction: crash, exit, cabin collision and clue. */
    InputState in;
    memset(&in,0,sizeof(in));
    in.pressed[KEY_E]=true;
    game_update(&g,&in,1.0f/60.0f);
    CHECK(g.scene==SCENE_EXPLORING);
    CHECK(!g.note_found);
    const FragmentSite *pre_clue_sites=world_fragment_sites();
    g.player_x=pre_clue_sites[0].x; g.player_z=pre_clue_sites[0].z;
    CHECK(!game_can_collect(&g,0));

    /* The closed front wall blocks the player away from the doorway. */
    g.player_x=5.0f; g.player_z=5.1f; g.player_yaw=PI_F;
    memset(&in,0,sizeof(in)); in.down[KEY_W]=true;
    for(int i=0;i<20;i++)game_update(&g,&in,0.08f);
    CHECK(g.player_z>4.55f);

    /* The door opens only when interacted with nearby, and admits the player. */
    g.player_x=0.0f; g.player_z=5.1f;
    memset(&in,0,sizeof(in)); in.pressed[KEY_E]=true;
    game_update(&g,&in,1.0f/60.0f);
    CHECK(g.door_open);
    memset(&in,0,sizeof(in)); in.down[KEY_W]=true;
    for(int i=0;i<12;i++)game_update(&g,&in,0.08f);
    CHECK(g.player_z<4.65f);

    /* The partition stops a straight path but allows the kitchen doorway. */
    memset(&in,0,sizeof(in)); in.down[KEY_W]=true;
    for(int i=0;i<24;i++)game_update(&g,&in,0.08f);
    CHECK(g.player_z>-1.60f);
    g.player_x=-3.0f; g.player_z=2.0f;
    for(int i=0;i<24;i++)game_update(&g,&in,0.08f);
    CHECK(g.player_z<-1.60f);

    /* Side walls also block the player from leaving the cabin laterally. */
    g.player_x=6.0f; g.player_z=1.0f;
    memset(&in,0,sizeof(in)); in.down[KEY_A]=true;
    for(int i=0;i<10;i++)game_update(&g,&in,0.08f);
    CHECK(g.player_x<6.6f);

    g.player_x=2.3f; g.player_z=0.7f;
    memset(&in,0,sizeof(in)); in.pressed[KEY_E]=true;
    game_update(&g,&in,1.0f/60.0f);
    CHECK(g.note_found && g.enemy_active);

    /* Collect all seven physical fragments using the same interaction path. */
    const FragmentSite *story_sites=world_fragment_sites();
    for(int i=0;i<FRAGMENT_COUNT;i++) {
        g.player_x=story_sites[i].x;g.player_z=story_sites[i].z;
        memset(&in,0,sizeof(in));in.pressed[KEY_E]=true;
        game_update(&g,&in,1.0f/60.0f);
        CHECK((g.fragment_mask&(1u<<i))!=0);
        CHECK(g.fragments==i+1);
    }
    g.player_x=0.0f;g.player_z=158.0f;
    memset(&in,0,sizeof(in));in.pressed[KEY_E]=true;
    game_update(&g,&in,1.0f/60.0f);
    CHECK(g.scene==SCENE_FINISHED);

    /* Timed cabin events culminate in the first Slender reveal. */
    Game haunt;
    game_init(&haunt);
    haunt.scene=SCENE_EXPLORING;
    haunt.note_found=true; haunt.enemy_active=true;
    haunt.note_time=0.0f; haunt.last_cabin_event_time=0.0f;
    haunt.elapsed=5.1f; haunt.player_x=0.0f; haunt.player_z=1.0f;
    memset(&in,0,sizeof(in));
    game_update(&haunt,&in,1.0f/60.0f);
    CHECK(haunt.cabin_event_step==1 && !haunt.door_open && haunt.flicker_timer>0.0f);
    haunt.elapsed=9.2f;
    game_update(&haunt,&in,1.0f/60.0f);
    CHECK(haunt.cabin_event_step==2);
    haunt.elapsed=13.3f;
    game_update(&haunt,&in,1.0f/60.0f);
    CHECK(haunt.enemy_has_appeared && haunt.cabin_event_step==3);
    CHECK(haunt.enemy_reveal_timer>0.0f && haunt.scene==SCENE_EXPLORING);
    haunt.enemy_reveal_timer=0.0f;
    haunt.player_x=haunt.enemy_x;haunt.player_z=haunt.enemy_z;
    game_update(&haunt,&in,1.0f/60.0f);
    CHECK(haunt.scene==SCENE_DEAD);

    /* Input update clamps large frame deltas and never produces invalid state. */
    g.scene=SCENE_EXPLORING;g.enemy_active=false;g.enemy_has_appeared=false;
    g.player_x=0.0f;g.player_z=20.0f;
    memset(&in,0,sizeof(in));
    in.down[KEY_W]=true;
    in.down[KEY_SHIFT]=true;
    for(int i=0;i<600;i++) game_update(&g,&in,0.016f);
    CHECK(g.player_x>-140.0f && g.player_x<140.0f);
    CHECK(g.player_z>-140.0f && g.player_z<175.0f);
    CHECK(g.stamina>=0.0f && g.stamina<=100.0f);
    CHECK(g.flashlight_charge>=0.0f && g.flashlight_charge<=100.0f);

    /* Procedural terrain must stay finite across the playable bounds. */
    for(int z=-130;z<=170;z+=15) for(int x=-130;x<=130;x+=13) {
        float h=world_height((float)x,(float)z);
        CHECK(h==h); /* NaN check */
        CHECK(h>-5.0f && h<5.0f);
    }
    const FragmentSite *sites=world_fragment_sites();
    for(int i=0;i<FRAGMENT_COUNT;i++) for(int j=i+1;j<FRAGMENT_COUNT;j++) {
        CHECK(sg_dist2(sites[i].x,sites[i].z,sites[j].x,sites[j].z)>25.0f);
    }
    Renderer r;
    CHECK(renderer_init(&r,GAME_W,GAME_H));
    renderer_begin(&r,sg_v3(0,2,20),PI_F,0,true);
    renderer_triangle(&r,sg_v3(-1,0,0),sg_v3(1,0,0),sg_v3(0,2,0),0x00ffffffu);
    CHECK(r.pixels!=NULL && r.depth!=NULL);
    renderer_begin(&r,sg_v3(0,0,0),0.0f,0.0f,false);
    renderer_triangle(&r,sg_v3(-1,-0.5f,0.10f),sg_v3(1,-0.5f,2.0f),sg_v3(0,1.0f,2.0f),0x00ffffffu);
    renderer_flush(&r);
    int clipped_pixels=0;
    for(int i=0;i<GAME_W*GAME_H;i++)if(r.depth[i]<1.0e9f)clipped_pixels++;
    CHECK(clipped_pixels>0);
    renderer_begin(&r,sg_v3(0,0,0),0.0f,0.0f,false);
    renderer_triangle(&r,sg_v3(-1,-0.5f,0.05f),sg_v3(1,-0.5f,0.10f),sg_v3(0,1.0f,0.10f),0x00ffffffu);
    renderer_flush(&r);
    int behind_pixels=0;
    for(int i=0;i<GAME_W*GAME_H;i++)if(r.depth[i]<1.0e9f)behind_pixels++;
    CHECK(behind_pixels==0);
    renderer_destroy(&r);

    puts("All C gameplay and renderer tests passed.");
    return 0;
}
