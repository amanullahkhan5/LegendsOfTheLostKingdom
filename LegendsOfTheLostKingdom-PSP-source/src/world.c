/* World: procedural terrain of Aerthal, landmarks, and dungeon interiors. */
#include "game.h"

Obj objs[MAX_OBJ];
int nobjs = 0;
Solid solids[MAX_SOLID];
int nsolids = 0;
int curArea = AREA_OVERWORLD;
Interior inter;

static float hmap[(TN + 1) * (TN + 1)];
#define CH 12
#define NCH (TN / CH)
static Vtx __attribute__((aligned(16))) terrV[TN * TN * 6];
static Vtx __attribute__((aligned(16))) waterV[NCH * NCH * 16 * 6];
static unsigned char chunkWater[NCH * NCH];
static float chunkMinH[NCH * NCH], chunkMaxH[NCH * NCH];

#define MAXIV 14000
static Vtx __attribute__((aligned(16))) interV[MAXIV];
static int ninterV = 0;

static unsigned int rngState = 1234567;
static float wrand(void) { rngState = rngState * 1664525u + 1013904223u; return ((rngState >> 8) & 0xffff) / 65535.0f; }

/* ---------------- noise ---------------- */
static float hash2(int x, int z)
{
    unsigned int h = (unsigned int)x * 374761393u + (unsigned int)z * 668265263u + 99991u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xffff) / 65535.0f;
}

static float vnoise(float x, float z)
{
    int ix = (int)floorf(x), iz = (int)floorf(z);
    float fx = x - ix, fz = z - iz, a, b, c, d;
    fx = fx * fx * (3 - 2 * fx); fz = fz * fz * (3 - 2 * fz);
    a = hash2(ix, iz); b = hash2(ix + 1, iz); c = hash2(ix, iz + 1); d = hash2(ix + 1, iz + 1);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fz);
}

static float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

static float flatten(float h, float x, float z, float cx, float cz, float R, float target)
{
    float dx = x - cx, dz = z - cz, r = sqrtf(dx * dx + dz * dz), t;
    if (r >= R) return h;
    t = r < R * 0.55f ? 1.0f : 1.0f - (r - R * 0.55f) / (R * 0.45f);
    t = smooth01(t);
    return h * (1 - t) + target * t;
}

static float bump(float x, float z, float cx, float cz, float R, float amp)
{
    float dx = x - cx, dz = z - cz, d2 = (dx * dx + dz * dz) / (R * R);
    return d2 > 4 ? 0 : amp * expf(-d2);
}

/* ---------------- roads ---------------- */
static const float roads[][4] = {
    {144, 215, 150, 176}, {150, 176, 144, 146}, {144, 215, 98, 190}, {98, 190, 52, 168},
    {144, 215, 190, 160}, {190, 160, 232, 94}, {144, 215, 203, 240}, {150, 176, 100, 140}, {100, 140, 64, 60}
};
#define NROADS (int)(sizeof(roads) / sizeof(roads[0]))

static float road_dist(float x, float z)
{
    int i; float best = 1e9f;
    for (i = 0; i < NROADS; i++) {
        float ax = roads[i][0], az = roads[i][1], bx = roads[i][2], bz = roads[i][3];
        float vx = bx - ax, vz = bz - az, wx = x - ax, wz = z - az;
        float t = clampf((wx * vx + wz * vz) / (vx * vx + vz * vz), 0, 1);
        float dx = wx - vx * t, dz = wz - vz * t, d = dx * dx + dz * dz;
        if (d < best) best = d;
    }
    return sqrtf(best);
}

/* ---------------- height field ---------------- */
static float gen_height(float x, float z)
{
    float n = vnoise(x * 0.025f, z * 0.025f) + 0.5f * vnoise(x * 0.06f, z * 0.06f) + 0.25f * vnoise(x * 0.14f, z * 0.14f);
    float h = 4.2f + (n - 0.875f) * 7.0f, d, m;
    if (z < 110) { m = (110 - z) / 110.0f; h += m * sqrtf(m) * 46.0f * (0.6f + 0.8f * vnoise(x * 0.045f, z * 0.045f)); }
    d = x; if (WSIZE - x < d) d = WSIZE - x; if (z < d) d = z; if (WSIZE - z < d) d = WSIZE - z;
    if (d < 26) h += (26 - d) * (26 - d) * 0.07f;
    h += bump(x, z, 210, 262, 12, 12);        /* cave hill */
    h += bump(x, z, 90, 120, 8, 5);           /* ruins hill */
    h = flatten(h, x, z, 215, 185, 38, -5.0f); /* Mirror Lake */
    h = flatten(h, x, z, 221, 186, 7, 1.6f);   /* lake islet */
    h = flatten(h, x, z, 120, 80, 16, 17.0f);  /* waterfall cliff */
    h = flatten(h, x, z, 120, 101, 9, -2.5f);  /* waterfall pool */
    h = flatten(h, x, z, 144, 215, 32, 4.0f);  /* Brindlehollow village */
    h = flatten(h, x, z, 150, 176, 10, 5.0f);  /* Dawn Shrine */
    h = flatten(h, x, z, 144, 145, 14, 5.0f);  /* Skywell field */
    h = flatten(h, x, z, 50, 160, 18, 7.0f);   /* Temple of Winds */
    h = flatten(h, x, z, 235, 85, 18, 10.0f);  /* Temple of Embers */
    h = flatten(h, x, z, 60, 45, 15, 27.0f);   /* Temple of Stone */
    h = flatten(h, x, z, 205, 240, 7, 6.0f);   /* cave mouth */
    return h;
}

float terrain_h(float x, float z)
{
    float fx, fz, h00, h10, h01, h11;
    int ix, iz;
    x /= TCELL; z /= TCELL;
    if (x < 0) x = 0; if (z < 0) z = 0;
    if (x > TN - 0.001f) x = TN - 0.001f; if (z > TN - 0.001f) z = TN - 0.001f;
    ix = (int)x; iz = (int)z; fx = x - ix; fz = z - iz;
    h00 = hmap[iz * (TN + 1) + ix]; h10 = hmap[iz * (TN + 1) + ix + 1];
    h01 = hmap[(iz + 1) * (TN + 1) + ix]; h11 = hmap[(iz + 1) * (TN + 1) + ix + 1];
    if (fx + fz < 1) return h00 + (h10 - h00) * fx + (h01 - h00) * fz;
    return h11 + (h01 - h11) * (1 - fx) + (h10 - h11) * (1 - fz);
}

int world_in_water(float x, float z) { return terrain_h(x, z) < WATER_Y - 0.2f; }

static unsigned int terrain_col(float x, float z, float h, float ny)
{
    float n = vnoise(x * 0.12f, z * 0.12f);
    float badlands = smooth01((x - 190) / 30.0f) * smooth01((125 - z) / 30.0f);
    float forest = smooth01((105 - x) / 25.0f) * smooth01((z - 100) / 20.0f);
    unsigned int grass;
    if (h < -0.4f) return col_lerp(RGB(170, 160, 112), RGB(70, 96, 112), clampf(-h / 5, 0, 1));
    if (h < 0.9f) return col_lerp(RGB(220, 204, 146), RGB(206, 190, 134), n);
    if (ny < 0.70f) return col_lerp(col_lerp(RGB(128, 118, 104), RGB(98, 92, 90), n), RGB(170, 96, 66), badlands * 0.6f);
    if (h > 31) return col_lerp(RGB(236, 240, 250), RGB(214, 222, 238), n);
    if (h > 23) return col_lerp(RGB(118, 132, 86), RGB(138, 132, 120), n);
    if (road_dist(x, z) < 2.6f) return col_lerp(RGB(184, 158, 108), RGB(166, 142, 98), n);
    grass = col_lerp(RGB(92, 166, 70), RGB(132, 190, 84), n);
    grass = col_lerp(grass, col_lerp(RGB(58, 120, 56), RGB(76, 140, 60), n), forest);
    grass = col_lerp(grass, col_lerp(RGB(196, 140, 84), RGB(172, 112, 72), n), badlands);
    return grass;
}

static void build_terrain(void)
{
    int x, z, cx, cz, k = 0;
    const float L[3] = {0.45f, 0.78f, 0.43f};
    for (z = 0; z <= TN; z++)
        for (x = 0; x <= TN; x++)
            hmap[z * (TN + 1) + x] = gen_height(x * TCELL, z * TCELL);

    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) {
            int ci = cz * NCH + cx;
            chunkMinH[ci] = 1e9f; chunkMaxH[ci] = -1e9f; chunkWater[ci] = 0;
            for (z = cz * CH; z < cz * CH + CH; z++)
                for (x = cx * CH; x < cx * CH + CH; x++) {
                    float p[4][3]; int t, j;
                    static const int tris[2][3] = {{0, 1, 2}, {3, 2, 1}};
                    p[0][0] = x * TCELL; p[0][2] = z * TCELL; p[0][1] = hmap[z * (TN + 1) + x];
                    p[1][0] = (x + 1) * TCELL; p[1][2] = z * TCELL; p[1][1] = hmap[z * (TN + 1) + x + 1];
                    p[2][0] = x * TCELL; p[2][2] = (z + 1) * TCELL; p[2][1] = hmap[(z + 1) * (TN + 1) + x];
                    p[3][0] = (x + 1) * TCELL; p[3][2] = (z + 1) * TCELL; p[3][1] = hmap[(z + 1) * (TN + 1) + x + 1];
                    for (j = 0; j < 4; j++) {
                        if (p[j][1] < chunkMinH[ci]) chunkMinH[ci] = p[j][1];
                        if (p[j][1] > chunkMaxH[ci]) chunkMaxH[ci] = p[j][1];
                        if (p[j][1] < WATER_Y) chunkWater[ci] = 1;
                    }
                    for (t = 0; t < 2; t++) {
                        const float *a = p[tris[t][0]], *b = p[tris[t][1]], *c = p[tris[t][2]];
                        float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
                        float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
                        float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
                        float l = sqrtf(nx * nx + ny * ny + nz * nz), dot, hh;
                        unsigned int col;
                        if (l < 1e-6f) l = 1;
                        nx /= l; ny /= l; nz /= l;
                        if (ny < 0) { nx = -nx; ny = -ny; nz = -nz; }
                        dot = nx * L[0] + ny * L[1] + nz * L[2];
                        hh = (a[1] + b[1] + c[1]) / 3.0f;
                        col = terrain_col((a[0] + b[0] + c[0]) / 3, (a[2] + b[2] + c[2]) / 3, hh, ny);
                        col = col_scale(col, 0.55f + 0.5f * clampf(dot, 0, 1));
                        for (j = 0; j < 3; j++) {
                            const float *q = p[tris[t][j]];
                            terrV[k].color = col; terrV[k].x = q[0]; terrV[k].y = q[1]; terrV[k].z = q[2]; k++;
                        }
                    }
                }
            /* water quads */
            {
                int qx, qz; Vtx *w = &waterV[ci * 96];
                float s = CH * TCELL / 4.0f;
                for (qz = 0; qz < 4; qz++)
                    for (qx = 0; qx < 4; qx++) {
                        float x0 = cx * CH * TCELL + qx * s, z0 = cz * CH * TCELL + qz * s;
                        unsigned int c1 = RGBA(70, 140, 205, 150), c2 = RGBA(96, 170, 225, 150);
                        Vtx *q = w + (qz * 4 + qx) * 6;
                        q[0].color = c1; q[0].x = x0; q[0].y = WATER_Y; q[0].z = z0;
                        q[1].color = c2; q[1].x = x0 + s; q[1].y = WATER_Y; q[1].z = z0;
                        q[2].color = c1; q[2].x = x0 + s; q[2].y = WATER_Y; q[2].z = z0 + s;
                        q[3] = q[0]; q[4] = q[2];
                        q[5].color = c2; q[5].x = x0; q[5].y = WATER_Y; q[5].z = z0 + s;
                    }
            }
        }
}

void world_build_map(unsigned int *pix)
{
    int px, pz;
    for (pz = 0; pz < 128; pz++)
        for (px = 0; px < 128; px++) {
            float x = (px + 0.5f) * WSIZE / 128.0f, z = (pz + 0.5f) * WSIZE / 128.0f;
            float h = terrain_h(x, z);
            float hx = terrain_h(x + 1, z) - h, hz = terrain_h(x, z + 1) - h;
            float ny = 1.0f / sqrtf(1 + hx * hx + hz * hz);
            unsigned int c = h < WATER_Y ? RGB(60, 120, 190) : terrain_col(x, z, h, ny);
            c = col_scale(c, 0.8f + clampf(-hx * 0.3f, -0.3f, 0.3f));
            pix[pz * 128 + px] = c | 0xff000000;
        }
    sceKernelDcacheWritebackAll();
}

/* ---------------- objects ---------------- */
static Obj *add_obj(int type, float x, float z, float yaw, float s)
{
    Obj *o;
    if (nobjs >= MAX_OBJ) return 0;
    o = &objs[nobjs++];
    memset(o, 0, sizeof(*o));
    o->type = type; o->x = x; o->z = z; o->yaw = yaw; o->s = s;
    o->y = terrain_h(x, z);
    o->id = -1;
    return o;
}

static int clear_spot(float x, float z, float minH)
{
    static const float keep[][3] = {
        {144, 215, 34}, {150, 176, 12}, {144, 145, 14}, {50, 160, 16}, {235, 85, 16}, {60, 45, 13},
        {205, 240, 8}, {120, 92, 10}};
    int i;
    float h = terrain_h(x, z);
    if (h < minH) return 0;
    for (i = 0; i < (int)(sizeof(keep) / sizeof(keep[0])); i++) {
        float dx = x - keep[i][0], dz = z - keep[i][1];
        if (dx * dx + dz * dz < keep[i][2] * keep[i][2]) return 0;
    }
    if (road_dist(x, z) < 3.5f) return 0;
    if (terrain_h(x + 1.5f, z) - terrain_h(x - 1.5f, z) > 3.0f) return 0;
    return 1;
}

static void place_objects(void)
{
    int i;
    Obj *o;
    nobjs = 0;

    /* Dawn Shrine */
    o = add_obj(OT_SHRINE, 150, 172, 0, 1);
    /* Village of Brindlehollow */
    add_obj(OT_HOUSE, 128, 203, 0, 1);
    add_obj(OT_HOUSE, 160, 203, 0, 1.1f);
    add_obj(OT_HOUSE, 126, 228, PI / 2, 1);
    add_obj(OT_HOUSE, 162, 228, PI / 2, 1.2f);
    add_obj(OT_HOUSE, 144, 240, 0, 1.3f);
    add_obj(OT_WELL, 144, 215, 0, 1);
    add_obj(OT_CAULDRON, 136, 219, 0, 1);
    add_obj(OT_LAMP, 136, 208, 0, 1); add_obj(OT_LAMP, 152, 208, 0, 1);
    add_obj(OT_LAMP, 136, 224, 0, 1); add_obj(OT_LAMP, 152, 224, 0, 1);
    for (i = 0; i < 8; i++) {
        add_obj(OT_FENCE, 116 + i * 4, 196, 0, 1);
        add_obj(OT_FENCE, 116 + i * 4 + (i > 3 ? 24 : 0), 248, 0, 1);
    }
    /* Temples */
    o = add_obj(OT_TEMPLE, 50, 156, 0, 1); o->id = AREA_T_WIND;
    o = add_obj(OT_TEMPLE, 235, 81, 0, 1); o->id = AREA_T_EMBER;
    o = add_obj(OT_TEMPLE, 60, 42, 0, 1); o->id = AREA_T_STONE;
    o = add_obj(OT_CAVE, 205, 244, 0, 1); o->id = AREA_CAVE;
    /* Skywell updraft + floating islands + citadel */
    o = add_obj(OT_UPDRAFT, 144, 145, 0, 1);
    o = add_obj(OT_ISLAND, 112, 150, 0, 7); o->y = 26;
    o = add_obj(OT_ISLAND, 125, 120, 0, 10); o->y = 34;
    o = add_obj(OT_ISLAND, 164, 128, 0, 8); o->y = 42;
    o = add_obj(OT_ISLAND, 178, 104, 0, 7); o->y = 47;
    o = add_obj(OT_ISLAND, 144, 92, 0, 26); o->y = 56;
    o = add_obj(OT_CITADEL, 144, 86, 0, 1); o->y = 56; o->id = AREA_CITADEL;
    /* Waterfall */
    o = add_obj(OT_WATERFALL, 120, 93, 0, 1);
    /* Ruins */
    {
        static const float ruins[][2] = {{90, 120}, {190, 150}, {72, 222}, {236, 232}, {176, 60}, {100, 70}, {250, 140}};
        int r;
        for (r = 0; r < 7; r++) {
            float rx = ruins[r][0], rz = ruins[r][1];
            add_obj(OT_PILLAR, rx - 4, rz - 3, 0, 1.0f);
            add_obj(OT_PILLAR, rx + 4, rz - 3, 0, 0.55f);
            add_obj(OT_PILLAR, rx - 4, rz + 4, 0, 0.8f);
            add_obj(OT_RUINWALL, rx + 3, rz + 4, (r & 1) ? PI / 2 : 0, 1);
            add_obj(OT_ARCH, rx, rz, (r & 1) ? 0 : PI / 2, 1);
        }
    }
    /* Overworld chests (ids 0..11) */
    {
        static const float ch[12][3] = {
            {92, 121, 0}, {191, 152, 0}, {73, 224, 0}, {236, 233, 0}, {221, 188, 0}, {125, 76, 0},
            {125, 120, 34}, {164, 128, 42}, {60, 30, 0}, {250, 141, 0}, {30, 250, 0}, {262, 40, 0}};
        for (i = 0; i < 12; i++) {
            o = add_obj(OT_CHEST, ch[i][0], ch[i][1], 0, 1); o->id = i;
            if (ch[i][2] > 0) o->y = ch[i][2];
        }
    }
    /* Sky Feathers (ids 0..11) */
    {
        static const float fe[12][3] = {
            {112, 150, 26}, {178, 104, 47}, {150, 92, 56}, {120, 79, 0}, {221, 184, 0}, {30, 30, 0},
            {258, 258, 0}, {45, 152, 0}, {240, 78, 0}, {176, 61, 0}, {20, 140, 0}, {100, 255, 0}};
        for (i = 0; i < 12; i++) {
            o = add_obj(OT_FEATHER, fe[i][0], fe[i][1], 0, 1); o->id = i;
            o->y = (fe[i][2] > 0 ? fe[i][2] : o->y) + 1.2f;
        }
        /* feathers on temple roofs (ids 7, 8) */
        objs[nobjs - 5].y += 9.0f; objs[nobjs - 4].y += 9.0f;
    }
    /* Ore nodes */
    for (i = 0; i < 18; i++) {
        float x = 20 + wrand() * 248, z = 15 + wrand() * 110;
        if (clear_spot(x, z, 1.5f)) { o = add_obj(OT_ORE, x, z, wrand() * 6, 1); o->hp = 3; }
    }
    for (i = 0; i < 6; i++) {
        float x = 200 + wrand() * 60, z = 60 + wrand() * 60;
        if (clear_spot(x, z, 1.5f)) { o = add_obj(OT_ORE, x, z, wrand() * 6, 1); o->hp = 3; }
    }
    /* Herbs */
    for (i = 0; i < 45; i++) {
        float x = 20 + wrand() * 248, z = 100 + wrand() * 165;
        if (clear_spot(x, z, 1.2f)) add_obj(OT_HERB, x, z, 0, 1);
    }
    /* Trees: forest west + scattered */
    for (i = 0; i < 520 && nobjs < MAX_OBJ - 200; i++) {
        float x = 15 + wrand() * 258, z = 15 + wrand() * 258, h;
        float forest = (x < 105 && z > 95) ? 1.0f : 0.22f;
        if (wrand() > forest) continue;
        if (!clear_spot(x, z, 1.0f)) continue;
        h = terrain_h(x, z);
        if (h > 26) continue;
        o = add_obj((z < 100 || h > 14) ? OT_PINE : OT_TREE, x, z, wrand() * 6, 0.8f + wrand() * 0.6f);
        o->hp = 3;
    }
    /* Rocks, bushes, flowers */
    for (i = 0; i < 90; i++) {
        float x = 15 + wrand() * 258, z = 15 + wrand() * 258;
        if (clear_spot(x, z, 0.5f)) add_obj(OT_ROCK, x, z, wrand() * 6, 0.6f + wrand() * 1.8f);
    }
    for (i = 0; i < 110; i++) {
        float x = 15 + wrand() * 258, z = 95 + wrand() * 175;
        if (clear_spot(x, z, 1.0f)) add_obj(wrand() < 0.5f ? OT_BUSH : OT_FLOWER, x, z, wrand() * 6, 0.7f + wrand() * 0.6f);
    }
    (void)o;
}

void world_rebuild_solids(void)
{
    int i;
    nsolids = 0;
    for (i = 0; i < nobjs && nsolids < MAX_SOLID - 4; i++) {
        Obj *o = &objs[i];
        Solid *s = &solids[nsolids];
        float hw = 0, hd = 0, h = 0, y0 = o->y;
        int climb = 1;
        switch (o->type) {
        case OT_TREE: case OT_PINE: hw = hd = 0.4f; h = 3.0f * o->s; climb = 0; break;
        case OT_ROCK: hw = hd = 0.55f * o->s; h = 0.8f * o->s; break;
        case OT_HOUSE: hw = hd = 4.2f * o->s; h = 5.5f * o->s; break;
        case OT_PILLAR: hw = hd = 0.9f; h = 7.0f * o->s; break;
        case OT_RUINWALL: if (o->yaw != 0) { hw = 0.6f; hd = 3.5f; } else { hw = 3.5f; hd = 0.6f; } h = 3.5f; break;
        case OT_TEMPLE: hw = 7.0f; hd = 5.0f; h = 9.0f; break;
        case OT_ISLAND: hw = hd = o->s * 0.5f; h = 3.0f; y0 = o->y - 3.0f; break;
        case OT_CITADEL: hw = 6.0f; hd = 5.0f; h = 14.0f; break;
        case OT_WELL: hw = hd = 1.1f; h = 1.0f; break;
        case OT_STONEPILLAR: hw = hd = 1.2f; h = o->hp; break;
        case OT_SHRINE: hw = hd = 1.0f; h = 3.5f; climb = 0; break;
        case OT_CHEST: hw = 0.6f; hd = 0.45f; h = 0.9f; climb = 0; break;
        case OT_CAULDRON: hw = hd = 0.7f; h = 1.0f; break;
        default: continue;
        }
        s->x0 = o->x - hw; s->x1 = o->x + hw; s->z0 = o->z - hd; s->z1 = o->z + hd;
        s->y0 = y0 - 0.5f; s->y1 = (o->type == OT_ISLAND ? o->y : o->y + h);
        s->climb = climb; s->obj = i;
        nsolids++;
    }
}

float surface_h(float x, float z, float y)
{
    float h;
    int i;
    if (curArea != AREA_OVERWORLD) return interior_floor(x, z, y);
    h = terrain_h(x, z);
    for (i = 0; i < nsolids; i++) {
        Solid *s = &solids[i];
        if (x > s->x0 && x < s->x1 && z > s->z0 && z < s->z1 && s->y0 < y + 1.8f && s->y1 > h) h = s->y1;
    }
    return h;
}

int solid_climbable_at(float x, float z, float y)
{
    int i;
    if (curArea != AREA_OVERWORLD) return 0;
    for (i = 0; i < nsolids; i++) {
        Solid *s = &solids[i];
        if (x > s->x0 && x < s->x1 && z > s->z0 && z < s->z1 && s->y0 < y + 1.8f && s->y1 > y) return s->climb;
    }
    return 1; /* terrain is climbable */
}

void world_init(void)
{
    rngState = 1234567;
    build_terrain();
    place_objects();
    world_rebuild_solids();
    sceKernelDcacheWritebackAll();
}

/* ---------------- drawing ---------------- */
extern Game g;

static void draw_tree(Obj *o, float dist)
{
    float s = o->s;
    unsigned int leaf = col_lerp(RGB(52, 138, 60), RGB(84, 168, 66), (((int)(o->x * 3 + o->z)) & 7) / 7.0f);
    sceGumLoadIdentity();
    gfx_translate(o->x, o->y, o->z);
    gfx_roty(o->yaw);
    if (o->flag) { gfx_cube(0.5f * s, 0.6f * s, 0.5f * s, RGB(120, 84, 52)); return; } /* stump */
    gfx_cube(0.45f * s, 2.0f * s, 0.45f * s, RGB(110, 76, 48));
    if (o->type == OT_TREE) {
        gfx_translate(0, 1.6f * s, 0);
        gfx_cube_c(2.6f * s, 2.0f * s, 2.6f * s, leaf);
        if (dist < 45) {
            gfx_translate(0.4f * s, 1.0f * s, 0.2f * s);
            gfx_cube_c(1.8f * s, 1.6f * s, 1.8f * s, col_scale(leaf, 1.15f));
        }
    } else {
        unsigned int pc = RGB(40, 104, 70);
        gfx_translate(0, 1.0f * s, 0);
        gfx_cone(6, 1.7f * s, 2.4f * s, pc);
        if (dist < 50) {
            gfx_translate(0, 1.3f * s, 0); gfx_cone(6, 1.3f * s, 2.0f * s, col_scale(pc, 1.1f));
            gfx_translate(0, 1.1f * s, 0); gfx_cone(6, 0.9f * s, 1.6f * s, col_scale(pc, 1.2f));
        }
    }
}

static void draw_house(Obj *o)
{
    float s = o->s;
    sceGumLoadIdentity();
    gfx_translate(o->x, o->y - 0.5f, o->z);
    gfx_roty(o->yaw);
    gfx_cube(8.4f * s, 1.0f, 8.4f * s, RGB(130, 120, 110));
    gfx_translate(0, 1.0f, 0);
    gfx_cube(8.0f * s, 3.6f * s, 8.0f * s, RGB(232, 220, 196));
    gfx_push(); gfx_translate(0, 0, 4.0f * s); gfx_cube(1.4f, 2.4f, 0.2f, RGB(110, 70, 40)); gfx_pop();
    gfx_push(); gfx_translate(-2.4f * s, 1.4f, 4.0f * s); gfx_cube(1.2f, 1.0f, 0.15f, RGB(250, 220, 120)); gfx_pop();
    gfx_push(); gfx_translate(2.4f * s, 1.4f, 4.0f * s); gfx_cube(1.2f, 1.0f, 0.15f, RGB(250, 220, 120)); gfx_pop();
    gfx_translate(0, 3.6f * s, 0);
    gfx_roty(PI / 4);
    gfx_cone(4, 6.6f * s, 3.4f * s, (((int)o->x) & 2) ? RGB(176, 72, 56) : RGB(70, 104, 160));
}

static void draw_temple(Obj *o)
{
    unsigned int stone = RGB(190, 184, 170), accent;
    int done = (g.templesDone >> o->id) & 1;
    switch (o->id) {
    case AREA_T_WIND: accent = RGB(120, 220, 200); break;
    case AREA_T_EMBER: accent = RGB(255, 130, 60); stone = RGB(176, 140, 120); break;
    default: accent = RGB(200, 170, 255); stone = RGB(150, 150, 160); break;
    }
    sceGumLoadIdentity();
    gfx_translate(o->x, o->y - 0.6f, o->z);
    gfx_cube(16, 1.2f, 12, col_scale(stone, 0.8f));
    gfx_translate(0, 1.2f, 0);
    gfx_cube(14, 7.0f, 10, stone);
    {
        int i;
        for (i = -3; i <= 3; i += 2) {
            gfx_push(); gfx_translate(i * 2.0f, 0, 5.6f); gfx_cube(1.0f, 7.0f, 1.0f, col_scale(stone, 1.1f)); gfx_pop();
        }
    }
    gfx_push(); gfx_translate(0, 0, 5.05f);
    gfx_cube(3.0f, 4.2f, 0.2f, done ? RGB(255, 240, 180) : col_scale(accent, 0.7f)); gfx_pop();
    gfx_translate(0, 7.0f, 0);
    gfx_cube(16, 1.0f, 12.6f, col_scale(stone, 0.9f));
    gfx_translate(0, 1.0f, 0);
    gfx_roty(PI / 4);
    gfx_cone(4, 9.5f, 4.5f, col_scale(stone, 0.75f));
    gfx_roty(-PI / 4);
    gfx_translate(0, 4.6f, 0);
    gfx_cube_c(1.0f, 1.0f, 1.0f, done ? RGB(255, 240, 180) : accent);
}

static void draw_island(Obj *o)
{
    float s = o->s;
    sceGumLoadIdentity();
    gfx_translate(o->x, o->y - 1.0f, o->z);
    gfx_cube(s, 1.0f, s, RGB(104, 176, 82));
    gfx_translate(0, -2.0f, 0);
    gfx_cube(s * 0.98f, 2.0f, s * 0.98f, RGB(140, 112, 84));
    gfx_rotx(PI);
    gfx_roty(PI / 4);
    gfx_cone(6, s * 0.62f, s * 0.9f, RGB(118, 100, 84));
}

static void draw_obj(Obj *o, V3 cam, float dist)
{
    float t = g.gameTime;
    switch (o->type) {
    case OT_TREE: case OT_PINE: draw_tree(o, dist); break;
    case OT_ROCK:
        gfx_box(o->x, o->y - 0.3f, o->z, 1.1f * o->s, 1.1f * o->s, 1.0f * o->s, o->yaw, RGB(140, 136, 128));
        break;
    case OT_BUSH:
        gfx_box(o->x, o->y, o->z, 1.2f * o->s, 0.9f * o->s, 1.2f * o->s, o->yaw, RGB(70, 140, 58));
        break;
    case OT_FLOWER:
        gfx_box(o->x, o->y, o->z, 0.08f, 0.5f, 0.08f, 0, RGB(60, 130, 50));
        gfx_box(o->x, o->y + 0.5f, o->z, 0.3f, 0.2f, 0.3f, o->yaw, (((int)(o->x * 5)) & 1) ? RGB(250, 220, 90) : RGB(240, 110, 160));
        break;
    case OT_HOUSE: draw_house(o); break;
    case OT_PILLAR:
        gfx_box(o->x, o->y - 0.5f, o->z, 1.8f, 7.0f * o->s, 1.8f, 0, RGB(196, 190, 176));
        if (o->s > 0.9f) gfx_box(o->x, o->y + 6.5f, o->z, 2.4f, 0.6f, 2.4f, 0, RGB(180, 174, 160));
        break;
    case OT_RUINWALL:
        gfx_box(o->x, o->y - 0.5f, o->z, 7.0f, 3.5f, 1.2f, o->yaw, RGB(176, 170, 156));
        gfx_box(o->x, o->y + 3.0f, o->z, 4.0f, 1.2f, 1.2f, o->yaw, RGB(166, 160, 146));
        break;
    case OT_ARCH:
        sceGumLoadIdentity(); gfx_translate(o->x, o->y - 0.3f, o->z); gfx_roty(o->yaw);
        gfx_push(); gfx_translate(-2.2f, 0, 0); gfx_cube(1, 5, 1, RGB(190, 184, 170)); gfx_pop();
        gfx_push(); gfx_translate(2.2f, 0, 0); gfx_cube(1, 5, 1, RGB(190, 184, 170)); gfx_pop();
        gfx_translate(0, 5, 0); gfx_cube(5.6f, 0.9f, 1.2f, RGB(176, 170, 156));
        break;
    case OT_TEMPLE: draw_temple(o); break;
    case OT_CAVE:
        sceGumLoadIdentity(); gfx_translate(o->x, o->y - 0.5f, o->z);
        gfx_push(); gfx_translate(-3.2f, 0, 0); gfx_cube(2.4f, 5.5f, 3, RGB(110, 100, 92)); gfx_pop();
        gfx_push(); gfx_translate(3.2f, 0, 0); gfx_cube(2.4f, 5.5f, 3, RGB(110, 100, 92)); gfx_pop();
        gfx_push(); gfx_translate(0, 4.5f, 0); gfx_cube(9, 2.4f, 3.2f, RGB(100, 92, 86)); gfx_pop();
        gfx_translate(0, 0.5f, -0.6f); gfx_cube(4.0f, 4.0f, 0.2f, RGB(12, 10, 16));
        break;
    case OT_CHEST: {
        int open = (g.chests[o->id >> 5] >> (o->id & 31)) & 1;
        sceGumLoadIdentity(); gfx_translate(o->x, o->y, o->z); gfx_roty(o->yaw);
        gfx_cube(1.2f, 0.7f, 0.9f, RGB(140, 90, 40));
        gfx_push(); gfx_translate(0, 0.25f, 0.46f); gfx_cube(0.25f, 0.25f, 0.05f, RGB(250, 210, 80)); gfx_pop();
        gfx_translate(0, 0.7f, -0.45f);
        if (open) gfx_rotx(-1.6f);
        gfx_translate(0, 0, 0.45f);
        gfx_cube(1.24f, 0.25f, 0.94f, RGB(160, 104, 48));
        break; }
    case OT_FEATHER:
        if ((g.feathers >> o->id) & 1) break;
        sceGumLoadIdentity(); gfx_translate(o->x, o->y + 0.2f * sinf(t * 2 + o->id), o->z); gfx_roty(t * 1.5f);
        gfx_rotz(0.5f);
        gfx_cube_c(0.12f, 1.0f, 0.45f, RGB(250, 250, 255));
        gfx_cube_c(0.14f, 0.9f, 0.1f, RGB(120, 200, 255));
        break;
    case OT_ORE:
        if (o->flag) break;
        sceGumLoadIdentity(); gfx_translate(o->x, o->y - 0.3f, o->z); gfx_roty(o->yaw);
        gfx_cube(1.4f, 1.1f, 1.2f, RGB(100, 96, 104));
        gfx_translate(0.3f, 0.9f, 0.3f); gfx_cube_c(0.4f, 0.4f, 0.4f, RGB(230, 190, 110));
        gfx_translate(-0.7f, -0.3f, -0.4f); gfx_cube_c(0.35f, 0.35f, 0.35f, RGB(230, 190, 110));
        break;
    case OT_HERB:
        if (o->flag) break;
        sceGumLoadIdentity(); gfx_translate(o->x, o->y, o->z);
        gfx_cone(5, 0.35f, 0.6f, RGB(90, 200, 120));
        gfx_translate(0, 0.6f, 0); gfx_cube_c(0.18f, 0.18f, 0.18f, RGB(200, 255, 220));
        break;
    case OT_ISLAND: draw_island(o); break;
    case OT_CITADEL:
        sceGumLoadIdentity(); gfx_translate(o->x, o->y, o->z);
        gfx_cube(12, 10, 10, RGB(214, 206, 230));
        gfx_push(); gfx_translate(-6, 0, 5); gfx_cube(2.5f, 16, 2.5f, RGB(200, 192, 220));
        gfx_translate(0, 16, 0); gfx_cone(6, 1.8f, 4, RGB(120, 90, 170)); gfx_pop();
        gfx_push(); gfx_translate(6, 0, 5); gfx_cube(2.5f, 16, 2.5f, RGB(200, 192, 220));
        gfx_translate(0, 16, 0); gfx_cone(6, 1.8f, 4, RGB(120, 90, 170)); gfx_pop();
        gfx_push(); gfx_translate(0, 0, 5.05f); gfx_cube(3, 5, 0.2f, (g.templesDone & 14) == 14 ? RGB(255, 230, 160) : RGB(60, 30, 80)); gfx_pop();
        gfx_translate(0, 10, 0); gfx_cube(7, 8, 6, RGB(220, 212, 236));
        gfx_translate(0, 8, 0); gfx_roty(PI / 4); gfx_cone(4, 5.5f, 7, RGB(110, 80, 160));
        break;
    case OT_WATERFALL: {
        int i;
        float top = terrain_h(120, 86) + 0.5f;
        gfx_alpha_mode(1);
        for (i = 0; i < 6; i++) {
            float y0 = top - i * (top + 1.0f) / 6.0f, y1 = y0 - (top + 1.0f) / 6.0f;
            float w = 0.5f * sinf(t * 6 + i);
            gfx_box(o->x, y1, o->z - 3 + i * 0.6f, 5.0f + w, y0 - y1, 1.0f, 0, RGBA(170, 215, 250, 170));
        }
        gfx_alpha_mode(0);
        break; }
    case OT_WELL:
        gfx_box(o->x, o->y - 0.3f, o->z, 2.2f, 1.3f, 2.2f, 0, RGB(150, 146, 140));
        gfx_box(o->x, o->y + 0.9f, o->z, 1.6f, 0.2f, 1.6f, 0, RGB(60, 110, 180));
        gfx_box(o->x - 1, o->y, o->z, 0.2f, 3.0f, 0.2f, 0, RGB(110, 76, 48));
        gfx_box(o->x + 1, o->y, o->z, 0.2f, 3.0f, 0.2f, 0, RGB(110, 76, 48));
        gfx_box(o->x, o->y + 2.8f, o->z, 2.6f, 0.6f, 1.2f, 0, RGB(176, 72, 56));
        break;
    case OT_CAULDRON:
        gfx_box(o->x, o->y, o->z, 1.3f, 0.9f, 1.3f, PI / 4, RGB(50, 50, 56));
        gfx_box(o->x, o->y + 0.85f, o->z, 1.0f, 0.1f, 1.0f, 0, RGB(120, 220, 140));
        break;
    case OT_SHRINE:
        gfx_box(o->x, o->y - 0.4f, o->z, 5.0f, 0.6f, 5.0f, 0, RGB(200, 196, 184));
        gfx_box(o->x, o->y + 0.2f, o->z, 1.4f, 2.2f, 1.4f, 0, RGB(220, 214, 200));
        gfx_box(o->x, o->y + 2.4f, o->z, 0.9f, 0.9f, 0.9f, t * 0.8f, RGB(255, 230, 140));
        break;
    case OT_FENCE:
        gfx_box(o->x, o->y, o->z, 0.25f, 1.1f, 0.25f, 0, RGB(130, 96, 60));
        gfx_box(o->x + 2, o->y + 0.6f, o->z, 4.0f, 0.2f, 0.15f, 0, RGB(150, 110, 70));
        break;
    case OT_LAMP:
        gfx_box(o->x, o->y, o->z, 0.2f, 2.6f, 0.2f, 0, RGB(70, 60, 56));
        gfx_box(o->x, o->y + 2.6f, o->z, 0.5f, 0.5f, 0.5f, 0, game_is_night() ? RGB(255, 220, 120) : RGB(200, 190, 160));
        break;
    case OT_UPDRAFT: {
        unsigned int c = RGBA(200, 240, 255, 90);
        int i;
        gfx_box(o->x, o->y - 0.4f, o->z, 7, 0.6f, 7, PI / 4, RGB(170, 200, 210));
        gfx_alpha_mode(1);
        for (i = 0; i < 8; i++) {
            float yy = fmodf(t * 8 + i * 8, 64.0f);
            float a = t * 2 + i;
            gfx_billboard(o->x + cosf(a) * 2.5f, o->y + yy, o->z + sinf(a) * 2.5f, 0.35f, c);
        }
        gfx_alpha_mode(0);
        break; }
    case OT_STONEPILLAR:
        gfx_box(o->x, o->y - 0.5f, o->z, 2.4f, o->hp + 0.5f, 2.4f, 0, RGB(170, 150, 210));
        break;
    }
    (void)cam;
}

void world_draw(V3 cam)
{
    int cx, cz, i;
    V3 f = gfx_cam_fwd();
    float far2 = 120.0f * 120.0f;
    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) {
            float mx = (cx + 0.5f) * CH * TCELL, mz = (cz + 0.5f) * CH * TCELL;
            float dx = mx - cam.x, dz = mz - cam.z, d = sqrtf(dx * dx + dz * dz);
            if (d > 150) continue;
            if (d > 30 && (dx * f.x + dz * f.z) / d < -0.25f) continue;
            gfx_draw_static(&terrV[(cz * NCH + cx) * CH * CH * 6], CH * CH * 6);
        }
    for (i = 0; i < nobjs; i++) {
        Obj *o = &objs[i];
        float dx = o->x - cam.x, dz = o->z - cam.z, d2 = dx * dx + dz * dz, d;
        float lim = far2;
        if (o->type == OT_FLOWER || o->type == OT_HERB || o->type == OT_BUSH) lim = 40 * 40;
        else if (o->type == OT_TREE || o->type == OT_PINE || o->type == OT_ROCK) lim = 95 * 95;
        else lim = 190 * 190;
        if (d2 > lim) continue;
        d = sqrtf(d2);
        if (d > 12 && (dx * f.x + dz * f.z) / d < -0.1f) continue;
        draw_obj(o, cam, d);
    }
}

void world_draw_water(V3 cam)
{
    int cx, cz;
    gfx_alpha_mode(1);
    for (cz = 0; cz < NCH; cz++)
        for (cx = 0; cx < NCH; cx++) {
            float mx = (cx + 0.5f) * CH * TCELL, mz = (cz + 0.5f) * CH * TCELL;
            float dx = mx - cam.x, dz = mz - cam.z;
            if (!chunkWater[cz * NCH + cx]) continue;
            if (dx * dx + dz * dz > 150 * 150) continue;
            gfx_draw_static(&waterV[(cz * NCH + cx) * 96], 96);
        }
    gfx_alpha_mode(0);
}

/* ======================= INTERIORS ======================= */
/* Legend:
   # wall   . floor   ' ' pit   ^ ledge(3m)   q ledge+crystal switch
   S start  X exit    B block   P plate   D puzzle door   d enemy door
   W windmill (Gale)  F brazier (Ember)  R bramble (Ember)  L lift rune (Stone Lift)
   Q crystal switch (sword)  C chest  A altar  E brambling  H hollow knight  I wisp
   K boss   G boss gate   T torch   N lost lantern   c crystal ore */
const LevelDef levels[AREA_COUNT] = {
    {"Aerthal", MUS_FIELD, 0, 0, 0, 0, 0, {0}},
    {"Temple of Winds", MUS_TEMPLE, AB_GALE, RGB(150, 190, 180), RGB(110, 150, 150), RGB(40, 70, 74), RGB(120, 230, 210), {
        "####################",
        "######........######",
        "######........######",
        "######...K....######",
        "######........######",
        "######T......T######",
        "#########GG#########",
        "#########DD#########",
        "###W...P....P...W###",
        "###.............E###",
        "###...B..  ...B..###",
        "###.....E........###",
        "#########..#########",
        "#########..#########",
        "##.....#T..T#..C..##",
        "##..A.....E.......##",
        "##.....#....#.....##",
        "#########..#########",
        "#########SX#########",
        "####################"}},
    {"Temple of Embers", MUS_TEMPLE, AB_EMBER, RGB(170, 120, 100), RGB(130, 80, 70), RGB(60, 26, 20), RGB(255, 130, 60), {
        "####################",
        "######........######",
        "######...K....######",
        "######........######",
        "######T......T######",
        "#########GG#########",
        "#########DD#########",
        "####F..........F####",
        "####..  ....  ..####",
        "####..H.....I...####",
        "####......F.....####",
        "#########RR#########",
        "#########..#########",
        "##.C..#T....T#..A.##",
        "##....R..E...#....##",
        "##....#...........##",
        "#######..........###",
        "#########..#########",
        "#########SX#########",
        "####################"}},
    {"Temple of Stone", MUS_TEMPLE, AB_STONE, RGB(150, 150, 165), RGB(105, 105, 125), RGB(34, 30, 50), RGB(200, 170, 255), {
        "####################",
        "######........######",
        "######...K....######",
        "######........######",
        "######T......T######",
        "#########GG#########",
        "#########DD#########",
        "###^^q....H....q^^##",
        "###^^^.........^^^##",
        "###L............L.##",
        "###.....E....E....##",
        "###......c.......###",
        "#########..#########",
        "##....#T....T#....##",
        "##.A..........E..C##",
        "##....#......#....##",
        "#########..#########",
        "#########..#########",
        "#########SX#########",
        "####################"}},
    {"Glimmer Cave", MUS_CAVE, 0, RGB(96, 92, 110), RGB(70, 64, 84), RGB(10, 10, 22), RGB(120, 200, 255), {
        "####################",
        "#..c..#####...c..N##",
        "#.....#####..I....##",
        "#..E....   .......##",
        "##....#   ##.c..####",
        "###..##...##....####",
        "###..#######..E.####",
        "##..c..#####......##",
        "##.....######..C..##",
        "###..I..####.....###",
        "####.....##....#####",
        "#####..E......######",
        "######...c....######",
        "#######......#######",
        "########....########",
        "########....########",
        "#########..#########",
        "#########..#########",
        "#########SX#########",
        "####################"}},
    {"Sky Citadel", MUS_FINAL, 0, RGB(196, 188, 214), RGB(150, 130, 180), RGB(40, 20, 60), RGB(200, 120, 255), {
        "####################",
        "#####..........#####",
        "#####..........#####",
        "#####....K.....#####",
        "#####..........#####",
        "#####T........T#####",
        "#########GG#########",
        "#########dd#########",
        "####H..........H####",
        "####..I.    .I..####",
        "####....    ....####",
        "####.E..    ..E.####",
        "####..T......T..####",
        "#########..#########",
        "####C...#....#...C##",
        "####........E.....##",
        "####.H..#....#..H.##",
        "#########..#########",
        "#########SX#########",
        "####################"}},
};

static const int chestBases[AREA_COUNT] = {0, 16, 18, 20, 22, 24};

char interior_char(int tx, int tz)
{
    if (tx < 0 || tz < 0 || tx >= inter.w || tz >= inter.h) return '#';
    return inter.t[tz][tx];
}

int interior_tile(float x, float z)
{
    int tx = (int)floorf(x / TS), tz = (int)floorf(z / TS);
    return tz * IMAX + tx;
}

float interior_floor(float x, float z, float y)
{
    int tx = (int)floorf(x / TS), tz = (int)floorf(z / TS);
    char c = interior_char(tx, tz);
    (void)y;
    if (tx >= 0 && tz >= 0 && tx < IMAX && tz < IMAX && inter.blk[tz][tx]) return 99;
    switch (c) {
    case '#': case 'W': case 'F': case 'Q': case 'A': case 'T': case 'c': return 99;
    case 'C': return 99;
    case ' ': return -60;
    case '^': return 3.0f;
    case 'q': {
        float lx = x - tx * TS - TS / 2, lz = z - tz * TS - TS / 2;
        if (lx * lx + lz * lz < 1.0f) return 99;
        return 3.0f; }
    case 'L': return inter.pillar[tz][tx];
    case 'D': return inter.doorOpen ? 0 : 99;
    case 'd': return inter.killOpen ? 0 : 99;
    case 'G': return inter.gateClosed ? 99 : 0;
    case 'R': return inter.lit[tz][tx] ? 0 : 99;
    }
    return 0;
}

static void iv_push(float x, float y, float z, unsigned int c)
{
    if (ninterV >= MAXIV) return;
    interV[ninterV].color = c; interV[ninterV].x = x; interV[ninterV].y = y; interV[ninterV].z = z;
    ninterV++;
}

static void iv_quad_h(float x0, float z0, float x1, float z1, float y, unsigned int c)
{
    iv_push(x0, y, z0, c); iv_push(x1, y, z0, c); iv_push(x1, y, z1, c);
    iv_push(x0, y, z0, c); iv_push(x1, y, z1, c); iv_push(x0, y, z1, c);
}

static void iv_wall(float x0, float z0, float x1, float z1, float yb, float yt, unsigned int c)
{
    iv_push(x0, yb, z0, c); iv_push(x1, yb, z1, c); iv_push(x1, yt, z1, c);
    iv_push(x0, yb, z0, c); iv_push(x1, yt, z1, c); iv_push(x0, yt, z0, c);
}

static int is_solid_wall(char c) { return c == '#'; }

static void build_interior_mesh(void)
{
    const LevelDef *L = &levels[curArea];
    int x, z;
    ninterV = 0;
    for (z = 0; z < inter.h; z++)
        for (x = 0; x < inter.w; x++) {
            char c = inter.t[z][x];
            float x0 = x * TS, z0 = z * TS, x1 = x0 + TS, z1 = z0 + TS;
            if (c == '#') {
                /* walls: only faces toward non-wall neighbours, plus top */
                int any = 0;
                unsigned int wc = col_scale(L->wallCol, 0.9f + 0.1f * ((x * 7 + z * 3) % 3));
                if (!is_solid_wall(interior_char(x, z - 1))) { iv_wall(x0, z0, x1, z0, -0.1f, 8, col_scale(wc, 0.85f)); any = 1; }
                if (!is_solid_wall(interior_char(x, z + 1))) { iv_wall(x0, z1, x1, z1, -0.1f, 8, col_scale(wc, 0.95f)); any = 1; }
                if (!is_solid_wall(interior_char(x - 1, z))) { iv_wall(x0, z0, x0, z1, -0.1f, 8, col_scale(wc, 0.7f)); any = 1; }
                if (!is_solid_wall(interior_char(x + 1, z))) { iv_wall(x1, z0, x1, z1, -0.1f, 8, col_scale(wc, 0.78f)); any = 1; }
                if (any) iv_quad_h(x0, z0, x1, z1, 8, col_scale(wc, 1.1f));
                continue;
            }
            if (c == ' ') {
                /* pit walls going down */
                unsigned int pc = col_scale(L->wallCol, 0.45f);
                if (interior_char(x, z - 1) != ' ') iv_wall(x0, z0, x1, z0, -12, 0, pc);
                if (interior_char(x, z + 1) != ' ') iv_wall(x0, z1, x1, z1, -12, 0, pc);
                if (interior_char(x - 1, z) != ' ') iv_wall(x0, z0, x0, z1, -12, 0, pc);
                if (interior_char(x + 1, z) != ' ') iv_wall(x1, z0, x1, z1, -12, 0, pc);
                continue;
            }
            if (c == '^' || c == 'q') {
                unsigned int lc = col_scale(L->wallCol, 1.05f);
                iv_quad_h(x0, z0, x1, z1, 3, col_scale(L->floorCol, 1.1f));
                if (interior_char(x, z + 1) != '^' && interior_char(x, z + 1) != 'q') iv_wall(x0, z1, x1, z1, 0, 3, lc);
                if (interior_char(x, z - 1) != '^' && interior_char(x, z - 1) != 'q') iv_wall(x0, z0, x1, z0, 0, 3, lc);
                if (interior_char(x - 1, z) != '^' && interior_char(x - 1, z) != 'q') iv_wall(x0, z0, x0, z1, 0, 3, col_scale(lc, 0.8f));
                if (interior_char(x + 1, z) != '^' && interior_char(x + 1, z) != 'q') iv_wall(x1, z0, x1, z1, 0, 3, col_scale(lc, 0.8f));
                continue;
            }
            {
                unsigned int fc = ((x + z) & 1) ? L->floorCol : col_scale(L->floorCol, 0.9f);
                if (c == 'S' || c == 'X') fc = col_scale(L->accent, 0.6f);
                if (c == 'P') fc = RGB(90, 80, 70);
                iv_quad_h(x0, z0, x1, z1, 0, fc);
            }
        }
    sceKernelDcacheWritebackAll();
}

void interior_load(int area)
{
    const LevelDef *L = &levels[area];
    int x, z, chestN = 0;
    memset(&inter, 0, sizeof(inter));
    curArea = area;
    inter.h = 0; inter.w = 0;
    inter.chestBase = chestBases[area];
    for (z = 0; z < IMAX && L->rows[z]; z++) {
        int len = strlen(L->rows[z]);
        if (len > IMAX) len = IMAX;
        if (len > inter.w) inter.w = len;
        for (x = 0; x < len; x++) inter.t[z][x] = L->rows[z][x];
        inter.h = z + 1;
    }
    ent_clear();
    for (z = 0; z < inter.h; z++)
        for (x = 0; x < inter.w; x++) {
            char c = inter.t[z][x];
            float wx = x * TS + TS / 2, wz = z * TS + TS / 2;
            switch (c) {
            case 'S': inter.startX = wx; inter.startZ = wz; break;
            case 'B': inter.blk[z][x] = 1; inter.blkHome[z][x] = 1; inter.t[z][x] = '.'; break;
            case 'E': ent_spawn(EN_BRAMBLING, wx, 0, wz); inter.t[z][x] = '.'; break;
            case 'H': ent_spawn(EN_KNIGHT, wx, 0, wz); inter.t[z][x] = '.'; break;
            case 'I': ent_spawn(EN_WISP, wx, 0, wz); inter.t[z][x] = '.'; break;
            case 'T': inter.lit[z][x] = 1; break;
            case 'C': inter.lit[z][x] = (unsigned char)(chestN++); break;
            case 'A': if (g.abilities & L->ability) inter.lit[z][x] = 1; break;
            case 'N': if (g.sideLantern >= 2 || g.lanternItem) inter.t[z][x] = '.'; break;
            }
        }
    if (g.templesDone & (1 << area)) { inter.doorOpen = 1; inter.bossDone = 1; inter.killOpen = 1; }
    build_interior_mesh();
}

static void draw_flame(float x, float y, float z, float s)
{
    float t = g.gameTime;
    gfx_alpha_mode(1);
    gfx_billboard(x, y + 0.2f * s, z, 0.55f * s * (0.9f + 0.1f * sinf(t * 20)), RGBA(255, 120, 30, 200));
    gfx_billboard(x, y + 0.4f * s, z, 0.32f * s, RGBA(255, 230, 120, 230));
    gfx_alpha_mode(0);
}

void interior_draw(V3 cam)
{
    const LevelDef *L = &levels[curArea];
    int x, z;
    float t = g.gameTime;
    (void)cam;
    gfx_draw_static(interV, ninterV);
    for (z = 0; z < inter.h; z++)
        for (x = 0; x < inter.w; x++) {
            char c = inter.t[z][x];
            float wx = x * TS + TS / 2, wz = z * TS + TS / 2;
            if (inter.blk[z][x]) {
                gfx_box(wx, 0, wz, 3.6f, 2.4f, 3.6f, 0, RGB(176, 150, 110));
                gfx_box(wx, 2.4f, wz, 2.0f, 0.05f, 2.0f, 0, col_scale(L->accent, 0.8f));
            }
            switch (c) {
            case 'P': {
                int on = inter.blk[z][x];
                gfx_box(wx, on ? -0.05f : 0, wz, 3.0f, 0.15f, 3.0f, 0, on ? L->accent : RGB(140, 120, 90));
                break; }
            case 'D':
                if (!inter.doorOpen) gfx_box(wx, 0, wz, TS, 8, TS * 0.6f, 0, col_scale(L->accent, 0.55f));
                break;
            case 'd':
                if (!inter.killOpen) gfx_box(wx, 0, wz, TS, 8, TS * 0.6f, 0, RGB(80, 40, 100));
                break;
            case 'G':
                if (inter.gateClosed) {
                    int i;
                    for (i = -1; i <= 1; i++) gfx_box(wx + i * 1.3f, 0, wz, 0.3f, 6, 0.3f, 0, RGB(90, 90, 100));
                }
                break;
            case 'W': {
                gfx_box(wx, 0, wz, 1.0f, 4.0f, 1.0f, 0, RGB(150, 140, 120));
                sceGumLoadIdentity(); gfx_translate(wx, 4.0f, wz + 0.6f);
                gfx_rotz(inter.lit[z][x] ? t * 6 : 0.3f);
                gfx_cube_c(0.4f, 5.0f, 0.15f, inter.lit[z][x] ? L->accent : RGB(200, 200, 190));
                gfx_cube_c(5.0f, 0.4f, 0.15f, inter.lit[z][x] ? L->accent : RGB(200, 200, 190));
                break; }
            case 'F':
                gfx_box(wx, 0, wz, 1.2f, 1.6f, 1.2f, PI / 4, RGB(90, 80, 76));
                gfx_box(wx, 1.6f, wz, 1.8f, 0.4f, 1.8f, 0, RGB(70, 60, 56));
                if (inter.lit[z][x]) draw_flame(wx, 2.0f, wz, 2.0f);
                break;
            case 'T':
                gfx_box(wx, 0, wz, 0.6f, 2.4f, 0.6f, 0, RGB(80, 70, 60));
                draw_flame(wx, 2.4f, wz, 1.3f);
                break;
            case 'R':
                if (!inter.lit[z][x]) {
                    int i;
                    for (i = 0; i < 4; i++) {
                        sceGumLoadIdentity(); gfx_translate(wx + (i - 1.5f) * 0.9f, 0, wz); gfx_rotz(0.3f * (i & 1 ? 1 : -1));
                        gfx_cube(0.5f, 4.5f, 2.5f, RGB(80, 110, 50));
                        gfx_translate(0, 2.5f, 0); gfx_cone(4, 0.6f, 1.2f, RGB(150, 60, 70));
                    }
                }
                break;
            case 'L': {
                float ph = inter.pillar[z][x];
                gfx_box(wx, ph - 0.02f, wz, 3.2f, 0.06f, 3.2f, t, inter.pillar[z][x] > 0 ? RGB(140, 120, 190) : L->accent);
                if (ph > 0) gfx_box(wx, -0.2f, wz, 3.6f, ph + 0.2f, 3.6f, 0, RGB(150, 130, 190));
                break; }
            case 'Q': case 'q': {
                float by = c == 'q' ? 3.0f : 0;
                gfx_box(wx, by, wz, 0.8f, 1.0f, 0.8f, 0, RGB(110, 100, 120));
                sceGumLoadIdentity(); gfx_translate(wx, by + 1.6f, wz); gfx_roty(t * 2);
                gfx_cube_c(0.7f, 1.1f, 0.7f, inter.lit[z][x] ? L->accent : RGB(90, 90, 140));
                break; }
            case 'A': {
                gfx_box(wx, 0, wz, 2.4f, 1.1f, 1.6f, 0, RGB(200, 196, 184));
                if (!inter.lit[z][x]) {
                    sceGumLoadIdentity(); gfx_translate(wx, 2.0f + 0.2f * sinf(t * 2), wz); gfx_roty(t);
                    gfx_cube_c(0.7f, 0.7f, 0.7f, L->accent);
                    gfx_alpha_mode(1); gfx_billboard(wx, 2.0f, wz, 0.9f, (L->accent & 0x00ffffff) | 0x60000000); gfx_alpha_mode(0);
                }
                break; }
            case 'C': {
                int id = inter.chestBase + inter.lit[z][x];
                int open = (g.chests[id >> 5] >> (id & 31)) & 1;
                sceGumLoadIdentity(); gfx_translate(wx, 0, wz);
                gfx_cube(1.6f, 0.9f, 1.2f, RGB(140, 90, 40));
                gfx_translate(0, 0.9f, -0.6f); if (open) gfx_rotx(-1.6f); gfx_translate(0, 0, 0.6f);
                gfx_cube(1.64f, 0.3f, 1.24f, RGB(200, 160, 60));
                break; }
            case 'N':
                sceGumLoadIdentity(); gfx_translate(wx, 0.6f + 0.15f * sinf(t * 3), wz); gfx_roty(t);
                gfx_cube_c(0.5f, 0.7f, 0.5f, RGB(255, 220, 120));
                gfx_alpha_mode(1); gfx_billboard(wx, 0.7f, wz, 0.8f, RGBA(255, 220, 120, 80)); gfx_alpha_mode(0);
                break;
            case 'c':
                if (!inter.lit[z][x]) {
                    sceGumLoadIdentity(); gfx_translate(wx, 0, wz); gfx_roty(0.4f);
                    gfx_cone(5, 1.0f, 2.6f, RGB(120, 200, 255));
                    gfx_translate(0.8f, 0, 0.4f); gfx_cone(5, 0.6f, 1.6f, RGB(160, 230, 255));
                } else gfx_box(wx, 0, wz, 1.0f, 0.3f, 1.0f, 0, RGB(90, 120, 150));
                break;
            case 'X':
                gfx_alpha_mode(1);
                gfx_billboard(wx, 1.0f + 0.3f * sinf(t * 3), wz, 0.6f, (L->accent & 0x00ffffff) | 0x90000000);
                gfx_alpha_mode(0);
                break;
            }
        }
    if (inter.portal) {
        int i;
        gfx_alpha_mode(1);
        for (i = 0; i < 6; i++) {
            float a = t * 2 + i * PI / 3;
            gfx_billboard(inter.portalX + cosf(a) * 1.5f, 1.0f + i * 0.4f, inter.portalZ + sinf(a) * 1.5f, 0.4f, RGBA(255, 240, 180, 200));
        }
        gfx_billboard(inter.portalX, 1.5f, inter.portalZ, 1.4f, RGBA(255, 255, 220, 120));
        gfx_alpha_mode(0);
    }
}

void interior_check_puzzle(void)
{
    int x, z, need = 0, have = 0, alive = 0, i;
    for (z = 0; z < inter.h; z++)
        for (x = 0; x < inter.w; x++) {
            char c = inter.t[z][x];
            if (c == 'P') { need++; if (inter.blk[z][x]) have++; }
            if (c == 'W' || c == 'F' || c == 'Q' || c == 'q') { need++; if (inter.lit[z][x]) have++; }
        }
    if (!inter.doorOpen && need > 0 && have == need) {
        inter.doorOpen = 1;
        audio_sfx(SFX_DOOR);
        game_message("A heavy door rumbles open...");
        g.shake = 0.5f;
    }
    for (i = 0; i < MAX_EN; i++) if (ens[i].alive && ens[i].type < EN_B_WARDEN) alive++;
    if (!inter.killOpen && alive == 0) {
        for (z = 0; z < inter.h; z++) for (x = 0; x < inter.w; x++) if (inter.t[z][x] == 'd') {
            inter.killOpen = 1; audio_sfx(SFX_DOOR); game_message("The sealed door opens.");
            return;
        }
        inter.killOpen = 1;
    }
}

void interior_update(float dt)
{
    int x, z;
    (void)dt;
    /* boss trigger */
    if (!inter.bossActive && !inter.bossDone) {
        for (z = 0; z < inter.h; z++)
            for (x = 0; x < inter.w; x++)
                if (inter.t[z][x] == 'K') {
                    float wx = x * TS + TS / 2, wz = z * TS + TS / 2;
                    float dx = pl.x - wx, dz = pl.z - wz;
                    if (dx * dx + dz * dz < 9.0f * 9.0f) {
                        int type = curArea == AREA_T_WIND ? EN_B_WARDEN : curArea == AREA_T_EMBER ? EN_B_WYRM :
                                   curArea == AREA_T_STONE ? EN_B_COLOSSUS : EN_B_KING;
                        g.bossIdx = ent_spawn(type, wx, 0, wz - 2);
                        inter.bossActive = 1; inter.gateClosed = 1;
                        inter.portalX = wx; inter.portalZ = wz;
                        audio_music(curArea == AREA_CITADEL ? MUS_FINAL : MUS_BOSS);
                        audio_sfx(SFX_DOOR);
                    }
                }
    }
    /* portal */
    if (inter.portal) {
        float dx = pl.x - inter.portalX, dz = pl.z - inter.portalZ;
        if (dx * dx + dz * dz < 1.6f * 1.6f && pl.state == PS_GROUND) game_leave_interior();
    }
    /* lantern pickup */
    {
        int tx = (int)(pl.x / TS), tz = (int)(pl.z / TS);
        if (interior_char(tx, tz) == 'N') {
            inter.t[tz][tx] = '.'; g.lanternItem = 1; if (g.sideLantern == 1) g.sideLantern = 2;
            audio_sfx(SFX_CHEST); game_message("Found Pip's Lantern!");
        }
    }
    interior_check_puzzle();
}
