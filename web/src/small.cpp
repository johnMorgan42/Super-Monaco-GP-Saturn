// Three small things that Python in the page needs from outside: capstone's 68000 disassembler, the Z80 disassembler of
// Ivan Kosarev's z80 (both as tools/ use them on a computer), and tools/lz2.py in C, because it is slow in the browser.
#include <capstone/capstone.h>
#include <cstdio>
#include <cstring>
#include <cassert>
#include <unordered_map>
#include <vector>
#include "z80.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif
using z80::fast_u8; using z80::least_u8;
static char out[256];

// one 68000 instruction: "size<tab>mnemonic<tab>operands", or "" if there is none
extern "C" EMSCRIPTEN_KEEPALIVE const char *dis68(const uint8_t *b, int n, unsigned at)
{
    static csh h; static cs_insn *i; const uint8_t *p = b; size_t left = n; uint64_t a = at; out[0] = 0;
    if (!h) { if (cs_open(CS_ARCH_M68K, (cs_mode)(CS_MODE_M68K_000 | CS_MODE_BIG_ENDIAN), &h)) return "?"; i = cs_malloc(h); }
    if (cs_disasm_iter(h, &p, &left, &a, i)) snprintf(out, sizeof out, "%d\t%s\t%s", i->size, i->mnemonic, i->op_str);
    return out;
}

struct dis80 : z80::z80_disasm<dis80> {
    typedef z80::z80_disasm<dis80> base; unsigned at = 0; least_u8 code[8] = {}; char text[64] = "";
    void on_emit(const char *s) { snprintf(text, sizeof text, "%s", s); }
    void on_format_char(char c, const void **&args, base::output_buff &o) { if (c >= 'A' && c <= 'Z') o.append(c); base::on_format_char(c, args, o); }
    fast_u8 on_read_next_byte() { return code[at++ & 7]; }
    void on_disassemble() { base::on_disassemble(); if (get_iregp_kind() != z80::iregp::hl) base::on_disassemble(); }
};
extern "C" EMSCRIPTEN_KEEPALIVE const char *disz80(const uint8_t *b)
{
    dis80 d; memcpy(d.code, b, 6); d.on_disassemble(); snprintf(out, sizeof out, "%u\t%s", d.at, d.text); return out;
}

// tools/lz2.py. "order" holds, for each match length below 400, the lengths to try in the order Python tries them (0 ends)
extern "C" EMSCRIPTEN_KEEPALIVE int lz2(const uint8_t *d, int n, const int *order, uint8_t *o)
{
    struct m { int l, o; }; struct c3 { int r, q, o; };
    std::vector<m> near(n + 1, m{0, 0}), far(n + 1, m{0, 0}); std::vector<int> prev(n + 1, -1), cost(n + 1, 1 << 30); std::vector<c3> ch(n + 1); std::unordered_map<unsigned, int> last;
    auto ext = [](int v, int k) { return v < k ? 0 : 1 + (v - k) / 255; };
    for (int i = 0; i < n - 2; i++) {
        unsigned k = d[i] << 16 | d[i + 1] << 8 | d[i + 2]; auto it = last.find(k); m bn{0, 0}, bf{0, 0}; int c = it == last.end() ? -1 : it->second; prev[i] = c;
        for (int t = 0; t < 64 && c >= 0; t++, c = prev[c]) {
            int l = 3; while (i + l < n && d[c + l] == d[i + l]) l++;
            if (i - c < 256) { if (l > bn.l) bn = {l, i - c}; } else if (l > bf.l && l > bn.l) bf = {l, i - c};
        }
        near[i] = bn; far[i] = bf; last[k] = i;
    }
    cost[n] = 2; ch[n] = {0, 0, 0};
    for (int i = n - 1; i >= 0; i--) {
        int best = 1 + ext(n - i, 7) + (n - i) + 1; c3 bc{n - i, 0, 0};
        for (int r = 0; r < (n - i < 48 ? n - i : 48); r++) {
            int j = i + r, base = 1 + ext(r, 7) + r;
            for (int f = 0; f < 2; f++) {
                m x = f ? far[j] : near[j]; if (x.l < 3) continue; int one[2] = {x.l, 0}; const int *q = x.l < 400 ? order + x.l * 6 : one;
                for (; *q; q++) { int c = base + 1 + f + ext(*q - 3, 15) + cost[j + *q]; if (c < best) best = c, bc = {r, *q, x.o}; }
            }
        }
        cost[i] = best; ch[i] = bc;
    }
    uint8_t *s = o; auto e = [&](int v) { while (v >= 255) *o++ = 255, v -= 255; *o++ = v; };
    for (int i = 0;;) {
        c3 x = ch[i]; *o++ = (x.r < 7 ? x.r : 7) << 5 | (x.o > 255 ? 16 : 0) | (x.q ? (x.q - 3 < 15 ? x.q - 3 : 15) : 0);
        if (x.r >= 7) e(x.r - 7);
        memcpy(o, d + i, x.r); o += x.r; if (!x.q) { *o++ = 0; break; }
        if (x.o > 255) *o++ = x.o >> 8; *o++ = x.o; if (x.q - 3 >= 15) e(x.q - 18); i += x.r + x.q;
    }
    return o - s;
}
