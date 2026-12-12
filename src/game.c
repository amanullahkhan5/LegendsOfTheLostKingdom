/*
 * LEGENDS OF THE LOST KINGDOM
 * An original open-world action adventure for Sony PSP.
 * Main loop, story, NPCs, menus, HUD, sky/weather, save system.
 */
#include "game.h"
#include <stdarg.h>

PSP_MODULE_INFO("LOTLK", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);

Game g;
Input in;

static unsigned int __attribute__((aligned(16))) mapPix[128 * 128];
static volatile int exitReq = 0;
static int running = 1;

#define SAVE_DIR "ms0:/PSP/SAVEDATA/LOTLK00001"
#define SAVE_PATH SAVE_DIR "/SAVE.BIN"
#define SAVE_MAGIC 0x4C4F544Bu
#define SAVE_VER 3

/* ---------------- callbacks ---------------- */
static int exit_cb(int a, int b, void *c) { (void)a; (void)b; (void)c; exitReq = 1; return 0; }
static int cb_thread(SceSize args, void *argp)
{
    int id = sceKernelCreateCallback("Exit Callback", exit_cb, NULL);
    (void)args; (void)argp;
    sceKernelRegisterExitCallback(id);
    sceKernelSleepThreadCB();
    return 0;
}
static void setup_callbacks(void)
{
    int th = sceKernelCreateThread("cb_thread", cb_thread, 0x11, 0xFA0, 0, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
}

/* ---------------- input ---------------- */
static void read_input(void)
{
    SceCtrlData pad;
    unsigned int old = in.held;
    float lx, ly;
    sceCtrlPeekBufferPositive(&pad, 1);
    in.held = pad.Buttons;
    in.pressed = in.held & ~old;
    in.released = old & ~in.held;
    lx = (pad.Lx - 128) / 127.0f; ly = (pad.Ly - 128) / 127.0f;
    if (fabsf(lx) < 0.25f) lx = 0; if (fabsf(ly) < 0.25f) ly = 0;
    in.lx = clampf(lx, -1, 1); in.ly = clampf(ly, -1, 1);
}

/* ---------------- messages & dialog ---------------- */
void game_message(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g.msg, sizeof(g.msg), fmt, ap);
    va_end(ap);
    g.msgTimer = 3.0f;
}

enum { ACT_NONE, ACT_QUEST1, ACT_SHOP, ACT_SMITH, ACT_COOK, ACT_PIP_REWARD, ACT_HUNTER_REWARD, ACT_MERCHANT_REWARD,
       ACT_ALTAR, ACT_ENDING, ACT_SHRINE, ACT_START_PLAY };

static const char *dlgSpeaker;
static const char *dlgLines[12];
static int dlgCount, dlgIdx, dlgAction;
static float dlgChars;
static int prevState = ST_PLAY;

void dialog_start(const char *speaker, const char **lines, int n, int action)
{
    int i;
    if (n > 12) n = 12;
    dlgSpeaker = speaker;
    for (i = 0; i < n; i++) dlgLines[i] = lines[i];
    dlgCount = n; dlgIdx = 0; dlgChars = 0; dlgAction = action;
    prevState = g.state == ST_DIALOG ? ST_PLAY : g.state;
    g.state = ST_DIALOG;
    audio_sfx(SFX_SELECT);
}

/* ---------------- NPCs ---------------- */
typedef struct { const char *name; int kind; float x, z, yaw; } NPC;
static const NPC npcs[] = {
    {"Elder Maren", 0, 141, 211, 0.3f},
    {"Tobb the Merchant", 1, 153, 219, -PI / 2},
    {"Ilsa the Smith", 2, 131, 213, PI / 2},
    {"Pip", 3, 149, 231, PI},
    {"Dorran the Hunter", 4, 161, 213, -PI / 2},
    {"Sage Vela", 5, 148, 152, PI},
    {"Lio the Bard", 6, 139, 232, 0.5f},
};
#define NNPC (int)(sizeof(npcs) / sizeof(npcs[0]))

static int count_bits(unsigned int v) { int c = 0; while (v) { c += v & 1; v >>= 1; } return c; }
static int temples_count(void) { return count_bits(g.templesDone & ((1 << AREA_T_WIND) | (1 << AREA_T_EMBER) | (1 << AREA_T_STONE))); }
static int all_temples(void) { return temples_count() == 3; }

static int shopKind = 0, shopCursor = 0;

static void npc_talk(int i)
{
    static const char *L[12];
    int n = 0, act = ACT_NONE;
    switch (i) {
    case 0:
        if (g.quest == 0) {
            L[n++] = "Kael! So the Dawn Shrine woke you at last. Lumen said you would come.";
            L[n++] = "A hundred years ago Morvakar, the Hollow King, seized the Sky Citadel above us. Since then Aerthal has withered.";
            L[n++] = "Three temples hold the old seals: Winds in the western forest, Embers in the red eastern crags, and Stone high in the northern peaks.";
            L[n++] = "Each has fallen to a corrupted guardian. Free all three and the barrier around the Citadel will fade.";
            L[n++] = "Then ride the Skywell updraft, just north of the Dawn Shrine, and face him.";
            L[n++] = "Take this Windcloak: press X in mid-air to glide. And here are some gold coins and arrows for the road.";
            act = ACT_QUEST1;
        } else if (g.gameCleared) {
            L[n++] = "The sky is clear again. Aerthal will remember the Dawnwarden. Thank you, Kael.";
        } else if (all_temples()) {
            L[n++] = "I felt it - all three seals are restored! The barrier is gone.";
            L[n++] = "Glide inside the Skywell's winds to rise into the sky, then glide to the great island. Morvakar awaits.";
        } else {
            static char buf[96];
            snprintf(buf, sizeof(buf), "You have restored %d of 3 seals. Check your map (START) for the temples.", temples_count());
            L[n++] = buf;
            L[n++] = "If the road is hard, ask Ilsa to temper your blade, and cook Healing Draughts at the cauldron.";
        }
        break;
    case 1:
        if (g.sideMerchant == 0) {
            L[n++] = "Tobb's Traveling Goods! Arrows, draughts, tonics - all fresh.";
            L[n++] = "Say, if you find 5 Crystal Shards, bring them to me. I'll pay handsomely.";
            g.sideMerchant = 1; act = ACT_SHOP;
        } else if (g.sideMerchant == 1 && g.mats[MAT_CRYSTAL] >= 5) {
            L[n++] = "Five Crystal Shards! Marvellous. Here: 120 gold and two Stamina Tonics.";
            act = ACT_MERCHANT_REWARD;
        } else { L[n++] = "Take a look at my wares, friend."; act = ACT_SHOP; }
        break;
    case 2:
        L[n++] = "Need your steel improved? Bring ore and monster parts, and I'll work the forge.";
        act = ACT_SMITH;
        break;
    case 3:
        if (g.sideLantern == 0) {
            L[n++] = "Waaah... I went exploring in Glimmer Cave, past the lake to the south-east...";
            L[n++] = "Something chased me and I dropped my lantern! It was my grandpa's. Can you find it?";
            g.sideLantern = 1;
        } else if (g.sideLantern == 2 || (g.sideLantern == 1 && g.lanternItem)) {
            L[n++] = "My lantern! You found it! Thank you, thank you!";
            L[n++] = "Grandpa said this charm makes your heart stronger. You should have it!";
            act = ACT_PIP_REWARD;
        } else if (g.sideLantern == 3) L[n++] = "I'm going to be a Dawnwarden too someday!";
        else L[n++] = "Glimmer Cave is south-east, past Mirror Lake. Please find my lantern!";
        break;
    case 4:
        if (g.sideHunter == 0) {
            L[n++] = "Hollow Knights prowl the ruins. Their armour sheds Hollow Shards when they fall.";
            L[n++] = "Bring me 5 shards and I'll give you my spare quiver and a fair bounty.";
            g.sideHunter = 1;
        } else if (g.sideHunter == 1 && g.mats[MAT_SHARD] >= 5) {
            L[n++] = "Five shards! You're a true hunter. Take 40 arrows and 150 gold.";
            act = ACT_HUNTER_REWARD;
        } else if (g.sideHunter == 2) L[n++] = "At night the Knights grow stronger. Keep your shield up.";
        else L[n++] = "Hollow Knights guard the old ruins. Their shards are what I need.";
        break;
    case 5:
        L[n++] = "I am Vela. I study the winds of the Skywell behind me.";
        L[n++] = "Glide into the rising column and it will carry you high. From there you can reach the floating isles.";
        L[n++] = "Sky Feathers are scattered across Aerthal. Every four you gather strengthen your spirit (stamina).";
        L[n++] = "Remember: the rain makes stone slippery. Climb in fair weather.";
        break;
    default:
        L[n++] = "~ They say the Citadel was built by the sky-folk, who taught us to ride the wind... ~";
        L[n++] = "~ When the Hollow King came, the three guardians sealed him away - but the seals cracked with time. ~";
        L[n++] = "Strike crystal switches with your blade, burn what blocks your path, and lift what you cannot climb!";
        break;
    }
    dialog_start(npcs[i].name, L, n, act);
}

/* ---------------- loot & items ---------------- */
static const char *matNames[MAT_COUNT] = {"Wood", "Ore", "Herb", "Crystal Shard", "Thorn", "Hollow Shard"};

void game_give_material(int m, int n)
{
    g.mats[m] += n;
    if (g.mats[m] > 999) g.mats[m] = 999;
    game_message("+%d %s", n, matNames[m]);
    audio_sfx(SFX_PICKUP);
}

int game_open_chest(int id)
{
    if ((g.chests[id >> 5] >> (id & 31)) & 1) return 0;
    g.chests[id >> 5] |= 1u << (id & 31);
    audio_sfx(SFX_CHEST);
    switch (id) {
    case 0: g.gold += 50; game_message("Found 50 gold!"); break;
    case 1: g.arrows += 15; game_message("Found 15 arrows!"); break;
    case 2: g.mats[MAT_CRYSTAL] += 3; game_message("Found 3 Crystal Shards!"); break;
    case 3: g.potions++; game_message("Found a Healing Draught!"); break;
    case 4: g.gold += 100; game_message("Found 100 gold!"); break;
    case 5: g.mats[MAT_ORE] += 4; game_message("Found 4 Ore!"); break;
    case 6: g.gold += 80; game_message("Found 80 gold!"); break;
    case 7: g.tonics += 2; game_message("Found 2 Stamina Tonics!"); break;
    case 8: g.mats[MAT_SHARD] += 3; game_message("Found 3 Hollow Shards!"); break;
    case 9: g.potions += 2; game_message("Found 2 Healing Draughts!"); break;
    case 10: g.gold += 120; game_message("Found 120 gold!"); break;
    case 11: g.arrows += 20; game_message("Found 20 arrows!"); break;
    case 16: g.gold += 100; g.arrows += 10; game_message("Found 100 gold and 10 arrows!"); break;
    case 18: g.potions += 2; game_message("Found 2 Healing Draughts!"); break;
    case 20: g.gold += 150; game_message("Found 150 gold!"); break;
    case 22: g.mats[MAT_CRYSTAL] += 5; g.gold += 60; game_message("Found 5 Crystals and 60 gold!"); break;
    case 24: g.potions += 3; game_message("Found 3 Healing Draughts!"); break;
    case 25: g.arrows += 30; game_message("Found 30 arrows!"); break;
    default: g.gold += 30; game_message("Found 30 gold!"); break;
    }
    return 1;
}

int game_is_night(void) { return g.time >= 20.0f || g.time < 5.0f; }

void game_feather(int id)
{
    int n;
    if ((g.feathers >> id) & 1) return;
    g.feathers |= 1u << id;
    n = count_bits(g.feathers);
    audio_sfx(SFX_CHEST);
    if (n % 4 == 0) {
        pl.maxStamina += 25; pl.stamina = pl.maxStamina;
        game_message("Sky Feather %d/12! Max stamina increased!", n);
    } else game_message("Sky Feather %d/12 (%d more for stamina)", n, 4 - n % 4);
}

/* ---------------- areas ---------------- */
static void set_player_at(float x, float y, float z, float yaw)
{
    pl.x = x; pl.y = y; pl.z = z; pl.vx = pl.vy = pl.vz = 0; pl.yaw = yaw;
    pl.state = PS_GROUND; pl.safeX = x; pl.safeY = y; pl.safeZ = z;
    g.camYaw = yaw;
}

static void area_exit_point(int area, float *x, float *y, float *z)
{
    int i;
    for (i = 0; i < nobjs; i++) {
        Obj *o = &objs[i];
        if ((o->type == OT_TEMPLE || o->type == OT_CAVE || o->type == OT_CITADEL) && o->id == area) {
            if (o->type == OT_TEMPLE) { *x = o->x; *z = o->z + 8.0f; *y = terrain_h(*x, *z); }
            else if (o->type == OT_CAVE) { *x = o->x; *z = o->z - 4.0f; *y = terrain_h(*x, *z); }
            else { *x = o->x; *z = o->z + 8.0f; *y = 56.0f; }
            return;
        }
    }
    *x = 150; *z = 178; *y = terrain_h(150, 178);
}

void game_enter_area(int area)
{
    g.fromArea = area;
    interior_load(area);
    set_player_at(inter.startX, 0, inter.startZ, PI);
    g.camDist = 5.0f;
    audio_music(levels[area].music);
    game_message("%s", levels[area].name);
    g.msgTimer = 3.5f;
    audio_sfx(SFX_DOOR);
}

void game_leave_interior(void)
{
    float x, y, z;
    int from = curArea;
    curArea = AREA_OVERWORLD;
    world_rebuild_solids();
    area_exit_point(from, &x, &y, &z);
    set_player_at(x, y, z, 0);
    g.respawnX = x; g.respawnZ = z;
    ent_reset_overworld_enemies();
    g.camDist = 6.0f;
    audio_sfx(SFX_DOOR);
    game_message("Aerthal");
}

void game_boss_defeated(int type)
{
    static const char *L[6];
    int n = 0;
    inter.bossDone = 1; inter.bossActive = 0; inter.gateClosed = 0; inter.portal = 1;
    g.bossIdx = -1;
    if (type == EN_B_KING) {
        L[n++] = "Morvakar: \"No... the light... it was never meant to return...\"";
        L[n++] = "The Hollow King crumbles into drifting ash. The Citadel's crystal heart blazes with dawnlight.";
        L[n++] = "Lumen: \"You did it, Kael. The kingdom breathes again. Aerthal is free.\"";
        g.templesDone |= 1 << AREA_CITADEL;
        dialog_start("", L, n, ACT_ENDING);
        audio_music(MUS_ENDING);
        return;
    }
    g.templesDone |= 1 << curArea;
    g.hearts++; pl.maxhp++; pl.hp = pl.maxhp;
    audio_music(MUS_TEMPLE);
    L[n++] = "The guardian's corruption fades. A Heart Container rises from its light! (+1 max heart)";
    if (all_temples()) L[n++] = "Lumen: \"All three seals are restored! The Citadel's barrier is falling. To the Skywell, Kael!\"";
    else L[n++] = "Lumen: \"The seal is restored. Step into the light to return to the surface.\"";
    dialog_start("", L, n, ACT_NONE);
}

/* ---------------- interaction ---------------- */
enum { IK_NONE, IK_NPC, IK_CHEST, IK_HERB, IK_TEMPLE, IK_CAVE, IK_CITADEL, IK_COOK, IK_SHRINE, IK_ICHEST, IK_ALTAR, IK_EXIT };

static int find_interaction(int *idx)
{
    int i;
    float fx = sinf(pl.yaw), fz = cosf(pl.yaw);
    if (curArea == AREA_OVERWORLD) {
        for (i = 0; i < NNPC; i++) {
            float dx = npcs[i].x - pl.x, dz = npcs[i].z - pl.z;
            if (dx * dx + dz * dz < 2.6f * 2.6f && fabsf(terrain_h(npcs[i].x, npcs[i].z) - pl.y) < 2) { *idx = i; return IK_NPC; }
        }
        for (i = 0; i < nobjs; i++) {
            Obj *o = &objs[i];
            float dx = o->x - pl.x, dz = o->z - pl.z, d2 = dx * dx + dz * dz;
            if (d2 > 36) continue;
            switch (o->type) {
            case OT_CHEST:
                if (d2 < 2.4f * 2.4f && fabsf(o->y - pl.y) < 1.5f && !((g.chests[o->id >> 5] >> (o->id & 31)) & 1)) { *idx = i; return IK_CHEST; }
                break;
            case OT_HERB:
                if (!o->flag && d2 < 1.8f * 1.8f) { *idx = i; return IK_HERB; }
                break;
            case OT_TEMPLE: {
                float ex = o->x - pl.x, ez = o->z + 6.5f - pl.z;
                if (ex * ex + ez * ez < 3.0f * 3.0f && fabsf(pl.y - o->y) < 2) { *idx = i; return IK_TEMPLE; }
                break; }
            case OT_CAVE: {
                float ex = o->x - pl.x, ez = o->z - 2.0f - pl.z;
                if (ex * ex + ez * ez < 3.0f * 3.0f) { *idx = i; return IK_CAVE; }
                break; }
            case OT_CAULDRON:
                if (d2 < 2.5f * 2.5f) { *idx = i; return IK_COOK; }
                break;
            case OT_SHRINE:
                if (d2 < 3.4f * 3.4f) { *idx = i; return IK_SHRINE; }
                break;
            }
        }
        {
            float dx = 144 - pl.x, dz = 93.5f - pl.z;
            if (dx * dx + dz * dz < 3.5f * 3.5f && pl.y > 54) { *idx = 0; return IK_CITADEL; }
        }
    } else {
        int tx = (int)(pl.x / TS), tz = (int)(pl.z / TS);
        int fx2 = (int)((pl.x + fx * 2.6f) / TS), fz2 = (int)((pl.z + fz * 2.6f) / TS);
        char c = interior_char(fx2, fz2);
        if (interior_char(tx, tz) == 'X') { *idx = 0; return IK_EXIT; }
        if (c == 'C') {
            int id = inter.chestBase + inter.lit[fz2][fx2];
            if (!((g.chests[id >> 5] >> (id & 31)) & 1)) { *idx = id; return IK_ICHEST; }
        }
        if (c == 'A' && !inter.lit[fz2][fx2]) { *idx = fz2 * IMAX + fx2; return IK_ALTAR; }
        (void)fz;
    }
    return IK_NONE;
}

int game_interact_available(char *label)
{
    int idx, k = find_interaction(&idx);
    static const char *names[] = {"", "Talk", "Open", "Pick", "Enter", "Enter", "Enter", "Cook", "Pray", "Open", "Touch", "Leave"};
    if (label) strcpy(label, names[k]);
    return k != IK_NONE;
}

void game_try_interact(void)
{
    int idx, k = find_interaction(&idx);
    static const char *L[6];
    switch (k) {
    case IK_NPC: {
        float dx = pl.x - npcs[idx].x, dz = pl.z - npcs[idx].z;
        (void)dx; (void)dz;
        npc_talk(idx);
        break; }
    case IK_CHEST: game_open_chest(objs[idx].id); break;
    case IK_HERB: objs[idx].flag = 1; game_give_material(MAT_HERB, 1); break;
    case IK_TEMPLE: game_enter_area(objs[idx].id); break;
    case IK_CAVE: game_enter_area(AREA_CAVE); break;
    case IK_CITADEL:
        if (all_temples()) game_enter_area(AREA_CITADEL);
        else game_message("A dark seal bars the way. Restore all three temples.");
        break;
    case IK_COOK: shopKind = 2; shopCursor = 0; g.state = ST_SHOP; audio_sfx(SFX_SELECT); break;
    case IK_SHRINE:
        pl.hp = pl.maxhp; pl.stamina = pl.maxStamina;
        g.respawnX = objs[idx].x; g.respawnZ = objs[idx].z + 4;
        L[0] = "Warm light washes over you. Hearts restored. (Save your journey from the START menu.)";
        dialog_start("Dawn Shrine", L, 1, ACT_NONE);
        break;
    case IK_ICHEST: game_open_chest(idx); break;
    case IK_ALTAR: {
        int ab = levels[curArea].ability, n = 0;
        inter.lit[idx / IMAX][idx % IMAX] = 1;
        g.abilities |= ab; g.selAbility = ab;
        audio_sfx(SFX_MAGIC);
        if (ab == AB_GALE) {
            L[n++] = "You learned GALE BURST! Press Triangle to unleash a gust of wind.";
            L[n++] = "Gusts spin windmills, shove stone blocks and knock flying foes to the ground. Used while gliding, it lifts you up!";
        } else if (ab == AB_EMBER) {
            L[n++] = "You learned EMBER RUNE! Press Triangle to hurl a fireball.";
            L[n++] = "Fire lights braziers and burns away brambles. SELECT switches between abilities.";
        } else {
            L[n++] = "You learned STONE LIFT! Press Triangle near a rune stone to raise a pillar.";
            L[n++] = "Out in the wild, Stone Lift raises a pillar wherever you stand facing - climb it to reach new heights.";
        }
        dialog_start("Ancient Altar", L, n, ACT_NONE);
        break; }
    case IK_EXIT: game_leave_interior(); break;
    }
}

/* ---------------- save/load ---------------- */
typedef struct { unsigned int magic, version; Game gs; Player ps; int area; } SaveFile;
static SaveFile sf;

static int save_game(void)
{
    SceUID fd;
    sf.magic = SAVE_MAGIC; sf.version = SAVE_VER; sf.gs = g; sf.ps = pl; sf.area = curArea;
    sceIoMkdir("ms0:/PSP", 0777);
    sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
    sceIoMkdir(SAVE_DIR, 0777);
    fd = sceIoOpen(SAVE_PATH, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return 0;
    sceIoWrite(fd, &sf, sizeof(sf));
    sceIoClose(fd);
    return 1;
}

static int save_exists(void)
{
    SceUID fd = sceIoOpen(SAVE_PATH, PSP_O_RDONLY, 0);
    if (fd < 0) return 0;
    sceIoClose(fd);
    return 1;
}

static int load_game(void)
{
    SceUID fd = sceIoOpen(SAVE_PATH, PSP_O_RDONLY, 0);
    int r;
    if (fd < 0) return 0;
    r = sceIoRead(fd, &sf, sizeof(sf));
    sceIoClose(fd);
    if (r != (int)sizeof(sf) || sf.magic != SAVE_MAGIC || sf.version != SAVE_VER) return 0;
    g = sf.gs; pl = sf.ps;
    g.state = ST_PLAY; g.msgTimer = 0; g.bossIdx = -1; g.shake = 0;
    curArea = AREA_OVERWORLD;
    world_rebuild_solids();
    if (sf.area != AREA_OVERWORLD) game_enter_area(sf.area);
    else { ent_reset_overworld_enemies(); pl.state = PS_GROUND; pl.y = surface_h(pl.x, pl.z, pl.y + 1); }
    pl.lockTarget = -1;
    audio_volume(g.musicVol, g.sfxVol);
    return 1;
}

/* ---------------- new game ---------------- */
static void new_game(void)
{
    int ms = 7, ss = 8, cs = 3, inv = 0, sm = 1;
    if (g.musicVol || g.sfxVol) { ms = g.musicVol; ss = g.sfxVol; cs = g.camSpeed; inv = g.invertCam; sm = g.showMap; }
    memset(&g, 0, sizeof(g));
    memset(&pl, 0, sizeof(pl));
    g.musicVol = ms; g.sfxVol = ss; g.camSpeed = cs; g.invertCam = inv; g.showMap = sm;
    g.time = 7.0f; g.day = 1; g.weather = W_CLEAR; g.weatherTimer = 240;
    g.swordLv = 1; g.shieldLv = 1; g.selAbility = AB_GALE;
    g.camDist = 6.0f; g.camPitch = 0.33f; g.bossIdx = -1;
    pl.maxhp = 3; pl.hp = 3; pl.maxStamina = 100; pl.stamina = 100; pl.lockTarget = -1;
    g.respawnX = 150; g.respawnZ = 177;
    curArea = AREA_OVERWORLD;
    world_init();
    ent_reset_overworld_enemies();
    set_player_at(150, terrain_h(150, 178), 178, PI);
}

/* ---------------- sky / weather ---------------- */
typedef struct { float h; unsigned int top, bot; float dark; } SkyKey;
static const SkyKey skyKeys[] = {
    {0, RGB(8, 12, 36), RGB(26, 32, 66), 0.45f},
    {4.5f, RGB(10, 14, 40), RGB(36, 40, 78), 0.40f},
    {6.0f, RGB(90, 110, 170), RGB(250, 170, 120), 0.10f},
    {8.0f, RGB(80, 150, 230), RGB(190, 220, 245), 0.0f},
    {16.5f, RGB(80, 150, 230), RGB(190, 220, 245), 0.0f},
    {18.5f, RGB(90, 80, 150), RGB(250, 140, 90), 0.08f},
    {20.5f, RGB(16, 20, 50), RGB(50, 44, 90), 0.38f},
    {24, RGB(8, 12, 36), RGB(26, 32, 66), 0.45f},
};

static void sky_colors(unsigned int *top, unsigned int *bot, float *dark)
{
    int i;
    float h = g.time;
    for (i = 0; i < (int)(sizeof(skyKeys) / sizeof(skyKeys[0])) - 1; i++) {
        if (h >= skyKeys[i].h && h <= skyKeys[i + 1].h) {
            float t = (h - skyKeys[i].h) / (skyKeys[i + 1].h - skyKeys[i].h);
            *top = col_lerp(skyKeys[i].top, skyKeys[i + 1].top, t);
            *bot = col_lerp(skyKeys[i].bot, skyKeys[i + 1].bot, t);
            *dark = lerpf(skyKeys[i].dark, skyKeys[i + 1].dark, t);
            break;
        }
    }
    if (g.weather >= W_CLOUDY) {
        float k = g.weather == W_STORM ? 0.75f : g.weather == W_RAIN ? 0.6f : 0.4f;
        *top = col_lerp(*top, col_scale(RGB(130, 136, 146), 1 - *dark), k);
        *bot = col_lerp(*bot, col_scale(RGB(160, 166, 172), 1 - *dark), k);
        if (g.weather == W_STORM) *dark += 0.12f;
    }
    if (g.lightning > 0) { *top = col_lerp(*top, RGB(240, 240, 255), g.lightning); *bot = col_lerp(*bot, RGB(240, 240, 255), g.lightning); }
}

static void update_time_weather(float dt)
{
    g.time += dt / 60.0f;   /* 1 in-game hour per real minute */
    if (g.time >= 24) { g.time -= 24; g.day++; }
    g.weatherTimer -= dt;
    if (g.weatherTimer <= 0) {
        float r = frand();
        int old = g.weather;
        g.weather = r < 0.45f ? W_CLEAR : r < 0.6f ? W_CLOUDY : r < 0.72f ? W_FOG : r < 0.92f ? W_RAIN : W_STORM;
        g.weatherTimer = 120 + frand() * 180;
        if (g.weather != old && curArea == AREA_OVERWORLD) {
            static const char *wn[] = {"The skies clear.", "Clouds roll in.", "A thick fog settles.", "Rain begins to fall.", "A storm is brewing!"};
            game_message("%s", wn[g.weather]);
        }
    }
    g.lightning -= dt * 3;
    if (g.weather == W_STORM && curArea == AREA_OVERWORLD && frand() < dt * 0.12f) { g.lightning = 1.0f; audio_sfx(SFX_THUNDER); }
}

static void draw_rain(V3 cam)
{
    int i;
    int n = g.weather == W_STORM ? 110 : 70;
    float t = g.gameTime;
    gfx_alpha_mode(1);
    for (i = 0; i < n; i++) {
        float ox = ((i * 7919) % 400) / 10.0f - 20, oz = ((i * 104729) % 400) / 10.0f - 20;
        float fall = fmodf(t * 22 + i * 3.7f, 16.0f);
        V3 a, b;
        a.x = cam.x + ox; a.z = cam.z + oz; a.y = cam.y + 8 - fall;
        b = a; b.y -= 1.0f; b.x += 0.15f;
        gfx_line3(a, b, RGBA(200, 210, 230, 30), RGBA(200, 210, 230, 160));
    }
    gfx_alpha_mode(0);
}

/* ---------------- camera ---------------- */
static V3 camEye, camAt;
static int camInit = 0;

static void update_camera(float dt, V3 *eye, V3 *at)
{
    float dist = g.camDist, height = 1.5f, pitch = g.camPitch, rotSpd = 0.6f + g.camSpeed * 0.45f;
    float fx, fz, side = 0;
    V3 te, ta;
    int dir = g.invertCam ? -1 : 1;
    if (g.state == ST_PLAY) {
        if (in.held & PSP_CTRL_LEFT) g.camYaw += rotSpd * dt * dir;
        if (in.held & PSP_CTRL_RIGHT) g.camYaw -= rotSpd * dt * dir;
        if ((in.pressed & PSP_CTRL_LTRIGGER) && pl.lockTarget < 0) g.camYaw = pl.yaw;
    }
    if (pl.lockTarget >= 0 && ens[pl.lockTarget].alive) {
        Enemy *e = &ens[pl.lockTarget];
        float target = atan2f(e->x - pl.x, e->z - pl.z);
        g.camYaw += wrap_angle(target - g.camYaw) * clampf(dt * 5, 0, 1);
    } else if (pl.speed > 4 && pl.state == PS_GROUND && fabsf(in.lx) > 0.3f) {
        g.camYaw += wrap_angle(pl.yaw - g.camYaw) * clampf(dt * 0.7f, 0, 1);
    }
    g.camYaw = wrap_angle(g.camYaw);
    if (pl.aiming) { dist = 2.3f; height = 1.7f; side = 0.7f; pitch = 0.1f - pl.aimPitch * 0.5f; }
    if (pl.state == PS_GLIDE) dist += 1.5f;
    if (pl.state == PS_CLIMB) { dist += 1.0f; pitch = 0.15f; }
    if (curArea != AREA_OVERWORLD && inter.bossActive) dist += 2.5f;
    fx = sinf(g.camYaw); fz = cosf(g.camYaw);
    ta.x = pl.x + (-fz) * side; ta.y = pl.y + height; ta.z = pl.z + fx * side;
    if (pl.aiming) { ta.x += fx * 4; ta.z += fz * 4; ta.y += sinf(pl.aimPitch) * 4; }
    te.x = pl.x - fx * dist * cosf(pitch) + (-fz) * side;
    te.z = pl.z - fz * dist * cosf(pitch) + fx * side;
    te.y = pl.y + height + dist * sinf(pitch) + 0.6f;
    /* collision */
    if (curArea == AREA_OVERWORLD) {
        float gnd = surface_h(te.x, te.z, te.y);
        if (gnd < 90 && te.y < gnd + 0.7f) te.y = gnd + 0.7f;
    } else {
        int k;
        float bx = pl.x, bz = pl.z, by = pl.y + height;
        for (k = 1; k <= 20; k++) {
            float t = k / 20.0f;
            float x = lerpf(bx, te.x, t), z = lerpf(bz, te.z, t), y = lerpf(by, te.y, t);
            if (interior_floor(x, z, y) > y - 0.3f) {
                float t2 = (k - 1.5f) / 20.0f; if (t2 < 0) t2 = 0;
                te.x = lerpf(bx, te.x, t2); te.z = lerpf(bz, te.z, t2); te.y = lerpf(by, te.y, t2) + 0.3f;
                break;
            }
        }
    }
    if (!camInit) { camEye = te; camAt = ta; camInit = 1; }
    {
        float k = clampf(dt * (pl.aiming ? 14 : 9), 0, 1);
        camEye.x = lerpf(camEye.x, te.x, k); camEye.y = lerpf(camEye.y, te.y, k); camEye.z = lerpf(camEye.z, te.z, k);
        camAt.x = lerpf(camAt.x, ta.x, clampf(dt * 14, 0, 1)); camAt.y = lerpf(camAt.y, ta.y, clampf(dt * 14, 0, 1)); camAt.z = lerpf(camAt.z, ta.z, clampf(dt * 14, 0, 1));
    }
    *eye = camEye; *at = camAt;
    if (g.shake > 0) { eye->x += (frand() - .5f) * g.shake; eye->y += (frand() - .5f) * g.shake; }
}

/* ---------------- scene rendering ---------------- */
static float skyDark = 0;

static void draw_npcs(void)
{
    int i;
    for (i = 0; i < NNPC; i++) {
        float dx = npcs[i].x - pl.x, dz = npcs[i].z - pl.z, yaw = npcs[i].yaw;
        if (dx * dx + dz * dz > 80 * 80) continue;
        if (dx * dx + dz * dz < 5 * 5) yaw = atan2f(-dx, -dz);
        draw_npc_model(npcs[i].kind, npcs[i].x, terrain_h(npcs[i].x, npcs[i].z), npcs[i].z, yaw, g.gameTime);
        if (i == 0 && g.quest == 0) {
            gfx_alpha_mode(1);
            gfx_billboard(npcs[i].x, terrain_h(npcs[i].x, npcs[i].z) + 2.8f + 0.2f * sinf(g.gameTime * 4), npcs[i].z, 0.3f, RGBA(255, 220, 80, 230));
            gfx_alpha_mode(0);
        }
    }
}

static void draw_sky_3d(V3 eye)
{
    float a = (g.time - 6.0f) / 12.0f * PI;
    int i;
    sceGuDisable(GU_FOG);
    gfx_alpha_mode(1);
    if (g.weather < W_RAIN) {
        float sx = cosf(a), sy = sinf(a);
        if (sy > -0.1f) gfx_billboard(eye.x + sx * 150, eye.y + sy * 150, eye.z + 50, 9, RGBA(255, 245, 200, 255));
        if (sy > -0.1f) gfx_billboard(eye.x + sx * 150, eye.y + sy * 150, eye.z + 50, 15, RGBA(255, 230, 160, 60));
        if (-sy > -0.1f) gfx_billboard(eye.x - sx * 150, eye.y - sy * 150, eye.z - 50, 6, RGBA(230, 235, 255, 255));
    }
    for (i = 0; i < 14; i++) {
        float cx = fmodf(i * 53.0f + g.gameTime * 1.2f, 360.0f) - 40, cz = fmodf(i * 97.0f, 330.0f) - 20;
        unsigned int c = col_scale(RGB(250, 250, 255), 1.0f - skyDark);
        if (g.weather >= W_CLOUDY) c = col_scale(RGB(170, 175, 185), 1.0f - skyDark);
        gfx_box(cx, 85 + (i % 3) * 6, cz, 26 + (i % 4) * 8, 3, 14 + (i % 3) * 6, 0, (c & 0x00ffffff) | 0xb0000000);
    }
    gfx_alpha_mode(0);
    sceGuEnable(GU_FOG);
}

static void draw_barrier(void)
{
    int i;
    if (all_temples()) return;
    gfx_alpha_mode(1);
    for (i = 0; i < 24; i++) {
        float a = i * 2 * PI / 24 + g.gameTime * 0.2f;
        gfx_billboard(144 + cosf(a) * 22, 56 + 6 * sinf(g.gameTime + i), 92 + sinf(a) * 22, 3.5f, RGBA(150, 70, 220, 70));
    }
    gfx_alpha_mode(0);
}

static void render_scene(float dt)
{
    unsigned int top, bot;
    float dark, fogNear, fogFar;
    V3 eye, at;
    update_camera(dt, &eye, &at);
    if (curArea == AREA_OVERWORLD) {
        sky_colors(&top, &bot, &dark);
        skyDark = dark;
        fogNear = 45; fogFar = 135;
        if (g.weather == W_FOG) { fogNear = 6; fogFar = 48; }
        else if (g.weather >= W_RAIN) { fogNear = 25; fogFar = 95; }
        gfx_begin(bot);
        gfx_begin2d();
        gfx_grad(0, 0, SCR_W, SCR_H, top, bot);
        if (dark > 0.25f) {
            int i;
            for (i = 0; i < 60; i++) gfx_rect((i * 7919) % 480, (i * 3571) % 150, 1 + (i % 3 == 0), 1, RGBA(255, 255, 255, (int)(255 * (dark - 0.2f) * 2) > 255 ? 255 : (int)(255 * (dark - 0.2f) * 2)));
        }
        gfx_set3d(eye, at, 62, bot, fogNear, fogFar);
        draw_sky_3d(eye);
        world_draw(eye);
        draw_npcs();
        draw_barrier();
    } else {
        const LevelDef *L = &levels[curArea];
        dark = 0; skyDark = 0;
        gfx_begin(L->fogCol);
        gfx_set3d(eye, at, 62, L->fogCol, 12, 52);
        interior_draw(eye);
    }
    ents_draw();
    player_draw();
    particles_draw();
    if (curArea == AREA_OVERWORLD) {
        world_draw_water(eye);
        if (g.weather >= W_RAIN) draw_rain(eye);
    }
    gfx_begin2d();
    if (curArea == AREA_OVERWORLD && dark > 0.01f) gfx_rect(0, 0, SCR_W, SCR_H, RGBA(10, 14, 50, (int)(dark * 255)));
    if (curArea == AREA_OVERWORLD && eye.y < WATER_Y) gfx_rect(0, 0, SCR_W, SCR_H, RGBA(40, 90, 160, 110));
    if (pl.hurtFlash > 0) gfx_rect(0, 0, SCR_W, SCR_H, RGBA(255, 40, 40, (int)(pl.hurtFlash * 200)));
    if (g.lightning > 0.5f) gfx_rect(0, 0, SCR_W, SCR_H, RGBA(255, 255, 255, (int)((g.lightning - 0.5f) * 300)));
}

/* ---------------- HUD ---------------- */
static void draw_heart(float x, float y, float fill)
{
    gfx_rect(x, y + 2, 11, 7, RGBA(60, 10, 20, 220));
    gfx_rect(x + 1, y, 4, 3, RGBA(60, 10, 20, 220)); gfx_rect(x + 6, y, 4, 3, RGBA(60, 10, 20, 220));
    gfx_rect(x + 3, y + 9, 5, 2, RGBA(60, 10, 20, 220));
    if (fill > 0) {
        float w = 11 * clampf(fill, 0, 1);
        gfx_rect(x, y + 2, w, 7, RGB(240, 50, 70));
        gfx_rect(x + 1, y, w > 4 ? 4 : w, 3, RGB(240, 50, 70));
        if (w > 6) gfx_rect(x + 6, y, w - 6 > 4 ? 4 : w - 6, 3, RGB(240, 50, 70));
        if (w > 3) gfx_rect(x + 3, y + 9, w - 3 > 5 ? 5 : w - 3, 2, RGB(240, 50, 70));
        gfx_rect(x + 2, y + 2, 2, 2, RGB(255, 190, 200));
    }
}

static void map_marker(float mx, float my, float mw, float wx, float wz, unsigned int c, int sz)
{
    float px = mx + wx / WSIZE * mw, py = my + wz / WSIZE * mw;
    gfx_rect(px - sz / 2 - 1, py - sz / 2 - 1, sz + 2, sz + 2, RGB(0, 0, 0));
    gfx_rect(px - sz / 2, py - sz / 2, sz, sz, c);
}

static void draw_map(float x, float y, float w, int full)
{
    float t = g.gameTime;
    gfx_map_draw(x, y, w, w, 0, 0, 128, 128, RGB(255, 255, 255));
    map_marker(x, y, w, 50, 156, (g.templesDone >> AREA_T_WIND) & 1 ? RGB(255, 240, 180) : RGB(120, 230, 210), 6);
    map_marker(x, y, w, 235, 81, (g.templesDone >> AREA_T_EMBER) & 1 ? RGB(255, 240, 180) : RGB(255, 130, 60), 6);
    map_marker(x, y, w, 60, 42, (g.templesDone >> AREA_T_STONE) & 1 ? RGB(255, 240, 180) : RGB(200, 170, 255), 6);
    map_marker(x, y, w, 144, 92, RGB(150, 70, 220), 7);
    map_marker(x, y, w, 144, 215, RGB(250, 220, 120), 5);
    map_marker(x, y, w, 205, 244, RGB(120, 200, 255), 4);
    map_marker(x, y, w, 144, 145, RGB(220, 255, 255), 4);
    if (((int)(t * 4)) & 1 || !full) map_marker(x, y, w, pl.x, pl.z, RGB(255, 60, 60), 5);
    if (full) {
        gfx_text(x + w + 12, y + 4, "Legend", RGB(250, 230, 160), 1);
        gfx_rect(x + w + 12, y + 22, 6, 6, RGB(120, 230, 210)); gfx_text(x + w + 22, y + 21, "Temple of Winds", RGB(255, 255, 255), 1);
        gfx_rect(x + w + 12, y + 36, 6, 6, RGB(255, 130, 60)); gfx_text(x + w + 22, y + 35, "Temple of Embers", RGB(255, 255, 255), 1);
        gfx_rect(x + w + 12, y + 50, 6, 6, RGB(200, 170, 255)); gfx_text(x + w + 22, y + 49, "Temple of Stone", RGB(255, 255, 255), 1);
        gfx_rect(x + w + 12, y + 64, 6, 6, RGB(150, 70, 220)); gfx_text(x + w + 22, y + 63, "Sky Citadel", RGB(255, 255, 255), 1);
        gfx_rect(x + w + 12, y + 78, 6, 6, RGB(250, 220, 120)); gfx_text(x + w + 22, y + 77, "Brindlehollow", RGB(255, 255, 255), 1);
        gfx_rect(x + w + 12, y + 92, 6, 6, RGB(120, 200, 255)); gfx_text(x + w + 22, y + 91, "Glimmer Cave", RGB(255, 255, 255), 1);
        gfx_rect(x + w + 12, y + 106, 6, 6, RGB(220, 255, 255)); gfx_text(x + w + 22, y + 105, "Skywell", RGB(255, 255, 255), 1);
        gfx_rect(x + w + 12, y + 120, 6, 6, RGB(255, 60, 60)); gfx_text(x + w + 22, y + 119, "You", RGB(255, 255, 255), 1);
        gfx_text(x + w + 12, y + 140, "(gold = seal restored)", RGB(200, 200, 200), 1);
    }
}

static void draw_hud(void)
{
    char buf[64], label[16];
    int i;
    float x;
    for (i = 0; i < pl.maxhp; i++) draw_heart(8 + (i % 10) * 14, 8 + (i / 10) * 13, pl.hp - i);
    {
        float sy = 10 + ((pl.maxhp - 1) / 10 + 1) * 13, w = pl.maxStamina * 0.9f;
        if (pl.stamina < pl.maxStamina || pl.state == PS_CLIMB || pl.state == PS_GLIDE) {
            unsigned int c = pl.stamLock ? (((int)(g.gameTime * 8) & 1) ? RGB(255, 80, 60) : RGB(200, 60, 40)) : RGB(110, 230, 90);
            gfx_rect(8, sy, w + 2, 6, RGBA(0, 0, 0, 160));
            gfx_rect(9, sy + 1, w * pl.stamina / pl.maxStamina, 4, c);
        }
    }
    /* time & weather */
    if (curArea == AREA_OVERWORLD) {
        static const char *wn[] = {"Clear", "Cloudy", "Fog", "Rain", "Storm"};
        int hh = (int)g.time, mm = (int)((g.time - hh) * 60);
        snprintf(buf, sizeof(buf), "Day %d %02d:%02d %s", g.day, hh, mm, wn[g.weather]);
        gfx_text(SCR_W - gfx_text_w(buf, 1) - 8, 6, buf, RGB(255, 255, 255), 1);
        if (g.showMap) {
            float cu = pl.x / WSIZE * 128, cv = pl.z / WSIZE * 128, r = 18;
            float u0 = clampf(cu - r, 0, 128 - 2 * r), v0 = clampf(cv - r, 0, 128 - 2 * r);
            float mx = SCR_W - 74, my = 18;
            gfx_rect(mx - 2, my - 2, 68, 68, RGBA(230, 200, 120, 200));
            gfx_map_draw(mx, my, 64, 64, u0, v0, u0 + 2 * r, v0 + 2 * r, RGBA(255, 255, 255, 230));
            {
                float px = mx + (cu - u0) / (2 * r) * 64, py = my + (cv - v0) / (2 * r) * 64;
                gfx_rect(px - 2, py - 2, 5, 5, RGB(255, 50, 50));
                gfx_rect(px + sinf(pl.yaw) * 5 - 1, py + cosf(pl.yaw) * 5 - 1, 3, 3, RGB(255, 255, 255));
            }
        }
    } else gfx_text(SCR_W - gfx_text_w(levels[curArea].name, 1) - 8, 6, levels[curArea].name, levels[curArea].accent, 1);

    /* equipment */
    x = SCR_W - 150;
    gfx_rect(x - 4, SCR_H - 46, 150, 42, RGBA(0, 0, 0, 120));
    if (pl.weapon == 0) snprintf(buf, sizeof(buf), "Sword Lv%d  Shield Lv%d", g.swordLv, g.shieldLv);
    else snprintf(buf, sizeof(buf), "Bow   Arrows: %d", g.arrows);
    gfx_text(x, SCR_H - 42, buf, RGB(255, 255, 255), 1);
    if (g.abilities) {
        const char *an = g.selAbility == AB_GALE ? "Gale Burst" : g.selAbility == AB_EMBER ? "Ember Rune" : "Stone Lift";
        snprintf(buf, sizeof(buf), "/\\ %s", (g.abilities & g.selAbility) ? an : "---");
        gfx_text(x, SCR_H - 30, buf, pl.abilityCD > 0 ? RGB(140, 140, 140) : RGB(140, 230, 255), 1);
    }
    snprintf(buf, sizeof(buf), "Draughts:%d  Gold:%d", g.potions, g.gold);
    gfx_text(x, SCR_H - 18, buf, RGB(255, 220, 140), 1);

    /* interaction prompt */
    if (pl.state == PS_GROUND && game_interact_available(label)) {
        snprintf(buf, sizeof(buf), "X  %s", label);
        gfx_rect(SCR_W / 2 - 40, SCR_H - 58, 80, 16, RGBA(0, 0, 0, 150));
        gfx_textc(SCR_W / 2, SCR_H - 54, buf, RGB(255, 255, 200), 1);
    }
    /* boss bar */
    if (g.bossIdx >= 0 && ens[g.bossIdx].alive) {
        Enemy *e = &ens[g.bossIdx];
        static const char *bn[] = {"", "", "", "Tempest Warden", "Cinder Wyrm", "Stone Colossus", "Morvakar, the Hollow King"};
        gfx_textc(SCR_W / 2, SCR_H - 34, bn[e->type], RGB(255, 200, 200), 1);
        gfx_rect(SCR_W / 2 - 101, SCR_H - 22, 202, 8, RGB(0, 0, 0));
        gfx_rect(SCR_W / 2 - 100, SCR_H - 21, 200 * clampf(e->hp / e->maxhp, 0, 1), 6, RGB(220, 60, 200));
    }
    /* message */
    if (g.msgTimer > 0) {
        unsigned int a = (unsigned int)(255 * clampf(g.msgTimer, 0, 1));
        float w = gfx_text_w(g.msg, 1) + 16;
        gfx_rect(SCR_W / 2 - w / 2, 46, w, 16, RGBA(0, 0, 0, a / 2));
        gfx_textc(SCR_W / 2, 50, g.msg, (a << 24) | 0x00ffffff, 1);
    }
    if (pl.aiming) { gfx_rect(SCR_W / 2 - 1, SCR_H / 2 - 6, 2, 12, RGB(255, 255, 255)); gfx_rect(SCR_W / 2 - 6, SCR_H / 2 - 1, 12, 2, RGB(255, 255, 255)); }
}

/* ---------------- menus ---------------- */
static int pauseTab = 0, pauseCur = 0;
static int hasSave = 0;
static const char *tabNames[] = {"MAP", "INVENTORY", "QUESTS", "SYSTEM"};

static void quest_text(char *out, int n)
{
    if (g.gameCleared) snprintf(out, n, "Aerthal is free! Explore, find every Sky Feather and chest.");
    else if (g.quest == 0) snprintf(out, n, "Speak with Elder Maren in Brindlehollow (south of the Dawn Shrine).");
    else if (!all_temples()) snprintf(out, n, "Restore the three seals (%d/3): Winds (west forest), Embers (east crags), Stone (north peaks).", temples_count());
    else snprintf(out, n, "Glide into the Skywell updraft, soar to the Sky Citadel and defeat Morvakar.");
}

static void draw_pause(void)
{
    char buf[160];
    int i;
    gfx_rect(0, 0, SCR_W, SCR_H, RGBA(0, 0, 20, 150));
    gfx_frame(16, 16, SCR_W - 32, SCR_H - 32);
    for (i = 0; i < 4; i++) {
        float tx = 30 + i * 108;
        gfx_rect(tx, 24, 100, 16, i == pauseTab ? RGBA(230, 200, 120, 230) : RGBA(60, 70, 100, 200));
        gfx_textc(tx + 50, 28, tabNames[i], i == pauseTab ? RGB(20, 20, 30) : RGB(220, 220, 230), 1);
    }
    gfx_text(30, SCR_H - 30, "L/R: Tab   Up/Down: Select   X: Confirm   START: Resume", RGB(170, 170, 190), 1);
    switch (pauseTab) {
    case 0:
        draw_map(40, 50, 180, 1);
        snprintf(buf, sizeof(buf), "Sky Feathers %d/12   Seals %d/3", count_bits(g.feathers), temples_count());
        gfx_text(232, 214, buf, RGB(255, 255, 255), 1);
        break;
    case 1: {
        static const char *items[] = {"Use Healing Draught", "Use Stamina Tonic"};
        for (i = 0; i < MAT_COUNT; i++) {
            snprintf(buf, sizeof(buf), "%-14s %3d", matNames[i], g.mats[i]);
            gfx_text(36, 52 + i * 13, buf, RGB(230, 230, 240), 1);
        }
        snprintf(buf, sizeof(buf), "Gold %d   Arrows %d", g.gold, g.arrows); gfx_text(36, 136, buf, RGB(255, 220, 140), 1);
        snprintf(buf, sizeof(buf), "Draughts %d   Tonics %d", g.potions, g.tonics); gfx_text(36, 150, buf, RGB(255, 180, 190), 1);
        snprintf(buf, sizeof(buf), "Sword Lv%d  Shield Lv%d  Hearts %d", g.swordLv, g.shieldLv, pl.maxhp); gfx_text(36, 164, buf, RGB(200, 230, 255), 1);
        snprintf(buf, sizeof(buf), "Abilities: %s%s%s", g.abilities & AB_GALE ? "Gale " : "", g.abilities & AB_EMBER ? "Ember " : "", g.abilities & AB_STONE ? "Stone" : "");
        if (!g.abilities) strcat(buf, "none yet");
        gfx_text(36, 178, buf, RGB(140, 230, 255), 1);
        gfx_text(36, 192, g.lanternItem && g.sideLantern < 3 ? "Key item: Pip's Lantern" : "", RGB(255, 220, 120), 1);
        for (i = 0; i < 2; i++) {
            gfx_rect(270, 60 + i * 20, 170, 16, i == pauseCur ? RGBA(230, 200, 120, 220) : RGBA(50, 60, 90, 200));
            gfx_text(276, 64 + i * 20, items[i], i == pauseCur ? RGB(20, 20, 30) : RGB(255, 255, 255), 1);
        }
        gfx_text(270, 110, "Quick-use Draught: D-pad Down", RGB(170, 170, 190), 1);
        break; }
    case 2:
        quest_text(buf, sizeof(buf));
        gfx_text(36, 52, "MAIN QUEST", RGB(250, 220, 140), 1);
        gfx_text_wrap(36, 66, 400, buf, 999, RGB(255, 255, 255));
        gfx_text(36, 104, "SIDE QUESTS", RGB(250, 220, 140), 1);
        gfx_text(36, 118, g.sideLantern == 0 ? "- ???" : g.sideLantern < 3 ? (g.lanternItem ? "- Pip's Lantern: return it to Pip" : "- Pip's Lantern: search Glimmer Cave") : "- Pip's Lantern: COMPLETE", RGB(255, 255, 255), 1);
        snprintf(buf, sizeof(buf), g.sideHunter == 0 ? "- ???" : g.sideHunter == 1 ? "- Hunter's Bounty: Hollow Shards %d/5" : "- Hunter's Bounty: COMPLETE", g.mats[MAT_SHARD]);
        gfx_text(36, 132, buf, RGB(255, 255, 255), 1);
        snprintf(buf, sizeof(buf), g.sideMerchant == 0 ? "- ???" : g.sideMerchant == 1 ? "- Tobb's Crystals: Crystal Shards %d/5" : "- Tobb's Crystals: COMPLETE", g.mats[MAT_CRYSTAL]);
        gfx_text(36, 146, buf, RGB(255, 255, 255), 1);
        snprintf(buf, sizeof(buf), "- Sky Feathers: %d/12", count_bits(g.feathers));
        gfx_text(36, 160, buf, RGB(255, 255, 255), 1);
        snprintf(buf, sizeof(buf), "Foes defeated: %d", g.kills);
        gfx_text(36, 186, buf, RGB(180, 180, 200), 1);
        break;
    case 3: {
        char opts[8][40];
        snprintf(opts[0], 40, "Save Journey");
        snprintf(opts[1], 40, "Load Journey");
        snprintf(opts[2], 40, "Music Volume   < %d >", g.musicVol);
        snprintf(opts[3], 40, "Effects Volume < %d >", g.sfxVol);
        snprintf(opts[4], 40, "Camera Speed   < %d >", g.camSpeed);
        snprintf(opts[5], 40, "Invert Camera  < %s >", g.invertCam ? "On" : "Off");
        snprintf(opts[6], 40, "Minimap        < %s >", g.showMap ? "On" : "Off");
        snprintf(opts[7], 40, "Quit to Title");
        for (i = 0; i < 8; i++) {
            gfx_rect(40, 52 + i * 21, 240, 17, i == pauseCur ? RGBA(230, 200, 120, 220) : RGBA(50, 60, 90, 200));
            gfx_text(48, 57 + i * 21, opts[i], i == pauseCur ? RGB(20, 20, 30) : RGB(255, 255, 255), 1);
        }
        gfx_text(300, 60, "Saving is allowed", RGB(170, 170, 190), 1);
        gfx_text(300, 72, "anywhere, any time.", RGB(170, 170, 190), 1);
        break; }
    }
}

static void update_pause(void)
{
    int n = pauseTab == 1 ? 2 : pauseTab == 3 ? 8 : 0;
    if (in.pressed & PSP_CTRL_START) { g.state = ST_PLAY; audio_sfx(SFX_MENU); return; }
    if (in.pressed & PSP_CTRL_CIRCLE) { g.state = ST_PLAY; return; }
    if (in.pressed & PSP_CTRL_RTRIGGER) { pauseTab = (pauseTab + 1) % 4; pauseCur = 0; audio_sfx(SFX_MENU); }
    if (in.pressed & PSP_CTRL_LTRIGGER) { pauseTab = (pauseTab + 3) % 4; pauseCur = 0; audio_sfx(SFX_MENU); }
    if (n) {
        if (in.pressed & PSP_CTRL_DOWN) { pauseCur = (pauseCur + 1) % n; audio_sfx(SFX_MENU); }
        if (in.pressed & PSP_CTRL_UP) { pauseCur = (pauseCur + n - 1) % n; audio_sfx(SFX_MENU); }
    }
    if (pauseTab == 1 && (in.pressed & PSP_CTRL_CROSS)) {
        if (pauseCur == 0 && g.potions > 0 && pl.hp < pl.maxhp) { g.potions--; pl.hp = clampf(pl.hp + 3, 0, pl.maxhp); audio_sfx(SFX_PICKUP); game_message("+3 hearts"); }
        else if (pauseCur == 1 && g.tonics > 0) { g.tonics--; pl.stamina = pl.maxStamina; pl.stamLock = 0; audio_sfx(SFX_PICKUP); game_message("Stamina restored!"); }
        else audio_sfx(SFX_BLOCK);
    }
    if (pauseTab == 3) {
        int d = (in.pressed & PSP_CTRL_RIGHT) ? 1 : (in.pressed & PSP_CTRL_LEFT) ? -1 : 0;
        if ((in.pressed & PSP_CTRL_CROSS) && pauseCur >= 2 && pauseCur <= 6) d = 1;
        switch (pauseCur) {
        case 0: if (in.pressed & PSP_CTRL_CROSS) { if (save_game()) { game_message("Journey saved."); hasSave = 1; } else game_message("Save failed!"); audio_sfx(SFX_CHEST); g.state = ST_PLAY; } break;
        case 1: if (in.pressed & PSP_CTRL_CROSS) { if (load_game()) game_message("Journey loaded."); else game_message("No saved journey found."); g.state = ST_PLAY; camInit = 0; } break;
        case 2: if (d) { g.musicVol = (g.musicVol + d + 11) % 11; audio_volume(g.musicVol, g.sfxVol); } break;
        case 3: if (d) { g.sfxVol = (g.sfxVol + d + 11) % 11; audio_volume(g.musicVol, g.sfxVol); audio_sfx(SFX_PICKUP); } break;
        case 4: if (d) g.camSpeed = (g.camSpeed + d + 4) % 5 + 1; break;
        case 5: if (d) g.invertCam ^= 1; break;
        case 6: if (d) g.showMap ^= 1; break;
        case 7: if (in.pressed & PSP_CTRL_CROSS) { g.state = ST_TITLE; hasSave = save_exists(); audio_music(MUS_TITLE); } break;
        }
    }
}

/* shop: 0 merchant, 1 smith, 2 cauldron */
typedef struct { const char *name; const char *desc; } ShopItem;
static int shop_count(void) { return shopKind == 0 ? 4 : shopKind == 1 ? 2 : 3; }

static void shop_line(int i, char *buf, int n)
{
    if (shopKind == 0) {
        static const char *s[] = {"Arrows x10          20g", "Healing Draught     35g", "Stamina Tonic       40g", "Herb x3             15g"};
        snprintf(buf, n, "%s", s[i]);
    } else if (shopKind == 1) {
        if (i == 0) {
            if (g.swordLv == 1) snprintf(buf, n, "Sword Lv2: 5 Ore, 3 Thorn, 100g");
            else if (g.swordLv == 2) snprintf(buf, n, "Sword Lv3: 8 Ore, 5 Hollow Shard, 3 Crystal, 250g");
            else snprintf(buf, n, "Sword: MASTERWORK");
        } else {
            if (g.shieldLv == 1) snprintf(buf, n, "Shield Lv2: 4 Ore, 3 Wood, 80g");
            else if (g.shieldLv == 2) snprintf(buf, n, "Shield Lv3: 6 Ore, 4 Hollow Shard, 200g");
            else snprintf(buf, n, "Shield: MASTERWORK");
        }
    } else {
        static const char *s[] = {"Healing Draught: 3 Herb", "Stamina Tonic: 2 Herb + 1 Crystal", "Arrows x10: 2 Wood + 1 Ore"};
        snprintf(buf, n, "%s", s[i]);
    }
}

static int take(int gold, int m0, int c0, int m1, int c1, int m2, int c2)
{
    if (g.gold < gold) return 0;
    if (m0 >= 0 && g.mats[m0] < c0) return 0;
    if (m1 >= 0 && g.mats[m1] < c1) return 0;
    if (m2 >= 0 && g.mats[m2] < c2) return 0;
    g.gold -= gold;
    if (m0 >= 0) g.mats[m0] -= c0;
    if (m1 >= 0) g.mats[m1] -= c1;
    if (m2 >= 0) g.mats[m2] -= c2;
    return 1;
}

static void shop_buy(int i)
{
    int ok = 0;
    if (shopKind == 0) {
        if (i == 0 && (ok = take(20, -1, 0, -1, 0, -1, 0))) g.arrows += 10;
        if (i == 1 && (ok = take(35, -1, 0, -1, 0, -1, 0))) g.potions++;
        if (i == 2 && (ok = take(40, -1, 0, -1, 0, -1, 0))) g.tonics++;
        if (i == 3 && (ok = take(15, -1, 0, -1, 0, -1, 0))) g.mats[MAT_HERB] += 3;
    } else if (shopKind == 1) {
        if (i == 0) {
            if (g.swordLv == 1 && (ok = take(100, MAT_ORE, 5, MAT_THORN, 3, -1, 0))) g.swordLv = 2;
            else if (g.swordLv == 2 && (ok = take(250, MAT_ORE, 8, MAT_SHARD, 5, MAT_CRYSTAL, 3))) g.swordLv = 3;
        } else {
            if (g.shieldLv == 1 && (ok = take(80, MAT_ORE, 4, MAT_WOOD, 3, -1, 0))) g.shieldLv = 2;
            else if (g.shieldLv == 2 && (ok = take(200, MAT_ORE, 6, MAT_SHARD, 4, -1, 0))) g.shieldLv = 3;
        }
    } else {
        if (i == 0 && (ok = take(0, MAT_HERB, 3, -1, 0, -1, 0))) g.potions++;
        if (i == 1 && (ok = take(0, MAT_HERB, 2, MAT_CRYSTAL, 1, -1, 0))) g.tonics++;
        if (i == 2 && (ok = take(0, MAT_WOOD, 2, MAT_ORE, 1, -1, 0))) g.arrows += 10;
    }
    if (ok) { audio_sfx(SFX_CHEST); game_message(shopKind == 1 ? "The forge roars - upgraded!" : shopKind == 2 ? "Crafted!" : "Thank you kindly!"); }
    else { audio_sfx(SFX_BLOCK); game_message("Not enough materials or gold."); }
}

static void draw_shop(void)
{
    static const char *titles[] = {"TOBB'S TRAVELING GOODS", "ILSA'S FORGE", "VILLAGE CAULDRON"};
    char buf[80];
    int i, n = shop_count();
    gfx_frame(40, 40, 400, 170);
    gfx_textc(SCR_W / 2, 48, titles[shopKind], RGB(250, 220, 140), 1);
    for (i = 0; i < n; i++) {
        shop_line(i, buf, sizeof(buf));
        gfx_rect(52, 68 + i * 22, 376, 18, i == shopCursor ? RGBA(230, 200, 120, 220) : RGBA(50, 60, 90, 200));
        gfx_text(60, 73 + i * 22, buf, i == shopCursor ? RGB(20, 20, 30) : RGB(255, 255, 255), 1);
    }
    snprintf(buf, sizeof(buf), "Gold %d  Ore %d  Wood %d  Herb %d  Crys %d  Thorn %d  Shard %d",
             g.gold, g.mats[MAT_ORE], g.mats[MAT_WOOD], g.mats[MAT_HERB], g.mats[MAT_CRYSTAL], g.mats[MAT_THORN], g.mats[MAT_SHARD]);
    gfx_text(52, 168, buf, RGB(200, 220, 255), 1);
    gfx_text(52, 190, "X: Buy/Craft    O: Leave", RGB(170, 170, 190), 1);
}

static void update_shop(void)
{
    int n = shop_count();
    if (in.pressed & PSP_CTRL_DOWN) { shopCursor = (shopCursor + 1) % n; audio_sfx(SFX_MENU); }
    if (in.pressed & PSP_CTRL_UP) { shopCursor = (shopCursor + n - 1) % n; audio_sfx(SFX_MENU); }
    if (in.pressed & PSP_CTRL_CROSS) shop_buy(shopCursor);
    if (in.pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_START)) g.state = ST_PLAY;
}

/* ---------------- dialog ---------------- */
static void run_action(int a)
{
    switch (a) {
    case ACT_QUEST1: g.quest = 1; g.gold += 40; g.arrows += 15; g.potions += 1; game_message("Got the Windcloak, 40 gold, 15 arrows, a Draught!"); audio_sfx(SFX_CHEST); break;
    case ACT_SHOP: shopKind = 0; shopCursor = 0; g.state = ST_SHOP; return;
    case ACT_SMITH: shopKind = 1; shopCursor = 0; g.state = ST_SHOP; return;
    case ACT_PIP_REWARD: g.sideLantern = 3; g.lanternItem = 0; g.hearts++; pl.maxhp++; pl.hp = pl.maxhp; game_message("Pip's Charm: +1 max heart!"); audio_sfx(SFX_CHEST); break;
    case ACT_HUNTER_REWARD: g.mats[MAT_SHARD] -= 5; g.arrows += 40; g.gold += 150; g.sideHunter = 2; game_message("+40 arrows, +150 gold"); audio_sfx(SFX_CHEST); break;
    case ACT_MERCHANT_REWARD: g.mats[MAT_CRYSTAL] -= 5; g.gold += 120; g.tonics += 2; g.sideMerchant = 2; game_message("+120 gold, +2 Stamina Tonics"); audio_sfx(SFX_CHEST); break;
    case ACT_ENDING: g.state = ST_ENDING; g.gameCleared = 1; g.msgTimer = 0; return;
    }
    g.state = ST_PLAY;
}

static void update_dialog(float dt)
{
    int len = strlen(dlgLines[dlgIdx]);
    dlgChars += dt * 60;
    if (in.pressed & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE)) {
        if (dlgChars < len) dlgChars = len;
        else {
            dlgIdx++; dlgChars = 0; audio_sfx(SFX_MENU);
            if (dlgIdx >= dlgCount) { g.state = prevState == ST_DIALOG ? ST_PLAY : ST_PLAY; run_action(dlgAction); }
        }
    }
}

static void draw_dialog(void)
{
    gfx_frame(20, SCR_H - 92, SCR_W - 40, 80);
    if (dlgSpeaker && dlgSpeaker[0]) {
        float w = gfx_text_w(dlgSpeaker, 1) + 14;
        gfx_rect(28, SCR_H - 104, w, 14, RGBA(230, 200, 120, 240));
        gfx_text(35, SCR_H - 101, dlgSpeaker, RGB(20, 20, 30), 1);
    }
    if (dlgIdx < dlgCount) {
        int done = gfx_text_wrap(32, SCR_H - 82, SCR_W - 64, dlgLines[dlgIdx], (int)dlgChars, RGB(255, 255, 255));
        if (done && ((int)(g.gameTime * 3) & 1)) gfx_text(SCR_W - 44, SCR_H - 26, ">", RGB(250, 220, 140), 1);
    }
}

/* ---------------- title / intro / ending ---------------- */
static int titleCur = 0, titleHelp = 0;
static int introPage = 0;
static float introT = 0, endT = 0;

static const char *introText[] = {
    "Long ago, the Kingdom of Aerthal flourished beneath the Sky Citadel, where the sky-folk kept the Dawnlight burning.",
    "Then came Morvakar, the Hollow King. He devoured the light and took the Citadel for his throne.",
    "Three guardians - of Wind, Ember and Stone - sealed him within. But a century has passed, and the seals have cracked.",
    "The guardians have fallen to his corruption. Darkness creeps across the land.",
    "In the Dawn Shrine, the last Dawnwarden stirs from a long sleep...",
};
#define NINTRO 5

static void draw_title(void)
{
    static const char *opts[] = {"New Journey", "Continue", "How to Play"};
    int i;
    float t = g.gameTime;
    gfx_rect(0, 0, SCR_W, SCR_H, RGBA(0, 0, 20, 90));
    gfx_textc(SCR_W / 2 + 2, 42, "LEGENDS OF THE", RGBA(0, 0, 0, 160), 2);
    gfx_textc(SCR_W / 2, 40, "LEGENDS OF THE", RGB(250, 230, 170), 2);
    gfx_textc(SCR_W / 2, 64, "LOST KINGDOM", RGB(255, 210, 110), 3);
    gfx_textc(SCR_W / 2, 98, "~ Echoes of Aerthal ~", RGB(200, 230, 255), 1);
    if (titleHelp) {
        gfx_frame(40, 116, 400, 140);
        gfx_text(50, 122, "Stick: Move        X: Jump / Interact / Glide", RGB(255, 255, 255), 1);
        gfx_text(50, 134, "Square: Attack     O: Dodge roll (climb: let go)", RGB(255, 255, 255), 1);
        gfx_text(50, 146, "R: Block (sword) / Aim (bow)   L: Target", RGB(255, 255, 255), 1);
        gfx_text(50, 158, "Triangle: Ability  SELECT: Switch ability", RGB(255, 255, 255), 1);
        gfx_text(50, 170, "D-pad L/R: Camera  Up: Sword/Bow  Down: Draught", RGB(255, 255, 255), 1);
        gfx_text(50, 182, "START: Map, items, quests, save & settings", RGB(255, 255, 255), 1);
        gfx_text(50, 198, "Walk into cliffs to climb (uses stamina).", RGB(200, 230, 255), 1);
        gfx_text(50, 210, "Tap L with no enemy near to re-center camera.", RGB(200, 230, 255), 1);
        gfx_text(50, 236, "O: Back", RGB(250, 220, 140), 1);
        return;
    }
    for (i = 0; i < 3; i++) {
        unsigned int c = (i == 1 && !hasSave) ? RGB(110, 110, 120) : RGB(255, 255, 255);
        if (i == titleCur) {
            gfx_rect(SCR_W / 2 - 80, 140 + i * 24, 160, 18, RGBA(230, 200, 120, 200));
            c = RGB(20, 20, 30);
        }
        gfx_textc(SCR_W / 2, 145 + i * 24, opts[i], c, 1);
    }
    gfx_textc(SCR_W / 2, 250, "An original homebrew adventure for PSP", RGBA(200, 200, 220, (int)(160 + 60 * sinf(t * 2))), 1);
}

static void update_title(void)
{
    if (titleHelp) { if (in.pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS)) titleHelp = 0; return; }
    if (in.pressed & PSP_CTRL_DOWN) { titleCur = (titleCur + 1) % 3; audio_sfx(SFX_MENU); }
    if (in.pressed & PSP_CTRL_UP) { titleCur = (titleCur + 2) % 3; audio_sfx(SFX_MENU); }
    if (in.pressed & (PSP_CTRL_CROSS | PSP_CTRL_START)) {
        audio_sfx(SFX_SELECT);
        if (titleCur == 0) { new_game(); g.state = ST_INTRO; introPage = 0; introT = 0; audio_music(MUS_TITLE); }
        else if (titleCur == 1) {
            if (hasSave && load_game()) { camInit = 0; audio_sfx(SFX_CHEST); }
            else game_message("No saved journey found.");
        } else titleHelp = 1;
    }
}

static void draw_intro(void)
{
    float a = clampf(introT * 2, 0, 1);
    gfx_rect(0, 0, SCR_W, SCR_H, RGB(4, 6, 16));
    gfx_text_wrap(60, 110, 360, introText[introPage], (int)(introT * 50), RGBA(230, 225, 210, (int)(a * 255)));
    gfx_text(SCR_W - 150, SCR_H - 20, "X: Next  START: Skip", RGB(120, 120, 140), 1);
}

static void start_play_after_intro(void)
{
    static const char *L[4];
    g.state = ST_PLAY;
    camInit = 0;
    L[0] = "Kael... can you hear me? I am Lumen, the last light of the Dawn Shrine.";
    L[1] = "You have slept for a hundred years. Aerthal needs its Dawnwarden again.";
    L[2] = "Go south to the village of Brindlehollow and find Elder Maren. Press START any time to view your map.";
    dialog_start("Lumen", L, 3, ACT_NONE);
}

static void update_intro(float dt)
{
    introT += dt;
    if (in.pressed & PSP_CTRL_START) { start_play_after_intro(); return; }
    if (in.pressed & PSP_CTRL_CROSS) {
        if (introT * 50 < strlen(introText[introPage])) introT = 100;
        else { introPage++; introT = 0; audio_sfx(SFX_MENU); if (introPage >= NINTRO) start_play_after_intro(); }
    }
}

static void draw_ending(void)
{
    static const char *credits[] = {
        "THE END", "", "Legends of the Lost Kingdom", "~ Echoes of Aerthal ~", "",
        "The Hollow King has fallen.", "The Dawnlight returns to the Sky Citadel,",
        "and the people of Aerthal look up once more.", "",
        "Design, code, music & world", "built with PSPSDK", "", "Thank you for playing!", "",
        "Aerthal is yours to explore.", "Find every Sky Feather and chest."};
    int i, n = (int)(sizeof(credits) / sizeof(credits[0]));
    float y0 = SCR_H - endT * 22;
    gfx_rect(0, 0, SCR_W, SCR_H, RGBA(4, 6, 20, 230));
    for (i = 0; i < n; i++) {
        float y = y0 + i * 20;
        if (y < -10 || y > SCR_H) continue;
        gfx_textc(SCR_W / 2, y, credits[i], i == 0 ? RGB(255, 210, 110) : RGB(230, 230, 240), i == 0 ? 2 : 1);
    }
    if (endT > 8) gfx_text(SCR_W - 140, SCR_H - 18, "X: Continue", RGB(160, 160, 180), 1);
}

static void update_ending(float dt)
{
    endT += dt;
    if (endT > 8 && (in.pressed & PSP_CTRL_CROSS)) {
        endT = 0;
        g.state = ST_PLAY;
        curArea = AREA_OVERWORLD;
        world_rebuild_solids();
        set_player_at(150, terrain_h(150, 178), 178, PI);
        pl.hp = pl.maxhp;
        ent_reset_overworld_enemies();
        g.time = 7; g.weather = W_CLEAR;
        game_message("Aerthal is at peace. Explore freely!");
        camInit = 0;
    }
}

/* ---------------- game over ---------------- */
static float goT = 0;
static void update_gameover(float dt)
{
    goT += dt;
    if (goT > 1.5f && (in.pressed & PSP_CTRL_CROSS)) {
        goT = 0;
        pl.hp = pl.maxhp; pl.stamina = pl.maxStamina; pl.stamLock = 0; pl.invuln = 2;
        if (curArea != AREA_OVERWORLD) {
            int i;
            for (i = 0; i < MAX_EN; i++) if (ens[i].alive && ens[i].type >= EN_B_WARDEN) ens[i].alive = 0;
            inter.bossActive = 0; inter.gateClosed = 0; g.bossIdx = -1;
            ents_clear_projectiles();
            set_player_at(inter.startX, 0, inter.startZ, PI);
            audio_music(levels[curArea].music);
        } else {
            set_player_at(g.respawnX, terrain_h(g.respawnX, g.respawnZ), g.respawnZ, PI);
            ent_reset_overworld_enemies();
        }
        g.state = ST_PLAY; camInit = 0;
    }
}

/* ---------------- main play update ---------------- */
static void update_music(void)
{
    if (curArea != AREA_OVERWORLD) return;
    {
        float dx = pl.x - 144, dz = pl.z - 215;
        if (dx * dx + dz * dz < 38 * 38) audio_music(MUS_VILLAGE);
        else if (game_is_night()) audio_music(MUS_NIGHT);
        else audio_music(MUS_FIELD);
    }
}

static void update_play(float dt)
{
    int i;
    if (in.pressed & PSP_CTRL_START) { g.state = ST_PAUSE; pauseTab = 0; pauseCur = 0; audio_sfx(SFX_MENU); return; }
    player_update(dt);
    if (g.state != ST_PLAY) return;
    enemies_update(dt);
    projectiles_update(dt);
    particles_update(dt);
    if (curArea != AREA_OVERWORLD) interior_update(dt);
    else {
        /* feathers */
        for (i = 0; i < nobjs; i++) {
            Obj *o = &objs[i];
            if (o->type == OT_FEATHER && !((g.feathers >> o->id) & 1)) {
                float dx = o->x - pl.x, dz = o->z - pl.z;
                if (dx * dx + dz * dz < 1.7f * 1.7f && fabsf(o->y - (pl.y + 1)) < 2.0f) {
                    game_feather(o->id);
                    particles_spawn(o->x, o->y, o->z, 16, RGB(200, 240, 255), 3, 0.8f);
                }
            }
        }
        /* citadel barrier */
        if (!all_temples()) {
            float dx = pl.x - 144, dy = pl.y - 56, dz = pl.z - 92, d = sqrtf(dx * dx + dy * dy + dz * dz);
            if (d < 22 && d > 0.1f) {
                pl.x = 144 + dx / d * 22.5f; pl.z = 92 + dz / d * 22.5f;
                if (pl.state == PS_GLIDE || pl.state == PS_AIR) { pl.vx = dx / d * 6; pl.vz = dz / d * 6; }
                if (g.msgTimer <= 0) game_message("A dark barrier repels you!");
                audio_sfx(SFX_BLOCK);
            }
        }
        update_time_weather(dt);
    }
    if (curArea != AREA_OVERWORLD) {
        g.time += dt / 60.0f; if (g.time >= 24) { g.time -= 24; g.day++; }
    }
    update_music();
    if (pl.state == PS_DEAD) { g.state = ST_GAMEOVER; goT = 0; audio_sfx(SFX_HURT); audio_music(MUS_NONE); }
}

/* ---------------- main ---------------- */
int main(int argc, char *argv[])
{
    u64 lastTick, tick;
    float tickRes;
    (void)argc; (void)argv;
    setup_callbacks();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    gfx_init();
    audio_init();

    memset(&g, 0, sizeof(g));
    g.musicVol = 7; g.sfxVol = 8; g.camSpeed = 3; g.showMap = 1;
    new_game();
    world_build_map(mapPix);
    gfx_map_tex_set(mapPix);
    audio_volume(g.musicVol, g.sfxVol);
    hasSave = save_exists();
    g.state = ST_TITLE;
    g.time = 17.5f;
    audio_music(MUS_TITLE);

    sceRtcGetCurrentTick(&lastTick);
    tickRes = (float)sceRtcGetTickResolution();

    while (running && !exitReq) {
        float dt;
        sceRtcGetCurrentTick(&tick);
        dt = (float)(tick - lastTick) / tickRes;
        lastTick = tick;
        if (dt > 1.0f / 15.0f) dt = 1.0f / 15.0f;
        if (dt < 0.001f) dt = 0.001f;

        read_input();
        g.gameTime += dt;
        if (g.msgTimer > 0) g.msgTimer -= dt;
        if (g.shake > 0) g.shake -= dt;

        switch (g.state) {
        case ST_TITLE: {
            float a = g.gameTime * 0.08f;
            g.camYaw = a; g.camDist = 30; g.camPitch = 0.25f;
            pl.x = 150 + sinf(a) * 20; pl.z = 170 + cosf(a) * 20; pl.y = terrain_h(pl.x, pl.z) + 6;
            pl.state = PS_DEAD; pl.speed = 0;
            render_scene(dt);
            draw_title();
            if (g.msgTimer > 0) gfx_textc(SCR_W / 2, 230, g.msg, RGB(255, 200, 200), 1);
            update_title();
            if (g.state != ST_TITLE) { g.camDist = 6; g.camPitch = 0.33f; camInit = 0; }
            break; }
        case ST_INTRO:
            gfx_begin(RGB(4, 6, 16));
            gfx_begin2d();
            draw_intro();
            update_intro(dt);
            break;
        case ST_PLAY:
            update_play(dt);
            render_scene(dt);
            draw_hud();
            break;
        case ST_PAUSE:
            render_scene(0);
            draw_pause();
            update_pause();
            break;
        case ST_DIALOG:
            particles_update(dt);
            render_scene(dt);
            draw_hud();
            draw_dialog();
            update_dialog(dt);
            break;
        case ST_SHOP:
            render_scene(dt);
            draw_shop();
            if (g.msgTimer > 0) gfx_textc(SCR_W / 2, 220, g.msg, RGB(255, 255, 200), 1);
            update_shop();
            break;
        case ST_GAMEOVER:
            render_scene(dt);
            gfx_rect(0, 0, SCR_W, SCR_H, RGBA(60, 0, 0, (int)(clampf(goT, 0, 1) * 170)));
            gfx_textc(SCR_W / 2, 100, "You have fallen...", RGB(255, 200, 200), 2);
            if (goT > 1.5f) gfx_textc(SCR_W / 2, 150, "X: Rise again", RGB(255, 255, 255), 1);
            update_gameover(dt);
            break;
        case ST_ENDING:
            render_scene(dt);
            draw_ending();
            update_ending(dt);
            break;
        }
        gfx_end();
    }
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
