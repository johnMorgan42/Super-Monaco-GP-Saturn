/* Memory map for the translated arcade code, Saturn version. */
#include "arcade.h"
u8 a_io[8]; u32 g_d0, g_d1, g_a5, g_sp, s_sp;
u8 d_row[544], d_col[512]; u16 a_road[1536];
typedef struct { s16 mu[2]; u16 dv[6]; } chip_t;
static chip_t mc, sc; static u32 zero;
static inline s32 divide32(s32 n, s32 b) { *(volatile s32 *)0xFFFFFF00 = b; *(volatile s32 *)0xFFFFFF04 = n; return *(volatile s32 *)0xFFFFFF04; }
static u32 c_r(chip_t *c, u32 a)
{
    if (!(a & 0x4000)) { s32 p; switch (a & 6) { case 0: return (u16)c->mu[0]; case 2: return (u16)c->mu[1]; case 4: p = c->mu[0] * c->mu[1]; return (u32)p >> 16; default: p = c->mu[0] * c->mu[1]; return p & 0xFFFF; } }
    return c->dv[a >> 1 & 7];
}
static void c_w(chip_t *c, u32 a, u32 v)
{
    if (!(a & 0x4000)) { if (!(a & 4)) c->mu[a >> 1 & 1] = v; return; }
    if ((a >> 1 & 3) < 3) c->dv[a >> 1 & 3] = v;
    if (a & 0x10) {
        s32 n = (s32)((u32)c->dv[0] << 16 | c->dv[1]), q, r, b = (s16)c->dv[2];
        if (!b) q = n; else if (b == -1) q = n == (s32)0x80000000 ? n : -n; else q = divide32(n, b);
        r = (s32)((u32)n - (u32)q * (u32)b);
        c->dv[4] = q < -32768 ? -32768 : q > 32767 ? 32767 : q; c->dv[5] = r;
    }
}
static u8 *odd(u32 a, int wr, u32 v)
{
    zero = 0;
    if (!wr && a >= 0x150000 && a < 0x150008) return a_io + (a >> 1 & 3);
    if (wr && a == 0xE8017) sound_byte(v);
    else if (!((a >= 0xE8000 && a < 0xEA000) || (a >= 0x140000 && a < 0x140010) || (a >= 0x150000 && a < 0x150010) || a == 0x160000 || (a >= 0x2F0000 && a < 0x2F0040))) a_bad(a);
    return (u8 *)&zero;
}
static inline u8 *map(u32 a)              /* reading */
{
    if (a >= 0xFFFF8000u) return a_ram + (a & 0x7FFF);
    a &= 0xFFFFFF;
    if (a < 0x40000) return (u8 *)MROM + a;
    if (a - 0x2A0000u < 0x4000) return a_sub + (a & 0x3FFF);
    if (a - 0x200000u < 0x40000) return (u8 *)SROM + (a & 0x3FFFF);
    if (a - 0xC0000u < 0x11000) return a_tile + (a - 0xC0000);
    if (a - 0x120000u < 0x4000) return a_pal + (a & 0x3FFF);
    if (a >= 0xFF8000 || a - 0x3F8000u < 0x8000) return a_ram + (a & 0x7FFF);
    return odd(a, 0, 0);
}
static inline u8 *mapw(u32 a, u32 v)
{
    if (a >= 0xFFFF8000u) return a_ram + (a & 0x7FFF);
    a &= 0xFFFFFF;
    if (a - 0x2A0000u < 0x4000) return a_sub + (a & 0x3FFF);
    if (a - 0xC0000u < 0x11000) { a -= 0xC0000; d_row[a >> 7] = 1; return a_tile + a; }
    if (a - 0x120000u < 0x4000) { a &= 0x3FFF; d_col[a >> 5] = 1; return a_pal + a; }
    if (a >= 0xFF8000 || a - 0x3F8000u < 0x8000) return a_ram + (a & 0x7FFF);
    return odd(a, 1, v);
}
#define CHIP(a) ((a) - 0xE0000u < 0x8000u)
u32 m_r8(u32 a) { if (CHIP(a)) { u32 v = c_r(&mc, a); return a & 1 ? v & 255 : v >> 8; } return *map(a); }
u32 m_r16(u32 a) { if (CHIP(a)) return c_r(&mc, a); return BE16(map(a)); }
u32 m_r32(u32 a)
{
    if (CHIP(a)) return a == 0xE0004 ? (u32)(mc.mu[0] * mc.mu[1]) : c_r(&mc, a) << 16 | c_r(&mc, a + 2);
    u8 *p = map(a); if ((u32)p & 2) return BE16(p) << 16 | BE16(p + 2); return BE32(p);
}
void m_w8(u32 a, u32 v) { *mapw(a, v) = v; }
void m_w16(u32 a, u32 v) { if (CHIP(a)) { c_w(&mc, a, v); return; } PUT16(mapw(a, v), v); }
void m_w32(u32 a, u32 v)
{
    if (CHIP(a)) { c_w(&mc, a, v >> 16); c_w(&mc, a + 2, v & 0xFFFF); return; }
    u8 *p = mapw(a, v); if ((u32)p & 2) { PUT16(p, v >> 16); PUT16(p + 2, v); if (!(a + 2 & 0x7F)) mapw(a + 2, v); } else PUT32(p, v);
}
/* second CPU: its own maths chips; what it sends to the road chip is kept for the sky and ground colours */
u32 s_chip_r(u32 a) { return a - 0x2E0000u < 0x8000u ? c_r(&sc, a) : 0; }
void s_chip_w(u32 a, u32 v) { if (a - 0x2E0000u < 0x8000u) c_w(&sc, a, v); else if (a - 0x2EC000u < 0xC00) a_road[(a - 0x2EC000u) >> 1] = v; else if (a != 0x2EE000) a_bad(a); }
