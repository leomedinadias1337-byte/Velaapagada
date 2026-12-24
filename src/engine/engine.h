#ifndef SETE_ENGINE_H
#define SETE_ENGINE_H

#include <stdbool.h>
#include <stdint.h>

#define GAME_W 320
#define GAME_H 200
#define MAX_TREES 760
#define FRAGMENT_COUNT 7
/* Trecho da estrada, em coordenadas do mundo. */
typedef struct { float ax, az, bx, bz, w; } RoadSeg;
const RoadSeg *world_roads(int *count);

#ifndef RENDER_SS
#ifdef SETE_XENON
#define RENDER_SS 2   /* 640x400 internos; a interface continua em 320x200 */
#else
#define RENDER_SS 1
#endif
#endif
#define RENDER_STRIPES 6
#define PI_F 3.14159265358979323846f

#if defined(__GNUC__)
#define SG_NODISCARD __attribute__((warn_unused_result))
#else
#define SG_NODISCARD
#endif

typedef struct { float x, y, z; } Vec3;

typedef enum {
    KEY_NONE = 0,
    KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
    KEY_W, KEY_A, KEY_S, KEY_D,
    KEY_E, KEY_F, KEY_M, KEY_J,
    KEY_SHIFT, KEY_CTRL, KEY_ENTER, KEY_ESCAPE,
    KEY_SPACE, KEY_Q, KEY_R,
    KEY_COUNT
} Key;

typedef struct {
    bool down[KEY_COUNT];
    bool pressed[KEY_COUNT];
    bool released[KEY_COUNT];
    bool quit;
    float mouse_dx;
    float mouse_dy;
    float move_x;
    float move_y;
    float look_x;
    float look_y;
    bool pad_a, pad_b, pad_x, pad_y;
    bool pad_start, pad_back;
    bool pad_guide;     /* botao central do controle */
    bool pad_lb, pad_rb, pad_lt, pad_rt;
} InputState;

typedef struct {
    int width;
    int height;
    uint32_t *pixels;   /* 0x00RRGGBB */
    float *depth;
    Vec3 camera;
    float yaw;
    float pitch;
    bool flashlight;
    float flash_power;
    int pw, ph, ss;      /* tamanho real do buffer e escala */
} Renderer;

typedef enum {
    SCENE_MENU = 0,
    SCENE_DRIVING,
    SCENE_CRASHED,
    SCENE_EXPLORING,
    SCENE_MAP,
    SCENE_JOURNAL,
    SCENE_DEAD,
    SCENE_FINISHED
} Scene;

typedef struct {
    float x, z, height, radius;
    unsigned int seed;
} Tree;

typedef struct {
    float x, z;
    const char *name;
    const char *clue;
} FragmentSite;

typedef struct {
    Scene scene;
    float player_x, player_z, player_yaw;
    float player_pitch;
    float car_x, car_z, car_yaw, car_speed;
    float elapsed;
    float scene_time;
    float stamina;
    float flashlight_charge;
    bool flashlight_on;
    bool door_open;
    bool note_found;
    bool journal_seen;
    bool crouched;
    bool enemy_active;
    bool enemy_has_appeared;
    bool enemy_visible;
    bool enemy_telegraph;
    float enemy_x, enemy_z;
    float enemy_cooldown;
    float enemy_reveal_timer;
    float enemy_distance;
    float scare_intensity;
    int fragments;
    unsigned int fragment_mask;
    int menu_selection;
    int options_selection;
    float message_timer;
    float note_time;
    float last_cabin_event_time;
    float flicker_timer;
    int cabin_event_step;
    char message[160];
    float camera_bob;
    bool show_controls;
    bool paused;
} Game;

/* Platform boundary: desktop and Xenon implement only input, clock and presentation. */
typedef struct {
    void *opaque;
    int width;
    int height;
    bool initialized;
} Platform;

static inline float sg_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
static inline float sg_lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float sg_sq(float v) { return v * v; }
static inline float sg_dist2(float ax, float az, float bx, float bz) {
    return sg_sq(ax - bx) + sg_sq(az - bz);
}
static inline Vec3 sg_v3(float x, float y, float z) { Vec3 v = {x,y,z}; return v; }

float world_height(float x, float z);
const FragmentSite *world_fragment_sites(void);
void world_render(Renderer *r, const Game *g);
void game_init(Game *g);
void game_start(Game *g);
void game_update(Game *g, const InputState *in, float dt);
void game_render(Renderer *r, const Game *g);
void game_collect_fragment(Game *g, int index);
bool game_self_test(void);

/* A plataforma pode trocar por uma versao paralela: chama job(k) para k=0..5. */
typedef void (*RenderJob)(int stripe);
extern void (*renderer_parallel)(RenderJob job);
void renderer_flush(Renderer *r);
void renderer_set_scale(Renderer *r, int ss);
bool renderer_init(Renderer *r, int width, int height);
void renderer_destroy(Renderer *r);
void renderer_begin(Renderer *r, Vec3 camera, float yaw, float pitch, bool flashlight);
void renderer_triangle(Renderer *r, Vec3 a, Vec3 b, Vec3 c, uint32_t color);
void renderer_box(Renderer *r, Vec3 center, Vec3 size, uint32_t color);
void renderer_cylinder(Renderer *r, float x, float y0, float z, float radius, float height, uint32_t color, int sides);
void renderer_cone(Renderer *r, float x, float y0, float z, float radius, float height, uint32_t color, int sides);
void renderer_line3(Renderer *r, Vec3 a, Vec3 b, float radius, uint32_t color);
void renderer_rect(Renderer *r, int x, int y, int w, int h, uint32_t color);
void renderer_line2(Renderer *r, int x0, int y0, int x1, int y1, uint32_t color);
void renderer_circle(Renderer *r, int cx, int cy, int radius, uint32_t color);
void renderer_text(Renderer *r, int x, int y, const char *text, uint32_t color, int scale);
void renderer_text_center(Renderer *r, int y, const char *text, uint32_t color, int scale);
void renderer_sky(Renderer *r, bool red_tint);
bool renderer_write_ppm(const Renderer *r, const char *path);

/* Testable progression helpers; these are also used by interaction code. */
bool game_can_collect(const Game *g, int index);
bool game_has_all_fragments(const Game *g);

#endif
