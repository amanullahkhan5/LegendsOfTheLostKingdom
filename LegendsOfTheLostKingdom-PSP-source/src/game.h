/*
 * Legends of the Lost Kingdom - PSP homebrew
 * Shared declarations.
 */
#ifndef GAME_H
#define GAME_H

#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <psprtc.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define SCR_W 480
#define SCR_H 272
#define BUF_W 512
#define PI 3.14159265f

/* 0xAABBGGRR */
#define RGBA(r,g,b,a) ((unsigned int)(((a)<<24)|((b)<<16)|((g)<<8)|(r)))
#define RGB(r,g,b) RGBA(r,g,b,255)

typedef struct { float x, y, z; } V3;
typedef struct { unsigned int color; float x, y, z; } Vtx;
typedef struct { float u, v; unsigned int color; float x, y, z; } TVtx;

#define VTX_FMT (GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D)
#define VTX_FMT2D (GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D)
#define TVTX_FMT2D (GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D)

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float frand(void) { return (rand() & 0x7fff) / 32767.0f; }
static inline float wrap_angle(float a) { while (a > PI) a -= 2*PI; while (a < -PI) a += 2*PI; return a; }
unsigned int col_scale(unsigned int c, float f);
unsigned int col_lerp(unsigned int a, unsigned int b, float t);

/* ---------- input ---------- */
typedef struct {
    unsigned int held, pressed, released;
    float lx, ly;   /* -1..1, ly negative = up */
} Input;
extern Input in;

/* ---------- gfx.c ---------- */
void gfx_init(void);
void gfx_begin(unsigned int clear);
void gfx_end(void);
void gfx_set3d(V3 eye, V3 at, float fov, unsigned int fogCol, float fogNear, float fogFar);
void gfx_push(void);
void gfx_pop(void);
void gfx_translate(float x, float y, float z);
void gfx_rotx(float a);
void gfx_roty(float a);
void gfx_rotz(float a);
void gfx_cube(float sx, float sy, float sz, unsigned int color);           /* base at y=0 */
void gfx_cube_c(float sx, float sy, float sz, unsigned int color);         /* centered */
void gfx_cone(int sides, float r, float h, unsigned int color);
void gfx_box(float x, float y, float z, float sx, float sy, float sz, float yaw, unsigned int color);
void gfx_draw_static(const Vtx *v, int count);
void gfx_billboard(float x, float y, float z, float size, unsigned int color);
void gfx_line3(V3 a, V3 b, unsigned int ca, unsigned int cb);
void gfx_alpha_mode(int on);   /* disables depth writes for translucent passes */
V3   gfx_cam_right(void);
V3   gfx_cam_up(void);
V3   gfx_cam_fwd(void);
V3   gfx_cam_pos(void);
int  gfx_project(V3 p, float *sx, float *sy);

void gfx_begin2d(void);
void gfx_rect(float x, float y, float w, float h, unsigned int color);
void gfx_grad(float x, float y, float w, float h, unsigned int top, unsigned int bot);
void gfx_text(float x, float y, const char *s, unsigned int color, float scale);
void gfx_textc(float cx, float y, const char *s, unsigned int color, float scale);
int  gfx_text_wrap(float x, float y, float w, const char *s, int maxChars, unsigned int color);
float gfx_text_w(const char *s, float scale);
void gfx_frame(float x, float y, float w, float h);
void gfx_map_tex_set(const unsigned int *pix);
void gfx_map_draw(float x, float y, float w, float h, float u0, float v0, float u1, float v1, unsigned int col);

/* ---------- audio.c ---------- */
enum { MUS_NONE, MUS_TITLE, MUS_FIELD, MUS_NIGHT, MUS_VILLAGE, MUS_TEMPLE, MUS_CAVE, MUS_BOSS, MUS_FINAL, MUS_ENDING, MUS_COUNT };
enum { SFX_SWING, SFX_HIT, SFX_HURT, SFX_JUMP, SFX_CHEST, SFX_ARROW, SFX_MAGIC, SFX_MENU, SFX_SELECT, SFX_PICKUP, SFX_DOOR, SFX_FIRE, SFX_BLOCK, SFX_BOSSHIT, SFX_THUNDER, SFX_SPLASH, SFX_COUNT };
void audio_init(void);
void audio_music(int theme);
void audio_sfx(int id);
void audio_volume(int music, int sfx);

/* ---------- world.c ---------- */
#define TN 96
#define TCELL 3.0f
#define WSIZE (TN*TCELL)
#define WATER_Y 0.0f

enum { AREA_OVERWORLD = 0, AREA_T_WIND, AREA_T_EMBER, AREA_T_STONE, AREA_CAVE, AREA_CITADEL, AREA_COUNT };

enum {
    OT_NONE, OT_TREE, OT_PINE, OT_ROCK, OT_BUSH, OT_FLOWER, OT_HOUSE, OT_PILLAR, OT_RUINWALL,
    OT_TEMPLE, OT_CAVE, OT_CHEST, OT_FEATHER, OT_ORE, OT_HERB, OT_ISLAND, OT_CITADEL,
    OT_WATERFALL, OT_WELL, OT_CAULDRON, OT_SHRINE, OT_FENCE, OT_LAMP, OT_UPDRAFT, OT_STONEPILLAR,
    OT_CRYSTAL, OT_ARCH
};

typedef struct {
    unsigned char type, flag;
    short id;          /* chest id / temple area / npc idx */
    float x, y, z, yaw, s;
    float hp;
} Obj;

#define MAX_OBJ 1100
extern Obj objs[MAX_OBJ];
extern int nobjs;
extern int curArea;

typedef struct { float x0, y0, z0, x1, y1, z1; unsigned char climb; short obj; } Solid;
#define MAX_SOLID 700
extern Solid solids[MAX_SOLID];
extern int nsolids;

void  world_init(void);
float terrain_h(float x, float z);
float surface_h(float x, float z, float y);
int   solid_climbable_at(float x, float z, float y);
void  world_draw(V3 cam);
void  world_draw_water(V3 cam);
void  world_rebuild_solids(void);
void  world_build_map(unsigned int *pix);   /* 128x128 */
int   world_in_water(float x, float z);

/* interiors */
#define IMAX 24
#define TS 4.0f
typedef struct {
    const char *name;
    int music;
    int ability;      /* ability granted by altar (bit) */
    unsigned int floorCol, wallCol, fogCol, accent;
    const char *rows[IMAX];
} LevelDef;
extern const LevelDef levels[AREA_COUNT];

typedef struct {
    int w, h;
    char t[IMAX][IMAX];
    float pillar[IMAX][IMAX];
    unsigned char lit[IMAX][IMAX];   /* braziers, windmills, switches, plates */
    unsigned char blk[IMAX][IMAX];   /* pushable blocks */
    unsigned char blkHome[IMAX][IMAX];
    float blkPush;
    int killOpen;
    int doorOpen, gateClosed, bossActive, bossDone, portal;
    float portalX, portalZ;
    float startX, startZ;
    int chestBase;
} Interior;
extern Interior inter;

void  interior_load(int area);
float interior_floor(float x, float z, float y);
void  interior_draw(V3 cam);
void  interior_update(float dt);
int   interior_tile(float x, float z);
char  interior_char(int tx, int tz);
void  interior_check_puzzle(void);

/* ---------- entities.c ---------- */
enum { PS_GROUND, PS_AIR, PS_GLIDE, PS_CLIMB, PS_SWIM, PS_ROLL, PS_DEAD };
enum { AB_GALE = 1, AB_EMBER = 2, AB_STONE = 4 };
enum { MAT_WOOD, MAT_ORE, MAT_HERB, MAT_CRYSTAL, MAT_THORN, MAT_SHARD, MAT_COUNT };

typedef struct {
    float x, y, z, vx, vy, vz, yaw;
    int state;
    float hp; int maxhp;
    float stamina, maxStamina; float stamLock;
    float atkTimer; int combo; float comboWindow; int atkHit;
    float rollTimer, invuln, hurtFlash;
    float blockTimer; int blocking;
    int weapon;  /* 0 sword 1 bow */
    int aiming; float aimPitch;
    float climbDirX, climbDirZ;
    float walkPhase, speed;
    float fallStartY;
    float abilityCD;
    int lockTarget;
    float safeX, safeY, safeZ;
} Player;
extern Player pl;

enum { EN_BRAMBLING, EN_KNIGHT, EN_WISP, EN_B_WARDEN, EN_B_WYRM, EN_B_COLOSSUS, EN_B_KING };
typedef struct {
    int alive, type;
    float x, y, z, vx, vy, vz, yaw;
    float hp, maxhp;
    int state; float timer, atkCD, flash, stun;
    float homeX, homeZ;
    float anim;
    int phase;
    float tx, tz;
} Enemy;
#define MAX_EN 40
extern Enemy ens[MAX_EN];

void ent_reset_overworld_enemies(void);
void ent_clear(void);
int  ent_spawn(int type, float x, float y, float z);
void player_update(float dt);
void enemies_update(float dt);
void projectiles_update(float dt);
void particles_update(float dt);
void ents_draw(void);
void player_draw(void);
void particles_spawn(float x, float y, float z, int n, unsigned int col, float spd, float life);
void particles_draw(void);
void player_hurt(float dmg, float fromX, float fromZ);
int  boss_index(void);
void proj_spawn(int owner, int type, float x, float y, float z, float vx, float vy, float vz, float dmg);
void ents_clear_projectiles(void);
void draw_npc_model(int kind, float x, float y, float z, float yaw, float t);

/* ---------- game.c ---------- */
enum { ST_TITLE, ST_INTRO, ST_PLAY, ST_PAUSE, ST_DIALOG, ST_SHOP, ST_GAMEOVER, ST_ENDING };
enum { W_CLEAR, W_CLOUDY, W_FOG, W_RAIN, W_STORM };

typedef struct {
    int state;
    float time;         /* 0..24 */
    int day;
    int weather; float weatherTimer; float lightning;
    float gameTime;
    int mats[MAT_COUNT];
    int gold, arrows, potions, tonics;
    int swordLv, shieldLv;
    int abilities, selAbility;
    int templesDone;     /* bits 1<<AREA_x */
    int quest;           /* main quest stage */
    int sideLantern;     /* 0 none,1 accepted,2 found,3 done */
    int sideHunter;      /* 0,1 accepted,2 done */
    int sideMerchant;    /* 0,1,2 */
    unsigned int chests[3];
    unsigned int feathers;
    int hearts;          /* heart containers collected */
    int gameCleared;
    int lanternItem;
    int kills;
    /* settings */
    int musicVol, sfxVol, camSpeed, invertCam, showMap;
    float camYaw, camPitch, camDist;
    float shake;
    float msgTimer; char msg[64];
    int bossIdx;
    float respawnX, respawnZ;
    int fromArea;
} Game;
extern Game g;

void game_message(const char *fmt, ...);
void dialog_start(const char *speaker, const char **lines, int n, int action);
void game_enter_area(int area);
void game_leave_interior(void);
void game_boss_defeated(int type);
void game_give_material(int m, int n);
int  game_open_chest(int id);
int  game_is_night(void);
void game_feather(int id);
void game_try_interact(void);
int  game_interact_available(char *label);

#endif
