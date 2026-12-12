/* Graphics: GU setup, primitives, 2D text and UI helpers. */
#include "game.h"

static unsigned int __attribute__((aligned(16))) dlist[262144 * 3];
static unsigned int __attribute__((aligned(16))) fontTex[128 * 128];
static const unsigned int *mapTex = 0;
extern unsigned char msx[];

static void *fbp0, *fbp1, *zbp;
static V3 camPos, camRight, camUp, camFwd;
static ScePspFMatrix4 viewProj;

static float cubeP[36][3];
static float cubeS[36];

unsigned int col_scale(unsigned int c, float f)
{
    int r = (int)((c & 0xff) * f), gg = (int)(((c >> 8) & 0xff) * f), b = (int)(((c >> 16) & 0xff) * f);
    if (r > 255) r = 255; if (gg > 255) gg = 255; if (b > 255) b = 255;
    if (r < 0) r = 0; if (gg < 0) gg = 0; if (b < 0) b = 0;
    return (c & 0xff000000) | (b << 16) | (gg << 8) | r;
}

unsigned int col_lerp(unsigned int a, unsigned int b, float t)
{
    int i; unsigned int out = 0;
    t = clampf(t, 0, 1);
    for (i = 0; i < 32; i += 8) {
        int ca = (a >> i) & 0xff, cb = (b >> i) & 0xff;
        int c = (int)(ca + (cb - ca) * t);
        out |= (unsigned int)(c & 0xff) << i;
    }
    return out;
}

static void build_cube(void)
{
    static const float c[8][3] = {
        {-.5f,0,-.5f},{.5f,0,-.5f},{.5f,0,.5f},{-.5f,0,.5f},
        {-.5f,1,-.5f},{.5f,1,-.5f},{.5f,1,.5f},{-.5f,1,.5f}};
    static const int f[6][4] = {{4,5,6,7},{0,1,2,3},{0,1,5,4},{3,2,6,7},{0,3,7,4},{1,2,6,5}};
    static const float sh[6] = {1.0f, 0.45f, 0.72f, 0.86f, 0.62f, 0.78f};
    static const int tri[6] = {0,1,2,0,2,3};
    int i, j, k = 0;
    for (i = 0; i < 6; i++)
        for (j = 0; j < 6; j++) {
            const float *p = c[f[i][tri[j]]];
            cubeP[k][0] = p[0]; cubeP[k][1] = p[1]; cubeP[k][2] = p[2];
            cubeS[k] = sh[i]; k++;
        }
}

static void build_font(void)
{
    int ch, row, col;
    memset(fontTex, 0, sizeof(fontTex));
    for (ch = 0; ch < 256; ch++) {
        int tx = (ch & 15) * 8, ty = (ch >> 4) * 8;
        for (row = 0; row < 8; row++) {
            unsigned char bits = msx[ch * 8 + row];
            for (col = 0; col < 8; col++)
                if (bits & (0x80 >> col)) fontTex[(ty + row) * 128 + tx + col] = 0xffffffff;
        }
    }
}

void gfx_init(void)
{
    build_cube();
    build_font();
    sceKernelDcacheWritebackAll();

    fbp0 = guGetStaticVramBuffer(BUF_W, SCR_H, GU_PSM_8888);
    fbp1 = guGetStaticVramBuffer(BUF_W, SCR_H, GU_PSM_8888);
    zbp  = guGetStaticVramBuffer(BUF_W, SCR_H, GU_PSM_4444);

    sceGuInit();
    sceGuStart(GU_DIRECT, dlist);
    sceGuDrawBuffer(GU_PSM_8888, fbp0, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, fbp1, BUF_W);
    sceGuDepthBuffer(zbp, BUF_W);
    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuShadeModel(GU_SMOOTH);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void gfx_begin(unsigned int clear)
{
    sceGuStart(GU_DIRECT, dlist);
    sceGuClearColor(clear);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
}

void gfx_end(void)
{
    static unsigned int lastV = 0;
    unsigned int v;
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    /* lock to 30 fps: at least 2 vblanks per frame */
    v = sceDisplayGetVcount();
    while (v - lastV < 2) { sceDisplayWaitVblankStart(); v = sceDisplayGetVcount(); }
    lastV = v;
    sceGuSwapBuffers();
}

static void mat_mul(ScePspFMatrix4 *o, const ScePspFMatrix4 *a, const ScePspFMatrix4 *b)
{
    /* o = a * b (column-major, PSP style: v' = v * M) */
    const float *A = &a->x.x, *B = &b->x.x; float R[16]; int i, j, k;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++) {
            float s = 0;
            for (k = 0; k < 4; k++) s += A[i * 4 + k] * B[k * 4 + j];
            R[i * 4 + j] = s;
        }
    memcpy(&o->x.x, R, sizeof(R));
}

void gfx_set3d(V3 eye, V3 at, float fov, unsigned int fogCol, float fogNear, float fogFar)
{
    ScePspFVector3 e = {eye.x, eye.y, eye.z}, c = {at.x, at.y, at.z}, up = {0, 1, 0};
    ScePspFMatrix4 proj, view;
    float l;
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(fov, 480.0f / 272.0f, 0.8f, 240.0f);
    sceGumStoreMatrix(&proj);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&e, &c, &up);
    sceGumStoreMatrix(&view);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    mat_mul(&viewProj, &view, &proj);

    camPos = eye;
    camFwd.x = at.x - eye.x; camFwd.y = at.y - eye.y; camFwd.z = at.z - eye.z;
    l = sqrtf(camFwd.x * camFwd.x + camFwd.y * camFwd.y + camFwd.z * camFwd.z); if (l < 1e-4f) l = 1;
    camFwd.x /= l; camFwd.y /= l; camFwd.z /= l;
    camRight.x = -camFwd.z; camRight.y = 0; camRight.z = camFwd.x;
    l = sqrtf(camRight.x * camRight.x + camRight.z * camRight.z); if (l < 1e-4f) l = 1;
    camRight.x /= l; camRight.z /= l;
    camUp.x = camRight.y * camFwd.z - camRight.z * camFwd.y;
    camUp.y = camRight.z * camFwd.x - camRight.x * camFwd.z;
    camUp.z = camRight.x * camFwd.y - camRight.y * camFwd.x;
    if (camUp.y < 0) { camUp.x = -camUp.x; camUp.y = -camUp.y; camUp.z = -camUp.z; }

    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_FALSE);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuFog(fogNear, fogFar, fogCol);
    sceGuEnable(GU_FOG);
}

int gfx_project(V3 p, float *sx, float *sy)
{
    const float *M = &viewProj.x.x;
    float x = p.x * M[0] + p.y * M[4] + p.z * M[8] + M[12];
    float y = p.x * M[1] + p.y * M[5] + p.z * M[9] + M[13];
    float w = p.x * M[3] + p.y * M[7] + p.z * M[11] + M[15];
    if (w < 0.1f) return 0;
    *sx = (x / w * 0.5f + 0.5f) * SCR_W;
    *sy = (1.0f - (y / w * 0.5f + 0.5f)) * SCR_H;
    return 1;
}

V3 gfx_cam_right(void) { return camRight; }
V3 gfx_cam_up(void) { return camUp; }
V3 gfx_cam_fwd(void) { return camFwd; }
V3 gfx_cam_pos(void) { return camPos; }

void gfx_push(void) { sceGumPushMatrix(); }
void gfx_pop(void) { sceGumPopMatrix(); }
void gfx_translate(float x, float y, float z) { ScePspFVector3 v = {x, y, z}; sceGumTranslate(&v); }
void gfx_rotx(float a) { sceGumRotateX(a); }
void gfx_roty(float a) { sceGumRotateY(a); }
void gfx_rotz(float a) { sceGumRotateZ(a); }

static void draw_unit_cube(float yoff, unsigned int color)
{
    int i;
    Vtx *v = (Vtx *)sceGuGetMemory(36 * sizeof(Vtx));
    unsigned int sc[6];
    for (i = 0; i < 6; i++) sc[i] = col_scale(color, cubeS[i * 6]);
    for (i = 0; i < 36; i++) {
        v[i].color = sc[i / 6];
        v[i].x = cubeP[i][0]; v[i].y = cubeP[i][1] + yoff; v[i].z = cubeP[i][2];
    }
    sceGumDrawArray(GU_TRIANGLES, VTX_FMT, 36, 0, v);
}

void gfx_cube(float sx, float sy, float sz, unsigned int color)
{
    ScePspFVector3 s = {sx, sy, sz};
    sceGumPushMatrix();
    sceGumScale(&s);
    draw_unit_cube(0, color);
    sceGumPopMatrix();
}

void gfx_cube_c(float sx, float sy, float sz, unsigned int color)
{
    ScePspFVector3 s = {sx, sy, sz};
    sceGumPushMatrix();
    sceGumScale(&s);
    draw_unit_cube(-0.5f, color);
    sceGumPopMatrix();
}

void gfx_box(float x, float y, float z, float sx, float sy, float sz, float yaw, unsigned int color)
{
    sceGumLoadIdentity();
    gfx_translate(x, y, z);
    if (yaw != 0) sceGumRotateY(yaw);
    gfx_cube(sx, sy, sz, color);
}

void gfx_cone(int sides, float r, float h, unsigned int color)
{
    int i;
    Vtx *v;
    if (sides > 12) sides = 12;
    v = (Vtx *)sceGuGetMemory(sides * 6 * sizeof(Vtx));
    for (i = 0; i < sides; i++) {
        float a0 = i * 2 * PI / sides, a1 = (i + 1) * 2 * PI / sides;
        float sh = 0.62f + 0.38f * (0.5f + 0.5f * cosf((a0 + a1) * 0.5f - 0.8f));
        unsigned int c = col_scale(color, sh), cb = col_scale(color, 0.4f);
        Vtx *t = v + i * 6;
        t[0].color = c; t[0].x = cosf(a0) * r; t[0].y = 0; t[0].z = sinf(a0) * r;
        t[1].color = c; t[1].x = cosf(a1) * r; t[1].y = 0; t[1].z = sinf(a1) * r;
        t[2].color = col_scale(c, 1.15f); t[2].x = 0; t[2].y = h; t[2].z = 0;
        t[3].color = cb; t[3].x = cosf(a0) * r; t[3].y = 0; t[3].z = sinf(a0) * r;
        t[4].color = cb; t[4].x = cosf(a1) * r; t[4].y = 0; t[4].z = sinf(a1) * r;
        t[5].color = cb; t[5].x = 0; t[5].y = 0; t[5].z = 0;
    }
    sceGumDrawArray(GU_TRIANGLES, VTX_FMT, sides * 6, 0, v);
}

void gfx_draw_static(const Vtx *v, int count)
{
    sceGumLoadIdentity();
    sceGumDrawArray(GU_TRIANGLES, VTX_FMT, count, 0, v);
}

void gfx_billboard(float x, float y, float z, float s, unsigned int color)
{
    Vtx *v = (Vtx *)sceGuGetMemory(6 * sizeof(Vtx));
    float rx = camRight.x * s, ry = camRight.y * s, rz = camRight.z * s;
    float ux = camUp.x * s, uy = camUp.y * s, uz = camUp.z * s;
    sceGumLoadIdentity();
    v[0].color = color; v[0].x = x - rx - ux; v[0].y = y - ry - uy; v[0].z = z - rz - uz;
    v[1].color = color; v[1].x = x + rx - ux; v[1].y = y + ry - uy; v[1].z = z + rz - uz;
    v[2].color = color; v[2].x = x + rx + ux; v[2].y = y + ry + uy; v[2].z = z + rz + uz;
    v[3] = v[0]; v[4] = v[2];
    v[5].color = color; v[5].x = x - rx + ux; v[5].y = y - ry + uy; v[5].z = z - rz + uz;
    sceGumDrawArray(GU_TRIANGLES, VTX_FMT, 6, 0, v);
}

void gfx_line3(V3 a, V3 b, unsigned int ca, unsigned int cb)
{
    Vtx *v = (Vtx *)sceGuGetMemory(2 * sizeof(Vtx));
    sceGumLoadIdentity();
    v[0].color = ca; v[0].x = a.x; v[0].y = a.y; v[0].z = a.z;
    v[1].color = cb; v[1].x = b.x; v[1].y = b.y; v[1].z = b.z;
    sceGumDrawArray(GU_LINES, VTX_FMT, 2, 0, v);
}

void gfx_alpha_mode(int on)
{
    sceGuDepthMask(on ? GU_TRUE : GU_FALSE);
}

/* ---------------- 2D ---------------- */
void gfx_begin2d(void)
{
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_TRUE);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_TEXTURE_2D);
}

void gfx_rect(float x, float y, float w, float h, unsigned int color)
{
    Vtx *v = (Vtx *)sceGuGetMemory(2 * sizeof(Vtx));
    v[0].color = color; v[0].x = x; v[0].y = y; v[0].z = 0;
    v[1].color = color; v[1].x = x + w; v[1].y = y + h; v[1].z = 0;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_SPRITES, VTX_FMT2D, 2, 0, v);
}

void gfx_grad(float x, float y, float w, float h, unsigned int top, unsigned int bot)
{
    Vtx *v = (Vtx *)sceGuGetMemory(6 * sizeof(Vtx));
    sceGuDisable(GU_TEXTURE_2D);
    v[0].color = top; v[0].x = x; v[0].y = y; v[0].z = 0;
    v[1].color = top; v[1].x = x + w; v[1].y = y; v[1].z = 0;
    v[2].color = bot; v[2].x = x + w; v[2].y = y + h; v[2].z = 0;
    v[3] = v[0]; v[4] = v[2];
    v[5].color = bot; v[5].x = x; v[5].y = y + h; v[5].z = 0;
    sceGuDrawArray(GU_TRIANGLES, VTX_FMT2D, 6, 0, v);
}

static void font_bind(void)
{
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 128, 128, 128, fontTex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexFlush();
}

static void text_raw(float x, float y, const char *s, int n, unsigned int color, float sc)
{
    int i, len = 0;
    TVtx *v;
    float cx = x;
    for (i = 0; s[i] && i < n; i++) if (s[i] != '\n') len++;
    if (!len) return;
    v = (TVtx *)sceGuGetMemory(len * 2 * sizeof(TVtx));
    len = 0;
    for (i = 0; s[i] && i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        float u, vv;
        if (c == '\n') { cx = x; y += 10 * sc; continue; }
        u = (c & 15) * 8; vv = (c >> 4) * 8;
        v[len * 2].u = u; v[len * 2].v = vv; v[len * 2].color = color;
        v[len * 2].x = cx; v[len * 2].y = y; v[len * 2].z = 0;
        v[len * 2 + 1].u = u + 8; v[len * 2 + 1].v = vv + 8; v[len * 2 + 1].color = color;
        v[len * 2 + 1].x = cx + 8 * sc; v[len * 2 + 1].y = y + 8 * sc; v[len * 2 + 1].z = 0;
        cx += 7 * sc; len++;
    }
    sceGuDrawArray(GU_SPRITES, TVTX_FMT2D, len * 2, 0, v);
}

void gfx_text(float x, float y, const char *s, unsigned int color, float scale)
{
    font_bind();
    text_raw(x + scale, y + scale, s, 9999, RGBA(0, 0, 0, (color >> 24) * 3 / 4), scale);
    text_raw(x, y, s, 9999, color, scale);
    sceGuDisable(GU_TEXTURE_2D);
}

float gfx_text_w(const char *s, float scale)
{
    int n = 0, best = 0;
    for (; *s; s++) { if (*s == '\n') { if (n > best) best = n; n = 0; } else n++; }
    if (n > best) best = n;
    return best * 7 * scale;
}

void gfx_textc(float cx, float y, const char *s, unsigned int color, float scale)
{
    gfx_text(cx - gfx_text_w(s, scale) * 0.5f, y, s, color, scale);
}

/* word-wrapped text, returns 1 if all characters were shown */
int gfx_text_wrap(float x, float y, float w, const char *s, int maxChars, unsigned int color)
{
    char buf[512];
    int cols = (int)(w / 7), i = 0, o = 0, col = 0, lastSpace = -1, shown = 0;
    while (s[i] && o < 500) {
        char c = s[i];
        if (shown >= maxChars) break;
        buf[o] = c;
        if (c == '\n') { col = 0; lastSpace = -1; }
        else {
            if (c == ' ') lastSpace = o;
            col++;
            if (col > cols && lastSpace >= 0) { buf[lastSpace] = '\n'; col = o - lastSpace; lastSpace = -1; }
        }
        o++; i++; shown++;
    }
    buf[o] = 0;
    gfx_text(x, y, buf, color, 1.0f);
    return s[i] == 0;
}

void gfx_frame(float x, float y, float w, float h)
{
    gfx_rect(x - 2, y - 2, w + 4, h + 4, RGBA(230, 200, 120, 220));
    gfx_rect(x, y, w, h, RGBA(14, 20, 38, 225));
    gfx_rect(x, y, w, 1, RGBA(90, 110, 160, 200));
}

void gfx_map_tex_set(const unsigned int *pix) { mapTex = pix; }

void gfx_map_draw(float x, float y, float w, float h, float u0, float v0, float u1, float v1, unsigned int col)
{
    TVtx *v;
    if (!mapTex) return;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 128, 128, 128, mapTex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexFlush();
    v = (TVtx *)sceGuGetMemory(2 * sizeof(TVtx));
    v[0].u = u0; v[0].v = v0; v[0].color = col; v[0].x = x; v[0].y = y; v[0].z = 0;
    v[1].u = u1; v[1].v = v1; v[1].color = col; v[1].x = x + w; v[1].y = y + h; v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, TVTX_FMT2D, 2, 0, v);
    sceGuDisable(GU_TEXTURE_2D);
}
