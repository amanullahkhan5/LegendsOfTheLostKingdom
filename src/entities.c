/* Player, enemies, bosses, projectiles, particles and character models. */
#include "game.h"

Player pl;
Enemy ens[MAX_EN];

enum { PJ_ARROW, PJ_ORB, PJ_FIRE, PJ_EMBER, PJ_RING };
typedef struct {
    int alive, owner, type;
    float x, y, z, vx, vy, vz, life, dmg, r;
} Proj;
#define MAX_PJ 48
static Proj pjs[MAX_PJ];

typedef struct { float x, y, z, vx, vy, vz, life, max, size; unsigned int col; } Part;
#define MAX_PT 180
static Part pts[MAX_PT];
static int ptNext = 0;

static float pushTimer = 0;
static int queuedCombo = 0;
static int pillarNext = 0;

static const float enRadius[] = {0.5f, 0.7f, 0.5f, 1.4f, 1.3f, 2.2f, 1.0f};

/* ---------------- helpers ---------------- */
static float dist2d(float ax, float az, float bx, float bz) { float dx = ax - bx, dz = az - bz; return sqrtf(dx * dx + dz * dz); }

static int in_front(float yaw, float px, float pz, float tx, float tz, float cosLimit)
{
    float dx = tx - px, dz = tz - pz, d = sqrtf(dx * dx + dz * dz);
    if (d < 0.01f) return 1;
    return (dx * sinf(yaw) + dz * cosf(yaw)) / d >= cosLimit;
}

void particles_spawn(float x, float y, float z, int n, unsigned int col, float spd, float life)
{
    int i;
    for (i = 0; i < n; i++) {
        Part *p = &pts[ptNext]; ptNext = (ptNext + 1) % MAX_PT;
        p->x = x; p->y = y; p->z = z;
        p->vx = (frand() - 0.5f) * 2 * spd; p->vy = frand() * spd * 1.2f; p->vz = (frand() - 0.5f) * 2 * spd;
        p->life = p->max = life * (0.6f + 0.4f * frand()); p->col = col; p->size = 0.12f + 0.12f * frand();
    }
}

void particles_update(float dt)
{
    int i;
    for (i = 0; i < MAX_PT; i++) {
        Part *p = &pts[i];
        if (p->life <= 0) continue;
        p->life -= dt;
        p->x += p->vx * dt; p->y += p->vy * dt; p->z += p->vz * dt;
        p->vy -= 5.0f * dt; p->vx *= 0.97f; p->vz *= 0.97f;
    }
}

void particles_draw(void)
{
    int i;
    gfx_alpha_mode(1);
    for (i = 0; i < MAX_PT; i++) {
        Part *p = &pts[i];
        unsigned int a;
        if (p->life <= 0) continue;
        a = (unsigned int)(255 * clampf(p->life / p->max, 0, 1));
        gfx_billboard(p->x, p->y, p->z, p->size, (p->col & 0x00ffffff) | (a << 24));
    }
    gfx_alpha_mode(0);
}

void proj_spawn(int owner, int type, float x, float y, float z, float vx, float vy, float vz, float dmg)
{
    int i;
    for (i = 0; i < MAX_PJ; i++) if (!pjs[i].alive) {
        Proj *p = &pjs[i];
        p->alive = 1; p->owner = owner; p->type = type; p->x = x; p->y = y; p->z = z;
        p->vx = vx; p->vy = vy; p->vz = vz; p->dmg = dmg; p->life = type == PJ_RING ? 1.3f : 3.0f; p->r = 0;
        return;
    }
}

void ents_clear_projectiles(void) { memset(pjs, 0, sizeof(pjs)); memset(pts, 0, sizeof(pts)); }

void ent_clear(void) { memset(ens, 0, sizeof(ens)); ents_clear_projectiles(); g.bossIdx = -1; pl.lockTarget = -1; }

int ent_spawn(int type, float x, float y, float z)
{
    int i;
    static const float hp[] = {6, 18, 6, 45, 50, 60, 100};
    for (i = 0; i < MAX_EN; i++) if (!ens[i].alive) {
        Enemy *e = &ens[i];
        memset(e, 0, sizeof(*e));
        e->alive = 1; e->type = type; e->x = e->homeX = x; e->z = e->homeZ = z;
        e->y = surface_h(x, z, y + 2);
        if (curArea != AREA_OVERWORLD && e->y < 0) e->y = 0;
        e->hp = e->maxhp = hp[type];
        if (type == EN_KNIGHT && game_is_night()) e->hp = e->maxhp = 22;
        e->atkCD = 1 + frand() * 2;
        e->yaw = frand() * 6.28f;
        return i;
    }
    return -1;
}

int boss_index(void) { return g.bossIdx; }

void ent_reset_overworld_enemies(void)
{
    static const float camps[][3] = {
        {80, 140, 0}, {84, 144, 0}, {60, 200, 0}, {64, 204, 0}, {110, 250, 0}, {175, 185, 0}, {178, 188, 0},
        {92, 124, 1}, {191, 155, 1}, {236, 236, 1}, {48, 172, 1}, {232, 100, 1}, {176, 64, 1},
        {200, 230, 2}, {216, 250, 2}, {120, 60, 2}, {250, 150, 2}, {40, 90, 2}, {70, 60, 0}, {255, 60, 0},
        {130, 160, 0}, {30, 230, 1}};
    int i;
    ent_clear();
    for (i = 0; i < (int)(sizeof(camps) / sizeof(camps[0])); i++)
        ent_spawn((int)camps[i][2], camps[i][0], 0, camps[i][1]);
}

/* ---------------- damage ---------------- */
static void enemy_die(Enemy *e)
{
    unsigned int c = e->type == EN_WISP ? RGB(200, 120, 255) : RGB(60, 30, 70);
    e->alive = 0;
    particles_spawn(e->x, e->y + 1, e->z, 18, c, 3, 0.8f);
    audio_sfx(SFX_BOSSHIT);
    g.kills++;
    if (e->type >= EN_B_WARDEN) { game_boss_defeated(e->type); return; }
    g.gold += 3 + rand() % 6 + (e->type == EN_KNIGHT ? 8 : 0);
    if (e->type == EN_BRAMBLING) { game_give_material(MAT_THORN, 1); if (rand() % 3 == 0) game_give_material(MAT_WOOD, 1); }
    if (e->type == EN_KNIGHT) { game_give_material(MAT_SHARD, 1); if (rand() % 2) game_give_material(MAT_ORE, 1); }
    if (e->type == EN_WISP) game_give_material(MAT_CRYSTAL, 1);
    if (pl.lockTarget >= 0 && &ens[pl.lockTarget] == e) pl.lockTarget = -1;
}

/* source: 0 sword 1 arrow 2 ember 3 gale */
static int enemy_damage(Enemy *e, float dmg, int src, float kx, float kz)
{
    float mult = 1.0f;
    switch (e->type) {
    case EN_B_WARDEN:
        if (src == 3 && e->state <= 1) { e->state = 3; e->timer = 4.0f; e->y = 0; game_message("The Warden is knocked out of the sky!"); return 1; }
        if (src == 0 && e->state != 3) return 0;
        if (src == 1) mult = e->state == 3 ? 1.0f : 0.6f;
        if (src == 2) mult = 0.5f;
        break;
    case EN_B_WYRM:
        if (e->state < 2) return 0;
        if (src == 2) { game_message("The Wyrm drinks the flame..."); return 0; }
        break;
    case EN_B_COLOSSUS:
        if (e->state != 3) { mult = 0.25f; audio_sfx(SFX_BLOCK); }
        else mult = 1.5f;
        break;
    case EN_B_KING:
        if (e->state == 5) return 0; /* teleporting */
        if (e->phase == 2 && e->state <= 1) {
            if (src == 3) { e->state = 3; e->timer = 3.5f; game_message("Morvakar is cast down!"); return 1; }
            if (src == 0) return 0;
            mult = 0.6f;
        }
        break;
    case EN_WISP:
        if (src == 3) mult = 2.0f;
        break;
    }
    e->hp -= dmg * mult;
    e->flash = 0.12f;
    if (e->type < EN_B_WARDEN) {
        float l = sqrtf(kx * kx + kz * kz); if (l < 0.01f) l = 1;
        e->vx += kx / l * (src == 3 ? 12 : 5); e->vz += kz / l * (src == 3 ? 12 : 5);
        if (src == 3) e->stun = 1.0f;
        if (e->state >= 2 && e->type == EN_KNIGHT && src == 0 && frand() < 0.3f) e->stun = 0.6f;
    }
    audio_sfx(e->type >= EN_B_WARDEN ? SFX_BOSSHIT : SFX_HIT);
    particles_spawn(e->x, e->y + 1.0f, e->z, 6, RGB(255, 255, 220), 3, 0.3f);
    if (e->hp <= 0) enemy_die(e);
    return 1;
}

void player_hurt(float dmg, float fromX, float fromZ)
{
    if (pl.state == PS_DEAD || pl.invuln > 0 || pl.state == PS_ROLL) return;
    if (pl.blocking && pl.state == PS_GROUND && in_front(pl.yaw, pl.x, pl.z, fromX, fromZ, -0.1f)) {
        float cost = 14.0f / g.shieldLv;
        if (pl.stamina > cost && !pl.stamLock) {
            pl.stamina -= cost;
            audio_sfx(SFX_BLOCK);
            particles_spawn(pl.x + sinf(pl.yaw) * 0.6f, pl.y + 1.1f, pl.z + cosf(pl.yaw) * 0.6f, 6, RGB(255, 240, 160), 3, 0.3f);
            if (dmg > 0.9f && g.shieldLv < 2) { pl.hp -= dmg * 0.25f; if (pl.hp <= 0) { pl.hp = 0; pl.state = PS_DEAD; } }
            pl.vx -= sinf(pl.yaw) * 3; pl.vz -= cosf(pl.yaw) * 3;
            return;
        }
    }
    pl.hp -= dmg;
    pl.invuln = 1.0f; pl.hurtFlash = 0.3f;
    g.shake = 0.3f;
    {
        float dx = pl.x - fromX, dz = pl.z - fromZ, l = sqrtf(dx * dx + dz * dz);
        if (l > 0.01f) { pl.vx = dx / l * 7; pl.vz = dz / l * 7; }
    }
    audio_sfx(SFX_HURT);
    if (pl.hp <= 0) { pl.hp = 0; pl.state = PS_DEAD; }
}

/* ---------------- player ---------------- */
static int try_move(float dx, float dz, int *climbable)
{
    float nx = pl.x + dx, nz = pl.z + dz, len = sqrtf(dx * dx + dz * dz), lx, lz, h, lim;
    *climbable = 0;
    if (len < 1e-5f) return 1;
    lx = nx + dx / len * 0.35f; lz = nz + dz / len * 0.35f;
    h = surface_h(lx, lz, pl.y);
    if (pl.state == PS_GROUND || pl.state == PS_ROLL) lim = pl.y + 0.15f + (len + 0.35f) * 1.15f;
    else if (pl.state == PS_SWIM) lim = pl.y + 1.1f;
    else lim = pl.y + 0.3f;
    if (h > lim) { *climbable = (h < 90) && solid_climbable_at(lx, lz, pl.y); return 0; }
    if (curArea == AREA_OVERWORLD) { nx = clampf(nx, 4, WSIZE - 4); nz = clampf(nz, 4, WSIZE - 4); }
    pl.x = nx; pl.z = nz;
    return 1;
}

static int move_slide(float dx, float dz, int *climb)
{
    int c1 = 0, c2;
    if (try_move(dx, dz, &c1)) return 1;
    *climb = c1;
    if (try_move(dx, 0, &c2)) return 2;
    if (try_move(0, dz, &c2)) return 2;
    return 0;
}

static int nearest_enemy(float range)
{
    int i, best = -1; float bd = range;
    for (i = 0; i < MAX_EN; i++) if (ens[i].alive) {
        float d = dist2d(pl.x, pl.z, ens[i].x, ens[i].z);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static void sword_hit(void)
{
    int i;
    float dmg = 3.0f + (g.swordLv - 1) * 2.0f;
    float fx = sinf(pl.yaw), fz = cosf(pl.yaw);
    if (pl.combo == 3) dmg *= 1.5f;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &ens[i];
        float d;
        if (!e->alive) continue;
        d = dist2d(pl.x, pl.z, e->x, e->z);
        if (d < 2.4f + enRadius[e->type] && fabsf(e->y - pl.y) < 3.0f + (e->type == EN_B_COLOSSUS ? 3 : 0) &&
            in_front(pl.yaw, pl.x, pl.z, e->x, e->z, 0.25f))
            enemy_damage(e, dmg, 0, e->x - pl.x, e->z - pl.z);
    }
    if (curArea == AREA_OVERWORLD) {
        for (i = 0; i < nobjs; i++) {
            Obj *o = &objs[i];
            if (o->flag) continue;
            if (o->type != OT_TREE && o->type != OT_PINE && o->type != OT_ORE) continue;
            if (dist2d(pl.x, pl.z, o->x, o->z) > 2.3f || fabsf(o->y - pl.y) > 2) continue;
            if (!in_front(pl.yaw, pl.x, pl.z, o->x, o->z, 0.2f)) continue;
            o->hp -= 1;
            particles_spawn(o->x, o->y + 1, o->z, 5, o->type == OT_ORE ? RGB(230, 190, 110) : RGB(150, 110, 60), 2, 0.4f);
            audio_sfx(SFX_HIT);
            if (o->hp <= 0) {
                o->flag = 1;
                if (o->type == OT_ORE) { game_give_material(MAT_ORE, 2); if (rand() % 3 == 0) game_give_material(MAT_CRYSTAL, 1); }
                else game_give_material(MAT_WOOD, 2);
                world_rebuild_solids();
            }
            break;
        }
    } else {
        int tx = (int)((pl.x + fx * 2.2f) / TS), tz = (int)((pl.z + fz * 2.2f) / TS);
        char c = interior_char(tx, tz);
        if ((c == 'Q' || (c == 'q' && pl.y > 2.5f)) && !inter.lit[tz][tx]) {
            inter.lit[tz][tx] = 1; audio_sfx(SFX_MAGIC);
            particles_spawn(tx * TS + 2, (c == 'q' ? 3 : 0) + 1.6f, tz * TS + 2, 12, levels[curArea].accent, 3, 0.6f);
            game_message("The crystal switch hums with light.");
        } else if (c == 'c' && !inter.lit[tz][tx]) {
            inter.lit[tz][tx] = 1; game_give_material(MAT_CRYSTAL, 2); audio_sfx(SFX_PICKUP);
            particles_spawn(tx * TS + 2, 1, tz * TS + 2, 10, RGB(140, 210, 255), 3, 0.5f);
        }
    }
}

static void use_ability(void)
{
    float fx = sinf(pl.yaw), fz = cosf(pl.yaw);
    int i;
    if (!(g.abilities & g.selAbility)) { game_message("No ability yet. Seek the temples."); return; }
    if (pl.abilityCD > 0) return;
    if (g.selAbility == AB_GALE) {
        pl.abilityCD = 1.0f;
        audio_sfx(SFX_MAGIC);
        for (i = 0; i < 14; i++) {
            Part *p = &pts[ptNext]; ptNext = (ptNext + 1) % MAX_PT;
            p->x = pl.x + fx; p->y = pl.y + 1.0f + frand(); p->z = pl.z + fz;
            p->vx = fx * 14 + (frand() - .5f) * 4; p->vy = 1; p->vz = fz * 14 + (frand() - .5f) * 4;
            p->life = p->max = 0.5f; p->col = RGB(220, 255, 250); p->size = 0.25f;
        }
        if (pl.state == PS_GLIDE || pl.state == PS_AIR) {
            if (pl.stamina > 15) { pl.vy = 11; pl.stamina -= 15; pl.state = PS_GLIDE; }
            return;
        }
        for (i = 0; i < MAX_EN; i++) {
            Enemy *e = &ens[i];
            if (!e->alive) continue;
            if (dist2d(pl.x, pl.z, e->x, e->z) < 8 && in_front(pl.yaw, pl.x, pl.z, e->x, e->z, 0.5f))
                enemy_damage(e, 1, 3, e->x - pl.x, e->z - pl.z);
        }
        if (curArea != AREA_OVERWORLD) {
            int x, z;
            for (z = 0; z < inter.h; z++)
                for (x = 0; x < inter.w; x++) {
                    float wx = x * TS + 2, wz = z * TS + 2;
                    if (inter.t[z][x] == 'W' && !inter.lit[z][x] && dist2d(pl.x, pl.z, wx, wz) < 12 &&
                        in_front(pl.yaw, pl.x, pl.z, wx, wz, 0.6f)) {
                        inter.lit[z][x] = 1; game_message("The windmill spins!");
                    }
                }
            /* push block in front */
            {
                int tx = (int)((pl.x + fx * 3.0f) / TS), tz = (int)((pl.z + fz * 3.0f) / TS);
                int dx = fabsf(fx) > fabsf(fz) ? (fx > 0 ? 1 : -1) : 0, dz = dx ? 0 : (fz > 0 ? 1 : -1);
                if (tx >= 0 && tz >= 0 && tx < IMAX && tz < IMAX && inter.blk[tz][tx]) {
                    char n = interior_char(tx + dx, tz + dz);
                    if ((n == '.' || n == 'P' || n == 'E' || n == 'K') && !inter.blk[tz + dz][tx + dx]) {
                        inter.blk[tz][tx] = 0; inter.blk[tz + dz][tx + dx] = 1; audio_sfx(SFX_DOOR);
                    }
                }
            }
        }
    } else if (g.selAbility == AB_EMBER) {
        pl.abilityCD = 0.7f;
        audio_sfx(SFX_FIRE);
        proj_spawn(0, PJ_EMBER, pl.x + fx, pl.y + 1.2f, pl.z + fz, fx * 18, 0, fz * 18, 4);
    } else if (g.selAbility == AB_STONE) {
        pl.abilityCD = 1.2f;
        if (curArea != AREA_OVERWORLD) {
            int x, z, bx = -1, bz = -1; float bd = 7;
            for (z = 0; z < inter.h; z++)
                for (x = 0; x < inter.w; x++)
                    if (inter.t[z][x] == 'L') {
                        float d = dist2d(pl.x, pl.z, x * TS + 2, z * TS + 2);
                        if (d < bd) { bd = d; bx = x; bz = z; }
                    }
            if (bx >= 0) {
                inter.lit[bz][bx] = !inter.lit[bz][bx];
                audio_sfx(SFX_DOOR); g.shake = 0.3f;
            } else game_message("Stone Lift needs a rune stone here.");
        } else {
            Obj *o = 0;
            for (i = 0; i < nobjs; i++) if (objs[i].type == OT_STONEPILLAR && objs[i].id == pillarNext) { o = &objs[i]; break; }
            if (!o && nobjs < MAX_OBJ) { o = &objs[nobjs++]; memset(o, 0, sizeof(*o)); o->type = OT_STONEPILLAR; o->id = pillarNext; }
            if (o) {
                o->x = pl.x + fx * 2.6f; o->z = pl.z + fz * 2.6f; o->y = terrain_h(o->x, o->z); o->hp = 0.1f; o->s = 1;
                if (o->y < WATER_Y) o->y = WATER_Y - 1;
                pillarNext = (pillarNext + 1) % 3;
                audio_sfx(SFX_DOOR); g.shake = 0.3f;
                world_rebuild_solids();
            }
        }
    }
}

static void enter_climb(float dx, float dz)
{
    float l = sqrtf(dx * dx + dz * dz);
    if (l < 0.01f) return;
    pl.climbDirX = dx / l; pl.climbDirZ = dz / l;
    pl.state = PS_CLIMB; pl.vy = 0; pl.vx = pl.vz = 0;
    pl.yaw = atan2f(pl.climbDirX, pl.climbDirZ);
}

void player_update(float dt)
{
    float fx = sinf(g.camYaw), fz = cosf(g.camYaw);
    float rx = -fz, rz = fx;
    float mx = fx * -in.ly + rx * in.lx, mz = fz * -in.ly + rz * in.lx;
    float mag = sqrtf(mx * mx + mz * mz), ground, speed = 0;
    int climb = 0, wantInteract;
    float t;

    if (pl.state == PS_DEAD) return;
    if (mag > 1) { mx /= mag; mz /= mag; mag = 1; }

    pl.invuln -= dt; pl.hurtFlash -= dt; pl.abilityCD -= dt;
    if (pl.stamLock && pl.stamina >= pl.maxStamina) pl.stamLock = 0;

    /* lock-on */
    if (in.held & PSP_CTRL_LTRIGGER) {
        if (pl.lockTarget < 0 || !ens[pl.lockTarget].alive) pl.lockTarget = nearest_enemy(20);
    } else pl.lockTarget = -1;

    /* weapon / ability / item switching */
    if (in.pressed & PSP_CTRL_UP) { pl.weapon ^= 1; audio_sfx(SFX_MENU); game_message(pl.weapon ? "Equipped: Bow" : "Equipped: Sword & Shield"); }
    if (in.pressed & PSP_CTRL_SELECT) {
        int tries = 0;
        do { g.selAbility = g.selAbility == AB_GALE ? AB_EMBER : g.selAbility == AB_EMBER ? AB_STONE : AB_GALE; tries++; }
        while (!(g.abilities & g.selAbility) && tries < 3);
        audio_sfx(SFX_MENU);
    }
    if ((in.pressed & PSP_CTRL_DOWN) && g.potions > 0 && pl.hp < pl.maxhp) {
        g.potions--; pl.hp = clampf(pl.hp + 3, 0, pl.maxhp); audio_sfx(SFX_PICKUP);
        particles_spawn(pl.x, pl.y + 1, pl.z, 12, RGB(255, 120, 140), 2, 0.7f);
        game_message("Healing Draught: +3 hearts");
    }

    wantInteract = (in.pressed & PSP_CTRL_CROSS) && (pl.state == PS_GROUND) && game_interact_available(0);
    if (wantInteract) { game_try_interact(); return; }

    pl.blocking = 0; pl.aiming = 0;
    t = dt;

    switch (pl.state) {
    case PS_GROUND: {
        int r;
        ground = surface_h(pl.x, pl.z, pl.y + 0.5f);
        if (in.held & PSP_CTRL_RTRIGGER) {
            if (pl.weapon == 0) { pl.blocking = 1; pl.blockTimer += dt; }
            else pl.aiming = 1;
        } else pl.blockTimer = 0;

        if (pl.aiming) {
            if (pl.atkTimer > 0) pl.atkTimer -= dt;
            pl.yaw = wrap_angle(pl.yaw + in.lx * 2.0f * dt);
            pl.aimPitch = clampf(pl.aimPitch - in.ly * 1.2f * dt, -0.6f, 0.8f);
            mag = 0;
            g.camYaw = pl.yaw;
            if ((in.pressed & PSP_CTRL_SQUARE) && pl.atkTimer <= 0) {
                if (g.arrows > 0) {
                    float cp = cosf(pl.aimPitch);
                    g.arrows--;
                    proj_spawn(0, PJ_ARROW, pl.x + sinf(pl.yaw) * 0.6f, pl.y + 1.4f, pl.z + cosf(pl.yaw) * 0.6f,
                               sinf(pl.yaw) * cp * 34, sinf(pl.aimPitch) * 34, cosf(pl.yaw) * cp * 34, 3 + g.swordLv * 0.5f);
                    audio_sfx(SFX_ARROW); pl.atkTimer = 0.4f;
                } else game_message("Out of arrows! Craft or buy more.");
            }
        } else {
            if (pl.weapon == 1 && pl.atkTimer > 0) { pl.atkTimer -= dt; mag *= 0.6f; }
            else if (pl.atkTimer > 0) {
                float prev = pl.atkTimer;
                pl.atkTimer -= dt;
                if (!pl.atkHit && prev > 0.22f && pl.atkTimer <= 0.22f) { pl.atkHit = 1; sword_hit(); }
                if ((in.pressed & PSP_CTRL_SQUARE) && pl.combo < 3) queuedCombo = 1;
                if (pl.atkTimer <= 0) {
                    if (queuedCombo) { pl.combo++; pl.atkTimer = 0.36f; pl.atkHit = 0; queuedCombo = 0; audio_sfx(SFX_SWING); }
                    else pl.combo = 0;
                }
                mag *= 0.3f;
            } else if ((in.pressed & PSP_CTRL_SQUARE)) {
                if (pl.weapon == 0) { pl.combo = 1; pl.atkTimer = 0.36f; pl.atkHit = 0; queuedCombo = 0; audio_sfx(SFX_SWING); }
                else if (g.arrows > 0) {
                    g.arrows--;
                    proj_spawn(0, PJ_ARROW, pl.x + sinf(pl.yaw) * 0.6f, pl.y + 1.4f, pl.z + cosf(pl.yaw) * 0.6f,
                               sinf(pl.yaw) * 32, 1.0f, cosf(pl.yaw) * 32, 3 + g.swordLv * 0.5f);
                    audio_sfx(SFX_ARROW); pl.atkTimer = 0.4f;
                } else game_message("Out of arrows!");
            }
        }

        if ((in.pressed & PSP_CTRL_CIRCLE) && !pl.stamLock && pl.stamina >= 12 && pl.atkTimer <= 0) {
            pl.state = PS_ROLL; pl.rollTimer = 0.42f; pl.stamina -= 12;
            if (mag > 0.2f) pl.yaw = atan2f(mx, mz);
            audio_sfx(SFX_JUMP);
            break;
        }
        if (in.pressed & PSP_CTRL_TRIANGLE) use_ability();
        if (in.pressed & PSP_CTRL_CROSS) {
            pl.state = PS_AIR; pl.vy = 8.0f; pl.fallStartY = pl.y; audio_sfx(SFX_JUMP);
        }

        speed = (pl.blocking ? 2.6f : 7.0f) * mag;
        if (pl.lockTarget >= 0) {
            Enemy *e = &ens[pl.lockTarget];
            pl.yaw = atan2f(e->x - pl.x, e->z - pl.z);
            speed *= 0.75f;
        } else if (mag > 0.15f && pl.atkTimer <= 0) {
            float target = atan2f(mx, mz), d = wrap_angle(target - pl.yaw);
            pl.yaw = wrap_angle(pl.yaw + d * clampf(dt * 14, 0, 1));
        }
        r = move_slide(mx * speed * dt + pl.vx * dt, mz * speed * dt + pl.vz * dt, &climb);
        pl.vx *= 0.85f; pl.vz *= 0.85f;
        if (r == 0 && climb && mag > 0.6f && !pl.stamLock && pl.stamina > 1) {
            pushTimer += dt;
            if (pushTimer > 0.2f) { enter_climb(mx, mz); pushTimer = 0; }
        } else pushTimer = 0;
        pl.speed = speed;
        if (mag > 0.1f) pl.walkPhase += dt * speed * 1.6f;

        ground = surface_h(pl.x, pl.z, pl.y + 0.5f);
        if (curArea == AREA_OVERWORLD && ground < WATER_Y - 1.1f && pl.y <= WATER_Y - 0.4f) { pl.state = PS_SWIM; audio_sfx(SFX_SPLASH); }
        else if (ground < pl.y - 0.45f) { pl.state = PS_AIR; pl.vy = 0; pl.fallStartY = pl.y; }
        else if (ground <= pl.y + 1.0f) pl.y = ground;

        if (!pl.blocking && pl.atkTimer <= 0) {
            float regen = pl.stamLock ? 18 : 32;
            pl.stamina = clampf(pl.stamina + regen * dt, 0, pl.maxStamina);
        }
        if (pl.state == PS_GROUND) { pl.safeX = pl.x; pl.safeY = pl.y; pl.safeZ = pl.z; }
        break; }

    case PS_ROLL: {
        int r;
        pl.rollTimer -= dt;
        pl.invuln = pl.invuln < 0.05f ? 0.05f : pl.invuln;
        r = move_slide(sinf(pl.yaw) * 10 * dt, cosf(pl.yaw) * 10 * dt, &climb);
        (void)r;
        ground = surface_h(pl.x, pl.z, pl.y + 0.5f);
        if (ground < pl.y - 0.5f) { pl.state = PS_AIR; pl.vy = 0; pl.fallStartY = pl.y; break; }
        pl.y = ground;
        if (pl.rollTimer <= 0) { pl.state = PS_GROUND; pl.invuln = 0; }
        break; }

    case PS_AIR:
    case PS_GLIDE: {
        int r, gliding = pl.state == PS_GLIDE;
        float hs = gliding ? 7.5f : 6.0f;
        float tvx = mx * hs * (mag > 0.1f ? 1 : 0), tvz = mz * hs * (mag > 0.1f ? 1 : 0);
        if (gliding && mag < 0.1f) { tvx = sinf(pl.yaw) * 4; tvz = cosf(pl.yaw) * 4; }
        pl.vx = lerpf(pl.vx, tvx, clampf(dt * (gliding ? 3 : 2.5f), 0, 1));
        pl.vz = lerpf(pl.vz, tvz, clampf(dt * (gliding ? 3 : 2.5f), 0, 1));
        if (mag > 0.2f) pl.yaw = wrap_angle(pl.yaw + wrap_angle(atan2f(mx, mz) - pl.yaw) * clampf(dt * 6, 0, 1));
        pl.vy -= 24.0f * dt;
        if (gliding) {
            int i;
            if (pl.vy < -2.4f) pl.vy = -2.4f;
            pl.stamina -= 5.5f * dt;
            if (pl.stamina <= 0) { pl.stamina = 0; pl.stamLock = 1; pl.state = PS_AIR; }
            if (in.pressed & PSP_CTRL_CROSS) pl.state = PS_AIR;
            /* updraft */
            if (curArea == AREA_OVERWORLD)
                for (i = 0; i < nobjs; i++) if (objs[i].type == OT_UPDRAFT) {
                    if (dist2d(pl.x, pl.z, objs[i].x, objs[i].z) < 5.0f && pl.y < 80) pl.vy = clampf(pl.vy + 40 * dt, -3, 10);
                }
            if (in.pressed & PSP_CTRL_TRIANGLE) use_ability();
        } else {
            if (pl.vy < -32) pl.vy = -32;
            if ((in.pressed & PSP_CTRL_CROSS) && !pl.stamLock && pl.stamina > 1) {
                pl.state = PS_GLIDE; pl.fallStartY = pl.y; audio_sfx(SFX_MENU);
            }
            if (pl.y > pl.fallStartY) pl.fallStartY = pl.y;
        }
        r = move_slide(pl.vx * dt, pl.vz * dt, &climb);
        if (r == 0 && climb && mag > 0.5f && !pl.stamLock && pl.stamina > 1 && pl.vy < 3) { enter_climb(mx, mz); break; }
        pl.y += pl.vy * dt;
        ground = surface_h(pl.x, pl.z, pl.y + 0.3f);
        if (curArea == AREA_OVERWORLD && pl.y < WATER_Y - 0.5f && terrain_h(pl.x, pl.z) < WATER_Y - 1.1f) {
            pl.state = PS_SWIM; pl.y = WATER_Y - 0.9f; pl.vy = 0; audio_sfx(SFX_SPLASH);
            particles_spawn(pl.x, WATER_Y, pl.z, 12, RGB(200, 230, 255), 3, 0.6f);
            break;
        }
        if (pl.y <= ground && pl.vy <= 0) {
            float fall = pl.fallStartY - ground;
            pl.y = ground; pl.vy = 0; pl.state = PS_GROUND;
            if (!gliding && fall > 13) {
                player_hurt((fall - 13) * 0.25f + 0.5f, pl.x - sinf(pl.yaw), pl.z - cosf(pl.yaw));
                game_message("Ouch! Use the Windcloak (X in air).");
            }
        }
        if (pl.y > ground + 0.01f && pl.vy > 0 && surface_h(pl.x, pl.z, pl.y + 1.8f) > pl.y + 1.7f && surface_h(pl.x, pl.z, pl.y + 1.8f) < 90) pl.vy = 0;
        if (pl.y < -14) {
            player_hurt(1.0f, pl.x, pl.z);
            pl.x = pl.safeX; pl.y = pl.safeY; pl.z = pl.safeZ; pl.vx = pl.vz = pl.vy = 0;
            if (pl.state != PS_DEAD) pl.state = PS_GROUND;
        }
        break; }

    case PS_CLIMB: {
        float dx = pl.climbDirX, dz = pl.climbDirZ, ahead, up = -in.ly, side = in.lx;
        float rain = (g.weather >= W_RAIN && curArea == AREA_OVERWORLD) ? 1 : 0;
        int k;
        pl.stamina -= (fabsf(up) + fabsf(side) > 0.2f ? 11.0f : 2.5f) * dt;
        if (pl.stamina <= 0) {
            pl.stamina = 0; pl.stamLock = 1; pl.state = PS_AIR; pl.vy = 0; pl.vx = -dx * 2; pl.vz = -dz * 2;
            pl.fallStartY = pl.y; break;
        }
        if ((in.pressed & PSP_CTRL_CIRCLE)) { pl.state = PS_AIR; pl.vx = -dx * 3; pl.vz = -dz * 3; pl.vy = 0; pl.fallStartY = pl.y; break; }
        if ((in.pressed & PSP_CTRL_CROSS) && pl.stamina > 18) { pl.stamina -= 18; pl.y += 1.4f; audio_sfx(SFX_JUMP); }
        if (rain > 0 && frand() < dt * 0.8f) { pl.y -= 0.9f; game_message("Slippery in the rain!"); }
        pl.y += up * 2.4f * dt;
        if (fabsf(side) > 0.2f) {
            float sx = -dz * side * 1.8f * dt, sz = dx * side * 1.8f * dt;
            if (surface_h(pl.x + sx, pl.z + sz, pl.y) <= pl.y + 0.2f || surface_h(pl.x + sx + dx * 0.6f, pl.z + sz + dz * 0.6f, pl.y) > pl.y) {
                pl.x += sx; pl.z += sz;
            }
        }
        /* hug the slope */
        for (k = 0; k < 6; k++) {
            if (surface_h(pl.x + dx * 0.2f, pl.z + dz * 0.2f, pl.y) <= pl.y) { pl.x += dx * 0.2f; pl.z += dz * 0.2f; }
            else break;
        }
        ground = surface_h(pl.x, pl.z, pl.y);
        if (ground > pl.y) pl.y = ground;
        ahead = surface_h(pl.x + dx * 0.7f, pl.z + dz * 0.7f, pl.y);
        if (ahead <= pl.y + 0.35f) {
            /* top reached */
            pl.x += dx * 0.7f; pl.z += dz * 0.7f;
            pl.y = surface_h(pl.x, pl.z, pl.y + 0.5f);
            pl.state = PS_GROUND;
            break;
        }
        if (up < -0.3f && ground >= pl.y - 0.05f) {
            float sl = surface_h(pl.x - dx * 0.5f, pl.z - dz * 0.5f, pl.y);
            if (sl > pl.y - 0.6f) { pl.state = PS_GROUND; break; }
        }
        pl.walkPhase += dt * 6 * (fabsf(up) + fabsf(side));
        if (curArea == AREA_OVERWORLD && pl.y < WATER_Y - 0.6f) { pl.state = PS_SWIM; }
        break; }

    case PS_SWIM: {
        int r;
        float sp = 3.2f;
        if ((in.pressed & PSP_CTRL_CIRCLE) && pl.stamina > 15 && !pl.stamLock) { pl.stamina -= 15; pl.vx = mx * 9; pl.vz = mz * 9; audio_sfx(SFX_SPLASH); }
        r = move_slide(mx * sp * mag * dt + pl.vx * dt, mz * sp * mag * dt + pl.vz * dt, &climb);
        pl.vx *= 0.92f; pl.vz *= 0.92f;
        if (mag > 0.2f) pl.yaw = wrap_angle(pl.yaw + wrap_angle(atan2f(mx, mz) - pl.yaw) * clampf(dt * 8, 0, 1));
        pl.walkPhase += dt * 4 * mag;
        pl.y = WATER_Y - 0.95f + 0.08f * sinf(g.gameTime * 3);
        ground = surface_h(pl.x, pl.z, pl.y + 0.5f);
        if (ground > WATER_Y - 1.0f) { pl.y = ground; pl.state = PS_GROUND; }
        else if (r == 0 && climb && mag > 0.6f && pl.stamina > 1 && !pl.stamLock) enter_climb(mx, mz);
        pl.stamina = clampf(pl.stamina + 10 * dt, 0, pl.maxStamina);
        if (frand() < dt * 3 && mag > 0.2f) particles_spawn(pl.x, WATER_Y + 0.1f, pl.z, 1, RGB(230, 245, 255), 1, 0.5f);
        break; }
    }
    (void)t;
    if (pl.stamina < 0) pl.stamina = 0;
    if (pl.stamina <= 0 && pl.state != PS_CLIMB && pl.state != PS_GLIDE) pl.stamLock = 1;
}

/* ---------------- enemies ---------------- */
static void enemy_move(Enemy *e, float dx, float dz, int flying)
{
    float nx = e->x + dx, nz = e->z + dz, h = surface_h(nx, nz, e->y + 1.0f);
    if (h > e->y + 0.9f && !flying) return;
    if (!flying && h < e->y - 2.5f) return;
    if (curArea == AREA_OVERWORLD) {
        if (terrain_h(nx, nz) < 0.2f && !flying) return;
        nx = clampf(nx, 5, WSIZE - 5); nz = clampf(nz, 5, WSIZE - 5);
    } else if (h > 50) return;
    e->x = nx; e->z = nz;
}

static void face(Enemy *e, float tx, float tz, float rate, float dt)
{
    float target = atan2f(tx - e->x, tz - e->z);
    e->yaw = wrap_angle(e->yaw + wrap_angle(target - e->yaw) * clampf(rate * dt, 0, 1));
}

static void shoot_at_player(Enemy *e, int type, float spd, float dmg, float spread)
{
    float dx = pl.x - e->x, dy = (pl.y + 1.0f) - (e->y + 1.2f), dz = pl.z - e->z;
    float d = sqrtf(dx * dx + dy * dy + dz * dz);
    float a = atan2f(dx, dz) + spread;
    float hd = sqrtf(dx * dx + dz * dz);
    if (d < 0.1f) return;
    proj_spawn(1, type, e->x, e->y + 1.4f, e->z, sinf(a) * spd * hd / d, dy / d * spd, cosf(a) * spd * hd / d, dmg);
}

static void update_common(Enemy *e, float dt, int flying)
{
    e->flash -= dt;
    if (fabsf(e->vx) + fabsf(e->vz) > 0.05f) {
        enemy_move(e, e->vx * dt, e->vz * dt, flying);
        e->vx *= 0.88f; e->vz *= 0.88f;
    }
    if (!flying) {
        float gnd = surface_h(e->x, e->z, e->y + 1.0f);
        if (gnd < 50) {
            if (e->y > gnd) { e->vy -= 20 * dt; e->y += e->vy * dt; if (e->y < gnd) { e->y = gnd; e->vy = 0; } }
            else { e->y = gnd; e->vy = 0; }
        }
        if (e->y < -15) { e->hp = 0; enemy_die(e); }
    }
}

static void update_basic(Enemy *e, float dt, float d)
{
    float dx = pl.x - e->x, dz = pl.z - e->z;
    float aggro = game_is_night() ? 16 : 13;
    int flying = e->type == EN_WISP;
    update_common(e, dt, flying);
    if (!e->alive) return;
    if (e->stun > 0) { e->stun -= dt; return; }
    e->anim += dt;
    e->timer -= dt; e->atkCD -= dt;
    if (flying) {
        float gnd = surface_h(e->x, e->z, e->y + 3);
        if (gnd > 50) gnd = 0;
        e->y = lerpf(e->y, gnd + 1.8f + 0.4f * sinf(e->anim * 2), clampf(dt * 3, 0, 1));
    }
    if (pl.state == PS_DEAD) d = 999;
    switch (e->type) {
    case EN_BRAMBLING:
        if (e->state == 0) {
            if (d < aggro) { e->state = 1; break; }
            if (e->timer <= 0) { e->tx = e->homeX + (frand() - .5f) * 10; e->tz = e->homeZ + (frand() - .5f) * 10; e->timer = 2 + frand() * 3; }
            if (dist2d(e->x, e->z, e->tx, e->tz) > 0.5f) {
                face(e, e->tx, e->tz, 5, dt);
                enemy_move(e, sinf(e->yaw) * 1.5f * dt, cosf(e->yaw) * 1.5f * dt, 0);
            }
        } else if (e->state == 1) {
            face(e, pl.x, pl.z, 8, dt);
            if (d > aggro * 2 || dist2d(e->x, e->z, e->homeX, e->homeZ) > 35) { e->state = 0; break; }
            if (d > 2.2f) enemy_move(e, sinf(e->yaw) * 3.4f * dt, cosf(e->yaw) * 3.4f * dt, 0);
            else if (e->atkCD <= 0) { e->state = 2; e->timer = 0.4f; }
        } else if (e->state == 2) {
            face(e, pl.x, pl.z, 10, dt);
            if (e->timer <= 0) { e->state = 3; e->timer = 0.25f; e->vx = sinf(e->yaw) * 9; e->vz = cosf(e->yaw) * 9; }
        } else if (e->state == 3) {
            if (d < 1.3f && fabsf(pl.y - e->y) < 1.5f) { player_hurt(0.5f, e->x, e->z); e->state = 4; e->timer = 0.8f; }
            if (e->timer <= 0) { e->state = 4; e->timer = 0.7f; }
        } else { if (e->timer <= 0) { e->state = 1; e->atkCD = 0.8f + frand(); } }
        break;
    case EN_KNIGHT:
        if (e->state == 0) {
            if (d < aggro) { e->state = 1; break; }
            if (e->timer <= 0) { e->tx = e->homeX + (frand() - .5f) * 8; e->tz = e->homeZ + (frand() - .5f) * 8; e->timer = 3 + frand() * 3; }
            if (dist2d(e->x, e->z, e->tx, e->tz) > 0.5f) {
                face(e, e->tx, e->tz, 4, dt);
                enemy_move(e, sinf(e->yaw) * 1.2f * dt, cosf(e->yaw) * 1.2f * dt, 0);
            }
        } else if (e->state == 1) {
            face(e, pl.x, pl.z, 5, dt);
            if (d > aggro * 2 || dist2d(e->x, e->z, e->homeX, e->homeZ) > 40) { e->state = 0; break; }
            if (d > 2.4f) enemy_move(e, sinf(e->yaw) * 2.6f * dt, cosf(e->yaw) * 2.6f * dt, 0);
            else if (e->atkCD <= 0) { e->state = 2; e->timer = 0.7f; }
        } else if (e->state == 2) {
            face(e, pl.x, pl.z, 3, dt);
            if (e->timer <= 0) {
                e->state = 3; e->timer = 0.25f; audio_sfx(SFX_SWING);
                if (d < 3.0f && in_front(e->yaw, e->x, e->z, pl.x, pl.z, 0.2f) && fabsf(pl.y - e->y) < 2)
                    player_hurt(game_is_night() ? 1.5f : 1.0f, e->x, e->z);
            }
        } else if (e->state == 3) { if (e->timer <= 0) { e->state = 4; e->timer = 1.0f; } }
        else { if (e->timer <= 0) { e->state = 1; e->atkCD = 0.6f + frand() * 1.2f; } }
        break;
    case EN_WISP:
        if (d < aggro + 4) {
            face(e, pl.x, pl.z, 6, dt);
            if (d < 7) enemy_move(e, -dx / d * 2.5f * dt, -dz / d * 2.5f * dt, 1);
            else if (d > 11) enemy_move(e, dx / d * 2.5f * dt, dz / d * 2.5f * dt, 1);
            else enemy_move(e, -dz / d * 1.5f * dt, dx / d * 1.5f * dt, 1);
            if (e->atkCD <= 0) { shoot_at_player(e, PJ_ORB, 10, 0.5f, 0); e->atkCD = 2.4f + frand(); audio_sfx(SFX_MAGIC); }
        } else {
            enemy_move(e, (e->homeX - e->x) * 0.3f * dt, (e->homeZ - e->z) * 0.3f * dt, 1);
        }
        break;
    }
}

static void boss_center(float *cx, float *cz) { *cx = inter.portalX; *cz = inter.portalZ; }

static void update_boss(Enemy *e, float dt, float d)
{
    float cx, cz;
    int i;
    boss_center(&cx, &cz);
    e->flash -= dt; e->anim += dt; e->timer -= dt; e->atkCD -= dt;
    if (pl.state == PS_DEAD) return;
    switch (e->type) {
    case EN_B_WARDEN:
        if (e->state == 0) {  /* circle & shoot */
            float a = e->anim * 0.6f;
            e->tx = cx + cosf(a) * 8; e->tz = cz + sinf(a) * 8;
            e->x = lerpf(e->x, e->tx, clampf(dt * 1.5f, 0, 1)); e->z = lerpf(e->z, e->tz, clampf(dt * 1.5f, 0, 1));
            e->y = lerpf(e->y, 4.5f + sinf(e->anim * 2) * 0.5f, clampf(dt * 2, 0, 1));
            face(e, pl.x, pl.z, 6, dt);
            if (e->atkCD <= 0) {
                for (i = -1; i <= 1; i++) shoot_at_player(e, PJ_ORB, 11, 1.0f, i * 0.3f);
                e->atkCD = e->hp < 30 ? 1.6f : 2.4f; audio_sfx(SFX_MAGIC);
            }
            if (e->timer <= 0) { e->state = 1; e->timer = 0.9f; }
        } else if (e->state == 1) {  /* telegraph dive */
            e->y = lerpf(e->y, 8, clampf(dt * 3, 0, 1));
            face(e, pl.x, pl.z, 8, dt);
            e->tx = pl.x; e->tz = pl.z;
            if (e->timer <= 0) { e->state = 2; e->timer = 1.2f; }
        } else if (e->state == 2) {  /* dive */
            float dx = e->tx - e->x, dz = e->tz - e->z, l = sqrtf(dx * dx + dz * dz);
            if (l > 0.5f) { e->x += dx / l * 18 * dt; e->z += dz / l * 18 * dt; }
            e->y = lerpf(e->y, 0, clampf(dt * 5, 0, 1));
            if (dist2d(e->x, e->z, pl.x, pl.z) < 2.0f && pl.y < 2) player_hurt(1.5f, e->x, e->z);
            if (e->timer <= 0 || (l < 0.8f && e->y < 0.5f)) {
                e->state = 3; e->timer = 3.0f; e->y = 0; g.shake = 0.4f; audio_sfx(SFX_THUNDER);
                proj_spawn(1, PJ_RING, e->x, 0, e->z, 0, 0, 0, 1);
            }
        } else {  /* grounded, vulnerable */
            e->y = 0;
            if (e->timer <= 0) { e->state = 0; e->timer = 8 + frand() * 3; }
        }
        break;
    case EN_B_WYRM:
        if (e->state == 0) {  /* burrow toward player */
            float dx = pl.x - e->x, dz = pl.z - e->z, l = sqrtf(dx * dx + dz * dz);
            e->y = -3;
            if (l > 0.5f) { e->x += dx / l * 6 * dt; e->z += dz / l * 6 * dt; }
            if (frand() < dt * 20) particles_spawn(e->x, 0.1f, e->z, 1, RGB(170, 120, 90), 2, 0.5f);
            if (e->timer <= 0) { e->state = 1; e->timer = 0.9f; }
        } else if (e->state == 1) {  /* telegraph */
            if (frand() < dt * 40) particles_spawn(e->x + (frand() - .5f) * 3, 0.1f, e->z + (frand() - .5f) * 3, 1, RGB(255, 140, 60), 3, 0.5f);
            if (e->timer <= 0) {
                e->state = 2; e->timer = 0.6f; audio_sfx(SFX_FIRE); g.shake = 0.4f;
                if (dist2d(e->x, e->z, pl.x, pl.z) < 3.0f) player_hurt(1.5f, e->x, e->z);
            }
        } else if (e->state == 2) {  /* erupt */
            e->y = lerpf(e->y, 0, clampf(dt * 8, 0, 1));
            face(e, pl.x, pl.z, 4, dt);
            if (e->timer <= 0) {
                int n = e->hp < 35 ? 12 : 8;
                e->state = 3; e->timer = 3.2f;
                for (i = 0; i < n; i++) { float a = i * 2 * PI / n; proj_spawn(1, PJ_FIRE, e->x, 2.5f, e->z, sinf(a) * 8, 0, cosf(a) * 8, 1.0f); }
            }
        } else {
            e->y = 0; face(e, pl.x, pl.z, 3, dt);
            if (e->atkCD <= 0) { shoot_at_player(e, PJ_FIRE, 9, 1.0f, 0); e->atkCD = 1.2f; }
            if (e->timer <= 0) { e->state = 0; e->timer = 2.0f + frand(); }
        }
        break;
    case EN_B_COLOSSUS:
        e->y = 0;
        if (e->state == 0) {
            face(e, pl.x, pl.z, 2, dt);
            if (d > 4.5f) enemy_move(e, sinf(e->yaw) * (e->hp < 40 ? 2.6f : 1.9f) * dt, cosf(e->yaw) * (e->hp < 40 ? 2.6f : 1.9f) * dt, 0);
            if (d < 5.5f || e->timer <= 0) { e->state = 1; e->timer = 1.0f; }
        } else if (e->state == 1) {
            if (e->timer <= 0) {
                e->state = 2; e->timer = 0.3f; g.shake = 0.6f; audio_sfx(SFX_THUNDER);
                proj_spawn(1, PJ_RING, e->x, 0, e->z, 0, 0, 0, 1.5f);
                if (d < 3.5f) player_hurt(2, e->x, e->z);
            }
        } else if (e->state == 2) {
            if (e->timer <= 0) { e->state = 3; e->timer = 2.6f; }
        } else {
            if (e->timer <= 0) { e->state = 0; e->timer = 6 + frand() * 2; }
        }
        break;
    case EN_B_KING:
        if (e->phase == 0) e->phase = 1;
        if (e->phase == 1 && e->hp < e->maxhp * 0.5f) {
            e->phase = 2; e->state = 0; e->timer = 6;
            ent_spawn(EN_BRAMBLING, cx - 5, 0, cz); ent_spawn(EN_BRAMBLING, cx + 5, 0, cz);
            game_message("Morvakar: \"Then witness the Hollow!\"");
            audio_sfx(SFX_THUNDER); g.shake = 0.8f;
        }
        if (e->phase == 1) {
            e->y = 0;
            if (e->state == 0) {
                face(e, pl.x, pl.z, 4, dt);
                if (d > 2.6f) enemy_move(e, sinf(e->yaw) * 3.6f * dt, cosf(e->yaw) * 3.6f * dt, 0);
                else if (e->atkCD <= 0) { e->state = 1; e->timer = 0.55f; e->tx = 0; }
                if (e->timer <= 0) { e->state = 5; e->timer = 0.6f; particles_spawn(e->x, 1, e->z, 20, RGB(140, 60, 200), 3, 0.6f); }
            } else if (e->state == 1) {  /* combo windup/slash x3 */
                face(e, pl.x, pl.z, 6, dt);
                if (e->timer <= 0) {
                    audio_sfx(SFX_SWING);
                    if (d < 3.4f && in_front(e->yaw, e->x, e->z, pl.x, pl.z, 0.1f)) player_hurt(1.0f, e->x, e->z);
                    e->vx = sinf(e->yaw) * 6; e->vz = cosf(e->yaw) * 6;
                    e->tx += 1;
                    e->timer = 0.45f;
                    if (e->tx >= 3) { e->state = 2; e->timer = 1.4f; }
                }
                enemy_move(e, e->vx * dt, e->vz * dt, 0); e->vx *= 0.85f; e->vz *= 0.85f;
            } else if (e->state == 2) {  /* recover, vulnerable */
                if (e->timer <= 0) { e->state = 0; e->atkCD = 1.0f; e->timer = 6 + frand() * 3; }
            } else if (e->state == 5) {  /* teleport behind player */
                if (e->timer <= 0) {
                    e->x = clampf(pl.x - sinf(pl.yaw) * 3, cx - 14, cx + 14); e->z = clampf(pl.z - cosf(pl.yaw) * 3, cz - 6, cz + 8);
                    if (surface_h(e->x, e->z, 1) > 1) { e->x = cx; e->z = cz; }
                    particles_spawn(e->x, 1, e->z, 20, RGB(140, 60, 200), 3, 0.6f);
                    e->state = 1; e->timer = 0.35f; e->tx = 0;
                }
            }
        } else {
            if (e->state == 0) {  /* float and volley */
                float a = e->anim * 0.5f;
                e->x = lerpf(e->x, cx + cosf(a) * 7, clampf(dt, 0, 1)); e->z = lerpf(e->z, cz + sinf(a) * 5, clampf(dt, 0, 1));
                e->y = lerpf(e->y, 4.5f, clampf(dt * 2, 0, 1));
                face(e, pl.x, pl.z, 5, dt);
                if (e->atkCD <= 0) { for (i = -2; i <= 2; i++) shoot_at_player(e, PJ_ORB, 10, 1.0f, i * 0.22f); e->atkCD = 1.8f; audio_sfx(SFX_MAGIC); }
                if (e->timer <= 0) { e->state = 1; e->timer = 1.0f; e->tx = pl.x; e->tz = pl.z; }
            } else if (e->state == 1) {  /* slam down */
                e->x = lerpf(e->x, e->tx, clampf(dt * 4, 0, 1)); e->z = lerpf(e->z, e->tz, clampf(dt * 4, 0, 1));
                e->y = lerpf(e->y, 0, clampf(dt * 4, 0, 1));
                if (e->timer <= 0) {
                    e->y = 0; e->state = 3; e->timer = 2.5f; g.shake = 0.7f; audio_sfx(SFX_THUNDER);
                    proj_spawn(1, PJ_RING, e->x, 0, e->z, 0, 0, 0, 1.5f);
                    if (dist2d(e->x, e->z, pl.x, pl.z) < 2.5f) player_hurt(2, e->x, e->z);
                }
            } else {  /* grounded vulnerable */
                e->y = 0;
                if (e->timer <= 0) { e->state = 0; e->timer = 7; }
            }
        }
        break;
    }
}

void enemies_update(float dt)
{
    int i, j;
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &ens[i];
        float d;
        if (!e->alive) continue;
        d = dist2d(e->x, e->z, pl.x, pl.z);
        if (curArea == AREA_OVERWORLD && d > 75) continue;
        if (e->type >= EN_B_WARDEN) update_boss(e, dt, d);
        else update_basic(e, dt, d);
        /* separation */
        for (j = i + 1; j < MAX_EN; j++) {
            Enemy *f = &ens[j];
            float dx, dz, dd, rr;
            if (!f->alive) continue;
            dx = f->x - e->x; dz = f->z - e->z; dd = dx * dx + dz * dz;
            rr = enRadius[e->type] + enRadius[f->type];
            if (dd < rr * rr && dd > 0.0001f) {
                dd = sqrtf(dd);
                dx = dx / dd * (rr - dd) * 0.5f; dz = dz / dd * (rr - dd) * 0.5f;
                if (e->type < EN_B_WARDEN) enemy_move(e, -dx, -dz, e->type == EN_WISP);
                if (f->type < EN_B_WARDEN) enemy_move(f, dx, dz, f->type == EN_WISP);
            }
        }
        /* keep player from walking through */
        if (e->alive && pl.state != PS_DEAD && fabsf(pl.y - e->y) < 2) {
            float r = enRadius[e->type] + 0.4f, dx = pl.x - e->x, dz = pl.z - e->z, dd = sqrtf(dx * dx + dz * dz);
            if (dd < r && dd > 0.01f) { pl.x = e->x + dx / dd * r; pl.z = e->z + dz / dd * r; }
        }
    }
}

void projectiles_update(float dt)
{
    int i, j;
    for (i = 0; i < MAX_PJ; i++) {
        Proj *p = &pjs[i];
        float gh;
        if (!p->alive) continue;
        p->life -= dt;
        if (p->life <= 0) { p->alive = 0; continue; }
        if (p->type == PJ_RING) {
            float d = dist2d(p->x, p->z, pl.x, pl.z);
            p->r += 9 * dt;
            if (fabsf(d - p->r) < 0.7f && pl.state != PS_AIR && pl.state != PS_GLIDE && pl.y < p->y + 0.6f)
                player_hurt(p->dmg, p->x, p->z);
            continue;
        }
        p->x += p->vx * dt; p->y += p->vy * dt; p->z += p->vz * dt;
        if (p->type == PJ_ARROW) p->vy -= 6 * dt;
        if (p->type == PJ_EMBER && frand() < 0.5f) particles_spawn(p->x, p->y, p->z, 1, RGB(255, 150, 40), 0.5f, 0.3f);
        if (p->type == PJ_FIRE && frand() < 0.3f) particles_spawn(p->x, p->y, p->z, 1, RGB(255, 110, 40), 0.5f, 0.3f);
        gh = surface_h(p->x, p->z, p->y);
        if (p->y < gh) {
            if (curArea != AREA_OVERWORLD && p->type == PJ_EMBER) {
                int tx = (int)(p->x / TS), tz = (int)(p->z / TS);
                char c = interior_char(tx, tz);
                if ((c == 'F' || c == 'R') && !inter.lit[tz][tx]) {
                    inter.lit[tz][tx] = 1; audio_sfx(SFX_FIRE);
                    particles_spawn(tx * TS + 2, 2, tz * TS + 2, 16, RGB(255, 140, 40), 4, 0.8f);
                    game_message(c == 'F' ? "The brazier blazes!" : "The brambles burn away!");
                }
            }
            if (p->type == PJ_ARROW || p->type == PJ_EMBER) particles_spawn(p->x, p->y + 0.2f, p->z, 3, RGB(220, 200, 160), 1.5f, 0.3f);
            p->alive = 0; continue;
        }
        if (p->owner == 0) {
            for (j = 0; j < MAX_EN; j++) {
                Enemy *e = &ens[j];
                float r;
                if (!e->alive) continue;
                r = enRadius[e->type] + 0.4f;
                if (dist2d(p->x, p->z, e->x, e->z) < r && p->y > e->y - 0.5f && p->y < e->y + 2.5f + (e->type >= EN_B_WARDEN ? 2 : 0)) {
                    enemy_damage(e, p->dmg, p->type == PJ_EMBER ? 2 : 1, p->vx, p->vz);
                    p->alive = 0; break;
                }
            }
        } else {
            if (dist2d(p->x, p->z, pl.x, pl.z) < 0.8f && p->y > pl.y && p->y < pl.y + 2.0f) {
                if (pl.blocking && pl.blockTimer < 0.3f && in_front(pl.yaw, pl.x, pl.z, p->x, p->z, 0.2f)) {
                    p->owner = 0; p->vx = -p->vx * 1.3f; p->vy = 0; p->vz = -p->vz * 1.3f; p->dmg *= 3;
                    audio_sfx(SFX_BLOCK); game_message("Perfect guard! Reflected!");
                } else { player_hurt(p->dmg, p->x - p->vx, p->z - p->vz); p->alive = 0; }
            }
        }
    }
    /* overworld stone pillar growth */
    if (curArea == AREA_OVERWORLD) {
        int grow = 0;
        for (i = 0; i < nobjs; i++) if (objs[i].type == OT_STONEPILLAR && objs[i].hp < 6) {
            objs[i].hp = clampf(objs[i].hp + 8 * dt, 0, 6); grow = 1;
            if (dist2d(pl.x, pl.z, objs[i].x, objs[i].z) < 1.3f && pl.y < objs[i].y + objs[i].hp) pl.y = objs[i].y + objs[i].hp;
        }
        if (grow) world_rebuild_solids();
    } else {
        int x, z;
        for (z = 0; z < inter.h; z++)
            for (x = 0; x < inter.w; x++)
                if (inter.t[z][x] == 'L') {
                    float target = inter.lit[z][x] ? 3.0f : 0.0f, ph = inter.pillar[z][x];
                    if (ph != target) {
                        float n = ph + (target > ph ? 3 : -3) * dt;
                        if ((target > ph && n > target) || (target < ph && n < target)) n = target;
                        inter.pillar[z][x] = n;
                        if ((int)(pl.x / TS) == x && (int)(pl.z / TS) == z && pl.y <= ph + 0.3f && pl.state == PS_GROUND) pl.y = n;
                    }
                }
    }
}

/* ---------------- models ---------------- */
static void part(float x, float y, float z, float sx, float sy, float sz, unsigned int c)
{
    gfx_push(); gfx_translate(x, y, z); gfx_cube(sx, sy, sz, c); gfx_pop();
}

void player_draw(void)
{
    float t = g.gameTime, sw, prog;
    unsigned int tunic = RGB(40, 150, 140), skin = RGB(240, 196, 160), hair = RGB(150, 70, 40), pants = RGB(90, 70, 56);
    unsigned int blade = g.swordLv == 1 ? RGB(200, 205, 215) : g.swordLv == 2 ? RGB(150, 220, 255) : RGB(255, 225, 120);
    unsigned int shield = g.shieldLv == 1 ? RGB(140, 96, 52) : g.shieldLv == 2 ? RGB(110, 130, 170) : RGB(220, 200, 120);
    int moving = pl.speed > 0.5f || pl.state == PS_CLIMB || pl.state == PS_SWIM;
    if (pl.state == PS_DEAD) return;
    if (pl.invuln > 0 && pl.state != PS_ROLL && ((int)(t * 20) & 1)) return;
    if (pl.hurtFlash > 0) { tunic = RGB(255, 255, 255); }
    sw = moving ? sinf(pl.walkPhase) * 0.8f : 0;

    sceGumLoadIdentity();
    gfx_translate(pl.x, pl.y, pl.z);
    gfx_roty(pl.yaw);
    if (pl.state == PS_ROLL) {
        prog = 1 - pl.rollTimer / 0.42f;
        gfx_translate(0, 0.6f, 0); gfx_rotx(prog * 2 * PI); gfx_translate(0, -0.6f, 0);
    }
    if (pl.state == PS_SWIM) { gfx_translate(0, 0.6f, 0); gfx_rotx(1.2f); gfx_translate(0, -0.6f, 0); }

    /* legs */
    gfx_push(); gfx_translate(-0.15f, 0.8f, 0); gfx_rotx(sw); gfx_translate(0, -0.8f, 0); part(0, 0, 0, 0.22f, 0.8f, 0.26f, pants); part(0, 0, 0.04f, 0.24f, 0.2f, 0.3f, RGB(70, 50, 40)); gfx_pop();
    gfx_push(); gfx_translate(0.15f, 0.8f, 0); gfx_rotx(-sw); gfx_translate(0, -0.8f, 0); part(0, 0, 0, 0.22f, 0.8f, 0.26f, pants); part(0, 0, 0.04f, 0.24f, 0.2f, 0.3f, RGB(70, 50, 40)); gfx_pop();
    /* torso, belt */
    part(0, 0.78f, 0, 0.56f, 0.72f, 0.34f, tunic);
    part(0, 0.86f, 0, 0.6f, 0.1f, 0.38f, RGB(110, 76, 40));
    /* cape */
    gfx_push(); gfx_translate(0, 1.45f, -0.18f); gfx_rotx(0.15f + clampf(pl.speed * 0.06f, 0, 0.7f) + (pl.state == PS_AIR ? 0.8f : 0));
    gfx_translate(0, -0.8f, 0); gfx_cube(0.5f, 0.8f, 0.05f, RGB(200, 60, 50)); gfx_pop();
    /* head */
    part(0, 1.5f, 0, 0.4f, 0.4f, 0.4f, skin);
    part(0, 1.84f, -0.02f, 0.44f, 0.12f, 0.46f, hair);
    part(0, 1.52f, -0.2f, 0.44f, 0.36f, 0.08f, hair);
    part(-0.09f, 1.66f, 0.2f, 0.07f, 0.07f, 0.02f, RGB(30, 40, 60));
    part(0.09f, 1.66f, 0.2f, 0.07f, 0.07f, 0.02f, RGB(30, 40, 60));

    /* right arm + weapon */
    gfx_push();
    gfx_translate(0.36f, 1.42f, 0);
    if (pl.atkTimer > 0 && pl.weapon == 0) {
        prog = 1 - pl.atkTimer / 0.36f;
        if (pl.combo == 2) { gfx_rotx(-1.5f); gfx_rotz(lerpf(-1.4f, 1.6f, prog)); }
        else gfx_rotx(lerpf(-2.8f, 0.6f, prog));
    } else if (pl.state == PS_GLIDE || pl.state == PS_CLIMB) gfx_rotx(PI - 0.3f + (pl.state == PS_CLIMB ? sw * 0.4f : 0));
    else gfx_rotx(-sw * 0.8f);
    gfx_translate(0, -0.6f, 0);
    gfx_cube(0.18f, 0.6f, 0.2f, tunic);
    part(0, -0.08f, 0, 0.16f, 0.12f, 0.18f, skin);
    if (pl.weapon == 0 && pl.state != PS_GLIDE && pl.state != PS_CLIMB && pl.state != PS_SWIM) {
        gfx_translate(0, -0.02f, 0.05f); gfx_rotx(PI / 2);
        part(0, -0.05f, 0, 0.3f, 0.06f, 0.1f, RGB(120, 100, 60));
        part(0, 0.0f, 0, 0.09f, 1.05f, 0.04f, blade);
    }
    gfx_pop();

    /* left arm */
    gfx_push();
    gfx_translate(-0.36f, 1.42f, 0);
    if (pl.blocking) gfx_rotx(-1.4f);
    else if (pl.weapon == 1 && (pl.aiming || pl.atkTimer > 0)) gfx_rotx(-1.5f);
    else if (pl.state == PS_GLIDE || pl.state == PS_CLIMB) gfx_rotx(PI - 0.3f - (pl.state == PS_CLIMB ? sw * 0.4f : 0));
    else gfx_rotx(sw * 0.8f);
    gfx_translate(0, -0.6f, 0);
    gfx_cube(0.18f, 0.6f, 0.2f, tunic);
    part(0, -0.08f, 0, 0.16f, 0.12f, 0.18f, skin);
    if (pl.weapon == 1 && pl.state != PS_GLIDE && pl.state != PS_CLIMB) {
        gfx_push(); gfx_translate(0, -0.05f, 0); gfx_rotx(PI / 2);
        part(0, -0.6f, 0.08f, 0.06f, 0.55f, 0.06f, RGB(140, 90, 50)); gfx_rotx(0.5f);
        part(0, 0, 0.08f, 0.06f, 0.55f, 0.06f, RGB(140, 90, 50)); gfx_pop();
    }
    gfx_pop();

    /* shield */
    if (pl.blocking) part(0, 0.85f, 0.42f, 0.7f, 0.75f, 0.08f, shield);
    else if (pl.state != PS_GLIDE) {
        part(0, 0.8f, -0.24f, 0.6f, 0.7f, 0.08f, shield);
        part(0, 1.05f, -0.29f, 0.2f, 0.2f, 0.04f, RGB(250, 220, 120));
    }
    if (pl.weapon == 0 && pl.state != PS_GLIDE) { gfx_push(); gfx_translate(0.2f, 0.8f, -0.3f); gfx_rotz(0.6f); gfx_cube(0.06f, 0.9f, 0.06f, RGB(140, 90, 50)); gfx_pop(); }

    /* windcloak glider */
    if (pl.state == PS_GLIDE) {
        part(0, 2.55f, 0.1f, 2.8f, 0.08f, 1.1f, RGB(240, 230, 200));
        part(0, 2.6f, 0.1f, 2.4f, 0.06f, 0.5f, RGB(200, 60, 50));
        part(-1.2f, 1.7f, 0.1f, 0.04f, 0.9f, 0.04f, RGB(200, 190, 170));
        part(1.2f, 1.7f, 0.1f, 0.04f, 0.9f, 0.04f, RGB(200, 190, 170));
    }

    /* sword arc */
    if (pl.atkTimer > 0.1f && pl.atkTimer < 0.3f && pl.weapon == 0) {
        int i;
        gfx_alpha_mode(1);
        for (i = 0; i < 5; i++) {
            float a = pl.yaw + (i - 2) * 0.35f;
            gfx_billboard(pl.x + sinf(a) * 1.6f, pl.y + 1.1f, pl.z + cosf(a) * 1.6f, 0.25f, RGBA(255, 255, 240, 120));
        }
        gfx_alpha_mode(0);
    }
}

static void draw_enemy(Enemy *e)
{
    float t = e->anim;
    int fl = e->flash > 0;
    unsigned int W = RGB(255, 255, 255);
    sceGumLoadIdentity();
    gfx_translate(e->x, e->y, e->z);
    gfx_roty(e->yaw);
    if (e->stun > 0 && e->type < EN_B_WARDEN) gfx_rotz(0.2f * sinf(g.gameTime * 20));
    switch (e->type) {
    case EN_BRAMBLING: {
        unsigned int body = fl ? W : RGB(110, 120, 50);
        float hop = e->state == 3 ? 0.4f : fabsf(sinf(t * 8)) * 0.15f;
        gfx_translate(0, hop, 0);
        gfx_cube(0.9f, 0.8f, 0.9f, body);
        part(-0.2f, 0.45f, 0.45f, 0.14f, 0.14f, 0.04f, RGB(255, 230, 60));
        part(0.2f, 0.45f, 0.45f, 0.14f, 0.14f, 0.04f, RGB(255, 230, 60));
        gfx_push(); gfx_translate(0, 0.8f, 0); gfx_cone(4, 0.35f, 0.6f, RGB(170, 60, 70)); gfx_pop();
        gfx_push(); gfx_translate(0.4f, 0.5f, 0); gfx_rotz(-1.2f); gfx_cone(4, 0.15f, 0.5f, RGB(170, 60, 70)); gfx_pop();
        gfx_push(); gfx_translate(-0.4f, 0.5f, 0); gfx_rotz(1.2f); gfx_cone(4, 0.15f, 0.5f, RGB(170, 60, 70)); gfx_pop();
        part(-0.25f, -0.1f, 0, 0.2f, 0.15f, 0.3f, RGB(80, 70, 40));
        part(0.25f, -0.1f, 0, 0.2f, 0.15f, 0.3f, RGB(80, 70, 40));
        break; }
    case EN_KNIGHT: {
        unsigned int arm = fl ? W : RGB(54, 50, 70);
        float raise = e->state == 2 ? -2.6f : e->state == 3 ? 0.8f : -0.3f + sinf(t * 4) * 0.1f;
        part(-0.25f, 0, 0, 0.3f, 1.0f, 0.35f, col_scale(arm, 0.8f));
        part(0.25f, 0, 0, 0.3f, 1.0f, 0.35f, col_scale(arm, 0.8f));
        part(0, 1.0f, 0, 0.9f, 0.9f, 0.5f, arm);
        part(0, 1.9f, 0, 0.5f, 0.5f, 0.5f, arm);
        part(0, 2.05f, 0.26f, 0.36f, 0.08f, 0.02f, RGB(200, 80, 255));
        gfx_push(); gfx_translate(0, 2.4f, 0); gfx_cone(4, 0.2f, 0.5f, RGB(120, 40, 160)); gfx_pop();
        gfx_push(); gfx_translate(0.55f, 1.8f, 0); gfx_rotx(raise); gfx_translate(0, -0.7f, 0);
        gfx_cube(0.22f, 0.7f, 0.25f, arm);
        gfx_translate(0, 0, 0.1f); gfx_rotx(PI / 2); part(0, 0, 0, 0.12f, 1.6f, 0.05f, RGB(150, 140, 170));
        gfx_pop();
        part(-0.6f, 1.0f, 0.1f, 0.12f, 0.8f, 0.7f, col_scale(arm, 1.2f));
        break; }
    case EN_WISP: {
        unsigned int c = fl ? W : RGB(170, 100, 240);
        gfx_roty(t * 3);
        gfx_push(); gfx_translate(0, 0.0f, 0); gfx_cone(5, 0.5f, 0.7f, c); gfx_rotx(PI); gfx_cone(5, 0.5f, 0.7f, col_scale(c, 0.7f)); gfx_pop();
        gfx_alpha_mode(1); gfx_billboard(e->x, e->y, e->z, 0.9f, RGBA(200, 140, 255, 90)); gfx_alpha_mode(0);
        break; }
    case EN_B_WARDEN: {
        unsigned int c = fl ? W : RGB(200, 220, 235);
        float flap = sinf(t * (e->state == 3 ? 1 : 8)) * 0.6f;
        gfx_translate(0, 0.0f, 0);
        part(0, 0.8f, 0, 1.4f, 1.8f, 0.8f, c);
        part(0, 2.6f, 0, 0.8f, 0.8f, 0.8f, c);
        part(0, 2.8f, 0.41f, 0.6f, 0.12f, 0.02f, RGB(60, 255, 220));
        gfx_push(); gfx_translate(0, 3.4f, 0); gfx_cone(4, 0.4f, 1.0f, RGB(80, 160, 180)); gfx_pop();
        gfx_push(); gfx_translate(0.7f, 2.2f, -0.3f); gfx_rotz(-0.3f - flap); gfx_translate(1.6f, 0, 0); gfx_cube_c(3.2f, 0.15f, 1.4f, RGB(240, 245, 255)); gfx_pop();
        gfx_push(); gfx_translate(-0.7f, 2.2f, -0.3f); gfx_rotz(0.3f + flap); gfx_translate(-1.6f, 0, 0); gfx_cube_c(3.2f, 0.15f, 1.4f, RGB(240, 245, 255)); gfx_pop();
        part(0.9f, 0.6f, 0.4f, 0.15f, 2.2f, 0.15f, RGB(120, 140, 160));
        if (e->state == 3) { gfx_alpha_mode(1); gfx_billboard(e->x, e->y + 3.5f, e->z, 0.5f, RGBA(255, 255, 120, 200)); gfx_alpha_mode(0); }
        break; }
    case EN_B_WYRM: {
        int i;
        unsigned int c = fl ? W : RGB(220, 90, 40);
        if (e->y < -2) break;
        for (i = 4; i >= 0; i--) {
            float sy = i * 0.9f, sx = sinf(t * 3 + i) * 0.4f;
            part(sx, sy, -i * 0.3f, 1.6f - i * 0.1f, 1.0f, 1.6f - i * 0.1f, i & 1 ? c : col_scale(c, 0.8f));
        }
        gfx_translate(0, 4.4f, 0.4f);
        gfx_cube(1.8f, 1.2f, 2.0f, c);
        part(-0.5f, 0.6f, 1.0f, 0.3f, 0.3f, 0.05f, RGB(255, 255, 120));
        part(0.5f, 0.6f, 1.0f, 0.3f, 0.3f, 0.05f, RGB(255, 255, 120));
        gfx_push(); gfx_translate(-0.6f, 1.2f, -0.5f); gfx_rotx(-0.6f); gfx_cone(4, 0.25f, 1.2f, RGB(60, 40, 30)); gfx_pop();
        gfx_push(); gfx_translate(0.6f, 1.2f, -0.5f); gfx_rotx(-0.6f); gfx_cone(4, 0.25f, 1.2f, RGB(60, 40, 30)); gfx_pop();
        break; }
    case EN_B_COLOSSUS: {
        unsigned int c = fl ? W : RGB(130, 128, 120);
        float lift = e->state == 1 ? -2.6f * (1 - clampf(e->timer, 0, 1)) : e->state == 2 ? 0.4f : 0;
        float step = e->state == 0 ? sinf(t * 3) * 0.4f : 0;
        gfx_push(); gfx_translate(-0.9f, 2, 0); gfx_rotx(step); gfx_translate(0, -2, 0); gfx_cube(1.2f, 2.0f, 1.3f, col_scale(c, 0.8f)); gfx_pop();
        gfx_push(); gfx_translate(0.9f, 2, 0); gfx_rotx(-step); gfx_translate(0, -2, 0); gfx_cube(1.2f, 2.0f, 1.3f, col_scale(c, 0.8f)); gfx_pop();
        part(0, 2.0f, 0, 3.2f, 2.8f, 2.0f, c);
        part(0, 4.8f, 0.2f, 1.4f, 1.2f, 1.4f, c);
        part(0, 5.2f, 0.91f, 0.9f, 0.2f, 0.02f, RGB(255, 180, 60));
        part(0, 3.0f, 1.01f, 1.0f, 1.0f, 0.06f, e->state == 3 ? RGB(255, 200, 80) : RGB(110, 70, 50));
        gfx_push(); gfx_translate(2.0f, 4.4f, 0); gfx_rotx(lift); gfx_translate(0, -2.6f, 0); gfx_cube(1.0f, 2.6f, 1.0f, c); gfx_pop();
        gfx_push(); gfx_translate(-2.0f, 4.4f, 0); gfx_rotx(lift); gfx_translate(0, -2.6f, 0); gfx_cube(1.0f, 2.6f, 1.0f, c); gfx_pop();
        if (e->state == 3) { gfx_alpha_mode(1); gfx_billboard(e->x + sinf(e->yaw) * 1.2f, 3.5f, e->z + cosf(e->yaw) * 1.2f, 1.0f, RGBA(255, 200, 80, 120)); gfx_alpha_mode(0); }
        break; }
    case EN_B_KING: {
        unsigned int c = fl ? W : RGB(40, 30, 54);
        float raise = e->state == 1 ? (e->timer > 0.2f ? -2.6f : 0.6f) : -0.3f;
        if (e->state == 5) break;
        part(-0.3f, 0, 0, 0.35f, 1.2f, 0.4f, col_scale(c, 0.8f));
        part(0.3f, 0, 0, 0.35f, 1.2f, 0.4f, col_scale(c, 0.8f));
        part(0, 1.2f, 0, 1.1f, 1.1f, 0.6f, c);
        part(0, 2.35f, 0, 0.55f, 0.6f, 0.55f, RGB(200, 190, 210));
        part(-0.12f, 2.55f, 0.28f, 0.1f, 0.08f, 0.02f, RGB(255, 60, 120));
        part(0.12f, 2.55f, 0.28f, 0.1f, 0.08f, 0.02f, RGB(255, 60, 120));
        { int i; for (i = -1; i <= 1; i++) { gfx_push(); gfx_translate(i * 0.2f, 2.95f, 0); gfx_cone(4, 0.1f, 0.45f, RGB(230, 190, 60)); gfx_pop(); } }
        gfx_push(); gfx_translate(0, 2.1f, -0.32f); gfx_rotx(0.2f); gfx_translate(0, -1.9f, 0); gfx_cube(1.3f, 1.9f, 0.08f, RGB(90, 20, 50)); gfx_pop();
        gfx_push(); gfx_translate(0.7f, 2.1f, 0); gfx_rotx(raise); gfx_translate(0, -0.8f, 0); gfx_cube(0.25f, 0.8f, 0.3f, c);
        gfx_translate(0, 0, 0.1f); gfx_rotx(PI / 2); part(0, 0, 0, 0.16f, 2.2f, 0.06f, RGB(140, 60, 220)); gfx_pop();
        gfx_alpha_mode(1); gfx_billboard(e->x, e->y + 1.6f, e->z, 1.6f, RGBA(140, 60, 200, 50)); gfx_alpha_mode(0);
        break; }
    }
}

void draw_npc_model(int kind, float x, float y, float z, float yaw, float t)
{
    static const unsigned int shirts[] = {RGB(150, 120, 200), RGB(200, 140, 60), RGB(120, 120, 130), RGB(90, 170, 220), RGB(90, 120, 60), RGB(220, 220, 230), RGB(200, 90, 120)};
    unsigned int sh = shirts[kind % 7];
    float bob = sinf(t * 2 + kind) * 0.03f;
    sceGumLoadIdentity();
    gfx_translate(x, y + bob, z);
    gfx_roty(yaw);
    if (kind == 3) { ScePspFVector3 sc = {0.72f, 0.72f, 0.72f}; sceGumScale(&sc); }
    part(-0.13f, 0, 0, 0.2f, 0.75f, 0.24f, RGB(80, 70, 60));
    part(0.13f, 0, 0, 0.2f, 0.75f, 0.24f, RGB(80, 70, 60));
    part(0, 0.72f, 0, 0.55f, 0.75f, 0.34f, sh);
    part(-0.34f, 0.85f, 0, 0.14f, 0.6f, 0.18f, sh);
    part(0.34f, 0.85f, 0, 0.14f, 0.6f, 0.18f, sh);
    part(0, 1.45f, 0, 0.38f, 0.38f, 0.38f, RGB(236, 190, 150));
    part(-0.08f, 1.6f, 0.19f, 0.06f, 0.06f, 0.02f, RGB(30, 30, 40));
    part(0.08f, 1.6f, 0.19f, 0.06f, 0.06f, 0.02f, RGB(30, 30, 40));
    switch (kind) {
    case 0: /* elder: white hair, beard, staff, hat */
        part(0, 1.4f, 0.17f, 0.3f, 0.25f, 0.08f, RGB(240, 240, 240));
        gfx_push(); gfx_translate(0, 1.82f, 0); gfx_cone(6, 0.38f, 0.7f, RGB(110, 80, 160)); gfx_pop();
        part(0.5f, 0, 0.2f, 0.08f, 1.9f, 0.08f, RGB(130, 96, 60));
        break;
    case 1: /* merchant: big pack */
        part(0, 0.8f, -0.35f, 0.6f, 0.8f, 0.4f, RGB(150, 110, 70));
        part(0, 1.82f, 0, 0.46f, 0.12f, 0.46f, RGB(120, 60, 40));
        break;
    case 2: /* smith: apron, hammer */
        part(0, 0.6f, 0.17f, 0.45f, 0.7f, 0.04f, RGB(70, 60, 50));
        part(0, 1.8f, 0, 0.4f, 0.1f, 0.4f, RGB(40, 30, 30));
        part(0.45f, 0.4f, 0.1f, 0.25f, 0.2f, 0.2f, RGB(110, 110, 120));
        break;
    case 3: /* child */
        part(0, 1.8f, 0, 0.42f, 0.12f, 0.42f, RGB(220, 170, 60));
        break;
    case 4: /* hunter: hood, bow */
        gfx_push(); gfx_translate(0, 1.6f, -0.05f); gfx_cone(5, 0.32f, 0.55f, RGB(70, 100, 50)); gfx_pop();
        part(0, 0.9f, -0.22f, 0.06f, 1.0f, 0.06f, RGB(130, 90, 50));
        break;
    case 5: /* sage */
        gfx_push(); gfx_translate(0, 1.8f, 0); gfx_cone(6, 0.3f, 0.4f, RGB(240, 230, 180)); gfx_pop();
        gfx_alpha_mode(1); gfx_billboard(x, y + 2.4f, z, 0.25f, RGBA(255, 240, 160, 160)); gfx_alpha_mode(0);
        break;
    default:
        part(0, 1.8f, 0, 0.42f, 0.14f, 0.42f, RGB(60, 40, 30));
        break;
    }
}

void ents_draw(void)
{
    int i;
    V3 c = gfx_cam_pos();
    for (i = 0; i < MAX_EN; i++) {
        Enemy *e = &ens[i];
        if (!e->alive) continue;
        if (curArea == AREA_OVERWORLD && dist2d(c.x, c.z, e->x, e->z) > 85) continue;
        draw_enemy(e);
        if (pl.lockTarget == i) {
            gfx_alpha_mode(1);
            gfx_billboard(e->x, e->y + (e->type >= EN_B_WARDEN ? 6.5f : 3.0f) + 0.2f * sinf(g.gameTime * 6), e->z, 0.3f, RGBA(255, 80, 60, 230));
            gfx_alpha_mode(0);
        }
    }
    for (i = 0; i < MAX_PJ; i++) {
        Proj *p = &pjs[i];
        if (!p->alive) continue;
        switch (p->type) {
        case PJ_ARROW: {
            V3 a = {p->x, p->y, p->z}, b;
            float l = sqrtf(p->vx * p->vx + p->vy * p->vy + p->vz * p->vz);
            b.x = p->x - p->vx / l * 0.9f; b.y = p->y - p->vy / l * 0.9f; b.z = p->z - p->vz / l * 0.9f;
            gfx_line3(a, b, RGB(240, 240, 240), RGB(140, 90, 50));
            break; }
        case PJ_ORB:
            gfx_alpha_mode(1);
            gfx_billboard(p->x, p->y, p->z, 0.45f, p->owner ? RGBA(190, 110, 255, 220) : RGBA(255, 255, 180, 220));
            gfx_billboard(p->x, p->y, p->z, 0.2f, RGBA(255, 255, 255, 255));
            gfx_alpha_mode(0);
            break;
        case PJ_FIRE: case PJ_EMBER:
            gfx_alpha_mode(1);
            gfx_billboard(p->x, p->y, p->z, 0.5f, RGBA(255, 120, 30, 220));
            gfx_billboard(p->x, p->y, p->z, 0.25f, RGBA(255, 240, 160, 255));
            gfx_alpha_mode(0);
            break;
        case PJ_RING: {
            int k;
            gfx_alpha_mode(1);
            for (k = 0; k < 20; k++) {
                float a = k * 2 * PI / 20;
                gfx_billboard(p->x + cosf(a) * p->r, p->y + 0.3f, p->z + sinf(a) * p->r, 0.35f, RGBA(255, 200, 120, 180));
            }
            gfx_alpha_mode(0);
            break; }
        }
    }
}
