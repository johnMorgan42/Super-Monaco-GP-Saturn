#include "link.h"
#define R8(a)  (*(volatile u8 *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define SMR R8(0xFFFFFE00)
#define BRR R8(0xFFFFFE01)
#define SCR R8(0xFFFFFE02)
#define TDR R8(0xFFFFFE03)
#define SSR R8(0xFFFFFE04)
#define RDR R8(0xFFFFFE05)
#define IPRB R16(0xFFFFFE60)
#define VCRA R16(0xFFFFFE62)
#define VCRB R16(0xFFFFFE64)
#define SBYCR R8(0xFFFFFE91)
enum { TIE = 0x80, RIE = 0x40, TE = 0x20, RE = 0x10, TDRE = 0x80, RDRF = 0x40, ORER = 0x20, FER = 0x10, PER = 0x08, TEND = 0x04, VEC = 0x60, WRAP = 5 };
linkstat_t link_stat;
static u8 rx[LINK_ROOM], tx[LINK_MAX]; static volatile u32 wr; static u32 rd; static volatile int at_, n_; static int len_, open_;
#ifdef LINK_TIMING
static u16 last_;
#endif
#ifdef LINK_TIMING                        /* test disc only: reading the timer here would spoil a timer reading that this interrupt cuts in half */
static inline u16 now(void) { u8 h = R8(0xFFFFFE12); return h << 8 | R8(0xFFFFFE13); }
#define TIMED() do { u16 t = now(); if (at_ > 1 && (u16)(t - last_) > link_stat.longest) link_stat.longest = t - last_; last_ = t; } while (0)
#else
#define TIMED() do { } while (0)
#endif

/* One handler for all of them. A flag of SSR goes off only if it was read as 1 and then written as 0, and one write goes with one read:
   so read once, do everything, write once. Errors have to be cleared or nothing more is received. */
static void __attribute__((interrupt_handler)) on_byte(void)
{
    u8 s = SSR, done = s & (RDRF | ORER | FER | PER);
    if (s & ORER) link_stat.over++;
    if (s & FER) link_stat.frame++;
    if (s & PER) link_stat.parity++;
    if (s & RDRF) { rx[wr & (LINK_ROOM - 1)] = RDR; wr++; link_stat.came++; }
    if (s & TDRE && SCR & TIE) {
        if (at_ < n_) { TIMED(); TDR = tx[at_++]; done |= TDRE; link_stat.sent++; }
        if (at_ >= n_) SCR = RIE | TE | RE;
    }
    SSR = (u8)~done; (void)SSR;
}
void link_vectors(u32 *t) { t[VEC] = t[VEC + 1] = t[VEC + 2] = (u32)on_byte; }
static u32 hold(void) { u32 sr; __asm__ volatile("stc sr,%0" : "=r"(sr)); __asm__ volatile("ldc %0,sr" : : "r"(sr | 0xF0)); return sr; }
static void let(u32 sr) { __asm__ volatile("ldc %0,sr" : : "r"(sr)); }
void link_close(void)
{
    u32 sr = hold(); SCR = 0; (void)SCR; IPRB &= 0x0FFF; (void)IPRB; open_ = 0; let(sr);
}
void link_open(int speed, int len)
{
    link_close(); SBYCR &= 0xFE; SMR = 0; BRR = speed; for (volatile int i = 0; i < 400; i++) ;      /* at least one bit's time */
    (void)SSR; SSR = TDRE;                    /* clear errors and old bytes, leave the sender empty */
    wr = rd = 0; at_ = n_ = 0; len_ = len > LINK_MAX ? LINK_MAX : len; link_stat = (linkstat_t){ 0 };
    VCRA = VEC << 8 | (VEC + 1); VCRB = (VEC + 2) << 8 | (VEC + 2); IPRB = (IPRB & 0x0FFF) | 0xF000; open_ = 1;
    SCR = TE | RE; SCR = RIE | TE | RE;
}
int link_idle(void) { return at_ >= n_ && SSR & TEND; }
/* wrapping: A5 5A, a version, then the body, then two sums */
int link_send(const u8 *b)
{
    u32 s1 = 1, s2 = 0; if (!open_) return 0; if (at_ < n_) { link_stat.skipped++; return 0; }
    tx[0] = 0xA5; tx[1] = 0x5A; tx[2] = 1; for (int i = 0; i < len_ - WRAP; i++) tx[3 + i] = b[i];
    for (int i = 2; i < len_ - 2; i++) { s1 = (s1 + tx[i]) & 255; s2 = (s2 + s1) & 255; } tx[len_ - 2] = s2; tx[len_ - 1] = s1;
    at_ = 0; n_ = len_; u32 sr = hold(); SCR = TIE | RIE | TE | RE; let(sr); return 1;
}
#define AT(i) rx[(i) & (LINK_ROOM - 1)]
int link_poll(u8 *b)
{
    u32 end = wr; int got = 0; if (!open_) return 0; if (end - rd > LINK_ROOM - 128) rd = end - (LINK_ROOM - 128);
    while (end - rd >= (u32)len_) {
        if (AT(rd) != 0xA5 || AT(rd + 1) != 0x5A) { rd++; continue; }
        u32 s1 = 1, s2 = 0; for (int i = 2; i < len_ - 2; i++) { s1 = (s1 + AT(rd + i)) & 255; s2 = (s2 + s1) & 255; }
        if (AT(rd + len_ - 2) != s2 || AT(rd + len_ - 1) != s1) { rd++; link_stat.wrong++; continue; }
        for (int i = 0; i < len_ - WRAP; i++) b[i] = AT(rd + 3 + i);
        rd += len_; got = 1; link_stat.good++;
    }
    return got;
}
void link_last(u8 *to, int n) { u32 e = wr; while (n--) *to++ = AT(e - 1 - n); }
