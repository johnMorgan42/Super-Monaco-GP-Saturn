/* The arcade's music chip (YM2151, 4 MHz) played on the Saturn's sound chip. Each of its operators becomes one Saturn channel that
   plays a sine; operators that modulate others are wired through the chip's own sound stack. Included by snddrv.c.
   Pitch: the chip runs at 62500 samples a second with 2^20 steps to a cycle, ours at 44100 with 1024 samples to a cycle. Envelope rate r (0-63)
   there equals rate r / 2 here within a tenth. Loudness steps are 0.75 dB there and 0.375 here. Only 32 channels exist, shared with the samples:
   finished notes give theirs back, and when none is left the quietest modulator goes. */
#include "tabfm.h"
#define SINE 0x15000                            /* three cycles; the middle one is played, modulation reaches 1024 samples either way */
#define FM_VOL 48                               /* the music chip against the samples on the arcade board */
#define NONE 255
typedef struct { u8 slot[4], keyed, playing, start, dirty; u16 life; } fmch;
static u8 yr[256], own[32], fresh[32]; static u16 sh[32][12]; static fmch fc[8]; static u8 want_ex; static u16 fm_short;
static const u8 opr[4] = {0, 16, 8, 24};        /* operators 1 to 4 in the chip's registers */
static const u8 src[8][4] = {{0,1,2,4},{0,0,3,4},{0,0,2,5},{0,1,0,6},{0,1,0,4},{0,1,1,1},{0,1,0,0},{0,0,0,0}}, carrier[8] = {8,8,8,8,10,14,14,15};
static const u16 fade[4] = {12084, 9667, 8056, 6905};
static void setr(int k, int r, u16 v) { u16 *p = &sh[k][r >> 1]; if (*p != v) { *p = v; SLOT(k, r) = v; } }
static void slot_off(int k) { if (sh[k][0] & 0x800) { setr(k, 0, sh[k][0] & ~0x800); want_ex = 1; } }
void ym_write(u8 r, u8 v)
{
    if (r == 8) {
        fmch *c = &fc[v & 7]; u8 was = c->keyed; c->keyed = v >> 3 & 15;
        if (!was) c->start = c->keyed != 0;
        if (!c->keyed) c->start = 0;
        if (!c->keyed) c->dirty |= 2;
        return;
    }
    if (yr[r] == v) return;
    yr[r] = v; if (r >= 0x20) fc[r & 7].dirty |= 1;
}
static u32 frames(int r, int kc) { if (!r) return 0xFFFF; r += kc; if (r > 63) r = 63; return fade[r & 3] >> (r >> 2); }
static int kscale(int c, int o) { return yr[0x28 + c] >> 2 & 31; }
static void ch_free(int c) { for (int i = 0; i < 4; i++) if (fc[c].slot[i] != NONE) { slot_off(fc[c].slot[i]); own[fc[c].slot[i]] = 0; fc[c].slot[i] = NONE; } fc[c].playing = 0; }
static int slot_get(int who)
{
    int best = -1, k; u32 lo = 0xFFFFFF;
    for (k = 0; k < 32; k++) if (!own[k]) goto got;
    for (int c = 0; c < 8; c++) if (fc[c].playing && !fc[c].keyed && fc[c].life < lo) { lo = fc[c].life; best = c; }
    if (best >= 0) { ch_free(best); for (k = 0; k < 32; k++) if (!own[k]) goto got; }
    fm_short++; lo = 0; best = -1;
    for (int c = 0; c < 8; c++) { int car = carrier[yr[0x20 + c] & 7]; for (int i = 0; i < 4; i++) if (!(car >> i & 1) && fc[c].slot[i] != NONE) {
        u32 t = (yr[0x60 + c + opr[i]] & 127) + 1; if (!i) t = t > 12 ? t - 12 : 1; if (t > lo) { lo = t; best = c << 2 | i; } } }
    if (best < 0) return NONE;
    { fmch *c = &fc[best >> 2]; const u8 *w = src[yr[0x20 + (best >> 2)] & 7]; int i = best & 3; k = c->slot[i]; slot_off(k); c->slot[i] = NONE; c->dirty |= 1;
      while (--i >= 0) if (c->slot[i] != NONE) { int use = carrier[yr[0x20 + (best >> 2)] & 7] >> i & 1; for (int j = i + 1; j < 4; j++) if (c->slot[j] != NONE && w[j] >> i & 1) use = 1;
          if (!use) { slot_off(c->slot[i]); own[c->slot[i]] = 0; c->slot[i] = NONE; } } }      /* whatever fed only that one is not heard any more either */
got: own[k] = who; fresh[k] = 1; return k;
}
/* before the stop: give every note that starts now its channels */
static void fm_stop(void)
{
    for (int n = 0; n < 8; n++) {
        fmch *c = &fc[n]; int car = carrier[yr[0x20 + n] & 7], kc = kscale(n, 0);
        if (c->playing && (c->dirty & 2 || c->start)) for (int i = 0; i < 4; i++) if (c->slot[i] != NONE) slot_off(c->slot[i]);
        if (c->playing && c->dirty & 2) { u32 m = 0; for (int i = 0; i < 4; i++) if (car >> i & 1) { u32 f = frames((yr[0xE0 + n + opr[i]] & 15) * 4 + 2, kc >> (3 - (yr[0x80 + n + opr[i]] >> 6))); if (f > m) m = f; } c->life = m + 2; }
        if (c->playing && c->life != 0xFFFF && !--c->life) ch_free(n);
        c->dirty &= ~2;
    }
    for (int n = 0; n < 8; n++) if (fc[n].start) {
        fmch *c = &fc[n]; int car = carrier[yr[0x20 + n] & 7], kc = kscale(n, 0); u32 m = 0;
        for (int i = 3; i >= 0; i--) {
            u8 *q = yr + 0x60 + n + opr[i]; int need = c->keyed >> i & 1 && (car >> i & 1 || (q[0] & 127) < 80);
            if (need && !(car >> i & 1)) { need = 0; for (int j = i + 1; j < 4; j++) if (c->slot[j] != NONE && src[yr[0x20 + n] & 7][j] >> i & 1) need = 1; }
            if (!need) { if (c->slot[i] != NONE) { own[c->slot[i]] = 0; c->slot[i] = NONE; } }
            else if (c->slot[i] == NONE) c->slot[i] = slot_get(17 + n);
            if (need && car >> i & 1) { int ks = kc >> (3 - (q[0x20] >> 6)); u32 d2 = frames((q[0x60] & 31) * 2, ks), d1 = q[0x80] >> 4 ? frames((q[0x40] & 31) * 2, ks) : 0;
                u32 f = d2 == 0xFFFF || d1 == 0xFFFF ? 0xFFFF : d1 + d2 + 60; if (f > m) m = f; }
        }
        c->life = m > 0xFFFF ? 0xFFFF : m; c->playing = 1; c->dirty |= 1;
    }
}
static int rate(int r2, int ks) { if (!r2) return 0; r2 = (r2 + ks) >> 1; return r2 > 31 ? 31 : r2; }
static u16 fm_pitch(u32 v, int m)
{
    v = m ? v * m : v >> 1; int o = 0;
    if (v < 1024) { if (!v) v = 1; while (v < 1024) { v <<= 1; o--; } return (o & 15) << 11 | (v & 1023); }
    while (v >= 4096) { v = v >> 1; o++; }
    if (v >= 2048) { v = (v + 1) >> 1; o++; if (v == 2048) { v = 1024; o++; } }
    return o > 7 ? 0x3BFF : o << 11 | (v & 1023);
}
static void fm_go(void)
{
    static const u16 dt2[4] = {0, 384, 500, 608};
    for (int n = 0; n < 8; n++) {
        fmch *c = &fc[n]; if (!c->playing || !c->dirty) { c->start = 0; continue; }
        int al = yr[0x20 + n] & 7, fb = yr[0x20 + n] >> 3 & 7, car = carrier[al], kc = yr[0x28 + n] & 127, pan = yr[0x20 + n] >> 6, note = ((kc & 15) - ((kc & 15) >> 2)) * 64 + (yr[0x30 + n] >> 2);
        u16 out = pan == 3 ? 0xE000 : pan == 1 ? PAN_L : pan == 2 ? PAN_R : 0;
        for (int i = 0; i < 4; i++) {
            int k = c->slot[i]; if (k == NONE) continue;
            u8 *q = yr + 0x40 + n + opr[i]; int ks = (kc >> 2) >> (3 - (q[0x40] >> 6)), oc = kc >> 4, nt = note + dt2[q[0x80] >> 6];
            if (nt >= 768) { nt -= 768; if (oc < 7) oc++; else nt = 767; }
            u32 a = kc_step[nt >> 3], v; a += (kc_step[(nt >> 3) + 1] - a) * (nt & 7) >> 3; v = a >> (7 - oc);
            int d = detune[(kc >> 2) * 4 + (q[0] >> 4 & 3)]; if (q[0] & 0x40) v -= d; else v += d;
            if (fresh[k]) { fresh[k] = 0; setr(k, 2, SINE + 2048 & 0xFFFF); setr(k, 4, 0); setr(k, 6, 1024); setr(k, 0x12, 0); setr(k, 0x14, 0); }
            setr(k, 0x10, fm_pitch(v, q[0] & 15));
            int tl = (q[0x20] & 127) * 2; if (car >> i & 1) tl += FM_VOL; setr(k, 0xC, tl > 255 ? 255 : tl);
            setr(k, 8, rate((q[0x80] & 31) * 2, ks) << 11 | rate((q[0x60] & 31) * 2, ks) << 6 | rate((q[0x40] & 31) * 2, ks));
            int dl = q[0xA0] >> 4; setr(k, 0xA, 0x3C00 | (dl == 15 ? 31 : dl) << 5 | rate((q[0xA0] & 15) * 4 + 2, ks));
            int m = src[al][i], x = -1, y = -1; for (int j = 0; j < 3; j++) if (m >> j & 1 && c->slot[j] != NONE) { if (x < 0) x = c->slot[j]; else y = c->slot[j]; }
            u16 w = 0;
            if (!i) { if (fb) w = (4 + fb) << 12 | 32 << 6; }
            else if (x >= 0) { x = (x - k + 32) & 63; w = y < 0 ? 0xC000 | x << 6 | x : 0xD000 | x << 6 | ((y - k + 32) & 63); }
            setr(k, 0xE, w); setr(k, 0x16, car >> i & 1 ? out : 0);
            if (c->start) { setr(k, 0, 0x0820 | SINE >> 16); want_ex = 1; }
        }
        c->start = 0; c->dirty = 0;
    }
}
static void fm_init(void)
{
    volatile s16 *s = (volatile s16 *)SND(SINE);
    for (int i = 0; i < 3074; i++) { int a = i & 255, h = i >> 8 & 3; int v = h & 1 ? quarter[256 - a] : quarter[a]; s[i] = h & 2 ? -v : v; }
    for (int i = 0; i < 8; i++) for (int j = 0; j < 4; j++) fc[i].slot[j] = NONE;
}
