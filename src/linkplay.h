/* Link play: the arcade's own mode for linked cabinets, with the Saturn's link cable in place of the arcade's link board.
   The arcade program writes a block of 0x180 bytes about its own car and the 11 rivals it drives, and reads a block for each machine.
   One packet a step (30 a second) carries the state bytes, the player and three rivals in turn; the others move on by their last speed.
   Nothing is sent only once: a lost packet costs a little accuracy and no more. */
#define LP_BODY 78                         /* 83 bytes on the wire: 15.8 ms of a 33.4 ms step at 52,475 bits a second, 31.6 ms at 26,237 */
static int lp_safe;                        /* 0: 52,475 (sends correctly on a real console), 1: 26,237, the speed of the guide */
#define LP_SPEED (lp_safe ? 7 : 3)
#define LP_VERSION 2                       /* 2: disc 11 */
#define LP_K 3
#define LP_LEAD 1                          /* steps a packet spends on its way */
#define LP_OWN (a_sub + 0x3D00)
#define LP_IN(j) (a_sub + 0x3A00 + (j) * 0x180)
enum { LP_CALL = 1, LP_RACE, LP_BYE };
enum { LX, LZ, LY, LLAT, LSEG, LMOVE };
typedef struct { s32 f[LMOVE], d[LMOVE], raw[LMOVE]; s16 e; u16 spd, f2; u8 lap, fl, have; u32 at; } lcar_t;
static int lp_on, lp_me, lp_quiet, lp_got, lp_start, lp_hold, lp_mydiff, lp_left; static u32 lp_step, lp_turn; static u8 lp_keep[0x2A0]; static int lp_out; static lcar_t lp_car[12];
static const u16 lp_fl[4] = { 0, 0x8014, 0x8015, 0x8000 };
static u8 *bp; static u32 bacc; static int bn;
static void wbit(u32 v, int w) { bacc = bacc << w | (v & ((1u << w) - 1)); bn += w; while (bn >= 8) { bn -= 8; *bp++ = bacc >> bn; } }     /* at most 24 bits */
static u32 rbit(int w) { while (bn < w) { bacc = bacc << 8 | *bp++; bn += 8; } bn -= w; return bacc >> bn & ((1u << w) - 1); }
static s32 rsig(int w) { s32 v = rbit(w); return v >> (w - 1) ? v - (1 << w) : v; }
#define G16(p) ((p)[0] << 8 | (p)[1])
#define G32(p) ((u32)G16(p) << 16 | G16((p) + 2))
#define P16(p, v) do { u32 v_ = (v); (p)[0] = v_ >> 8; (p)[1] = v_; } while (0)
#define P32(p, v) do { u32 w_ = (v); P16(p, w_ >> 16); P16((p) + 2, w_); } while (0)
static void lp_put(int s)                  /* one record: 121 bits instead of 192 */
{
    const u8 *q = LP_OWN + s * 32; int n = AW(0xFC9A), fl = G16(q), k = 0, seg = G16(q + 16), dist = G16(q + 18), f2 = G16(q + 22);
    if (!s) k = fl & 1; else for (k = 0; k < 3 && lp_fl[k] != fl; k++) ;
    wbit(G32(q + 2), 20); wbit(G16(q + 6), 16); wbit(G32(q + 8), 20); wbit(G16(q + 12), 11); wbit(G16(q + 14), 11); wbit(seg, 14);
    wbit(n && dist > seg ? divide(dist - seg, n) : 0, 3); wbit(G16(q + 20), 12); wbit(f2 >> 8, 8); wbit(f2 & 15, 4); wbit(k, 2);
}
static void lp_get(int s)
{
    lcar_t *c = &lp_car[s]; s32 v[LMOVE]; int n = AW(0xFC9A), gap = lp_step - c->at;
    v[LX] = rsig(20); v[LZ] = rbit(16); v[LY] = rsig(20); v[LLAT] = rsig(11); c->e = rsig(11); v[LSEG] = rbit(14); c->lap = rbit(3); c->spd = rbit(12); c->f2 = rbit(8) << 8; c->f2 |= rbit(4); c->fl = rbit(2);
    for (int i = 0; i < LMOVE; i++) {
        s32 d = v[i] - c->raw[i]; if (i == LZ) d = (s16)d; if (i == LSEG && n) { if (d < -n / 2) d += n; else if (d > n / 2) d -= n; }
        if (!c->have || gap <= 0 || gap > 20) d = 0; else { d = divide(d * 256, gap); if (d > 4000 * 256 || d < -4000 * 256) d = 0; }
        c->raw[i] = v[i]; c->d[i] = d; c->f[i] = v[i] * 256 + d * LP_LEAD;
    }
    c->at = lp_step; c->have = 1;
}
static void lp_send(int type)
{
    static u8 b[LP_BODY]; u8 *own = LP_OWN; int k0 = lp_turn * LP_K % 11, alt = lp_turn & 1; memset(b, 0, LP_BODY);
    b[0] = type | (lp_start > 0) << 2 | alt << 3 | k0 << 4;
    if (type == LP_RACE) {
        memcpy(b + 1, own + 24, 8); memcpy(b + 9, own + (alt ? 56 : 88), 8); bp = b + 17; bn = 0; lp_put(0);
        for (int i = 0; i < LP_K; i++) lp_put(1 + (k0 + i) % 11); wbit(0, 4);
    }
    if (link_send(b)) lp_turn++;
}
static void lp_leave(const char *why);
static u8 lp_body[LP_BODY]; static int lp_new;
static void lp_receive(void)               /* once a step, while the second processor may still be at work: its memory stays untouched */
{
    u8 *b = lp_body; if (!lp_on) return; lp_new = 0;
    lp_step++; for (int s = 0; s < 12; s++) for (int i = 0; i < LMOVE; i++) lp_car[s].f[i] += lp_car[s].d[i];
    lp_quiet++; if (!link_poll(b)) return;
    lp_new = b[0] & 3; if (lp_new) lp_quiet = 0; int k0 = b[0] >> 4; if (lp_new != LP_RACE) return; if (k0 > 10) { lp_new = 0; return; }
    lp_got = 1; bp = b + 17; bn = 0; lp_get(0); for (int i = 0; i < LP_K; i++) lp_get(1 + (k0 + i) % 11);
}
static void lp_exchange(void)              /* then, while the second processor rests */
{
    u8 *b = lp_body; int j = 1 - lp_me; u8 *in = LP_IN(j); if (!lp_on) return;
    memcpy(LP_IN(lp_me), LP_OWN, 0x180);
    if (lp_new == LP_BYE) { lp_leave("THE OTHER PLAYER HAS LEFT"); return; }
    if (lp_new == LP_RACE) {
        memcpy(in + 24, b + 1, 8); memcpy(in + (b[0] & 8 ? 56 : 88), b + 9, 8);
        if (b[0] & 4 && !(AW(0xFC00) & 0x8000) && !start_p) start_p = 4;
    }
    if (lp_quiet > (lp_got ? 60 : 450)) { lp_leave("THE LINK IS LOST"); return; }
    int n = AW(0xFC9A);
    for (int s = 0; s < 12; s++) {
        lcar_t *c = &lp_car[s]; if (!c->have) continue; u8 *q = in + s * 32; int seg = c->f[LSEG] >> 8, lap = c->lap, dist;
        if (seg < 0) seg = 0; if (n && seg >= n && c->raw[LSEG] < n) { seg -= n; lap++; } dist = seg + lap * n;
        P16(q, s ? lp_fl[c->fl] : (j + 1) << 8 | j * 2 | (c->fl & 1)); P32(q + 2, c->f[LX] >> 8); P16(q + 6, c->f[LZ] >> 8); P32(q + 8, c->f[LY] >> 8);
        P16(q + 12, c->f[LLAT] >> 8); P16(q + 14, c->e); P16(q + 16, seg); P16(q + 18, dist); P16(q + 20, c->spd); P16(q + 22, c->f2);
    }
    if (lp_start) lp_start--;
    if (lp_left) { lp_send(LP_BYE); if (!--lp_left) lp_leave(0); return; }
    lp_send(LP_RACE);
#ifdef LPDBG
    { static char nb[80]; char *p = str(nb, "T"); p = num(p, lp_step, 5); p = str(p, " L"); p = num(p, tot.slow, 3); p = str(p, " G"); p = num(p, link_stat.good, 5); p = str(p, " W"); p = num(p, link_stat.wrong, 2); p = str(p, " S"); p = num(p, link_stat.skipped, 2); note = nb; note_t = 9; }
#endif
}
static void lp_controls(u32 k, u32 hit)    /* Start begins the next game for both; held down it leaves */
{
    if (hit & K_START && !(AW(0xFC00) & 0x8000)) lp_start = 30, start_p = 4;
    if (soft) { lp_out = soft; soft = 0; if (!lp_left) lp_left = 8; }        /* A, B, C and Start: say goodbye first */
    int ph = AW(0xFC0A) >> 8, drive = ph == 6 || ph == 7 || ph == 9;
    if (hit & K_START && AW(0xFC00) & 0x8000 && !drive) start_p = 4;
    if (hit & K_START && drive) { note = "HOLD START TO LEAVE"; note_t = 60; }
    lp_hold = k & K_START ? lp_hold + 1 : 0; if (lp_hold == 60) lp_left = 8;
}
/* ---------- the lobby ---------- */
static const char *lp_why;
static void restart(void); static void leave(void);
static COLD void lp_begin(int me, int d)
{
    memcpy(lp_keep, a_ram, sizeof lp_keep); lp_mydiff = diff; diff_set(d); lp_me = me; lp_on = 1; lp_quiet = lp_got = lp_left = lp_hold = lp_out = lp_new = 0; lp_step = lp_turn = 0; lp_start = 0; memset(lp_car, 0, sizeof lp_car);
    restart();
}
static COLD void lp_leave(const char *why)      /* the battery memory goes back to what it was: a linked game leaves nothing behind */
{
    link_close(); lp_on = 0; lp_why = why; memcpy(a_ram, lp_keep, sizeof lp_keep); diff_set(lp_mydiff);
    if (lp_out == 2) { page_begin(); V2(0x20) = 0; save_now(); leave(); }
    restart();
}
static COLD void link_page(void)                /* 0 back to the menu; otherwise it does not come back */
{
    static u8 out[LP_BODY], in[LP_BODY]; u32 dice = 0, theirs = 0, old = 0, was = ~0u; int heard = 0, both = 0, other = 0, their = 0, shown = -1, wrong = 0, n = 0, after = 0;
    link_open(LP_SPEED, LP_BODY + 5); memset(out, 0, LP_BODY);
    for (;;) {
        int st = (wrong ? 3 : both > 0 ? 2 : heard ? 1 : 0) + 4 * lp_safe;
        if (st != shown) {
            static const char *const s[4] = { "LOOKING FOR THE OTHER CONSOLE", "I CAN HEAR IT", "CONNECTED", "THE DISCS ARE NOT THE SAME" }; shown = st; st &= 3;
            int l = ncmd[cur] - 1; cmd_t *c = panel(page); c->ctrl = 0x8000; c++; menu_text();
            m_line(10, "LINK PLAY", 2); m_line(12, s[st], st == 2 ? 2 : 1); m_line(14, "BOTH CONSOLES NEED THIS DISC", 1); m_line(16, "AND MUST BE ON THIS SCREEN", 1);
            m_line(18, lp_safe ? "CABLE SPEED  < SLOW >" : "CABLE SPEED  < NORMAL >", 2); m_line(20, "USE THE SAME SPEED ON BOTH", 1); m_line(22, "A FULL SCREEN FOR EACH DRIVER", 1);
            upload(list[cur], l); upload_at(l, page, c - page); vb_in(); colours(); flip();
        }
        vb_in(); vb_out(); if (++n & 1) continue;
        u32 k = pad(), hit = k & ~old, up = old & ~k & ~was; was = k & K_START ? K_B : was & k; old = k; if (combo(k)) { soft = 2; break; } if (up & K_B && !after) break;
        if (hit & ~was & (K_LEFT | K_RIGHT) && both <= 0 && !after) { lp_safe ^= 1; heard = both = 0; link_open(LP_SPEED, LP_BODY + 5); continue; }
        if (!dice) dice = (ticks() << 16 ^ vb_n * 40503u ^ link_stat.came * 977u ^ ticks()) | 1;
        if (link_poll(in)) {
            if ((in[0] & 3) == LP_CALL) { heard = 30; wrong = in[1] != LP_VERSION; theirs = G32(in + 2); other = in[6]; their = in[7]; if (theirs == dice) dice = 0; }
            else if ((in[0] & 3) == LP_RACE && both > 0) after = 1;      /* it has gone on already */
        }
        if (heard) heard--; both = heard && other && dice && dice != theirs && !wrong ? both + 1 : after ? both : 0;
        out[0] = LP_CALL; out[1] = LP_VERSION; P32(out + 2, dice); out[6] = heard > 0; out[7] = diff; link_send(out);
        if (both >= 30 || after) lp_begin(dice > theirs ? 0 : 1, dice > theirs ? diff : their > 2 ? 2 : their);
    }
    link_close();
}
