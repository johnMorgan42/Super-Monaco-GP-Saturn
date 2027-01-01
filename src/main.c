/* Super Monaco GP on Saturn, disc 7: the arcade's own program from its power-on, with nothing of the game rewritten.
 * player.c is the arcade's main program and sub.c the program of its second processor, both translated instruction by
 * instruction (port7/m68k2c.py). This file stands in for the arcade's chips: it reads the pad as wheel, pedals and
 * coin slot, draws the arcade's sprite lists with VDP1, and shows its text and background tiles with VDP2. */
#include "arcade.h"
#include "data.h"
#define R8(a)  (*(volatile u8 *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define R32(a) (*(volatile u32 *)(a))
#define VDP2V 0x25E00000
#define CRAM  0x25F00000
#define V2(r) R16(0x25F80000 + (r))
#define VDP1V 0x25C00000
#define V1(r) R16(0x25D00000 + (r))
#define SCU_IST R32(0x25FE00A4)
#define SCU_IMS R32(0x25FE00A0)
#define SPRITE_END 0x2000
#ifdef TRACE_CD
static void halt(const char *s, u32 v);
#endif
#define TVMR 0
#define FBCR 2
#define PTMR 4
#define PAGES    (VDP2V + 0x40000)        /* 8 background pages, then the text page */
#define TEXTPG   (PAGES + 8 * 0x4000)
#define BACK_TAB (VDP2V + 0x70000)
#define MAXCMD  1000
#define FONT_AT 0x7E00                    /* VDP1 memory after the drawing list: my own letters, then the picture cache */
#define PIC_AT  0x8600
#define ART     ((const u8 *)0x00200000)
#define RGB(r,g,b) (0x8000 | ((b) << 10) | ((g) << 5) | (r))

typedef struct { u16 ctrl, link, pmod, colr, srca, size; s16 xa, ya, xb, yb, xc, yc, xd, yd; u16 grda, pad; } cmd_t;
static cmd_t list[2][MAXCMD + 8] __attribute__((aligned(16)));
static int ncmd[2], cur; static u32 frame_ticks;

void *memset(void *d, int c, unsigned long n) { u8 *p = d; while (n--) *p++ = c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
static inline u16 ticks(void)               /* two reads that share one latch: the blanking interrupts read it too, so keep them out */
{ u32 sr; __asm__ volatile("stc sr,%0" : "=r"(sr)); __asm__ volatile("ldc %0,sr" : : "r"(sr | 0xF0)); u8 h = R8(0xFFFFFE12), l = R8(0xFFFFFE13); __asm__ volatile("ldc %0,sr" : : "r"(sr)); return h << 8 | l; }
static inline int in_vb(void) { return V2(4) & 8; }
static void vb_in(void) { while (in_vb()) ; while (!in_vb()) ; }
static void vb_out(void) { while (in_vb()) ; V2(2); while ((V2(0x0A) & 0x3FF) > 4) V2(2); }
static int pal;                           /* a 50 Hz console */
static u32 us(u32 t) { return t * (pal ? 20000u : 16683u) / frame_ticks; }
static inline s32 divide(s32 a, s32 b) { R32(0xFFFFFF00) = b; R32(0xFFFFFF04) = a; return R32(0xFFFFFF04); }

/* ---------- when did VDP1 finish? ---------- */
static volatile int q_state, q_last, q_list, q_at;      /* q_state: 1 waiting, 2 swapped, 0 taken */
static int q_due;
static u16 t_kick, t_end; static volatile int v1_busy;
static inline void look(void) { if (v1_busy && (SCU_IST & SPRITE_END)) { t_end = ticks(); v1_busy = 0; } }
#define LISTB 501                         /* 50 Hz: the list memory holds two lists, see hand_over */
static volatile int vb_n;
static void kick(void) { SCU_IST = ~SPRITE_END; t_kick = ticks(); V1(PTMR) = 1; v1_busy = 1; }

/* ---------- my own letters, for start-up, pause and figures ---------- */
static const u8 font[][5] = {
#include "font.inc"
};
static cmd_t *put(cmd_t *c, int x, int y, const char *s, int pal)
{
    for (; *s; s++, x += 8) {
        if (*s == ' ') continue;
        c->ctrl = 0; c->link = 0; c->pmod = 0x0080; c->colr = pal << 4 | 0x4000;
        c->srca = (FONT_AT >> 3) + (*s - 32) * 4; c->size = 1 << 8 | 8; c->xa = x; c->ya = y; c++;
    }
    return c;
}
static cmd_t *box(cmd_t *c, int x0, int y0, int x1, int y1, int col)
{ c->ctrl = 4; c->link = 0; c->pmod = 0x00C0; c->colr = col; c->xa = c->xd = x0; c->xb = c->xc = x1; c->ya = c->yb = y0; c->yc = c->yd = y1; return c + 1; }
static char *str(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *num(char *p, u32 v, int w)
{ char t[10]; int n = 0; do { t[n++] = '0' + v % 10; v /= 10; } while (v); while (w-- > n) *p++ = ' '; while (n) *p++ = t[--n]; *p = 0; return p; }
static char *hex(char *p, u32 v, int w) { while (w--) *p++ = "0123456789ABCDEF"[v >> w * 4 & 15]; *p = 0; return p; }
static char *dec(char *p, u32 tenths, int w) { p = num(p, tenths / 10, w - 2); *p++ = '.'; *p++ = '0' + tenths % 10; *p = 0; return p; }
static cmd_t *head(cmd_t *c)
{
    c->ctrl = 9; c->xc = 319; c->yc = 223; c++; c->ctrl = 10; c->xa = 0; c->ya = 0; c++;
    return box(c, 0, 176, 319, 223, 0);    /* the blanking erase only reaches line 175 */
}

/* ---------- unpacking (tools/lz2.py) ---------- */
static u32 unpack(u8 *o, const u8 *s)
{
    u8 *b = o;
    for (;;) {
        u32 t = *s++, l = t >> 5, m = t & 15, f, e;
        if (l == 7) do { e = *s++; l += e; } while (e == 255);
        while (l) { *o++ = *s++; l--; }
        f = *s++; if (t & 16) f = f << 8 | *s++;
        if (!f) return o - b;
        if (m == 15) do { e = *s++; m += e; } while (e == 255);
        const u8 *q = o - f; for (m += 3; m; m--) *o++ = *q++;
    }
}

/* ---------- the CD block: read sectors from the disc ---------- */
#define CD(r) R16(0x25890000 + (r))
#define HIRQ 0x08
static u16 cr[4]; static u32 disc_at; static int cd_step;
static void spin(int n) { while (n--) { volatile int i = 60; while (i) i--; } }
static int cd_cmd(u16 a, u16 b, u16 c, u16 d)
{
    CD(HIRQ) = (u16)~0x0001; CD(0x18) = a; CD(0x1C) = b; CD(0x20) = c; CD(0x24) = d;
    for (int n = 0; !(CD(HIRQ) & 1); n++) { if (n > 60000) return 0; spin(1); }
    cr[0] = CD(0x18); cr[1] = CD(0x1C); cr[2] = CD(0x20); cr[3] = CD(0x24); return (cr[0] >> 8) != 0xFF;
}
static void dbg(u32 v);
static int cd_wait(u16 bit) { for (int n = 0; !(CD(HIRQ) & bit); n++) { if (n > 60000) return 0; spin(1); } return 1; }
#ifdef TRACE_CD
#define DBGX(v) dbg(v)
#else
#define DBGX(v)
#endif
static int cd_setup(void)
{
    for (int n = 0; n < 1500; n++) {                                  /* wait for the drive to settle on a disc */
        cd_cmd(0, 0, 0, 0); int st = cr[0] >> 8 & 15; if (st && st != 15 && cr[0] >> 8 != 0xFF && st != 2 && st != 4) break; spin(500); }
    DBGX(cr[0] >> 8);
    cd_cmd(0xE100, 0, 0, 0); DBGX(0xE1);
    if (!cr[1]) { CD(HIRQ) = (u16)~0x0200; cd_cmd(0xE000, 0, 0, 0); cd_wait(0x0200); DBGX(0xE0); }   /* only a disc the console has not looked at yet */
    DBGX(1); cd_cmd(0x7500, 0, 0, 0); DBGX(2); cd_wait(0x0200); DBGX(3);                         /* stop any file transfer */
    CD(HIRQ) = (u16)~0x0080; cd_cmd(0x0600, 0, 0, 0);                  /* end any data transfer */
    CD(HIRQ) = (u16)~0x0040; cd_cmd(0x6000, 0, 0, 0); cd_wait(0x0040); /* sectors of 2048 bytes */
    CD(HIRQ) = (u16)~0x0040; cd_cmd(0x48FC, 0, 0, 0); cd_wait(0x0040); /* clear the sector buffers */
    CD(HIRQ) = (u16)~0x0040; int r = cd_cmd(0x3000, 0, 0, 0); cd_wait(0x0040); DBGX(9); return r;
}
#ifdef TRACE_CD
#define DBG(v) dbg(v)
#else
#define DBG(v)
#endif
static u32 pos, want; static u8 *dst; static void (*progress)(void);
/* read n bytes from data sector s (counted from the start of DATA.BIN) */
static int cd_read(u32 s, u8 *d, u32 n)
{
    u32 fad = (disc_at + s + 150) | 0x800000, cnt = (n + 2047) / 2048; pos = 0; want = cnt; dst = d; (void)dst;
    cd_step = 1; DBGX(16);
    CD(HIRQ) = (u16)~0x0040; cd_cmd(0x4804, 0, 0, 0); cd_wait(0x0040);
    cd_step = 2;
    for (int t = 0; !cd_cmd(0x1000 | fad >> 16, fad, 0x0080 | cnt >> 16, cnt); t++) { if (t > 20) return 0; spin(3000); }
    u32 idle = 0; DBGX(17);
    while (pos < cnt) {
        cd_step = 3; if (!cd_cmd(0x5100, 0, 0, 0)) return 0;
        u32 k = cr[3]; if (!k) { spin(300); if (++idle > 20000) return 0; continue; }
        idle = 0; if (k > cnt - pos) k = cnt - pos; if (k > 16) k = 16;
        cd_step = 4; DBGX(18); CD(HIRQ) = (u16)~0x0082;
        if (!cd_cmd(0x6300, 0, 0, k)) { spin(300); continue; }
        if (!cd_wait(0x0002)) return 0;
        DBGX(19);
        for (u32 i = k * 512; i; i--) { u32 v = R32(0x25818000); if (n >= 4) { *(u32 *)d = v; d += 4; n -= 4; } else if (n) { u8 b[4]; *(u32 *)b = v; for (u32 j = 0; j < n; j++) *d++ = b[j]; n = 0; } }
        cd_step = 5; cd_cmd(0x0600, 0, 0, 0); cd_wait(0x0080);
        pos += k; if (progress) progress();
    }
    return 1;
}

/* ---------- video ---------- */
#define BANK_TILE 64                      /* colour banks: 0-2 mine, 3-63 sprites (43 at most at once), 64-127 tiles (51 in a race, with the mirror) */
static void flip(void)                   /* draw what is in the list and show it */
{ vb_in(); vb_out(); kick(); while (v1_busy) look(); vb_in(); V2(0x110) = 0; V1(TVMR) = 8; V1(FBCR) = 3; vb_out(); V1(TVMR) = 0; }
static void show(const cmd_t *l, int n)   /* start-up pages: draw and show at once */
{
    const u32 *s = (const u32 *)l; volatile u32 *d = (volatile u32 *)VDP1V;
    for (n *= 8; n; n--) *d++ = *s++;
    flip();
}
static void init_video(void)
{
    SCU_IMS = 0xFFFFFFFF;
    for (int i = 0; i < 0x120; i += 2) if (i != 4 && i != 6 && i != 8 && i != 0xA) V2(i) = 0;
    for (u32 a = 0; a < 0x80000; a += 4) R32(VDP2V + a) = 0;
    for (u32 a = 0; a < 0x1000; a += 2) R16(CRAM + a) = 0;
    V2(0x0E) = 0x1300;
    V2(0x10) = V2(0x14) = 0xEEEE; V2(0x12) = V2(0x16) = 0x456E;   /* banks A: tile pictures. Both halves of a pair must match */
    V2(0x18) = V2(0x1C) = 0x012E; V2(0x1A) = V2(0x1E) = 0xEEEE;   /* banks B: tile maps */
    V2(0xAC) = 0x8000 | (BACK_TAB & 0x7FFFF) >> 17; V2(0xAE) = (BACK_TAB & 0x1FFFF) >> 1;
    V2(0xF0) = 0x0705; V2(0xF2) = V2(0xF4) = V2(0xF6) = 0x0505;    /* sprites marked 0x4000 (map markers, gear panel, figures) go over the text */
    V2(0xF8) = 0x0102; V2(0xFA) = 0x0006;                     /* text over sprites over near layer over far layer */
    V2(0x78) = V2(0x7C) = V2(0x88) = V2(0x8C) = 1;
    V2(0x48) = V2(0x4A) = 0x1818; V2(0x90) = 192; V2(0x94) = 0;    /* text: page 24, first 24 columns are off screen */
    V1(TVMR) = 0; V1(FBCR) = 0; V1(PTMR) = 0; V1(6) = 0; V1(8) = 0; V1(0xA) = 0x50AF;
    R16(VDP1V) = 0x8000;
    R8(0xFFFFFE16) = 1;                                       /* timer: clock / 32 */
    for (int c = 0; c < 64; c++) for (int y = 0; y < 8; y++) {
        u32 l = 0;
        for (int x = 0; x < 8; x++) l = l << 4 | (x >= 1 && x < 6 && y < 7 && (font[c][x - 1] >> y & 1) ? 1 : 2);
        R16(VDP1V + FONT_AT + c * 32 + y * 4) = l >> 16; R16(VDP1V + FONT_AT + c * 32 + y * 4 + 2) = l;
    }
    static const u16 k[3] = { RGB(31,31,31), RGB(31,28,6), RGB(31,8,6) };
    for (int p = 0; p < 3; p++) { R16(CRAM + p * 32 + 2) = k[p]; R16(CRAM + p * 32 + 4) = RGB(2,2,6); }
    R16(CRAM + 6) = RGB(26,3,3); R16(CRAM + 8) = RGB(1,1,3);
    for (int y = 0; y < 8; y++) R32(VDP1V + FONT_AT + 32 * 32 + y * 4) = y & 4 ? 0x33331111 : 0x11113333;      /* the @ is a piece of the title's chequered border */
}

/* ---------- errors ---------- */
static u32 bad_at, nbad; void a_bad(u32 a) { if (!nbad++) bad_at = a; }
/* sound: the arcade's own sound program runs on the sound processor (sound/snddrv.c). The game sends it eleven bytes sixty times a second. */
#define SNDRAM 0x25A00000u
#define MAIL(i) R16(SNDRAM + 0xFE00 + (i) * 2)      /* 0 written by us, 1 read, 2 overruns, 3 worst, 4 alive, 5 errors, 16 bytes in: 32 packets of 12 */
extern const u8 d_snd[], d_snd_end[];
static int snd_n; static u16 snd_head;
#ifdef SNDLOG
static u8 last_cmd, snd_last[12];
#endif
static void halt(const char *s, u32 v);
static void report(const char *what, u32 pc, u32 pr, u32 x);
static int menu_, st_at = 1; static volatile int st_cmd, st_next, st_on;      /* sound test: the line chosen, commands to send, and whether it was used */
static int tune_t;                /* packets since the title music began: it starts again while the options are open */
void sound_byte(u32 v)
{
    if (!snd_n) { v &= 0xFF; tune_t++; if (v == 0x80 && st_cmd) { v = st_cmd; st_cmd = st_next; st_next = 0; } else if (menu_ == 1 && v == 0x80 && !st_on && tune_t > 800) v = 0x86; if (v == 0x86) tune_t = 0; }
#ifdef JUKE
    { static int t; if (snd_n == 0) v = ++t == 300 ? JUKE : 0x80; else if (snd_n != 3) v = 0;
#ifdef JUKEH
      if (t == JUKEH) { R16(0x25B00408) = 0; report("SOUND", (u32)MAIL(4) << 16 | MAIL(2), (u32)MAIL(0) << 16 | MAIL(1), (u32)MAIL(5) << 16 | R16(SNDRAM + 0x15900)); }
#endif
    }
#endif
#ifdef SNDLOG
    if (!snd_n && v > 0x80) last_cmd = v;
#endif
    static u8 b[12]; b[snd_n++] = v; if (snd_n < 11) return; snd_n = 0;
#ifdef SNDLOG
    for (int i = 0; i < 11; i++) snd_last[i] = b[i];
#endif
    volatile u16 *d = (volatile u16 *)(SNDRAM + 0xFE10 + (snd_head & 31) * 12); for (int i = 0; i < 6; i++) d[i] = b[2 * i] << 8 | b[2 * i + 1];
    MAIL(0) = ++snd_head;
}

/* ---------- picture cache in VDP1 memory ---------- */
typedef struct { u32 at; u16 len, pie, fw, fh; u8 n, slab; u16 pad; } rec_t;
typedef struct { u16 src, x, y; u8 w8, h; } pie_t;
extern const rec_t d_rec[]; extern const pie_t d_pie[];
#define PG 512
#define NPG ((0x80000 - PIC_AT) / PG)
static u16 r_pg[NREC], r_use[NREC], owner[NPG]; static u16 now_f = 100; static int hand; static u32 loads, load_b, misses;
static u8 raw[MAXRAW + 32] __attribute__((aligned(4)));
static int room(int n, int age)           /* n pages in a row, none of them used in the last few pictures */
{
    int run = 0;
    for (int k = 0; k < NPG + n; k++) {
        if (hand + 1 > NPG) { hand = 0; run = 0; }
        u16 o = owner[hand]; hand++;
        if (o && (u16)(now_f - r_use[o - 1]) < age) { run = 0; continue; }
        if (++run == n) return hand - n;
    }
    return -1;
}
static u16 t_start;
static int budget;
static int resident(int i)                /* page + 1, or 0 */
{
    if (r_pg[i]) { r_use[i] = now_f; return r_pg[i]; }
    const rec_t *r = &d_rec[i]; int n = (r->len + PG - 1) / PG; if (!n || budget <= 0) { misses++; return 0; }
    int p = room(n, 60); if (p < 0) p = room(n, 3); if (p < 0) { misses++; return 0; }
    for (int k = p; k < p + n; k++) if (owner[k]) { int o = owner[k] - 1; int q = r_pg[o] - 1, m = (d_rec[o].len + PG - 1) / PG; r_pg[o] = 0; for (; m; m--) owner[q++] = 0; }
    for (int k = p; k < p + n; k++) owner[k] = i + 1;
    unpack(raw, ART + r->at);
    const u32 *s = (const u32 *)raw; volatile u32 *d = (volatile u32 *)(VDP1V + PIC_AT + p * PG);
    for (int k = (r->len + 3) >> 2; k; k--) *d++ = *s++;
    r_pg[i] = p + 1; r_use[i] = now_f; loads++; load_b += r->len; budget -= r->len; look();
    return p + 1;
}

/* ---------- colours ---------- */
static u8 s_bank[256], b_pal[128], t_bank[128]; static u16 b_use[128]; static int t_next = BANK_TILE;
static int nlent; static u8 lent[BANK_TILE];                 /* sprite banks that hold tile colours for now */
static u8 fresh[128];                     /* colour banks to send in the next blanking */
static inline u16 colour(u32 v) { return 0x8000 | (v >> 8 & 15) << 11 | (v >> 14 & 1) << 10 | (v >> 4 & 15) << 6 | (v >> 13 & 1) << 5 | (v & 15) << 1 | (v >> 12 & 1); }
static int sbank(int p)
{
    int b = s_bank[p]; if (b) { b_use[b] = now_f; return b; }
    int old = 3; u16 age = 0;
    for (b = 3; b < BANK_TILE; b++) { if (lent[b]) continue; u16 a = now_f - b_use[b]; if (a > age) age = a, old = b; }
    if (b_pal[old]) s_bank[b_pal[old] - 1] = 0;
    b_pal[old] = p + 1; s_bank[p] = old; b_use[old] = now_f; fresh[old] = 1; return old;
}
static int t_full;
static __attribute__((cold, noinline)) int tbank_more(int p)      /* no bank left: borrow the sprite bank that has been idle longest; the next fresh start gives it back */
{
    int old = 0; u16 age = 8;
    for (int b = 3; b < BANK_TILE; b++) { u16 a = now_f - b_use[b]; if (!lent[b] && a > age) age = a, old = b; }
    if (!old || nlent >= 16) { t_full = 1; return 127; }
    if (b_pal[old]) s_bank[b_pal[old] - 1] = 0;
    nlent++; lent[old] = 1; b_pal[old] = p + 1; fresh[old] = 1; return t_bank[p] = old;
}
static inline int tbank(int p)
{
    if (t_bank[p]) return t_bank[p];
    if (t_next >= 128) return tbank_more(p);
    t_bank[p] = t_next; b_pal[t_next] = p + 1; fresh[t_next] = 1; return t_next++;
}
static void colours(void)                 /* in blanking */
{
    const u16 *p = (const u16 *)a_pal;
    for (int i = 0; i < 512; i++) if (d_col[i]) { d_col[i] = 0;
        if (i < 256 && s_bank[i]) fresh[s_bank[i]] = 1;
        else if (i >= 0x1C0) { int t = (i - 0x1C0) * 2; if (t_bank[t]) fresh[t_bank[t]] = 1; if (t_bank[t + 1]) fresh[t_bank[t + 1]] = 1; } }
    for (int b = 3; b < 128; b++) if (fresh[b]) { fresh[b] = 0; if (!b_pal[b]) continue;
        volatile u16 *d = (volatile u16 *)(CRAM + b * 32);
        if (b < BANK_TILE && !lent[b]) { const u16 *s = p + (b_pal[b] - 1) * 16; for (int i = 0; i < 16; i++) d[i] = colour(s[i]); }
        else { const u16 *s = p + 0x1C00 + (b_pal[b] - 1) * 8; for (int i = 0; i < 8; i++) d[i] = colour(s[i]); } }
}

/* ---------- tiles, scrolling, sky ---------- */
static u32 t_over;
#ifdef CHECKMAP
static void check_map(void);
#endif
/* The arcade has a second set of pages and scroll values, and each row of 8 lines can switch to it (bit 15 of its row word). The mirror
   uses it for the view behind, and the tunnel for black. Here the second set is the lower half of each layer's map, reached by a scroll
   value for every line (which includes the line number). The tables are written while the other pair is on screen. */
#define LTAB(k, n) (VDP2V + 0x71000 + (k) * 0x1000 + (n) * 0x800)
static const u8 alt_pg[6] = { 25, 26, 27, 29, 30, 31 }; static u8 alt_key[6]; static u16 alt_use[6], alt_f; static int l_now; static u16 l_map[2];
static u32 tile_word(u32 w) { return w & 0x1FFF ? tbank(w >> 6 & 0x7F) << 16 | (w & 0x1FFF) : 0; }
static int alt_page(int top, int low)     /* a Saturn page that holds arcade page "top" above page "low" */
{
    int k = low << 4 | top, i, old = 0; u16 age = 0; if (!k) return 16;
    for (i = 0; i < 6 && alt_key[i] != k; i++) { u16 a = alt_f - alt_use[i]; if (a >= age) age = a, old = i; }
    int all = i == 6; if (all) i = old, alt_key[i] = k;
    alt_use[i] = alt_f; volatile u32 *d = (volatile u32 *)(VDP2V + alt_pg[i] * 0x4000);
    for (int r = 0; r < 64; r++, d += 64) { int a = (r < 32 ? top : low) * 32 + (r & 31); if (!all && (a < 256 || !d_row[a])) continue;
        const u16 *q = (const u16 *)(a_tile + a * 128); for (int c = 0; c < 64; c++) d[c] = tile_word(q[c]); if (!(r & 7)) look(); }
    return alt_pg[i];
}
static void line_tables(void)
{
    const u16 *t = (const u16 *)(a_tile + 0x10E80); l_now ^= 1; alt_f++; u32 done = 0;
    for (int n = 0; n < 2; n++) {
        const u16 *row = (const u16 *)(a_tile + 0x10F80 + n * 64); volatile u32 *d = (volatile u32 *)LTAB(l_now, n); int any = 0;
        for (int k = 0; k < 28; k++) { int a = row[k] >> 15; any |= a; u32 x = ((0xC0 - t[12 + n + a * 2]) & 0x3FF) << 16; int y = t[8 + n + a * 2] + k * 8;
            for (int i = 0; i < 8; i++, y++, d += 2) { d[0] = x; d[1] = ((y & 0x1FF) | a << 9) << 16; } }
        look();
        if (any) { int v = t[2 + n], p = alt_page(v & 15, v >> 8 & 15), q = alt_page(v >> 4 & 15, v >> 12); l_map[n] = q << 8 | p; done |= 1 << (v & 15) | 1 << (v >> 4 & 15) | 1 << (v >> 8 & 15) | 1 << (v >> 12); }
    }
    for (int p = 8; p < 16; p++) if (done >> p & 1) {
        int ch = 0; for (int r = 0; r < 32; r++) ch |= d_row[p * 32 + r], d_row[p * 32 + r] = 0;
        if (ch) for (int i = 0; i < 6; i++) if (alt_use[i] != alt_f && ((alt_key[i] & 15) == p || alt_key[i] >> 4 == p)) alt_key[i] = 0;      /* a copy that is not on screen has missed this change */
    }
}
/* Menus: a panel on top of the picture, written in the arcade's own lettering on its text layer */
static int m_at, m_dirty; static s8 m_r0, m_r1, m_x0, m_x1;      /* the panel in letters: rows r0 up to r1, columns x0 up to x1 */
static __attribute__((cold, noinline)) void m_put(int r, int x, const char *s, int col)
{ volatile u32 *d = (volatile u32 *)(TEXTPG + r * 256) + 24 + x; u32 b = tbank(col) << 16; for (; *s; s++) *d++ = *s == ' ' ? 0 : b | *s; }
static void menu_text(void);
static void tile_rows(void)
{
    const u16 *reg = (const u16 *)(a_tile + 0x10E80); u32 seen = 0;      /* only the pages on screen; the others stay marked for later */
    for (int i = 0; i < 2; i++) seen |= 1 << (reg[i] & 7) | 1 << (reg[i] >> 4 & 7);
#ifdef SQUEEZE
    if (R16_(0xFC0A) >> 8 == 9 && t_next > BANK_TILE + 40 && t_next < BANK_TILE + SQUEEZE) t_next = BANK_TILE + SQUEEZE;
#endif
    if (t_full) { t_full = 0; t_over++; t_next = BANK_TILE; for (int i = 3; i < BANK_TILE; i++) if (lent[i]) { t_bank[b_pal[i] - 1] = 0; lent[i] = b_pal[i] = 0; } nlent = 0; for (int i = 0; i < 128; i++) t_bank[i] = 0; for (int i = 0; i < 6; i++) alt_key[i] = 0; for (int r = 0; r < 256; r++) d_row[r] = 1; for (int r = 512; r < 540; r++) d_row[r] = 1; m_dirty = 1; }
    for (int r = 512; r < 540; r++) if (d_row[r]) { d_row[r] = 0;
        const u16 *s = (const u16 *)(a_tile + r * 128); volatile u32 *d = (volatile u32 *)(TEXTPG + (r - 512) * 256);
        int in = menu_ && r - 512 >= m_r0 && r - 512 < m_r1;
        for (int i = 0; i < 64; i++, d++) { u32 w = *s++; if (!in || i < 24 + m_x0 || i >= 24 + m_x1) *d = w & 0x1FF ? tbank(w >> 9 & 7) << 16 | (w & 0x1FF) : 0; } }
    if (menu_ && m_dirty) menu_text();
    for (int r = 0; r < 256; r++) if (!(seen >> (r >> 5) & 1)) r |= 31; else if (d_row[r]) { d_row[r] = 0;
        const u16 *s = (const u16 *)(a_tile + r * 128); volatile u32 *d = (volatile u32 *)(PAGES + (r >> 5) * 0x4000 + (r & 31) * 256);
        for (int i = 0; i < 64; i++) { u32 w = *s++; u32 v = tile_word(w); d[0x800] = v; *d++ = v; }
        look(); }
    line_tables();
#ifdef CHECKMAP
    if (!t_full) check_map();
#endif
}
/* The arcade switches its screen off (bit 5 of its output byte) while it changes from one picture to the next. Sprites are shown one step later than the rest, so it comes back on one step later. */
static int scr_on; static u8 scr_was;
static void screen(void) { int on = a_ram[0x7E36] >> 5 & 1; scr_on = (on && scr_was) || menu_; scr_was = on; if (!on && (nlent || t_next > 96)) t_full = 1; }   /* and the colours start afresh while nobody sees it */
#ifdef CHECKMAP
static u32 cm_n, cm_first; static u16 cm_ph; static u8 cm_q;
static void check_map(void)               /* test only: is every visible letter of both layers what the arcade's memory says? */
{
    const u16 *t = (const u16 *)(a_tile + 0x10E80); int ph = R16_(0xFC0A) >> 8; if (ph == 9 && now_f & 15) return;
    for (int n = 0; n < 2; n++) for (int k = 0; k < 28; k++) {
        int al = ((const u16 *)(a_tile + 0x10F80 + n * 64))[k] >> 15, pg = t[n + al * 2], y = (t[8 + n + al * 2] + k * 8) & 511; u32 xs = (0xC0 - t[12 + n + al * 2]) & 1023;
        int half = y >> 8, r = y >> 3 & 31;
        for (int c = 0; c < 40; c++) { int x = (xs + c * 8) & 1023, rt = x >> 9, cc = x >> 3 & 63, p = pg >> (rt * 4 + half * 8) & 15;
            u16 w = *(const u16 *)(a_tile + p * 4096 + r * 128 + cc * 2); u32 want = w & 0x1FFF ? t_bank[w >> 6 & 0x7F] << 16 | (w & 0x1FFF) : 0;
            int sp = al ? (rt ? l_map[n] >> 8 : l_map[n] & 255) : 16 + (p & 7); u32 got = *(volatile u32 *)(VDP2V + sp * 0x4000 + (al ? half * 32 + r : r) * 256 + cc * 4);
            if (got != want) { if (!cm_n++) { cm_ph = R16_(0xFC0A); cm_first = n << 28 | al << 24 | p << 16 | r << 8 | cc; } } } }
}
#endif
static void scroll(void)                  /* in blanking */
{
    V2(0x110) = scr_on ? 0 : 0x7F;
    const u16 *t = (const u16 *)(a_tile + 0x10E80); int f = t[0], b = t[1];
#define MP(v) ((16 + ((v) >> 4 & 7)) << 8 | (16 + ((v) & 7)))
    V2(0x40) = MP(f); V2(0x42) = l_map[0]; V2(0x44) = MP(b); V2(0x46) = l_map[1];
    V2(0x70) = V2(0x74) = V2(0x80) = V2(0x84) = 0; V2(0x9A) = 0x0606;                      /* every line has its own place in the map */
    for (int n = 0; n < 2; n++) { u32 a = (LTAB(l_now, n) & 0x7FFFF) >> 1; V2(0xA0 + n * 4) = a >> 16; V2(0xA2 + n * 4) = a; }
    static u16 was[224]; const u16 *p = (const u16 *)a_pal + 0x1780;
    for (int y = 0; y < 224; y++) { u16 v = colour(p[a_road[y] & 0x7F]); if (v != was[y]) R16(BACK_TAB + y * 2) = was[y] = v; }
}

/* 50 Hz: the same two jobs in two halves. What is going to change is worked out as soon as a picture is ready; the blanking interrupt puts it in place. */
#define c_new ((u16 (*)[16])&list[0][LISTB + 2])     /* 4 KB: this half of the list is only used in the other mode */
static u16 b_new[224], m_new[2]; static u8 c_on[128], b_on; static int l_new;
static void prepare(void)
{
    const u16 *p = (const u16 *)a_pal, *t = (const u16 *)(a_tile + 0x10E80);
    for (int i = 0; i < 512; i++) if (d_col[i]) { d_col[i] = 0;
        if (i < 256 && s_bank[i]) fresh[s_bank[i]] = 1;
        else if (i >= 0x1C0) { int k = (i - 0x1C0) * 2; if (t_bank[k]) fresh[t_bank[k]] = 1; if (t_bank[k + 1]) fresh[t_bank[k + 1]] = 1; } }
    for (int b = 3; b < 128; b++) if (fresh[b]) { fresh[b] = 0; if (!b_pal[b]) continue; int n = b < BANK_TILE && !lent[b] ? 16 : 8;
        const u16 *s = n == 16 ? p + (b_pal[b] - 1) * 16 : p + 0x1C00 + (b_pal[b] - 1) * 8; for (int i = 0; i < n; i++) c_new[b][i] = colour(s[i]); c_on[b] = 1; }
    m_new[0] = MP(t[0]); m_new[1] = MP(t[1]); l_new = l_now; p += 0x1780;
    for (int y = 0; y < 224; y++) { u16 v = colour(p[a_road[y] & 0x7F]); if (v != b_new[y]) b_new[y] = v, b_on = 1; }
}
static void put_in_place(void)            /* in blanking, from the interrupt */
{
    V2(0x110) = scr_on ? 0 : 0x7F; V2(0x40) = m_new[0]; V2(0x42) = l_map[0]; V2(0x44) = m_new[1]; V2(0x46) = l_map[1]; V2(0x70) = V2(0x74) = V2(0x80) = V2(0x84) = 0; V2(0x9A) = 0x0606;
    for (int n = 0; n < 2; n++) { u32 a = (LTAB(l_new, n) & 0x7FFFF) >> 1; V2(0xA0 + n * 4) = a >> 16; V2(0xA2 + n * 4) = a; }
    for (int b = 3; b < 128; b++) if (c_on[b]) { c_on[b] = 0; volatile u16 *d = (volatile u16 *)(CRAM + b * 32); for (int i = 0, n = b < BANK_TILE && !lent[b] ? 16 : 8; i < n; i++) d[i] = c_new[b][i]; }
    if (b_on) { b_on = 0; for (int y = 0; y < 224; y++) R16(BACK_TAB + y * 2) = b_new[y]; }
}

/* ---------- the arcade's sprite list ---------- */
typedef struct { s32 left, top, s; u16 rec; s16 l0, l1; u8 fl, pal; } proj_t;
static int two;
static proj_t pj[470]; static int npj, nspr, fresh_list, off; static u32 cmds_max;
static int trim_road = 1;
#ifdef ADDBG
#define NOTEX 8
#else
#define NOTEX 96
#endif
static int auto_mark(void);
static cmd_t *panel(cmd_t *c);
static const char *note = ""; static int note_t;
#define DOT 1682                          /* the last entry of the arcade's table, a single point: the course on the circuit pages is drawn with it */
static cmd_t *emit(cmd_t *c, cmd_t *end, const proj_t *p)
{
    if (p->rec == DOT) {
        if (c >= end) return c;
        int x = (p->left + 3 * p->s) >> 16, y = p->top >> 16, w = p->s >> 16; if (!w) w = 1;
        c->ctrl = 4; c->link = 0; c->pmod = 0x00C0; c->colr = sbank(p->pal) << 4 | 5; c->xa = c->xd = x; c->xb = c->xc = x + w - 1; c->ya = c->yb = y; c->yc = c->yd = y + w - 1; return c + 1;
    }
    int i = p->rec, g = resident(i); const rec_t *r = &d_rec[i], *q = r;
    if (!g) {                              /* not unpacked in time: the next smaller or larger drawing of it stands in */
        static const s8 alt[4] = { 1, -1, 2, -2 };
        for (int k = 0; k < 4 && !g; k++) { int j = i + alt[k]; if (j < 0 || j >= NREC || !r_pg[j]) continue; q = &d_rec[j]; int e = q->fw * r->fh - r->fw * q->fh; if (e < 0) e = -e; if (e * 6 > r->fw * r->fh) continue; g = r_pg[j]; r_use[j] = now_f; }
        if (!g) return c;
    }
    s32 px = p->s, py = p->s; if (q != r) { px = divide((p->s >> 4) * r->fw, q->fw) << 4; py = divide((p->s >> 4) * r->fh, q->fh) << 4; }
    u32 base = (PIC_AT + (g - 1) * PG) >> 3; const pie_t *e = &d_pie[q->pie];
    for (int n = q->n; n; n--, e++) {
        int w = e->w8 * 8, h = e->h, ex = p->fl & 1 ? q->fw - e->x - w : e->x, ey = p->fl & 2 ? q->fh - e->y - h : e->y;
        int xa = (p->left + ex * px) >> 16, xb = (p->left + (ex + w) * px + 0xFFFF) >> 16; if (xb <= 0 || xa >= 320 || xb <= xa) continue;
        s32 y0 = p->top + ey * py; int ya = y0 >> 16, yb = (y0 + h * py + 0xFFFF) >> 16; if (yb <= p->l0 || ya >= p->l1 || yb <= ya) continue;
        int r0 = 0, r1 = h;
        if (ya < p->l0) { r0 = divide((p->l0 << 16) - y0, py); if (w & 8) r0 &= ~1; }
        if (yb > p->l1) { r1 = divide((p->l1 << 16) - y0, py) + 1; if (r1 > h) r1 = h; }
        if (w & 8 && p->fl & 2) r1 += (h - r1) & 1;
        if (r1 <= r0) continue;
        if (r0) ya = (y0 + r0 * py) >> 16;
        if (r1 != h) yb = (y0 + r1 * py) >> 16;
        if (yb <= ya || c >= end) continue;
        int skip = p->fl & 2 ? h - r1 : r0;
        c->ctrl = 1 | (p->fl & 3) << 4; c->link = 0; c->pmod = px < 65536 && py < 65536 ? 0x1080 : 0x0080; c->colr = sbank(p->pal) << 4 | (p->fl & 0x80 ? 0x4000 : 0);
        c->srca = base + e->src + (skip * w >> 4); c->size = e->w8 << 8 | (r1 - r0);
        c->xa = xa < -1023 ? -1023 : xa; c->ya = ya; c->xc = xb > 1023 ? 1022 : xb - 1; c->yc = yb - 1; c++;
    }
    return c;
}
static void flat(int rec, int x, int y, int pal)      /* a picture at its own size, from its top left corner */
{ if (npj >= 470) return; proj_t *p = &pj[npj++]; p->left = x << 16; p->top = y << 16; p->s = 65536; p->rec = (u32)(rec - 0x40E) / 6; p->l0 = 0; p->l1 = 224; p->fl = 0x80; p->pal = pal; }
static int show_ms; static char fig[3][44];
static u32 t_game0; static u16 build_t;
static int skip, debt;                    /* 50 Hz consoles: see wait_frame */
void draw_list(int race)
{
    if (skip) { for (int b = 0xC000; b < 0xE000; b += 0x20) W16_(b, 0); return; }     /* empty the sprite lists as drawing does, or the next picture shows this step's too */
    int total = 0, limit = race ? 0x1CA : 0x200, nsl = 0; static s16 sl[8][3]; u16 t0 = ticks();
    now_f++; budget = 24000; npj = 0;
    if (race && !(R16_(0xFE00) & 0x80) && !(R16_(0xFC42) & 0x8000)) {     /* course map: markers on top of the map */
        const u8 *tab = (const u8 *)0; u32 at = (u32)R16_(0xFEA8) << 16 | R16_(0xFEAA); tab = (const u8 *)(at >> 20 == 2 ? SROM : MROM) + (at & 0x3FFFF);
        int a = 0xF8E0, n = 24; if (R16_(0xFC0A) >> 8 < 9) a = R16_(0xFE6E) + 0x20, n = 2;
        proj_t t[24]; int nt = 0;
        for (; n; n--, a -= 0x20) {
            int i = (s16)R16_(a + 0x14) >> 4 & ~1; const u8 *e = tab + i;
            if (*RP(a + 0x1C) & 0x40) flat(0x1C02, (0x100 + e[0] - 5) - 190, e[1] - 1, 0x50 + *RP(a + 0x1D)); else flat(0x1BFC, 0x100 + e[0] - 190, e[1], R16_(a) & 0xFF);
        }
        for (int i = 0; i < npj; i++) t[i] = pj[i]; nt = npj; for (int i = 0; i < nt; i++) pj[i] = t[nt - 1 - i];
        const u16 *m = (const u16 *)(MROM + 0x956E + (s16)R16_(0xFC42)); int first = npj;
        for (int k = 0; k < 3; k++, m += 3) { int q = m[0]; flat(q, (m[2] & 0x1FF) - 189, ((m[1] + *(u16 *)(MROM + q)) & 0x1FF) - 256, 0x60); }
        proj_t u = pj[first]; pj[first] = pj[first + 2]; pj[first + 2] = u;
    }
    for (int b = 0xC000; b < 0xE000; b += 0x20) {              /* nearest first */
        int n = R16_(b) >> 1; if (!n) continue; W16_(b, 0);
        if (total + n > limit) { limit = 0; continue; } total += n; if (n > 15) n = 15;
        for (const u16 *l = &R16_(b + 2 * n); n; n--, l--) {
            const u16 *q = (const u16 *)(a_sub + (*l & 0x3FFF)); u32 at = q[0]; const u16 *z = (const u16 *)(MROM + 0x30000 + (s16)q[1]);
            u32 i = ((u16)(q[2] + z[0]) - 0x40Eu) * 43691u >> 18; if (i >= NREC && i != DOT) { a_bad(0xBAD000 | i); continue; }
            static const rec_t dot = { .fw = 8, .fh = 1, .n = 1 };
            const rec_t *r = i == DOT ? &dot : &d_rec[i]; if (!r->n || r->fh > 511) continue;     /* one entry of the arcade's table has a negative height, and the arcade leaves it out */
            u32 m = z[1]; int hw = r->fw * 32 * m >> 16, hh = r->fh * 64 * m >> 16; if (hh <= 0) continue;
            int x = (s16)q[3], y = (s16)q[4], l0 = 0, l1 = 224;
            if (!race) y += 112; else if (at & 0x1000) { y = ((y + (s16)q[6]) >> 1) + 48; l0 = 12; l1 = 63; } else { y += 172; l0 = 64; }
            y -= at & 0x2000 ? hh >> 1 : hh; x += (x < 0 ? 163 : 162) - hw;      /* the arcade draws what is left of the middle from its right edge, one dot further on */
            if (y >= l1 || y + hh <= l0 || x >= 320 || x + 2 * hw <= 0) continue;
            int slab = r->slab && race && l0 == 64 && trim_road;
            if (slab) {                    /* a road piece is hidden from the top of a nearer one down, but only where that one covers its whole width: there are side roads */
                int a = x < 0 ? 0 : x, b = x + 2 * hw > 320 ? 320 : x + 2 * hw, cover = 224;
                for (int k = nsl > 8 ? nsl - 8 : 0; k < nsl; k++) { const s16 *o = sl[k & 7]; if (o[0] > a + 1 || o[1] < b - 1) continue; if (o[2] < cover) cover = o[2]; }
                if (y >= cover) continue;
                s16 *o = sl[nsl++ & 7]; o[0] = a; o[1] = b; o[2] = y; l1 = cover;
            }
            if (npj >= 470) break;
            proj_t *p = &pj[npj++]; p->left = q[3] & 0x8000 ? (x + 2 * hw << 16) - r->fw * (m << 6) : x << 16; p->top = y << 16; p->s = m << 6; p->rec = i; p->l0 = l0; p->l1 = l1; p->fl = at >> 10 & 3; p->pal = at;
        }
        look();
    }
    nspr = npj;
    int nx = cur ^ 1; cmd_t *c = head(list[nx]), *end = list[nx] + MAXCMD - 130;
    if (pal) end = list[nx] + LISTB - 60;                 /* two lists share the list memory, see hand_over */
    for (int i = npj - 1; i >= 0; i--) { c = emit(c, end, &pj[i]); if (!(i & 7)) look(); }
#ifdef SHOWBAD
    if (nbad) { static char nb[24]; char *p = hex(nb, bad_at, 8); *p++ = ' '; hex(p, nbad, 4); c = put(c, 8, 70, nb, 1); }
#endif
#ifdef SNDLOG
    { static char nb[48]; char *p = hex(nb, last_cmd, 2); *p++ = ' '; p = hex(p, t_next - BANK_TILE, 2); *p++ = ' '; p = hex(p, t_over, 4); *p++ = ' '; p = hex(p, R16_(0xFC0A), 4); *p++ = ' '; for (int i = 2; i < 8; i++) p = hex(p, snd_last[i], 2); *p = 0; c = put(c, 8, 60, nb, 1); }
#endif
#ifdef CHECKMAP
    { static char nb[48]; char *p = hex(nb, cm_n, 6); *p++ = ' '; p = hex(p, cm_first, 8); *p++ = ' '; p = hex(p, cm_ph, 4); *p++ = ' '; p = hex(p, t_next - BANK_TILE, 2); *p++ = ' '; hex(p, t_over, 2); c = put(c, 8, 60, nb, 1); }
#endif
    if (note_t) c = put(c, NOTEX, 176, note, 1); if (auto_mark()) c = put(c, 6, show_ms ? 186 : 213, "AUTO DRIVE", 1); if (menu_) c = panel(c); if (show_ms) for (int k = 0; k < 3; k++) c = put(c, 0, 196 + k * 9, fig[k], 0);
    c->ctrl = 0x8000; c++; ncmd[nx] = c - list[nx]; if ((u32)ncmd[nx] > cmds_max) cmds_max = ncmd[nx];
    fresh_list = 1; off = 0; build_t = ticks() - t0;
}
void sprites_off(void) { W16_(0xFE02, R16_(0xFE02) & 0xFF); off = 1; }

/* ---------- pad ---------- */
enum { K_B = 1, K_C = 2, K_A = 4, K_START = 8, K_UP = 16, K_DOWN = 32, K_LEFT = 64, K_RIGHT = 128, K_Z = 256, K_Y = 512, K_X = 1024, K_R = 2048, K_L = 4096 };
static void settle(void) { for (volatile int i = 0; i < 8; i++) ; }
/* The console's controller chip (SMPC) reads the ports: command 10, INTBACK. It names the controller and gives its analog values. Reading the
   port by hand worked on a console, but emulators made from Yabause answer that like an ordinary pad, whatever is plugged in. The question goes
   out as each blanking ends, the answer takes about 2 ms, and nobody waits for it. */
enum { C_NONE, C_PAD, C_3D, C_WHEEL, C_STICK };
static int ctl, dev, an_off, an_x, an_y, an_gas, an_br, driving_;       /* dev: what is plugged in; ctl: how it is used; stick or wheel -128 to 127; triggers 0 to 255 */
#define SMPC_SF R8(0x20100063)
#define IREG(n) R8(0x20100001 + 2 * (n))
static volatile u8 p_hold, p_asked, p_new; static u8 p_lat[24], p_raw[24];
static void pad_latch(void)
{
    if (!p_asked || SMPC_SF & 1) return;
    for (int i = 0; i < 24; i++) p_lat[i] = R8(0x20100021 + 2 * i);
    if (R8(0x20100061) & 0x20) IREG(0) = 0x40;      /* more than fits at once (multitaps): only the first controller is wanted */
    p_asked = 0; p_new = 1;
}
static void pad_ask(void)                 /* from the blanking interrupt */
{
    pad_latch(); if (p_hold || SMPC_SF & 1) return;
    SMPC_SF = 1; IREG(0) = 0; IREG(1) = 0x0A; IREG(2) = 0xF0; R8(0x2010001F) = 0x10; p_asked = 1;
}
static u32 cross(u32 was, int v, u32 less, u32 more) { return v < (was & less ? -40 : -64) ? less : v > (was & more ? 40 : 64) ? more : 0; }      /* a stick as two buttons, without flutter */
/* A trigger rests at 0 on the real pad. Some emulators leave it at 127, or press only the button: so the lowest value seen counts as the rest. */
static int pedal(int i, int v, u32 down)
{
    static u8 low[2]; if (dev != C_3D) low[i] = 144; if (v < low[i]) low[i] = v; v = v < low[i] ? 0 : (v - low[i]) * 255 / (255 - low[i]);
    return v < 12 && down ? 255 : v;
}
static u32 pad(void)                      /* the first controller found */
{
    static u32 last, was; static int miss; u32 sr, k = 0; int at = 0, kind = C_NONE;
    __asm__("stc sr,%0" : "=r"(sr)); __asm__ volatile("ldc %0,sr" : : "r"(sr | 0xF0)); pad_latch(); int got = p_new; p_new = 0; memcpy(p_raw, p_lat, 24); __asm__ volatile("ldc %0,sr" : : "r"(sr));
    if (!got) return last;
    for (int port = 0; port < 2 && !kind; port++) for (int n = p_raw[at++] & 15; n && !kind && at < 16; n--) {
        int id = p_raw[at++]; const u8 *d = p_raw + at; if (id == 0xFF) continue;     /* an empty socket of a multitap */
        at += id & 15; if (id == 0xE1 || id == 0xE2) { kind = C_PAD; k = ~d[0] & 0xFF; } if (id >> 4 > 1 || (id & 15) < 2) continue;
        kind = id == 0x16 ? C_3D : id == 0x13 ? C_WHEEL : id == 0x15 ? C_STICK : C_PAD; k = (~d[0] & 0xFF) | (~d[1] >> 4 & 15) << 8 | (d[1] & 8 ? 0 : K_L);
        an_x = kind == C_PAD ? 0 : d[2] - 128; an_y = kind == C_3D || kind == C_STICK ? d[3] - 128 : 0;
       if (kind == C_3D) { an_gas = pedal(0, d[4], k & K_R); an_br = pedal(1, d[5], k & K_L); }
    }
    if (!kind && ++miss < 6) return last; miss = 0; dev = ctl = kind;     /* a bad reading now and then: keep the last one */
    if ((k & 0x30) == 0x30) k &= ~0x30; if ((k & 0xC0) == 0xC0) k &= ~0xC0;
    if (an_off && kind > C_PAD) ctl = C_PAD;
    was = kind == C_3D || kind == C_STICK ? cross(was, an_x, K_LEFT, K_RIGHT) | cross(was, an_y, K_UP, K_DOWN) : 0; if (!driving_ || ctl == C_PAD) k |= was;
    return last = k;
}

/* ---------- the two arcade programs take turns ---------- */
static void stuck(int where);
extern void swap_stack(u32 *save, u32 *load); extern u32 s_sp; extern void slave_start(void);
static u32 sp_main, sp_sub; u32 sub_stack[4096];
#define PURGE() (R8(0xFFFFFE92) = 0x11)
#define SHARED(v) (*(volatile u32 *)((u32)&(v) | 0x20000000))     /* past the caches */
static u32 f_go, f_done, f_ready, f_alive; static int turned; static u32 sub_t;
static void sub_forever(void) { s_sp = 0x2A3F80; sub_run(0x3348); a_bad(0x5B5B5B); for (;;) sub_wait(); }
u32 fault[10]; extern void exc_sub(void), set_vbr(u32 *); static u32 vec_sub[128];
void slave_main(void)                     /* runs on the second SH-2 */
{
    R8(0xFFFFFE92) = 0; R8(0xFFFFFE92) = 0x10; R8(0xFFFFFE92) = 1; R8(0xFFFFFE16) = 1;
    for (int i = 0; i < 128; i++) vec_sub[i] = (u32)exc_sub + 8 * (i == 4 ? 0 : i == 6 ? 1 : i == 9 ? 2 : i == 10 ? 3 : i == 11 ? 4 : 5); set_vbr(vec_sub);
    SHARED(f_alive) = 1; sub_wait(); sub_forever();
}
void sub_wait(void)
{
    if (!two) { swap_stack(&sp_sub, &sp_main); return; }
    static u16 t0; SHARED(sub_t) = (u16)(ticks() - t0); SHARED(f_done) = 1;
    while (!SHARED(f_go)) ;
    SHARED(f_go) = 0; PURGE(); t0 = ticks();
}
void sub_ready(void) { SHARED(f_ready) = 1; }
void sub_turn(void)                       /* the first processor lets the second one start its step */
{
    turned = 1; if (!two) { swap_stack(&sp_main, &sp_sub); return; }
    SHARED(f_ready) = 0; SHARED(f_done) = 0; SHARED(f_go) = 1;
    for (u32 n = 0; !SHARED(f_ready) && !SHARED(f_done); n++) if (n > 400000) stuck(1);         /* until it has read the camera, as on the arcade */
}
static void sub_finish(void) { if (!turned) sub_turn(); turned = 0; if (two) { for (u32 n = 0; !SHARED(f_done); n++) { look(); for (volatile int i = 0; i < 12; i++) ; if (n > 100000) stuck(2); } PURGE(); } }
static void smpc(u32 c) { p_hold = 1; while (R8(0x20100063) & 1) ; R8(0x20100063) = 1; R8(0x2010001F) = c; while (R8(0x20100063) & 1) ; p_hold = 0; }
static void sound_off(void)               /* the start-up jingle leaves the effect unit running, and it writes over part of sound memory */
{
    smpc(7); R16(0x25B00400) = 0x0200;
#ifdef DSPFAULT                                                 /* test: leave the effect unit writing over sound memory 30000-3FFFF */
    for (int i = 0; i < 0x400; i += 8) { R16(0x25B00800 + i) = 0; R16(0x25B00802 + i) = 0; R16(0x25B00804 + i) = i & 8 ? 0x4000 : 0; R16(0x25B00806 + i) = 0x8000 | (i >> 4 & 31) << 2; }
    for (int i = 0; i < 0x40; i += 2) R16(0x25B00780 + i) = i * 0x200;
    R16(0x25B00402) = 0x118; if (DSPFAULT == 1) return;
#endif
    for (int i = 0; i < 0x400; i += 2) R16(0x25B00800 + i) = 0;
    for (int i = 0; i < 0xC0; i += 2) R16(0x25B00700 + i) = 0;
    R16(0x25B00402) = 0;
}
static void sound_on(void)                /* the samples and the Z80's program are already in sound memory */
{
    const u16 *q = (const u16 *)d_snd; volatile u16 *d = (volatile u16 *)SNDRAM; u32 n = (d_snd_end - d_snd + 1) / 2;
    for (u32 i = 0; i < 0x8000; i++) d[i] = i < n ? q[i] : 0;
    for (u32 a = 0x15000; a < 0x20000; a += 2) R16(SNDRAM + a) = 0;
    smpc(6);
}
static void sound_mute(int m) { R16(0x25B00400) = m ? 0x0200 : 0x020F; }
static void sub_begin(void)
{
#ifndef ONE_CPU
    two = 1; smpc(3); for (volatile int i = 0; i < 20000; i++) ;
    R32(0x26000250) = (u32)slave_start; smpc(2);
    for (int n = 0; n < 300 && !SHARED(f_done); n++) { R32(0x26000240) = 0x32524459; spin(50); }
    if (SHARED(f_done)) return;
    smpc(3); two = 0;                      /* it did not come up: one processor does both jobs */
#endif
    sp_sub = (u32)&sub_stack[4096 - 10]; sub_stack[4096 - 10 + 2] = (u32)sub_forever;
}

/* ---------- one picture ---------- */
typedef struct { u32 frames, fields, slow, v1, v1max, cpu, cpumax, sub, submax; } tot_t;
static tot_t tot; static u16 last_vb; static u32 lastv1, lastcpu, lastsub, lastb; static int paused_, auto_on; static u32 pad_was = ~0u; static int coin, start_p; static s16 wheel;
static void upload_at(int at, const cmd_t *l, int n)
{ const u32 *s = (const u32 *)l; volatile u32 *d = (volatile u32 *)(VDP1V + at * 32); for (n *= 2; n; n--) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d += 4; s += 4; } }
static void upload(const cmd_t *l, int n) { upload_at(0, l, n); }
static void jump(int at) { R16(VDP1V + 2) = at * 4; R16(VDP1V) = 0x5009; }   /* skip this one and go on at that place */
#ifndef ATTRACT
#define ATTRACT 0
#endif
#ifndef NOFIG
#define NOFIG 0
#endif
#ifndef STOPAT
#define STOPAT 0
#endif
static int watching, sel_; static u8 was4;
#ifdef AUTO
#define AUTOPLAY 1
#else
#define AUTOPLAY 0
#endif
static int diff = 2;              /* 0 easy, 1 medium, 2 arcade */
static int opt_flags(void) { return show_ms << 1 | (2 - diff) << 2 | an_off << 4; }
static void opt_set(int f) { diff = 2 - (f >> 2 & 3); if (diff < 0) diff = 2; an_off = f >> 4 & 1; }
static void save_now(void);
#define AW(a) R16_(a)
#define AB(a) (a_ram[(a) & 0x7FFF])
#define ASET(a, v) (AB(a) = (v) >> 8, AB((a) + 1) = (v))
#define AROM(a) ((const u16 *)((((a) >> 20) == 2 ? SROM : MROM) + ((a) & 0x3FFFF)))
#define ROMR(a) (*(volatile u16 *)(MROM + (a)))
#define ROMSET(a, v) (ROMR(a) = (v))
#include "autodrive.h"
#include "difficulty.h"
#include "link.h"
#define COLD __attribute__((cold, noinline))   /* pages: small rather than fast */
static int lp_on; static void lp_controls(u32 k, u32 hit); static COLD void link_page(void); static int lp_dips(void); static void lp_receive(void);
/* A, B, C and Start together: once for each time they are pressed, and all four have to be let go in between */
#define K_ABC (K_A | K_B | K_C)
static int soft;                         /* 1 back to the title, 2 leave the game */
static volatile int nmi_, nmi_at;         /* the console's reset button, which may come at any moment, does the same */
void nmi_c(void) { if (vb_n - nmi_at > 20 || vb_n < nmi_at) nmi_ = 1; nmi_at = vb_n; }
static int combo(u32 k)
{
    if (nmi_) { nmi_ = 0; return 1; }
    static int held; u32 h = k & (K_ABC | K_START); if (!h) held = 0; if (h != (K_ABC | K_START) || held) return 0;
    return held = 1;
}
static int auto_mark(void) { int ph = R16_(0xFC0A) >> 8; return auto_on && R16_(0xFC00) & 0x8000 && (ph == 6 || ph == 7 || ph == 9); }
static void menu_open(int kind); static int menu_step(u32 k);
static void controls(void)
{
    u32 k = pad(), hit = k & ~pad_was; pad_was = k; int ph = R16_(0xFC0A) >> 8, drive = ph == 6 || ph == 7 || ph == 9;
#ifdef AUTO
    { static u32 n; n++; if (!drive && n % 90 == 60 && !ATTRACT && (ph == 3 || ph == 4)) hit |= K_START; if (n == STOPAT) for (;;) ; }
#endif
#ifdef WIN
    if (ph == 9 && (R16_(0xFE74) >> 8) >= 8 && (R16_(0xFE74) >> 8) <= 16) { a_ram[0x7C0D] = 1; if (a_ram[0x7C27] && a_ram[0x7C27] < 128 && R16_(0xFC60) > 1000) a_ram[0x7C27] = 0; }
#endif
#ifdef FLASH
    { static int n; if (ph == 9 && n < 90) n++, a_ram[0x7CF0] = 0xFF; }
#endif
#ifdef MENUAT                                                   /* test: open the options without a button */
    { static int n; if (++n == 300) menu_open(1), m_at = MENUAT; }
#endif
    if (combo(k)) soft = R16_(0xFC00) & 0x8000 ? 1 : 2; if ((k & K_ABC) == K_ABC) hit &= ~K_START;
    { static int was = -1; if (ph != was) { if (was >= 0 && ph != 9 && ph != 6 && !lp_on) save_now(); was = ph; } }
    { static u32 was; static int chord; u32 h = k & (K_X | K_Y | K_Z), up = was & ~h; was = h;       /* X, Y and Z together: self-driving; X let go alone: figures */
      if (h == (K_X | K_Y | K_Z) && chord < 2) { chord = 2; auto_on ^= 1; note = auto_on ? "AUTO DRIVE ON" : "AUTO DRIVE OFF"; note_t = 60; }
      else if (h & (h - 1) && !chord) chord = 1;
      if (!chord && up & K_X) show_ms ^= 1;
      if (!h) chord = 0; if (note_t) note_t--; }
    if (lp_on) lp_controls(k, hit); else if (menu_) { menu_step(k); k = 0; } else if (hit & K_START) { if (!(R16_(0xFC00) & 0x8000) && !AUTOPLAY) menu_open(1); else if (drive) paused_ = 1; else start_p = 4; }
    int t = k & K_LEFT ? -0x50 : k & K_RIGHT ? 0x50 : 0, d, gas = k & (K_A | K_C), brake = k & K_B;
    int shift = 0, g_v = -1, b_v = -1; driving_ = drive;
#ifdef PLAY                                                     /* test: stick and triggers from a recording, for the qualifying lap */
    { static const s16 rec_[][3] = {
#include "play.inc"
      }; static u32 n; if (ph == 6 && n < sizeof rec_ / 6) { ctl = C_3D; an_x = rec_[n][0]; an_gas = rec_[n][1]; an_br = rec_[n][2]; n++; t = 0; brake = 0; k = 0; auto_on = 0; } }
#endif
    if (drive && ctl == C_3D) {                /* the stick is the wheel, the triggers are the pedals, as far as they are pressed; A and C change gear */
        if (!t || an_x > 12 || an_x < -12) { t = an_x * 72 / 112; t = t > 72 ? 72 : t < -72 ? -72 : t; wheel = t; }
        g_v = an_gas < 12 ? 0 : (an_gas - 12) * 128 / 220; b_v = an_br < 12 ? 0 : (an_br - 12) * 128 / 220; if (g_v > 128) g_v = 128; if (b_v > 128 || brake) b_v = 128;
        shift = k & K_C ? 1 : k & K_A ? -1 : 0; k &= ~(K_L | K_R);
    } else if (drive && ctl == C_WHEEL) {      /* the paddles behind the wheel change gear: left down, right up */
        t = an_x * 72 / 112; t = t > 72 ? 72 : t < -72 ? -72 : t; wheel = t; shift = k & K_DOWN ? 1 : k & K_UP ? -1 : 0;
    }
    else if (drive && ctl == C_STICK) { if (!t || an_x > 8 || an_x < -8) { t = an_x * 72 / 112; t = t > 72 ? 72 : t < -72 ? -72 : t; wheel = t; } }
    if (auto_on && drive) shift = 0, g_v = b_v = -1; if (auto_on && drive) wheel = t = ad_drive(&gas, &brake, &shift); ad_rivals(auto_on && ph == 9);
    if (ph == 4) {                           /* choosing the gearbox: one step for each press, and all the time you like */
        if (!was4) sel_ = 0; was4 = 1; if (hit & K_LEFT && sel_) sel_--; if (hit & K_RIGHT && sel_ < 2) sel_++;
        t = sel_ == 2 ? 0x48 : sel_ ? 0x20 : -0x18;
        if (!lp_on && a_ram[0x7020] == 8) { W16_(0xFE86, 300); memset(a_tile + 0x10176, 0, 4); memset(a_tile + 0x101F6, 0, 4); }
    } else was4 = 0;
#ifdef ADDBG
    { static char nb[64]; char *p = str(nb, "G"); p = num(p, gas != 0, 1); p = str(p, " B"); p = num(p, brake != 0, 1); p = str(p, " S"); p = num(p, R16_(0xFC60), 5); p = str(p, " "); p = hex(p, R16_(0xFE40), 4); *p++ = ' '; p = hex(p, R16_(0xFE44), 4); *p++ = ' '; p = hex(p, R16_(0xF260), 4); *p++ = ' '; p = hex(p, R16_(0xFC9A), 4); *p++ = ' '; hex(p, R16_(0xE014), 4); note = nb; note_t = 9; }
#endif
    d = t - wheel; int m = t ? 10 : 14; wheel += d > m ? m : d < -m ? -m : d;             /* a pad has no half-way: ease the wheel over */
    a_ram[0x7E3A] = 0x80 + wheel; a_ram[0x7E3E] = g_v >= 0 ? 0x38 + g_v : gas ? 0xB8 : 0x38; a_ram[0x7E42] = b_v >= 0 ? (b_v ? 0x28 + b_v : 0) : brake ? 0xA8 : 0;
    u32 io = 0xFF; if (start_p) { if (start_p > 2) io &= ~8; start_p--; }
    if (k & K_R || shift > 0) io &= ~0x20; if (k & K_L || shift < 0) io &= ~0x10;
    a_io[0] = io; a_io[1] = 0xFF; a_io[3] = lp_dips(); a_io[2] = 0;   /* coin switch A at zero: the arcade's own free play */
}
static void ticks60(void)                 /* the arcade's two frame interrupts */
{
    u32 s = g_sp; a_ram[0x7E00] = 1;           /* on the arcade a step always starts so: in a flash the first interrupt sets the background grey, the second sets it black again */
    for (int i = 0; i < 2; i++) { g_sp = 0xFFFFBE00; arcade_run(0x7A8A); u32 q = s_sp; s_sp = 0x2A3F74; sub_run(0x30D2); s_sp = q; }
    g_sp = s;
}

/* ---------- records and settings, kept in the Saturn's own save memory ----------
   The arcade keeps them in battery memory: settings and best lap at FFFF8000 (check word, 30 bytes, spare copy at 8020),
   the ranking at FFFF8200 (check word, 140 bytes, spare copy at 828E). It checks and repairs both itself when it starts. */
static u32 bup_lib[4096], bup_work[2078];
static u8 saved[192] __attribute__((aligned(4)));
static int save_ok, save_err = 1, demo_sound;      /* save_err: 0 fine, 1 not available, others as the library gives them */
typedef struct { char name[12], comment[11]; u8 lang; u32 date, size; u16 blocks; } bupdir_t;
#define BUPF(n) ((int (*)(u32, ...))R32(R32(0x06000354) + (n) * 4))
static u32 quiet(void) { u32 sr; __asm__("stc sr,%0" : "=r"(sr)); __asm__ volatile("ldc %0,sr" : : "r"(sr | 0xF0)); R16(0xFFFFFE80) = 0xA51F; smpc(0x1A); return sr; }
static void unquiet(u32 sr) { smpc(0x19); R16(0xFFFFFE80) = 0x5A00; if (watching) R16(0xFFFFFE80) = 0xA53F; __asm__ volatile("ldc %0,sr" : : "r"(sr)); }
static u32 check_word(const u8 *p, int n) { u32 v = 3; while (n--) { v ^= p[0] << 8 | p[1]; p += 2; v = v & 1 ? v >> 1 ^ 0x8810 : v >> 1; } return v; }
static void save_pack(u8 *b) { memset(b, 0, 192); b[0] = 'S'; b[1] = 'M'; b[2] = 1; b[3] = opt_flags(); memcpy(b + 16, a_ram, 26); memcpy(b + 48, a_ram + 0x200, 142); u32 v = check_word(b, 96); b[4] = v >> 8; b[5] = v; }
static void save_init(void)               /* before the arcade starts: its battery memory is empty at this point */
{
    u32 f = R32(0x06000358); u16 conf[6] = { 0 }; if (!f || f & 1 || (f >= 0x80000 && (f < 0x06000000 || f >= 0x06004000))) return;
    u32 sr = quiet(); ((void (*)(u32 *, u32 *, u16 *))f)(bup_lib, bup_work, conf); u32 st[6] = { 0 }; int r = BUPF(3)(0, 192, st); unquiet(sr);
    if (r) { save_err = r; return; }
    save_ok = 1; save_err = 0; sr = quiet(); r = BUPF(5)(0, "SMGP_ARCADE", saved); unquiet(sr);
    u32 v = saved[4] << 8 | saved[5]; saved[4] = saved[5] = 0;
    if (r || v != check_word(saved, 96) || saved[0] != 'S' || saved[1] != 'M' || saved[2] != 1) { memset(saved, 0, 192); return; }
    memcpy(a_ram, saved + 16, 26); { u32 v = check_word(a_ram + 2, 15); a_ram[0] = v >> 8; a_ram[1] = v; } memcpy(a_ram + 0x20, a_ram + 2, 30); memcpy(a_ram + 0x200, saved + 48, 142); memcpy(a_ram + 0x28E, a_ram + 0x202, 140); opt_set(saved[3]); diff_set(diff); saved[4] = v >> 8; saved[5] = v;
}
static int same(const u8 *a, const u8 *b) { for (int i = 2; i < 192; i++) if (a[i] != b[i] && (i < 16 || i > 17)) return 0; return 1; }
static void save_now(void)
{
    static u8 b[192] __attribute__((aligned(4))); if (!save_ok) return; save_pack(b); if (same(b, saved)) return;
    bupdir_t d; memset(&d, 0, sizeof d); memcpy(d.name, "SMGP_ARCADE", 12); memcpy(d.comment, "S.MONACOGP", 11); d.lang = 1; d.size = 192; d.date = 24717600;
    u32 sr = quiet(); int r = BUPF(4)(0, &d, b, 0); unquiet(sr); save_err = r; if (!r) memcpy(saved, b, 192);
}
static cmd_t page[700];
static void page_begin(void)
{
    for (u32 w = vb_n; q_state && (u32)vb_n - w < 100; ) look(); while (v1_busy) look();
    sound_mute(1);
}
static void page_end(void)
{
    pad_was = ~0u; paused_ = menu_ = 0; sound_mute(0); memset(&tot, 0, sizeof tot); misses = loads = load_b = cmds_max = 0;
    upload(list[cur], ncmd[cur]); tile_rows(); flip(); V2(0x20) = 7; last_vb = t_start = ticks();
}
/* ---------- menus: 1 options, over the running title; 5 pause, over the stopped picture; 6 waiting for the other console. 2, 3 and 4 ask wait_frame to start, close or link ---------- */
static u32 m_old, m_abc; static int m_s;
static void menu_open(int kind)
{
    m_r0 = 9; m_r1 = kind == 5 ? 18 : 24; m_x0 = kind == 5 ? 8 : 2; m_x1 = 40 - m_x0;
    menu_ = kind; m_at = 0; m_dirty = m_s = 1; m_old = ~0u; m_abc = 0; st_on = 0;
}
static COLD void menu_close(void) { menu_ = 0; for (int r = 0; r < 28; r++) d_row[512 + r] = 1; }
static COLD u32 menu_keys(u32 k)          /* A, B and C count when they are let go, so that all of them with Start can mean something else */
{
    u32 hit = k & ~m_old & ~K_ABC; if (!(k & K_START) && !m_s) hit |= m_abc & ~k;
    m_abc = k & K_START ? 0 : (m_abc | (k & ~m_old)) & k & K_ABC; m_s = (k & K_START) != 0; m_old = k; return hit;
}
static COLD cmd_t *panel(cmd_t *c)
{
    static const char edge[] = "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@"; const char *e = edge + 36 - (m_x1 - m_x0); int x = m_x0 * 8, y = m_r0 * 8, y1 = m_r1 * 8;
    c = box(c, x, y, m_x1 * 8 - 1, y1 - 1, 4); c = put(c, x, y, e, 0); c = put(c, x, y1 - 8, e, 0);
    if (menu_ < 6) { int b = (menu_ == 5 ? 13 : 11) * 8 + m_at * 16; c = box(c, x + 8, b - 4, m_x1 * 8 - 9, b + 11, 3); }
    return c;
}
static COLD void m_line(int r, const char *s, int col) { int n = 0; while (s[n]) n++; m_put(r, (40 - n) >> 1, s, col); }
static COLD void m_row(int r, int i, const char *name, const char *v)
{
    int x = m_x0 + 3, y = m_x1 - 13, on = m_at == i, col = on ? 2 : 1; m_put(r, x, name, col);
    if (v) { if (on) m_put(r, y, "<", col), m_put(r, y + 9, ">", col); m_put(r, y + 2, v, col); }
}
/* The sound test: what the arcade's sound program plays by itself. Left and right choose, A or C plays. */
static const struct { u8 cmd; char name[19]; } st_tab[] = { { 0x7F, "SILENCE" }, { 0x86, "TITLE" }, { 0x81, "TRANSMISSION" }, { 0x85, "BEFORE THE RACE" }, { 0x84, "RACE WON" }, { 0x83, "FINAL RESULT" }, { 0x82, "RANKING" },
    { 0x87, "MUSIC 7" }, { 0x88, "MUSIC 8" }, { 0x95, "CHOSEN" }, { 0x91, "RED LIGHTS" }, { 0x92, "GREEN LIGHTS" }, { 0x94, "CHECKPOINT" } };
#define ST_N 13
#define ST_ALL (ST_N + 11 + 22)
static COLD const char *st_name(void)
{
    static char b[24]; if (st_at < ST_N) return st_tab[st_at].name; int i = st_at - ST_N;
    *num(str(b, i < 11 ? "CRASH" : "VOICE"), i < 11 ? i + 1 : i - 10, 3) = 0; return b;
}
static COLD void st_play(void)            /* a tune wants silence first, as on the arcade */
{
    int i = st_at - ST_N, c = i < 0 ? st_tab[st_at].cmd : i < 11 ? 0xA0 + i : 0xE0 + i - 11; st_on = 1;
    if (c < 0x90) st_cmd = 0x7F, st_next = c == 0x7F ? 0 : c; else st_cmd = c, st_next = 0;
}
static COLD void menu_text(void)
{
    static const char *const dn[3] = { "EASY", "MEDIUM", "ARCADE" }, *const dt[3] = { "MORE TIME, MUCH SLOWER RIVALS", "A LITTLE MORE TIME, SLOWER RIVALS", "THE ORIGINAL ARCADE SETTINGS" };
    m_dirty = 0; for (int r = m_r0; r < m_r1; r++) for (int x = m_x0; x < m_x1; x++) m_put(r, x, " ", 1);
    if (menu_ == 5) { m_line(11, "PAUSE", 1); m_row(13, 0, "RESUME", 0); m_row(15, 1, "EXIT", 0); return; }
    if (menu_ == 6) return;
    static char info[40]; char *p; const char *t; p = num(str(info, "SOUND "), st_at, 2);
    m_row(11, 0, "START GAME", 0); m_row(13, 1, "DIFFICULTY", dn[diff]); m_row(15, 2, "LINK PLAY", 0); m_row(17, 3, "ANALOG CONTROLS", an_off ? "OFF" : "ON"); m_row(19, 4, "SOUND TEST", info + 6);
    if (m_at == 0) t = ctl == C_3D ? "STICK, TRIGGERS, A C GEARS" : ctl == C_WHEEL ? "A OR C GAS, B BRAKE" : "A OR C GAS, B BRAKE, L R GEARS";
    else if (m_at == 1) t = dt[diff]; else if (m_at == 2) t = "RACE A FRIEND ON A SECOND SATURN";
    else if (m_at == 4) t = st_name();
    else if (dev < C_3D) t = dev ? "THIS PAD SENDS NO ANALOG" : "NO CONTROLLER FOUND";
    else { static char live[40]; p = str(live, dev == C_3D ? "3D PAD " : dev == C_WHEEL ? "WHEEL " : "STICK "); p = str(p, an_x < 0 ? "LEFT" : "RIGHT"); p = num(p, an_x < 0 ? -an_x : an_x, 4);
        if (dev == C_3D) { p = num(str(p, " GAS"), an_gas, 4); p = num(str(p, " BRAKE"), an_br, 4); } *p = 0; t = live; }
#ifdef PADRAW                                                   /* test: what the controller chip answered */
    static char rw[40]; char *q = rw; for (int i = 0; i < 10; i++) q = hex(q, p_raw[i], 2); *q++ = ' '; q = hex(q, R8(0x20100061), 2); *q++ = ' '; q = hex(q, SMPC_SF, 2); *q++ = '0' + p_asked; *q = 0; t = rw;
#endif
    m_line(21, t, 1);
}
static COLD int menu_step(u32 k)          /* one look at the pad; says whether something changed */
{
    u32 hit = menu_keys(k); int last = menu_ == 5 ? 1 : 4, s = hit & K_LEFT ? -1 : hit & (K_RIGHT | K_A | K_C) ? 1 : 0;
    if (menu_ == 1) {                      /* the title waits for the menu, and any other page of the demonstration makes way for it */
        if (AB(0xFC0A) != 3) { AB(0xFE70) = 3; AB(0xFC0B) = 0xFF; } else if (AB(0xFE74) > 4) { AB(0xFE70) = 3; AB(0xFC0B) = AB(0xFE72) = 0xFF; } else if (AB(0xFE74) == 4 && AW(0xFE84) < 60) ASET(0xFE84, 60);
        static int held; held = k & (K_LEFT | K_RIGHT) && m_at == 4 ? held + 1 : 0; if (held > 12 && held % 3 == 0) hit |= k & (K_LEFT | K_RIGHT), s = k & K_LEFT ? -1 : 1;
        if (m_at == 3) m_dirty = 1;        /* live values */
    } else if (menu_ != 5) return 0;
    if (!hit) return 0;
    m_dirty = 1;
    if (hit & K_UP) m_at = m_at ? m_at - 1 : last; else if (hit & K_DOWN) m_at = m_at < last ? m_at + 1 : 0;
    else if (menu_ == 5) { if (hit & (K_START | K_B) || (!m_at && hit & (K_A | K_C))) menu_ = 3; else if (hit & (K_A | K_C)) soft = 1; }
    else if (hit & K_B) menu_ = 3;
    else if (m_at == 2 ? hit & (K_START | K_A | K_C) : hit & K_START || (!m_at && hit & (K_A | K_C))) menu_ = m_at == 2 ? 4 : 2;
    else if (s && m_at == 1) { diff += s; diff = diff < 0 ? 2 : diff > 2 ? 0 : diff; }
    else if (s && m_at == 3 && (dev < C_3D || hit & (K_A | K_C))) an_off ^= 1;      /* turning the stick here only moves the numbers */
    else if (m_at == 4 && hit & (K_A | K_C)) st_play(); else if (s && m_at == 4) st_at = (st_at + s + ST_ALL) % ST_ALL;
    return 1;
}
static COLD void menu_done(void)          /* start, close or link: the game stands still for this */
{
    int was = menu_; diff_set(diff); page_begin();
    if (was == 4) { menu_ = 6; m_r0 = 8; m_r1 = 25; m_dirty = 1; link_page(); if (soft) return; }
    menu_close(); save_now(); page_end(); if (was == 3 && st_on) st_cmd = 0x7F, st_next = 0; if (was == 2) start_p = 4; else if (was == 4) { menu_open(1); m_at = 2; }
}
#include "linkplay.h"
static int lp_dips(void) { return lp_on ? 0x7F & ~(8 | lp_me) : 0x7F; }   /* the arcade's switches: the upright cabinet, whose sound board plays the music too; two machines, and which one this is */
static COLD void pause_page(void)         /* the last picture is drawn again with the panel on top */
{
    int n = ncmd[cur] - 1; page_begin(); menu_open(5); soft = 0;
    while (menu_ == 5 && !soft) {
        cmd_t *c = panel(page); c->ctrl = 0x8000; c++; menu_text(); upload(list[cur], n); upload_at(n, page, c - page); vb_in(); colours(); flip();
        do { vb_in(); vb_out(); u32 k = pad(); if (combo(k)) soft = 1; else if (menu_step(k)) break; } while (!soft);
    }
    if (soft) return;
    menu_close(); page_end(); save_now();
}
static void report(const char *what, u32 pc, u32 pr, u32 x);
static u32 prof[5];
/* 50 Hz, 30-picture mode: a finished picture is handed over here and the blanking interrupts show it, so the next step can start at once.
   Its drawing list goes to the half of the list memory that is not being drawn (at 1 or at LISTB + 1). */
#define REARM() (R32(0x25FE00A0) = 0xBFFF, R32(0x25FE00A0) = 0xBFFC)
void vbin_c(void)                         /* blanking starts: show the finished picture, if there is one */
{
    SCU_IST = ~1u; REARM(); vb_n++;
    if (q_state == 1 && (int)(vb_n - q_last) >= 2) { look(); if (v1_busy) return; if (q_list) { V1(TVMR) = 8; V1(FBCR) = 3; } put_in_place(); q_last = vb_n; q_state = 2; return; }
}
void vbout_c(void) { SCU_IST = ~2u; REARM();
    if (q_state == 2) { if (q_list) { u32 y; do { V2(2); y = V2(0x0A) & 0x3FF; } while (y < 2 || y > 200); V1(TVMR) = 0; jump(q_at); kick(); } q_state = 0; }
    pad_ask();
}
/* The game always makes 30 steps a second. At 50 Hz a picture lasts 40 ms, so some pictures get two steps, or three after a long delay. */
#define STEP_US 33367
#ifdef HIST
static int didskip, debt_show, hist[8];
#endif
static void soft_reset(void);
static int plan(int fields)               /* how many steps the next picture needs */
{
    debt += fields * 20000 - STEP_US; if (debt > 6 * STEP_US) debt = 6 * STEP_US;
    if (debt >= STEP_US) { debt -= STEP_US; skip = 1; if (debt >= 3 * STEP_US) { debt -= STEP_US; skip = 2; } } else if (debt < -STEP_US) debt = -STEP_US;
    return fields;
}
static int hand_over(void)
{
    screen(); prepare(); q_list = fresh_list != 0;
    if (fresh_list) { fresh_list = 0; cur ^= 1; while (v1_busy && q_at != 1 && q_at != LISTB + 1) look(); int at = q_at == LISTB + 1 ? 1 : LISTB + 1; upload_at(at, list[cur], ncmd[cur]); q_at = at; }
    int due = vb_n + 1; if (due < q_last + 2) due = q_last + 2; int f = due - q_due; q_due = due; if (f < 0 || f > 12) f = 2;
    q_state = 1; last_vb = ticks(); plan(f); return f;
}
void wait_frame(void)
{
    tot_t *t = &tot; int fields;
#ifdef HIST
    if (skip) didskip = 1;
#endif
    if (skip) { skip--; lp_receive(); sub_finish(); lp_exchange(); controls(); ticks60(); look(); fresh_list = 0; off = 0; return; }
    u16 t0 = ticks(); prof[0] = (u16)(t0 - t_start); lp_receive(); u16 t0b = ticks(); sub_finish(); u32 waited = (u16)(ticks() - t0b); lastsub = two ? SHARED(sub_t) : waited; look();
    prof[1] = waited; u16 t2 = ticks(); lp_exchange(); controls(); ticks60(); prof[2] = (u16)(ticks() - t2); look(); int as = pal && watching; for (u32 w = vb_n; q_state && (u32)vb_n - w < 100; ) look();
    t2 = ticks(); tile_rows(); prof[3] = (u16)(ticks() - t2); look();
    if (off) { int nx = cur ^ 1; cmd_t *c = head(list[nx]); c->ctrl = 0x8000; c++; ncmd[nx] = c - list[nx]; fresh_list = 1; off = 0; }
    lastcpu = (u16)(ticks() - t_start);
    if (as) {
        if (!v1_busy) lastv1 = (u16)(t_end - t_kick);
        fields = hand_over(); t->frames++; t->fields += fields; t->slow += fields > 2; t->v1 += lastv1; if (lastv1 > t->v1max) t->v1max = lastv1;
        t->cpu += lastcpu; if (lastcpu > t->cpumax) t->cpumax = lastcpu; t->sub += lastsub; if (lastsub > t->submax) t->submax = lastsub;
#ifdef HIST
        { static u16 h_[2][6]; h_[didskip][fields > 5 ? 5 : fields]++; for (int i = 0; i < 4; i++) hist[i] = h_[0][i + 2], hist[i + 4] = h_[1][i + 2]; } didskip = 0;
#endif
        goto done;
    }
    while (v1_busy) look();
    lastv1 = (u16)(t_end - t_kick); vb_in(); static u32 seen_; for (u16 w = ticks(); SHARED(vb_n) == seen_ && (u16)(ticks() - w) < 600; ) ;     /* the timer wraps after 73 ms, so count the blanking interrupts */
    u32 v = SHARED(vb_n); fields = v - seen_; if (fields < 2) { vb_in(); for (u16 w = ticks(); SHARED(vb_n) == v && (u16)(ticks() - w) < 600; ) ; v = SHARED(vb_n); fields = 2; } seen_ = v; if (fields > 12) fields = 2;
#ifdef HIST
    { static u16 h_[2][6]; h_[didskip][fields > 5 ? 5 : fields]++; debt_show = debt; for (int i = 0; i < 4; i++) hist[i] = h_[0][i + 2], hist[i + 4] = h_[1][i + 2]; } didskip = 0;
#endif
    if (pal) plan(fields);
    if (fresh_list) { V1(TVMR) = 8; V1(FBCR) = 3; }
    screen(); scroll(); colours(); vb_out(); V1(TVMR) = 0;
     t->frames++; t->fields += fields; t->slow += fields > 2; t->v1 += lastv1; if (lastv1 > t->v1max) t->v1max = lastv1;
    t->cpu += lastcpu; if (lastcpu > t->cpumax) t->cpumax = lastcpu; t->sub += lastsub; if (lastsub > t->submax) t->submax = lastsub;
    if (fresh_list) { fresh_list = 0; cur ^= 1; upload(list[cur], ncmd[cur]); kick(); }
done:
    if (show_ms && !(t->frames & 7)) {
        char *p = str(fig[0], "FPS"); p = dec(p, (pal ? 5000u : 5994u) / 10 / fields, 5); p = str(p, " DRAW"); p = dec(p, us(lastv1) / 100, 5); p = str(p, " CPU"); p = dec(p, us(lastcpu) / 100, 5);
        p = str(fig[1], "SECOND"); p = dec(p, us(lastsub) / 100, 5); p = str(p, " LIST"); p = dec(p, us(build_t) / 100, 5); p = str(p, " SPR"); p = num(p, nspr, 4); p = str(p, " LATE"); num(p, t->slow, 4);
#ifdef HIST
        p = fig[2]; for (int i = 0; i < 8; i++) p = num(p, hist[i], 5); *p = 0; static char junk[80]; p = str(junk, "");
#else
        p = fig[2];
#endif
        p = str(p, two ? "2CPU" : "1CPU"); p = str(p, " MAIN"); p = dec(p, us(prof[0]) / 100, 5); p = str(p, " W"); p = dec(p, us(prof[1]) / 100, 4); p = str(p, " INT"); p = dec(p, us(prof[2]) / 100, 4); p = str(p, " T"); p = dec(p, us(prof[3]) / 100, 4); p = num(p, t_over, 4);
    }
    if (!soft && paused_) pause_page(); else if (!soft && menu_ > 1) menu_done();
    if (soft) soft_reset();
    t_start = ticks();
}

/* ---------- start-up ---------- */
static u32 done_, total_, slave_was;
static void bar(void)
{
    static u32 last; u32 w = (done_ + pos) * 200 / DATA_SECTORS; if (w == last) return; last = w;
    cmd_t *c = head(page); c = put(c, 116, 100, "LOADING", 1); c = box(c, 58, 116, 262, 124, 2); c = box(c, 60, 118, 60 + w, 122, 0x21); c->ctrl = 0x8000; c++; show(page, c - page);
}
static void halt(const char *s, u32 v)
{ char b[64], *p = str(b, s); *p++ = ' '; hex(p, v, 8); for (;;) { cmd_t *c = head(page); c = put(c, 8, 100, b, 2); p = str(b + 40, "CD "); p = hex(p, cr[0], 4); *p++ = ' '; hex(p, CD(HIRQ), 4); c = put(c, 8, 112, b + 40, 0); c->ctrl = 0x8000; c++; show(page, c - page); } }
static void report(const char *what, u32 pc, u32 pr, u32 x);
static void stuck(int where) { PURGE(); if (fault[0]) report("SECOND CPU ERROR", fault[0], fault[1], 0); report("SECOND CPU STOPPED", where, 0, 0); }
static void get(u32 at, void *d, u32 n)
{ for (int t = 0;; t++) { if (cd_read(at, d, n)) break; if (t == 3) halt("DISC READ FAILED", at << 8 | cd_step); cd_setup(); } done_ += (n + 2047) / 2048; pos = 0; }
#ifdef TRACE_CD
static void dbg(u32 v) { static char b[16][40]; static int n; if (n >= 16) return; char *p = hex(b[n++], v, 2); *p++ = ' '; p = hex(p, cr[0], 4); *p++ = ' '; p = hex(p, cr[1], 4); *p++ = ' '; p = hex(p, cr[2], 4); *p++ = ' '; p = hex(p, cr[3], 4); *p++ = ' '; hex(p, CD(HIRQ), 4);
    cmd_t *c = head(page); for (int i = 0; i < n; i++) c = put(c, 8, 8 + i * 9, b[i], 0); c->ctrl = 0x8000; c++; show(page, c - page); }
#endif
const volatile u32 data_lba[4] __attribute__((aligned(16))) = { 0x534D4750, 0x4C424121, 0, 0 };     /* the disc builder writes where DATA.BIN starts */

/* crash reports: a processor error, or the game standing still for two seconds, puts the place on the screen */
extern void nmi_entry(void), exc_entry(void), wdt_entry(void), vbin_entry(void), vbout_entry(void); static u32 vectors[128];
static void leave(void);
static void report(const char *what, u32 pc, u32 pr, u32 x)
{
    char b[3][48], *p; str(b[0], what); p = str(b[1], "AT "); p = hex(p, pc, 8); p = str(p, " FROM "); hex(p, pr, 8);
    p = str(b[2], "PHASE "); p = hex(p, R16_(0xFC0A), 4); p = str(p, " BAD "); p = hex(p, bad_at, 6); p = str(p, " X "); hex(p, x, 8);
    char r[2][48]; p = r[0]; for (int i = 2; i < 6; i++) { p = hex(p, fault[i], 8); *p++ = ' '; } *p = 0; p = r[1]; for (int i = 6; i < 10; i++) { p = hex(p, fault[i], 8); *p++ = ' '; } *p = 0;
    R16(0xFFFFFE80) = 0xA500; V2(0x20) = 0; for (volatile int i = 0; i < 100000; i++) ;
    for (nmi_ = 0;;) { if (nmi_) leave(); cmd_t *c = head(page); for (int i = 0; i < 3; i++) c = put(c, 8, 90 + i * 12, b[i], i == 0); c = put(c, 8, 126, r[0], 0); c = put(c, 8, 138, r[1], 0); c->ctrl = 0x8000; c++; show(page, c - page); }
}
void exc_c(u32 pc, u32 pr, u32 sp) { report("PROCESSOR ERROR", pc, pr, *(u32 *)(sp + 8)); }
void wdt_c(u32 pc, u32 pr)
{
    static u32 seen, n; (void)R8(0xFFFFFE80); R16(0xFFFFFE80) = 0xA53F;
    if (paused_ || menu_ || seen != tot.frames) { seen = tot.frames; n = 0; } else if (++n > 40) { R16(0xFFFFFE80) = 0xA500; report("STOPPED", pc, pr, 0); }
}
static void watch(void)
{
    R32(0x25FE00A0) = 0xBFFF; for (int i = 0; i < 128; i++) vectors[i] = (u32)exc_entry; vectors[11] = (u32)nmi_entry; vectors[0x78] = (u32)wdt_entry; vectors[0x40] = (u32)vbin_entry; vectors[0x41] = (u32)vbout_entry; link_vectors(vectors);
    R16(0xFFFFFEE4) = 0x7879; R16(0xFFFFFEE2) = 0x00F0; set_vbr(vectors); R16(0xFFFFFE80) = 0xA53F; watching = 1;
    smpc(0x19);                             /* the reset button may interrupt */
    R16(0xFFFFFEE0) = 0x0001;               /* interrupt numbers come from the SCU */
    R32(0x25FE00A4) = ~3u; __asm__ volatile("ldc %0,sr" : : "r"(0xD0)); R32(0x25FE00A0) = 0xBFFC;
}

static void play(void)                    /* the arcade's program, from its reset address */
{
    V2(0x20) = 7; last_vb = t_start = ticks(); arcade_run(0x99E6); V2(0x20) = 0; halt("GAME STOPPED", bad_at);
}
static void again(void)                   /* back to the title: everything is still in memory, so only the arcade's own memory is cleared, except its battery memory */
{
    memset(a_tile, 0, 0x11000); memset(a_ram + 0x400, 0, 0x14000 - 0x400); memset(a_sub + 0x3A00, 0, 0x600); memset(a_io, 0xFF, 8); a_io[2] = 0; a_io[3] = lp_dips();
    for (int i = 0; i < (int)sizeof d_row; i++) d_row[i] = 1;
    t_full = 1; SHARED(f_go) = 0; SHARED(f_done) = 0; SHARED(f_ready) = 0; SHARED(f_alive) = 0; turned = fresh_list = off = skip = debt = start_p = menu_ = paused_ = note_t = soft = wheel = 0; was4 = 0; st_cmd = st_next = st_on = 0; pad_was = ~0u;
    snd_n = 0; snd_head = 0; sub_begin(); sound_on(); sound_mute(0); g_sp = 0xFFFFBF00; play();
}
/* Leaving the game. The Saroo's firmware starts its menu from the cartridge when the console starts, so with a Saroo the whole console is
   restarted (SMPC command 0D). Without one the boot ROM's CD player is opened through its vector at 0600026C, as Sega's own library does. */
static void leave(void)
{
    static const char id[] = "SAROO"; u32 v = R32(0x0600026C); int cart = (v >> 24 & 0xDF) == 2;
    for (int i = 0, same_ = 1; i < 5; i++) { if (R8(0x22000060 + i) != id[i]) same_ = 0; if (i == 4 && same_) cart = 1; }
    smpc(3); smpc(7); R16(0xFFFFFE80) = 0xA500; R16(0xFFFFFEE2) = 0; R16(0xFFFFFE60) = 0; R8(0xFFFFFE02) = 0; R16(0xFFFFFEE0) = 0; R32(0x25FE00A0) = 0xBFFF; R32(0x26000250) = slave_was;
    if (!cart && v && !(v & 1) && (v < 0x80000 || (v >= 0x06000000 && v < 0x06004000))) { smpc(0x19); set_vbr((u32 *)0x06000000); __asm__ volatile("ldc %0,sr" : : "r"(0xF0)); PURGE(); ((void (*)(void))v)(); }
    p_hold = 1; while (R8(0x20100063) & 1) ; R8(0x20100063) = 1; R8(0x2010001F) = 0x0D; for (;;) ;
}
extern void go_fresh(u32 sp, void (*f)(void));
static COLD void restart(void)                 /* also the way into and out of a linked game */
{
    watching = 0; R16(0xFFFFFE80) = 0xA51F; page_begin(); V2(0x20) = 0;
    { cmd_t *c = head(page); if (lp_why) { c = box(c, 0, 0, 319, 223, 2); c = put(c, 40, 100, lp_why, 1); } c->ctrl = 0x8000; c++; show(page, c - page); show(page, c - page); if (lp_why) for (int i = 0; i < 150; i++) vb_in(); lp_why = 0; }
    smpc(3); smpc(7); R16(0xFFFFFE80) = 0x5A00; R16(0xFFFFFE80) = 0xA53F; watching = 1;
    go_fresh(0x060FFF00, again);          /* a real call: after an asm jump and __builtin_unreachable, gcc drops the stores made before it */
}
static void soft_reset(void)
{
    if (soft == 2) { watching = 0; R16(0xFFFFFE80) = 0xA51F; page_begin(); V2(0x20) = 0; cmd_t *c = head(page); c->ctrl = 0x8000; c++; show(page, c - page); save_now(); leave(); }
    page_begin(); save_now(); restart();
}

int main(void)
{
    slave_was = R32(0x26000250);
    R8(0xFFFFFE92) = 0; R8(0xFFFFFE92) = 0x10; R8(0xFFFFFE92) = 1;     /* cache on */
    init_video(); V2(0x112) = 0; V2(0x114) = V2(0x116) = V2(0x118) = 0x101; V2(0x110) = 0; V2(0) = 0x8000;      /* a colour offset of -255 makes the whole picture black while the arcade's screen is off */
    pal = V2(4) & 1; vb_in(); u16 a = ticks(); vb_in(); vb_in(); vb_in(); frame_ticks = (u16)(ticks() - a) / 3;
    disc_at = data_lba[2]; progress = bar; done_ = DATA_SECTORS / 200 + 1; bar(); done_ = 0;
    if (!cd_setup()) halt("CD SET-UP FAILED", cr[0]);
    sound_off(); get(ART_AT, (void *)ART, ART_LEN);
    get(MROM0_AT, (void *)MROM, MROM0_LEN); get(MROM1_AT, (void *)(MROM + 0x30000), MROM1_LEN);
    get(SROM0_AT, (void *)SROM, SROM0_LEN); get(SROM1_AT, (void *)(SROM + 0x20000), SROM1_LEN);
    u8 *t = (u8 *)ART + (ART_LEN + 3) / 4 * 4; get(TILE_AT, t, TILE_LEN);
    for (int i = 0; i < 8; i++) {          /* all 8192 background tiles, straight into VDP2 memory */
        u32 n = *(u32 *)t; if (unpack(a_tile, t + 4) != 32768) halt("TILES DAMAGED", i);
        const u32 *q = (const u32 *)a_tile; volatile u32 *d = (volatile u32 *)(VDP2V + i * 32768); for (int k = 0; k < 8192; k++) *d++ = *q++;
        t += 4 + (n + 3) / 4 * 4;
    }
    get(Z80_AT, (void *)(SNDRAM + 0x10000), Z80_LEN); get(PCM_AT, (void *)(SNDRAM + 0x20000), PCM_LEN);
    memset(a_tile, 0, 0x11000); memset(a_ram, 0, 0x14000); memset(a_io, 0xFF, 8); a_io[2] = 0; a_io[3] = lp_dips();
    for (int y = 0; y < 224; y++) R16(BACK_TAB + y * 2) = 0x8000;
    
#ifdef SNDTEST
    { extern const u8 d_pk[]; sound_on(); for (int f = 0; f < 2560; f++) { for (int i = 0; i < 11; i++) sound_byte(d_pk[f * 11 + i]); vb_in(); }
      char b[64], *q = str(b, "STEPS"); q = num(q, MAIL(4), 6); q = str(q, " LATE"); q = num(q, MAIL(2), 6); q = str(q, " ERR"); q = num(q, MAIL(5), 6); halt(b, 0); }
#endif
    memcpy((u8 *)MROM + 0x193B8, "PUSH LEFT OR RIGHT", 18); save_init(); sub_begin(); sound_on(); g_sp = 0xFFFFBF00;
#ifdef AUTO
    auto_on = 1; show_ms = !NOFIG;
#endif
    R8(0x2010007D) = 0; R8(0x2010007F) = 0; R8(0x20100079) = 0; R8(0x2010007B) = 0;      /* the controller chip works both ports */
    watch(); play();
    return 0;
}
