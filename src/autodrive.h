/* Self-driving. Reads the bends ahead from the arcade's own track table, brakes for them, takes the inside and moves over for cars in front.
   While it is on, the rivals drive 45 km/h slower: this uses the arcade's own rival-speed setting (F186), and it goes back when it is off.
   Needs AW(a) (16-bit read), AB(a) (8-bit read), ASET(a, v) (16-bit write) and AROM(a) (pointer to a word of the program's memory). */
static int ad_w(int v) { return ((v + 512) & 1023) - 512; }
static void ad_rivals(int on)
{
    static int base, set = -1; int v = AW(0xF186);
    if (on) { if (v != set) { base = v; set = v + 450; ASET(0xF186, set); } } else if (set >= 0) { if (v == set) ASET(0xF186, base); set = -1; }
}
static int ad_drive(int *gas, int *brake, int *shift)     /* gives the steering; shift: 1 up, -1 down */
{
    static int tick; int n = AW(0xFC9A), seg = AW(0xE014), sp = AW(0xFC60), lat = (s16)AW(0xE010), me = AW(0xFC76); *gas = 1; *brake = *shift = 0;
    if (!n || seg >= n) return 0;
    const u16 *h = AROM((u32)AW(0xFC9C) << 16 | AW(0xFC9E));
#define ADH(i) (h[(i) >= n ? (i) - n : (i)])
    int look = sp * 14 / 540, far = 60 + sp / 36, k, x = 0, want, best = 40, side = 0; if (look < 8) look = 8;
    u32 lim = 100000000, grip = AB(0xFC01) ? 121000000 : 169000000;
    for (k = 0; k < far; k += 8) { int c = ad_w(ADH(seg + k + 30) - ADH(seg + k)); if (c < 0) c = -c; if (c > 4) { u32 v = grip / c + (k > 6 ? (k - 6) * 88000 : 0); if (v < lim) lim = v; } }
    want = ad_w(ADH(seg + look + 30) - ADH(seg + look / 2)) * 6 / 5; want = want > 100 ? 100 : want < -100 ? -100 : want;
    for (k = 0; k < 24; k++) {
        int a = AW(0xF370 + k * 2), g, cl; if (a < 0x8000 || a == AW(0xFE6E) || AB(a + 0x1C) & 128) continue;
        g = AW(a + 0x14) - seg; if (g < 0) g += n; if (g <= 0 || g >= best) continue;
        cl = (s16)AW(a + 0x10); if ((cl - want < 95 && want - cl < 95) || (cl - lat < 70 && lat - cl < 70)) best = g, side = cl > 0 ? cl - 110 : cl + 110;
    }
    if (best < 40) want = side;
    for (k = 0; k < look; k++) x += ad_w(ADH(seg + k) - me);
    int t = (x * 149 / 256 + want - lat) * 489 / (look * 95); t = t > 72 ? 72 : t < -72 ? -72 : t;
    *gas = (u32)(sp * sp) < lim; *brake = sp > 100 && (u32)((sp - 100) * (sp - 100)) > lim;
    if (AB(0xFCE8) && ++tick % 6 < 2) { int r = AW(0xF260); *shift = r > 7900 ? 1 : r < 5200 ? -1 : 0; }
    return t;
}
