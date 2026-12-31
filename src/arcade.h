/* The arcade boards as the translated code sees them, Saturn version: everything sits at fixed places in high work RAM. */
#ifndef ARCADE_H
#define ARCADE_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
typedef signed char s8; typedef signed short s16; typedef signed int s32; typedef signed long long s64;
#define SROM 0x06084000u                  /* second CPU's ROM, 0-39FFF */
#define MROM 0x060BE000u                  /* main CPU's ROM, 0-3EFFF; the unused middles of both hold the boards' RAM */
#define a_tile   ((u8 *)(SROM + 0xE800))  /* tile and text RAM C0000-D0FFF */
#define a_ram    ((u8 *)(MROM + 0x1B800)) /* 8000-FFFF */
#define a_shared ((u8 *)(MROM + 0x23800)) /* second CPU's RAM 29C000-29FFFF, then shared RAM 2A0000-2A3FFF */
#define a_pal    ((u8 *)(MROM + 0x2B800)) /* palette 120000-123FFF */
#define a_sub    (a_shared + 0x4000)
#define a_srom   ((const u8 *)SROM)
extern u8 a_io[8];
extern u32 g_d0, g_d1, g_a5, g_sp;
extern u8 d_row[544], d_col[512]; extern u16 a_road[1536];   /* changed tile rows and palettes; road colour RAM */
#define BE16(p) (*(u16 *)(p))
#define BE32(p) (*(volatile u32 *)(p))      /* volatile: or the compiler reads ahead of the alignment test */
#define PUT16(p,v) (*(u16 *)(p) = (v))
#define PUT32(p,v) (*(u32 *)(p) = (v))
u32 m_r8(u32 a); u32 m_r16(u32 a); u32 m_r32(u32 a);
void m_w8(u32 a, u32 v); void m_w16(u32 a, u32 v); void m_w32(u32 a, u32 v);
#define KRAM(a) (__builtin_constant_p(a) && (a) >= 0xFFFF8000u)
#define RP(a) (a_ram + ((a) & 0x7FFF))
#define r8(a)  (KRAM(a) ? (u32)*RP(a) : m_r8(a))
#define r16(a) (KRAM(a) ? (u32)BE16(RP(a)) : m_r16(a))
#define r32(a) (KRAM(a) ? ((a) & 2 ? BE16(RP(a)) << 16 | BE16(RP(a) + 2) : (u32)BE32(RP(a))) : m_r32(a))
#define w8(a,v)  do { u32 v_ = (v); if (KRAM(a)) *RP(a) = v_; else m_w8(a, v_); } while (0)
#define w16(a,v) do { u32 v_ = (v); if (KRAM(a)) PUT16(RP(a), v_); else m_w16(a, v_); } while (0)
#define w32(a,v) do { u32 v_ = (v); if (KRAM(a)) { if ((a) & 2) { PUT16(RP(a), v_ >> 16); PUT16(RP(a) + 2, v_); } else PUT32(RP(a), v_); } else m_w32(a, v_); } while (0)
#define R16_(a) BE16(RP(a))
#define W16_(a,v) PUT16(RP(a), v)
void sound_byte(u32 v); void wait_frame(void); void draw_list(int race); void sprites_off(void); void sub_wait(void); void sub_turn(void); void sub_ready(void);
void a_bad(u32 pc);
#define BAD(pc) do { a_bad(pc); return; } while (0)
void arcade_run(u32 entry); void sub_run(u32 entry);
#endif
