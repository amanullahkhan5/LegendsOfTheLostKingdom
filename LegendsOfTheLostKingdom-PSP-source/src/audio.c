/* Procedural chiptune-style synth: original music themes + sound effects. */
#include "game.h"
#include <pspaudiolib.h>

#define RATE 44100.0f

typedef struct { short l, r; } Sample;

typedef struct {
    float phase, freq, vol, env, decay, sweep, duty;
    int wave;   /* 0 square, 1 triangle, 2 saw, 3 noise, 4 sine-ish */
    int len;    /* samples remaining (-1 = until env dies) */
} Voice;

/* Music: each theme = 4 bars of 16 steps (64 steps). 0 = rest, 1 = hold. MIDI notes otherwise. */
typedef struct {
    int bpm;
    const signed char *lead, *bass, *arp;
    int leadWave, bassWave, arpWave;
    float leadVol, bassVol, arpVol;
} Theme;

#define R 0
#define H 1
/* Title: noble, D minor -> F major */
static const signed char t_lead[64] = {
    62,H,H,H, 69,H,H,H, 67,H,65,H, 64,H,H,H,
    65,H,H,H, 67,H,69,H, 72,H,H,H, 69,H,H,H,
    70,H,H,H, 69,H,67,H, 65,H,H,H, 64,H,62,H,
    64,H,H,H, 61,H,H,H, 62,H,H,H, H,H,R,R };
static const signed char t_bass[64] = {
    38,H,H,H, 38,H,H,H, 46,H,H,H, 46,H,H,H,
    41,H,H,H, 41,H,H,H, 48,H,H,H, 48,H,H,H,
    43,H,H,H, 43,H,H,H, 45,H,H,H, 45,H,H,H,
    45,H,H,H, 45,H,H,H, 38,H,H,H, 38,H,H,H };
static const signed char t_arp[64] = {
    74,77,81,77, 74,77,81,77, 70,74,77,74, 70,74,77,74,
    72,77,81,77, 72,77,81,77, 72,76,79,76, 72,76,79,76,
    70,74,79,74, 70,74,79,74, 69,73,76,73, 69,73,76,73,
    69,73,76,79, 69,73,76,79, 74,77,81,77, 74,R,R,R };

/* Field (day): open, lilting, G mixolydian */
static const signed char f_lead[64] = {
    67,H,71,H, 74,H,H,72, 71,H,69,H, 67,H,H,H,
    65,H,69,H, 72,H,H,71, 69,H,67,H, 65,H,H,H,
    67,H,71,H, 74,H,76,H, 77,H,76,H, 74,H,72,H,
    71,H,69,H, 72,H,71,H, 67,H,H,H, H,H,R,R };
static const signed char f_bass[64] = {
    43,R,50,R, 43,R,50,R, 43,R,50,R, 43,R,50,R,
    41,R,48,R, 41,R,48,R, 41,R,48,R, 41,R,48,R,
    43,R,50,R, 43,R,50,R, 36,R,43,R, 36,R,43,R,
    38,R,45,R, 38,R,45,R, 43,R,50,R, 43,R,R,R };
static const signed char f_arp[64] = {
    79,R,83,R, 86,R,83,R, 79,R,83,R, 86,R,83,R,
    77,R,81,R, 84,R,81,R, 77,R,81,R, 84,R,81,R,
    79,R,83,R, 86,R,83,R, 76,R,79,R, 84,R,79,R,
    74,R,78,R, 81,R,78,R, 79,R,83,R, 86,R,R,R };

/* Night: sparse E minor */
static const signed char n_lead[64] = {
    64,H,H,H, H,H,R,R, 67,H,H,H, 66,H,H,H,
    64,H,H,H, H,H,R,R, 59,H,H,H, H,H,R,R,
    60,H,H,H, 64,H,H,H, 67,H,H,H, 71,H,H,H,
    69,H,H,H, 67,H,66,H, 64,H,H,H, H,H,R,R };
static const signed char n_bass[64] = {
    40,H,H,H, H,H,H,H, 40,H,H,H, H,H,H,H,
    36,H,H,H, H,H,H,H, 35,H,H,H, H,H,H,H,
    36,H,H,H, H,H,H,H, 43,H,H,H, H,H,H,H,
    38,H,H,H, H,H,H,H, 40,H,H,H, H,H,H,H };
static const signed char n_arp[64] = {
    R,R,R,R, 76,R,R,R, R,R,R,R, 79,R,R,R,
    R,R,R,R, 76,R,R,R, R,R,R,R, 71,R,R,R,
    R,R,R,R, 72,R,R,R, R,R,R,R, 79,R,R,R,
    R,R,R,R, 74,R,R,R, R,R,R,R, 76,R,R,R };

/* Village: warm, F major, bouncy */
static const signed char v_lead[64] = {
    72,H,69,H, 70,72,74,H, 72,H,69,H, 65,H,H,H,
    67,H,69,H, 70,H,72,H, 69,H,67,H, 65,H,H,H,
    72,H,69,H, 70,72,74,H, 77,H,76,H, 74,H,72,H,
    70,H,69,H, 67,H,69,H, 65,H,H,H, R,R,R,R };
static const signed char v_bass[64] = {
    41,R,48,R, 46,R,53,R, 41,R,48,R, 41,R,45,R,
    48,R,52,R, 46,R,50,R, 48,R,52,R, 41,R,45,R,
    41,R,48,R, 46,R,53,R, 38,R,45,R, 46,R,50,R,
    48,R,52,R, 48,R,52,R, 41,R,48,R, 41,R,R,R };
static const signed char v_arp[64] = {
    R,77,R,77, R,77,R,77, R,77,R,77, R,77,R,77,
    R,76,R,76, R,77,R,77, R,76,R,76, R,77,R,77,
    R,77,R,77, R,77,R,77, R,74,R,74, R,77,R,77,
    R,76,R,76, R,76,R,76, R,77,R,77, R,R,R,R };

/* Temple: mysterious, low, whole-tone flavour */
static const signed char m_lead[64] = {
    57,H,H,H, 59,H,H,H, 61,H,H,H, 63,H,H,H,
    61,H,H,H, 59,H,H,H, 57,H,H,H, H,H,H,H,
    55,H,H,H, 57,H,H,H, 59,H,61,H, 59,H,H,H,
    57,H,H,H, 56,H,H,H, 57,H,H,H, H,H,R,R };
static const signed char m_bass[64] = {
    33,H,H,H, H,H,H,H, 33,H,H,H, H,H,H,H,
    31,H,H,H, H,H,H,H, 33,H,H,H, H,H,H,H,
    29,H,H,H, H,H,H,H, 31,H,H,H, H,H,H,H,
    32,H,H,H, H,H,H,H, 33,H,H,H, H,H,H,H };
static const signed char m_arp[64] = {
    69,R,R,75, R,R,73,R, R,71,R,R, 69,R,R,R,
    69,R,R,75, R,R,73,R, R,71,R,R, 67,R,R,R,
    65,R,R,71, R,R,69,R, R,67,R,R, 65,R,R,R,
    68,R,R,71, R,R,74,R, R,71,R,R, 69,R,R,R };

/* Boss: driving A minor */
static const signed char b_lead[64] = {
    69,H,72,H, 76,H,75,H, 76,H,72,H, 69,H,71,H,
    72,H,71,H, 69,H,68,H, 69,H,H,H, 64,H,H,H,
    65,H,69,H, 72,H,71,H, 72,H,74,H, 76,H,H,H,
    77,H,76,H, 74,H,72,H, 71,H,H,H, 68,H,H,H };
static const signed char b_bass[64] = {
    45,45,57,45, 45,45,57,45, 45,45,57,45, 45,45,57,45,
    41,41,53,41, 41,41,53,41, 40,40,52,40, 40,40,52,40,
    41,41,53,41, 41,41,53,41, 43,43,55,43, 43,43,55,43,
    38,38,50,38, 38,38,50,38, 40,40,52,40, 44,44,56,44 };
static const signed char b_arp[64] = {
    81,R,76,R, 81,R,76,R, 81,R,76,R, 81,R,76,R,
    77,R,72,R, 77,R,72,R, 76,R,71,R, 76,R,71,R,
    77,R,72,R, 77,R,72,R, 79,R,74,R, 79,R,74,R,
    74,R,69,R, 74,R,69,R, 76,R,71,R, 80,R,76,R };

/* Final: dark, relentless C minor */
static const signed char x_lead[64] = {
    60,H,63,H, 67,H,H,H, 68,H,67,H, 63,H,H,H,
    62,H,65,H, 68,H,H,H, 67,H,65,H, 62,H,H,H,
    60,H,63,H, 67,H,72,H, 71,H,68,H, 67,H,H,H,
    65,H,63,H, 62,H,59,H, 60,H,H,H, H,H,R,R };
static const signed char x_bass[64] = {
    36,36,48,36, 36,36,48,36, 44,44,56,44, 44,44,56,44,
    43,43,55,43, 43,43,55,43, 41,41,53,41, 43,43,55,43,
    36,36,48,36, 36,36,48,36, 44,44,56,44, 39,39,51,39,
    41,41,53,41, 43,43,55,43, 36,36,48,36, 36,36,48,36 };
static const signed char x_arp[64] = {
    84,79,75,79, 84,79,75,79, 80,75,72,75, 80,75,72,75,
    79,74,71,74, 79,74,71,74, 77,72,68,72, 79,74,71,74,
    84,79,75,79, 84,79,75,79, 80,75,72,75, 87,82,79,82,
    77,72,68,72, 79,74,71,74, 84,79,75,79, 84,R,R,R };

static const Theme themes[MUS_COUNT] = {
    {100, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    { 84, t_lead, t_bass, t_arp, 1, 1, 0, 0.30f, 0.34f, 0.07f },  /* title */
    {112, f_lead, f_bass, f_arp, 0, 1, 1, 0.16f, 0.34f, 0.12f },  /* field */
    { 72, n_lead, n_bass, n_arp, 1, 1, 4, 0.26f, 0.30f, 0.14f },  /* night */
    {120, v_lead, v_bass, v_arp, 0, 1, 1, 0.14f, 0.32f, 0.12f },  /* village */
    { 70, m_lead, m_bass, m_arp, 1, 1, 4, 0.24f, 0.36f, 0.12f },  /* temple */
    { 64, m_lead, m_bass, n_arp, 4, 1, 4, 0.20f, 0.36f, 0.10f },  /* cave */
    {150, b_lead, b_bass, b_arp, 0, 2, 0, 0.13f, 0.20f, 0.06f },  /* boss */
    {140, x_lead, x_bass, x_arp, 2, 2, 0, 0.11f, 0.20f, 0.05f },  /* final */
    { 76, t_lead, t_bass, f_arp, 1, 1, 1, 0.30f, 0.34f, 0.10f },  /* ending */
};

static volatile int curTheme = MUS_NONE, reqTheme = MUS_NONE;
static int step = 0, stepSamples = 0;
static Voice mv[3];
#define NSFX 4
static Voice sv[NSFX];
static int sfxNext = 0;
static volatile float musVol = 0.7f, sfxVol = 0.8f;
static unsigned int noiseState = 0x12345;
static float fade = 1.0f;

static float midi_freq(int n) { return 440.0f * powf(2.0f, (n - 69) / 12.0f); }

static float wave(Voice *v)
{
    float p = v->phase, s;
    switch (v->wave) {
    case 0: s = p < v->duty ? 1.0f : -1.0f; break;
    case 1: s = p < 0.5f ? (p * 4 - 1) : (3 - p * 4); break;
    case 2: s = p * 2 - 1; break;
    case 3: noiseState = noiseState * 1103515245u + 12345u; s = ((noiseState >> 16) & 0x7fff) / 16384.0f - 1.0f; break;
    default: s = p < 0.5f ? (16 * p * (0.5f - p)) : (-16 * (p - 0.5f) * (1.0f - p)); break;
    }
    v->phase += v->freq / RATE;
    if (v->phase >= 1.0f) v->phase -= (int)v->phase;
    return s;
}

static void trigger(Voice *v, int note, int w, float vol, float decay)
{
    v->freq = midi_freq(note); v->wave = w; v->vol = vol; v->env = 1.0f;
    v->decay = decay; v->duty = 0.5f; v->sweep = 1.0f; v->len = -1;
}

static void seq_step(void)
{
    const Theme *t = &themes[curTheme];
    int n;
    if (!t->lead) return;
    n = t->lead[step];
    if (n > 1) trigger(&mv[0], n, t->leadWave, t->leadVol, 0.99993f);
    else if (n == 0) mv[0].decay = 0.9990f;
    n = t->bass[step];
    if (n > 1) trigger(&mv[1], n, t->bassWave, t->bassVol, 0.99990f);
    else if (n == 0) mv[1].decay = 0.9985f;
    n = t->arp[step];
    if (n > 1) trigger(&mv[2], n, t->arpWave, t->arpVol, 0.99955f);
    mv[0].duty = 0.25f;
    step = (step + 1) & 63;
}

static void audio_cb(void *buf, unsigned int reqn, void *pdata)
{
    Sample *out = (Sample *)buf;
    unsigned int i; int k;
    (void)pdata;
    for (i = 0; i < reqn; i++) {
        float m = 0, s = 0;
        if (reqTheme != curTheme) {
            fade -= 1.0f / 8000.0f;
            if (fade <= 0) { curTheme = reqTheme; step = 0; stepSamples = 0; fade = 1.0f;
                for (k = 0; k < 3; k++) mv[k].env = 0; }
        }
        if (curTheme != MUS_NONE && themes[curTheme].lead) {
            if (--stepSamples <= 0) {
                seq_step();
                stepSamples = (int)(RATE * 60.0f / themes[curTheme].bpm / 4.0f);
            }
            for (k = 0; k < 3; k++) {
                Voice *v = &mv[k];
                if (v->env > 0.001f) { m += wave(v) * v->vol * v->env; v->env *= v->decay; }
            }
        }
        for (k = 0; k < NSFX; k++) {
            Voice *v = &sv[k];
            if (v->env > 0.001f && v->len != 0) {
                s += wave(v) * v->vol * v->env;
                v->env *= v->decay; v->freq *= v->sweep;
                if (v->len > 0) v->len--;
            }
        }
        {
            float mix = m * musVol * fade + s * sfxVol;
            int o;
            if (mix > 1) mix = 1; if (mix < -1) mix = -1;
            o = (int)(mix * 30000);
            out[i].l = (short)o; out[i].r = (short)o;
        }
    }
}

void audio_init(void)
{
    memset(mv, 0, sizeof(mv)); memset(sv, 0, sizeof(sv));
    pspAudioInit();
    pspAudioSetChannelCallback(0, audio_cb, 0);
}

void audio_music(int theme) { reqTheme = theme; }

void audio_volume(int music, int sfx) { musVol = music / 10.0f; sfxVol = sfx / 10.0f; }

static void sfx_voice(float f, int w, float vol, float decay, float sweep, int len, float duty)
{
    Voice *v = &sv[sfxNext]; sfxNext = (sfxNext + 1) % NSFX;
    v->env = 0;
    v->phase = 0; v->freq = f; v->wave = w; v->vol = vol; v->decay = decay;
    v->sweep = sweep; v->len = len; v->duty = duty; v->env = 1.0f;
}

void audio_sfx(int id)
{
    switch (id) {
    case SFX_SWING:   sfx_voice(2200, 3, 0.18f, 0.9993f, 0.9997f, 5000, 0.5f); break;
    case SFX_HIT:     sfx_voice(180, 0, 0.30f, 0.9990f, 0.9995f, 6000, 0.5f); sfx_voice(900, 3, 0.2f, 0.999f, 1, 3000, 0.5f); break;
    case SFX_HURT:    sfx_voice(400, 0, 0.30f, 0.9994f, 0.99985f, 9000, 0.3f); break;
    case SFX_JUMP:    sfx_voice(300, 1, 0.25f, 0.9995f, 1.00006f, 5000, 0.5f); break;
    case SFX_CHEST:   sfx_voice(523, 0, 0.2f, 0.99995f, 1.0f, 9000, 0.25f); sfx_voice(659, 0, 0.18f, 0.99996f, 1, 14000, 0.25f); sfx_voice(784, 0, 0.18f, 0.99997f, 1, 22000, 0.25f); break;
    case SFX_ARROW:   sfx_voice(1400, 3, 0.15f, 0.9994f, 0.9996f, 4000, 0.5f); break;
    case SFX_MAGIC:   sfx_voice(600, 4, 0.3f, 0.99985f, 1.00005f, 16000, 0.5f); sfx_voice(1200, 1, 0.12f, 0.9998f, 1.00004f, 16000, 0.5f); break;
    case SFX_MENU:    sfx_voice(880, 0, 0.12f, 0.9992f, 1, 2000, 0.5f); break;
    case SFX_SELECT:  sfx_voice(660, 0, 0.15f, 0.9995f, 1.0001f, 5000, 0.5f); break;
    case SFX_PICKUP:  sfx_voice(988, 0, 0.15f, 0.9996f, 1.00008f, 6000, 0.25f); break;
    case SFX_DOOR:    sfx_voice(90, 2, 0.30f, 0.99993f, 0.99999f, 30000, 0.5f); break;
    case SFX_FIRE:    sfx_voice(300, 3, 0.22f, 0.99985f, 0.9999f, 12000, 0.5f); break;
    case SFX_BLOCK:   sfx_voice(1500, 0, 0.18f, 0.9988f, 0.9998f, 3000, 0.125f); break;
    case SFX_BOSSHIT: sfx_voice(110, 2, 0.35f, 0.9993f, 0.9998f, 9000, 0.5f); sfx_voice(1800, 3, 0.15f, 0.999f, 1, 3000, 0.5f); break;
    case SFX_THUNDER: sfx_voice(60, 3, 0.45f, 0.99993f, 0.99999f, 50000, 0.5f); break;
    case SFX_SPLASH:  sfx_voice(800, 3, 0.2f, 0.9996f, 0.9998f, 8000, 0.5f); break;
    }
}
