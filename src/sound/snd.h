typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef signed short s16;
#ifdef HOST
extern u8 M[65536+16];
#else
#define M ((u8 *)0x10000)
#endif
#ifdef RTEST
#define RND 0x55
#else
#define RND (u8)((rnd += 77) & 127)
#endif
extern u8 key[16]; extern u16 z80_bad; void z80_tick(void); extern void ym_write(u8, u8);
