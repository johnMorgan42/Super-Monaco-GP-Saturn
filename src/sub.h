/* The second CPU's side of the arcade board: its ROM at 0, its RAM and the shared RAM at 29C000-2A3FFF, its maths chips at 2E0000. */
#ifndef SUB_H
#define SUB_H
#include "arcade.h"
#undef r8
#undef r16
#undef r32
#undef w8
#undef w16
#undef w32
#undef BAD
#undef g_sp
extern u32 s_sp;
#define g_sp s_sp
u32 s_chip_r(u32 a); void s_chip_w(u32 a, u32 v); u32 s_bad(u32 a);
#define SIN(a) ((a) - 0x29C000u < 0x8000u)
#define SR_(a) (a_shared + ((a) - 0x29C000u))
static inline const u8 *s_p(u32 a) { return SIN(a) ? SR_(a) : a_srom + (a & 0x3FFFF); }
static inline u32 r8(u32 a) { return *s_p(a); }
static inline u32 r16(u32 a) { if (a >= 0x2A4000u) return s_chip_r(a); const u8 *p = s_p(a); return BE16(p); }
static inline u32 r32(u32 a) { if (a >= 0x2A4000u) return s_chip_r(a) << 16 | s_chip_r(a + 2); const u8 *p = s_p(a); if (a & 2) return BE16(p) << 16 | BE16(p + 2); return BE32(p); }
static inline void w8(u32 a, u32 v) { if (SIN(a)) *SR_(a) = v; }
static inline void w16(u32 a, u32 v) { if (SIN(a)) PUT16(SR_(a), v); else s_chip_w(a, v); }
static inline void w32(u32 a, u32 v) { if (SIN(a)) { u8 *p = SR_(a); if (a & 2) { PUT16(p, v >> 16); PUT16(p + 2, v); } else PUT32(p, v); } else { s_chip_w(a, v >> 16); s_chip_w(a + 2, v & 0xFFFF); } }
#define BAD(pc) do { a_bad(pc); return; } while (0)
void sub_wait(void);
#endif
