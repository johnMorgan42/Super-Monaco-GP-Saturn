/* Runs on the Saturn's sound processor. The arcade's sound program (snd.c) sets sixteen sample channels exactly as on the
   arcade board; this file plays each of them on two Saturn channels, one hard left and one hard right.
   Memory: 0 this program, FE00 mail from the SH-2, 10000 the Z80's memory, 20000-7FFFF the arcade's samples (made signed). */
#include "snd.h"
#include "tab.h"
#define SC(a) (*(volatile u16 *)(0x100000 + (a)))
#define SLOT(n, r) SC((n) * 32 + (r))
typedef struct { volatile u16 head, tail, busy, worst, alive, bad, pad[2]; volatile u8 p[32][12]; } mail_t;
#define mail ((mail_t *)0xFE00)
static u32 pos[16], sa[16]; static u8 on[16]; static u16 w_pit[16], w_tl[32], w_ctl[32];
static u16 timer(void) { return SC(0x418); }
static void slots_init(void)
{
    SC(0x400) = 0x020F;
    for (int i = 0; i < 32; i++) {
        SLOT(i, 0) = 0x0010; SLOT(i, 2) = 0; SLOT(i, 4) = 0; SLOT(i, 6) = 0; SLOT(i, 8) = 0x001F; SLOT(i, 0xA) = 0x3C1F; SLOT(i, 0xC) = 0x00FF;
        SLOT(i, 0xE) = 0; SLOT(i, 0x10) = 0; SLOT(i, 0x12) = 0; SLOT(i, 0x14) = 0; SLOT(i, 0x16) = i & 1 ? PAN_R : PAN_L; w_tl[i] = 0xFF; w_ctl[i] = 0x10;
    }
    SLOT(0, 0) = 0x1010;
}
static void play(void)
{
    const u8 *q = M + 0xF000; int off = 0, any = 0;
    for (int c = 0; c < 16; c++, q += 8) {
        u8 f = q[0x86];
        if (on[c] && !key[c]) {                    /* one-shot sounds: the chip marks the channel when it reaches the end */
            pos[c] += (u32)q[7] * 521;
            if (f & 2 && (pos[c] >> 16) > q[6]) { M[0xF086 + c * 8] |= 1; f |= 1; }
        }
        if (on[c] && (f & 1 || key[c])) { SLOT(2 * c, 0) = w_ctl[2 * c] = w_ctl[2 * c] & ~0x800; SLOT(2 * c + 1, 0) = w_ctl[2 * c + 1] = w_ctl[2 * c + 1] & ~0x800; on[c] = 0; off = 1; }
    }
    if (off) { SLOT(0, 0) = w_ctl[0] | 0x1000; for (volatile int i = 0; i < 24; i++) ; }     /* let the chip see the stop before the next start */
    q = M + 0xF000;
    for (int c = 0; c < 16; c++, q += 8) {
        u8 f = q[0x86];
        if (!(f & 1) && !on[c]) {
            u16 st = q[0x85] << 8 | q[0x84], lp = q[5] << 8 | q[4]; u32 end = (u32)(q[6] + 1) << 8;
            if (!(f & 2) && lp < st) st = lp;
            if (key[c]) pos[c] = (u32)st << 8;
            if (end > st) {
                u32 at = 0x20000 + ((u32)(f & 0x70) << 12) + st; sa[c] = st; on[c] = 1; any = 1;
                for (int k = 2 * c; k <= 2 * c + 1; k++) {
                    SLOT(k, 2) = at; SLOT(k, 4) = f & 2 ? 0 : lp - st; SLOT(k, 6) = end - st > 0xFFFF ? 0xFFFF : end - st;
                    SLOT(k, 0) = w_ctl[k] = 0x0810 | (f & 2 ? 0 : 0x20) | (at >> 16 & 15);
                }
            }
        }
        key[c] = 0;
        u16 p = pitch[q[7]]; if (p != w_pit[c]) { SLOT(2 * c, 0x10) = p; SLOT(2 * c + 1, 0x10) = p; w_pit[c] = p; }
        u16 t = on[c] && q[7] ? level[q[2] & 127] : 0xFF; if (t != w_tl[2 * c]) SLOT(2 * c, 0xC) = w_tl[2 * c] = t;
        t = on[c] && q[7] ? level[q[3] & 127] : 0xFF; if (t != w_tl[2 * c + 1]) SLOT(2 * c + 1, 0xC) = w_tl[2 * c + 1] = t;
    }
    if (any) SLOT(0, 0) = w_ctl[0] | 0x1000;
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
