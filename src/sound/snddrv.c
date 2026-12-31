/* Runs on the Saturn's sound processor. The arcade's sound program (snd.c) sets sixteen sample channels exactly as on the
   arcade board; this file plays each of them on a Saturn channel, and the music chip through fm.h.
   Memory: 0 this program, FE00 mail from the SH-2, 10000 the Z80's memory, 20000-7FFFF the arcade's samples (made signed), 15000 a sine for the music. */
#include "snd.h"
#include "tab.h"
#define SC(a) (*(volatile u16 *)(0x100000 + (a)))
#define SLOT(n, r) SC((n) * 32 + (r))
typedef struct { volatile u16 head, tail, busy, worst, alive, bad, pad[2]; volatile u8 p[32][12]; } mail_t;
#define mail ((mail_t *)0xFE00)
#ifndef SND
#define SND(a) (a)
#endif
static u32 pos[16]; static u8 on[16], ps[16];           /* ps: the Saturn channel of each arcade sample channel */
static u16 timer(void) { return SC(0x418); }
#include "fm.h"
static void slots_init(void)
{
    SC(0x400) = 0x020F;
    for (int i = 0; i < 32; i++) {
        SLOT(i, 0) = 0x0010; SLOT(i, 2) = 0; SLOT(i, 4) = 0; SLOT(i, 6) = 0; SLOT(i, 8) = 0x001F; SLOT(i, 0xA) = 0x3C1F; SLOT(i, 0xC) = 0x00FF;
        SLOT(i, 0xE) = 0; SLOT(i, 0x10) = 0; SLOT(i, 0x12) = 0; SLOT(i, 0x14) = 0; SLOT(i, 0x16) = 0;
        for (int j = 0; j < 12; j++) sh[i][j] = 0; sh[i][0] = 0x10; sh[i][4] = 0x1F; sh[i][5] = 0x3C1F; sh[i][6] = 0xFF;
    }
    SLOT(0, 0) = 0x1010; fm_init();
}
static void play(void)
{
    const u8 *q = M + 0xF000; u16 go = 0;
    for (int c = 0; c < 16; c++, q += 8) {
        u8 f = q[0x86];
        if (on[c] && !key[c]) {                    /* one-shot sounds: the chip marks the channel when it reaches the end */
            pos[c] += (u32)q[7] * 521;
            if (f & 2 && (pos[c] >> 16) > q[6]) { M[0xF086 + c * 8] |= 1; f |= 1; }
        }
        if (on[c] && (f & 1 || key[c])) { slot_off(ps[c]); own[ps[c]] = 0; on[c] = 0; }
    }
    fm_stop(); q = M + 0xF000;
    for (int c = 0; c < 16; c++, q += 8) {
        u8 f = q[0x86]; key[c] <<= 1;
        if (f & 1 || on[c]) continue;
        u16 st = q[0x85] << 8 | q[0x84], lp = q[5] << 8 | q[4]; u32 end = (u32)(q[6] + 1) << 8;
        if (!(f & 2) && lp < st) st = lp;
        if (key[c]) pos[c] = (u32)st << 8;
        if (end > st && (ps[c] = slot_get(1 + c)) != NONE) on[c] = 1, go |= 1 << c;
    }
    if (want_ex) { SLOT(0, 0) = sh[0][0] | 0x1000; want_ex = 0; for (volatile int i = 0; i < 24; i++) ; }     /* let the chip see the stop before the next start */
    fm_go(); q = M + 0xF000;
    for (int c = 0; c < 16; c++, q += 8) {
        key[c] = 0; if (!on[c]) continue;
        int k = ps[c];
        if (go >> c & 1) {
            u8 f = q[0x86]; u16 st = q[0x85] << 8 | q[0x84], lp = q[5] << 8 | q[4]; u32 end = (u32)(q[6] + 1) << 8, at;
            if (!(f & 2) && lp < st) st = lp;
            at = 0x20000 + ((u32)(f & 0x70) << 12) + st; fresh[k] = 0;
            setr(k, 2, at); setr(k, 4, f & 2 ? 0 : lp - st); setr(k, 6, end - st > 0xFFFF ? 0xFFFF : end - st);
            setr(k, 8, 0x1F); setr(k, 0xA, 0x3C1F); setr(k, 0xE, 0); setr(k, 0x12, 0); setr(k, 0x14, 0);
            setr(k, 0, 0x0810 | (f & 2 ? 0 : 0x20) | (at >> 16 & 15)); want_ex = 1;
        }
        setr(k, 0x10, pitch[q[7]]);
        int l = q[7] ? level[q[2] & 127] : 255, r = q[7] ? level[q[3] & 127] : 255, d = l - r, p;     /* louder side sets the level, the other goes down in steps of 3 dB */
        if (d < 0) { p = (4 - d) >> 3; p = 0x10 | (r == 255 || p > 15 ? 15 : p); } else { p = (4 + d) >> 3; p = l == 255 || p > 15 ? 15 : p; r = r; l = r; }
        setr(k, 0xC, l); setr(k, 0x16, 0xE000 | p << 8);
    }
    if (want_ex) { SLOT(0, 0) = sh[0][0] | 0x1000; want_ex = 0; }
}
void start(void)
{
    slots_init(); mail->tail = mail->head; mail->worst = 0; z80_tick();
    u16 n = 0; SC(0x418) = 0x0300 | (256 - 92); SC(0x422) = 0x40;       /* one tick every 736 samples, 1/60 second */
    for (;;) {
        while (!(SC(0x420) & 0x40)) ;
        SC(0x418) = 0x0300 | (256 - 92); SC(0x422) = 0x40; mail->alive = ++n;
        int k = 0;
        do {
            if (mail->tail == mail->head) break;
            volatile u8 *p = mail->p[mail->tail & 31]; for (int i = 0; i < 11; i++) M[0xF810 + i] = p[i];
            mail->tail++; M[0xF81E] = 0x80; z80_tick(); mail->bad = z80_bad;
        } while ((u16)(mail->head - mail->tail) > 4 && ++k < 3);
        play();
        if (SC(0x420) & 0x40) mail->busy++;             /* did not finish within 1/60 second */
    }
}
