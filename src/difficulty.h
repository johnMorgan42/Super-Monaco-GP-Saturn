/* Easy, medium and arcade. Uses the arcade's own settings: rival level 0-7 (8003, factory 4) and qualifying limit (8004, factory 45 s),
   and changes two of its tables: the rival speeds of levels 0 and 1 (13ECE, 13EDA) and the position limits (D8B6, nine for each race).
   Needs AB(a) (8-bit work RAM) and ROMR(a), ROMSET(a, v) (words of the main ROM, held in RAM). */
static void diff_set(int d)                /* 0 easy, 1 medium, 2 arcade */
{
    static u16 lim[18], sp[12]; static int have;
    static const u8 level[3] = { 0, 1, 4 }, secs[3] = { 0x59, 0x52, 0x45 }, more[3] = { 6, 3, 0 }, slower[2] = { 45, 15 };     /* km/h */
    if (!have) { have = 1; for (int i = 0; i < 18; i++) lim[i] = ROMR(0xD8B6 + i * 4); for (int i = 0; i < 12; i++) sp[i] = ROMR(0x13ECE + i * 2); }
    for (int i = 0; i < 18; i++) { int v = lim[i] + more[d], top = lim[i / 9 * 9]; ROMSET(0xD8B6 + i * 4, v > top ? top : v); }
    for (int i = 0; i < 12; i++) ROMSET(0x13ECE + i * 2, sp[i] + (i & 1 ? 10 : -10) * slower[i / 6]);     /* top speed, slowing */
    AB(0x8003) = level[d]; AB(0x8004) = secs[d];
    u32 v = 3; for (int i = 2; i < 32; i += 2) { v ^= AB(0x8000 + i) << 8 | AB(0x8001 + i); v = v & 1 ? v >> 1 ^ 0x8810 : v >> 1; }
    AB(0x8000) = v >> 8; AB(0x8001) = v; for (int i = 0; i < 30; i++) AB(0x8020 + i) = AB(0x8002 + i);
}
