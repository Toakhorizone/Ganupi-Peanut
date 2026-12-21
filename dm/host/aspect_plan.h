// PEANUTS: exact-build aspect rows (game.tsv aspect_plan). A game that builds its screen shape from one 16:9 number (a ratio, or a
// width beside a fixed height) follows the picture's shape (DM_VK_PICTURE_ASPECT=<w>:<h>, vka_present.c) with a profile row and no
// code of its own: the loader checks the word the row expects and writes the value for the chosen shape, before code is sealed.
// Spec (DM_ASPECT_PLAN): "<main build, 32 hex>,<kind>,m0x<offset in main>,<expected word, 8 hex as in the file>" rows, ';' between.
// Kinds: ratio_f32 (a float 16/9 becomes the shape), width_movz (a MOVZ's imm16 width for 16:9 becomes the width for the shape),
// width_u32 (the same for a 32-bit width in data), width_f32 (GANUPI: the same for a float width in data, as Animal Crossing's table of
// render widths 960 ... 3840), area_width_u32 and area_height_u32 (a 16:9 width and height that change together,
// the pixel count about kept), nop (a BL the shape makes needless), ratio_fmov (an FDIV or LDR that leaves the ratio in a float
// register becomes FMOV #imm8: the nearest value that instruction holds, within 3.2 % of the shape), ratio_movz and ratio_movk (the two
// halves of the float 16/9 built in a register become the shape's), width_orr (GANUPI: a width made by ORR Wd,WZR,#imm, a logical immediate as
// Mario Tennis Aces's docked 1920, becomes MOVZ Wd,#width for the shape), code_<word> (GANUPI: the instruction the row expects becomes
// <word>, 8 hex as in the file, whatever the shape: code that follows the screen's own size where the game assumed 16:9, written only
// with the other rows, so only when Fill is on), hscale_<f32> and wscale_<f32> (GANUPI: a MOVZ or MOVK that builds one half of the float
// <f32>, its bits as 8 hex digits (c3b40000 for -360.0), a 16:9 layout's height or width, becomes that half of the float scaled to the shape: heights by (16/9) / shape
// on a taller screen, widths by shape / (16/9) on a wider one, else kept; a MOVZ of the high half alone, with no MOVK for a low half of
// zeros, takes the nearest high half), shape_movz_<r> and shape_movk_<r> (GANUPI: the instruction the row expects, whatever it is, becomes MOVZ W<r>,#low or MOVK W<r>,#high,LSL #16:
// the halves of the shape's float in a register of the row's choice, for a routine written with code_ rows), drawzoom_<pixel shader key, 16 hex> (GANUPI: no word is written; m0x0 and the vertex shader key's low 8 hex digits: the Vulkan
// host draws that shader pair's draws with the viewport zoomed about its centre by the shape's extra height or width, for a full-screen effect sized for 16:9,
// vka_draw.c asp_draw_zoom). All rows are checked before any is written.
// GANUPI: a place n0x<offset> is in the pack's first NRO (nro0) in place of main: Mario Golf: Super Rush's main is a boot stub that holds the game's code as an NRO, so
// main's build ID names the NRO too. Each image is patched when it is mapped, with its own rows (asp_plan_of), and the expected words are checked an image at a time.
#ifndef DM_ASPECT_PLAN_H
#define DM_ASPECT_PLAN_H
#include "fpslocker_plan.h"
#include <math.h>
#include <stdio.h>
#define ASP_ROWS 512   // GANUPI: 64 left no room for code caves (Mario Kart 8 Deluxe 4.0.1: 273 rows)
#define ASP_TEXT 32768
#define ASP_K169 (16.0 / 9.0)
struct asp_row {
  char kind;   // 'F' width_f32 (GANUPI), 'z' drawzoom_<key> (GANUPI), 'H' hscale_<f32>, 'W' wscale_<f32> (GANUPI), 'c' code_<word> (GANUPI), 'o' width_orr (GANUPI), 'L' shape_movz_<r>, 'K' shape_movk_<r> (GANUPI), 'r' ratio_f32, 'w' width_movz, 'u' width_u32, 'a' area_width_u32, 'h' area_height_u32, 'n' nop, 'f' ratio_fmov, 'l' ratio_movz, 'k' ratio_movk
  uint64_t off;
  uint32_t expected;
  uint32_t lit;   // GANUPI: code_<word>'s word, hscale_ / wscale_'s float bits, or shape_mov?_'s register
  uint64_t key;   // GANUPI: drawzoom_'s pixel shader key
  char mod;       // GANUPI: 'm' main, 'n' the pack's first NRO
};
struct asp_plan {
  struct asp_row row[ASP_ROWS];
  unsigned n;
};
// DM_VK_PICTURE_ASPECT=<w>:<h> -> w / h, or 0 (unset, invalid, outside 0.4..4, or within 0.02 of 16:9): wide_shape.h's rule
static inline double asp_shape(const char *e) {
  int w = 0, h = 0;
  char tail;
  if (!e || sscanf(e, "%d:%d%c", &w, &h, &tail) != 2 || w <= 0 || h <= 0)
    return 0;
  double a = (double)w / h;
  return a > 0.4 && a < 4.0 && fabs(a - ASP_K169) >= 0.02 ? a : 0;
}
// A 16:9 width for the shape: even, as render sizes are
static inline uint32_t asp_width(uint32_t w169, double shape) {
  return (uint32_t)(lround(w169 * shape / ASP_K169 / 2.0) * 2);
}
// FMOV's 8-bit immediate nearest a shape, and its value: (16 + m) / 16 * 2^e, m 0..15, e -3..4. Between 0.4 and 4 a shape is within 3.2 % of one.
static inline double asp_fmov_value(unsigned imm8) {
  int r = ((imm8 & 0x40) ? 0 : 4) | ((imm8 >> 4) & 3);   // NOT(b):c:d
  return ldexp((16 + (imm8 & 15)) / 16.0, r - 3);
}
static inline unsigned asp_fmov_imm8(double shape) {
  unsigned best = 0x70;   // 1.0
  for (unsigned r = 0; r < 8; r++)
    for (unsigned m = 0; m < 16; m++) {
      unsigned imm8 = ((r & 4) ? 0 : 0x40) | ((r & 3) << 4) | m;
      if (fabs(asp_fmov_value(imm8) - shape) < fabs(asp_fmov_value(best) - shape))
        best = imm8;
    }
  return best;
}
// GANUPI: the value of ORR Wd/Xd,ZR,#imm's logical immediate (N:immr:imms), 0 where it is not one or not below 2^32
static inline uint64_t asp_orr_value(uint32_t w) {
  unsigned n = (w >> 22) & 1, immr = (w >> 16) & 63, imms = (w >> 10) & 63, len = 0;
  unsigned x = (n << 6) | (~imms & 63);
  for (int i = 6; i >= 0; i--)
    if (x & (1u << i)) { len = (unsigned)i; break; }
  if (len < 1)
    return 0;
  unsigned esize = 1u << len, levels = esize - 1, s = imms & levels, r = immr & levels;
  if (s == levels)
    return 0;
  uint64_t welem = (s + 1 == 64) ? ~0ull : ((1ull << (s + 1)) - 1), mask = esize == 64 ? ~0ull : ((1ull << esize) - 1);
  uint64_t e = r ? (((welem >> r) | (welem << (esize - r))) & mask) : welem, v = 0;
  for (unsigned i = 0; i < 64; i += esize)
    v |= e << i;
  return (w >> 31) ? v : (v & 0xffffffffull);
}
// The word a row writes for the shape, from the word it expects; 0 when the expected word is not what the kind takes
static inline int asp_word(const struct asp_row *r, double shape, uint32_t *out) {
  if (r->kind == 'z') {   // GANUPI: drawzoom_: nothing written
    *out = r->expected;
    return 1;
  }
  if (r->kind == 'c') {   // GANUPI: code_<word>: the row's own word
    *out = r->lit;
    return 1;
  }
  if (r->kind == 'L' || r->kind == 'K') {   // GANUPI: shape_movz_<r> / shape_movk_<r>
    float f = (float)shape;
    uint32_t bits;
    memcpy(&bits, &f, 4);
    *out = (r->kind == 'L' ? 0x52800000u | ((bits & 0xffff) << 5) : 0x72a00000u | ((bits >> 16) << 5)) | r->lit;
    return 1;
  }
  if (r->kind == 'H' || r->kind == 'W') {   // GANUPI: MOVZ / MOVK Wd,#imm16,LSL #(16 * hw), hw 0 or 1, holding that half of the float lit
    uint32_t op = r->expected & 0xff800000u, hw = (r->expected >> 21) & 3, imm = (r->expected >> 5) & 0xffff;
    if ((op != 0x52800000u && op != 0x72800000u) || hw > 1 || imm != (hw ? r->lit >> 16 : r->lit & 0xffff))
      return 0;
    float f;
    memcpy(&f, &r->lit, 4);
    double k = r->kind == 'H' ? ASP_K169 / shape : shape / ASP_K169;
    if (!isfinite(f) || fabs((double)f) > 65536.0 || shape <= 0)
      return 0;
    f = (float)((double)f * (k > 1.0 ? k : 1.0));
    uint32_t bits;
    memcpy(&bits, &f, 4);
    uint32_t half = hw ? bits >> 16 : bits & 0xffff;
    if (hw && op == 0x52800000u && (r->lit & 0xffff) == 0 && (bits & 0xffff) >= 0x8000)   // a high half alone: the nearest
      half = (half + 1) & 0xffff;
    *out = (r->expected & ~(0xffffu << 5)) | (half << 5);
    return 1;
  }
  if (r->kind == 'r') {
    float f;
    memcpy(&f, &r->expected, 4);
    if (!(fabs((double)f - ASP_K169) < 0.01))
      return 0;
    f = (float)shape;
    memcpy(out, &f, 4);
    return 1;
  }
  if (r->kind == 'w') {   // MOVZ, 32 or 64 bit, any shift: sf 10 100101 hw imm16 Rd
    if ((r->expected & 0x7f800000u) != 0x52800000u)
      return 0;
    uint32_t imm = (r->expected >> 5) & 0xffff, w = asp_width(imm, shape);
    if (imm < 64 || w < 64 || w > 0xffff)
      return 0;
    *out = (r->expected & ~(0xffffu << 5)) | (w << 5);
    return 1;
  }
  if (r->kind == 'o') {   // GANUPI: ORR Wd,WZR,#imm (sf 01 100100 N immr imms 11111 Rd) -> MOVZ Wd,#width, the same size and register
    if ((r->expected & 0x7f8003e0u) != 0x320003e0u)
      return 0;
    uint64_t v = asp_orr_value(r->expected);
    uint32_t w = v >= 64 && v <= 16384 ? asp_width((uint32_t)v, shape) : 0;
    if (w < 64 || w > 0xffff)
      return 0;
    *out = (r->expected & 0x8000001fu) | 0x52800000u | (w << 5);
    return 1;
  }
  if (r->kind == 'F') {   // GANUPI: a float holding a whole 16:9 width becomes the float of the shape's width
    float f;
    memcpy(&f, &r->expected, 4);
    if (!isfinite(f) || f < 64.0f || f > 16384.0f || f != floorf(f))
      return 0;
    uint32_t w = asp_width((uint32_t)f, shape);
    if (w < 64 || w > 65535)
      return 0;
    f = (float)w;
    memcpy(out, &f, 4);
    return 1;
  }
  if (r->kind == 'u') {
    uint32_t w = asp_width(r->expected, shape);
    if (r->expected < 64 || r->expected > 16384 || w < 64 || w > 65535)
      return 0;
    *out = w;
    return 1;
  }
  if (r->kind == 'a' || r->kind == 'h') {   // a width and a height kept beside each other: the shape with about the 16:9 size's pixel count
    double q = sqrt(shape / ASP_K169);
    uint32_t v = (uint32_t)(lround(r->expected * (r->kind == 'a' ? q : 1.0 / q) / 2.0) * 2);
    if (r->expected < 64 || r->expected > 16384 || v < 64 || v > 65535)
      return 0;
    *out = v;
    return 1;
  }
  if (r->kind == 'f') {   // an instruction that leaves the 16:9 ratio in a float register (FDIV Sd,Sn,Sm or LDR St,[Xn,#imm]) becomes FMOV Sd,#imm8
    if ((r->expected & 0xffe0fc00u) != 0x1e201800u && (r->expected & 0xffc00000u) != 0xbd400000u)
      return 0;
    *out = 0x1e201000u | ((uint32_t)asp_fmov_imm8(shape) << 13) | (r->expected & 0x1f);
    return 1;
  }
  if (r->kind == 'l' || r->kind == 'k') {   // the float 16/9 built in a register: MOVZ Wn,#0x8e39 then MOVK Wn,#0x3fe3,LSL #16. Each half becomes the shape's
    float f = (float)shape;
    uint32_t bits;
    memcpy(&bits, &f, 4);
    if (r->kind == 'l' ? (r->expected & 0x7fffffe0u) != (0x52800000u | (0x8e39u << 5)) : (r->expected & 0x7fffffe0u) != (0x72a00000u | (0x3fe3u << 5)))
      return 0;
    *out = (r->expected & ~(0xffffu << 5)) | ((r->kind == 'l' ? bits & 0xffff : bits >> 16) << 5);
    return 1;
  }
  if (r->kind == 'n') {   // a call the shape makes needless (a BL), made a NOP
    if ((r->expected >> 26) != 0x25)
      return 0;
    *out = 0xd503201fu;
    return 1;
  }
  return 0;
}
// The rows of `build` (their count), or -1 on a malformed spec. A row of another build is checked for form and left out.
static inline int asp_plan_parse(const char *spec, const char *build, struct asp_plan *out) {
  struct asp_plan plan = {0};
  char buf[ASP_TEXT];
  if (!spec || !*spec) {
    *out = plan;
    return 0;
  }
  if (strlen(spec) >= sizeof buf)
    return -1;
  strcpy(buf, spec);
  char *save = NULL;
  for (char *line = strtok_r(buf, ";", &save); line; line = strtok_r(NULL, ";", &save)) {
    char *f[4], *p = line;
    for (unsigned i = 0; i < 4; i++) {
      f[i] = p;
      char *comma = strchr(p, ',');
      if (i < 3) {
        if (!comma)
          return -1;
        *comma = 0;
        p = comma + 1;
      } else if (comma)
        return -1;
    }
    if (strlen(f[0]) != 32)
      return -1;
    for (unsigned i = 0; i < 32; i++)
      if (!strchr("0123456789abcdef", f[0][i]))
        return -1;
    struct asp_row r = {0};
    r.kind = !strcmp(f[1], "ratio_f32") ? 'r' : !strcmp(f[1], "width_movz") ? 'w' : !strcmp(f[1], "width_u32") ? 'u' : !strcmp(f[1], "width_f32") ? 'F'
             : !strcmp(f[1], "area_width_u32") ? 'a' : !strcmp(f[1], "area_height_u32") ? 'h' : !strcmp(f[1], "nop") ? 'n' : !strcmp(f[1], "ratio_fmov") ? 'f'
             : !strcmp(f[1], "ratio_movz") ? 'l' : !strcmp(f[1], "ratio_movk") ? 'k' : !strcmp(f[1], "width_orr") ? 'o' : 0;
    if (!r.kind && !strncmp(f[1], "code_", 5) && fpw_plan_word(f[1] + 5, &r.lit))   // GANUPI: code_<word>
      r.kind = 'c';
    if (!r.kind && (!strncmp(f[1], "hscale_", 7) || !strncmp(f[1], "wscale_", 7)) && strlen(f[1]) == 15 && strspn(f[1] + 7, "0123456789abcdef") == 8) {
      r.lit = (uint32_t)strtoul(f[1] + 7, NULL, 16);   // GANUPI: hscale_ / wscale_<f32>: the float's bits as a number (-360.0f is c3b40000)
      r.kind = f[1][0] == 'h' ? 'H' : 'W';
    }
    if (!r.kind && (!strncmp(f[1], "shape_movz_", 11) || !strncmp(f[1], "shape_movk_", 11)) && strlen(f[1]) <= 13 && f[1][11] && strspn(f[1] + 11, "0123456789") == strlen(f[1] + 11)) {   // GANUPI
      r.lit = (uint32_t)atoi(f[1] + 11);
      r.kind = r.lit > 30 ? 0 : f[1][9] == 'z' ? 'L' : 'K';
    }
    if (!r.kind && !strncmp(f[1], "drawzoom_", 9) && strlen(f[1]) == 25 && strspn(f[1] + 9, "0123456789abcdef") == 16) {   // GANUPI
      r.key = strtoull(f[1] + 9, NULL, 16);
      r.kind = 'z';
    }
    r.mod = f[2][0];
    if (!r.kind || (r.mod != 'm' && r.mod != 'n') || !fpw_plan_hex(f[2] + 1, &r.off) || !fpw_plan_word(f[3], &r.expected))
      return -1;
    if (strchr("wnflkocHWLK", r.kind) && (r.off & 3))
      return -1;
    if (r.kind == 'z' && (r.off || r.mod != 'm'))   // GANUPI: a drawzoom_ row names no site
      return -1;
    uint32_t probe;
    if (!asp_word(&r, 21.0 / 9.0, &probe))   // the expected word must be one the kind takes, whatever the build
      return -1;
    if (!strcmp(f[0], build)) {
      if (plan.n == ASP_ROWS)
        return -1;
      plan.row[plan.n++] = r;
    }
  }
  *out = plan;
  return (int)plan.n;
}
// GANUPI: keeps the rows of one image ('m' main, 'n' the first NRO): their count
static inline int asp_plan_of(struct asp_plan *p, char mod) {
  unsigned n = 0;
  for (unsigned i = 0; i < p->n; i++)
    if (p->row[i].mod == mod)
      p->row[n++] = p->row[i];
  p->n = n;
  return (int)n;
}
// Writes every row's word for the shape: the count, -1 (a site outside the image), -2 (a word that is not the expected one) or
// -3 (a width the shape cannot take). Nothing is written unless every row passes.
static inline int asp_plan_apply(const struct asp_plan *plan, uint8_t *image, uint64_t size, double shape) {
  uint32_t words[ASP_ROWS];
  unsigned n = 0;
  for (unsigned i = 0; i < plan->n; i++) {
    const struct asp_row *r = &plan->row[i];
    if (r->kind == 'z')   // GANUPI: drawzoom_ writes nothing
      continue;
    if (r->off > size || size - r->off < 4)
      return -1;
    uint32_t old;
    memcpy(&old, image + r->off, 4);
    if (old != r->expected)
      return -2;
    if (!asp_word(r, shape, &words[i]))
      return -3;
  }
  for (unsigned i = 0; i < plan->n; i++)
    if (plan->row[i].kind != 'z') {
      memcpy(image + plan->row[i].off, &words[i], 4);
      n++;
    }
  return (int)n;
}
// GANUPI: the drawzoom_ rows of a spec, of any build (the keys are the build's own): up to max (pixel key, vertex key's low 32 bits) pairs, their count
static inline int asp_draw_zooms(const char *spec, uint64_t *pix, uint32_t *vlo, int max) {
  int n = 0;
  for (const char *q = spec; q && (q = strstr(q, ",drawzoom_")) && n < max; q += 10) {
    const char *b = q - 32, *e = strchr(q, ';');
    size_t len = e ? (size_t)(e - b) : strlen(b);
    char row[128], bid[33];
    struct asp_plan p;
    if (b < spec || (b > spec && b[-1] != ';') || len >= sizeof row)
      continue;
    memcpy(row, b, len);
    row[len] = 0;
    memcpy(bid, row, 32);
    bid[32] = 0;
    if (asp_plan_parse(row, bid, &p) == 1 && p.row[0].kind == 'z') {
      pix[n] = p.row[0].key;
      vlo[n++] = __builtin_bswap32(p.row[0].expected);   // the row's 8 hex digits are read as file bytes (fpw_plan_word): the key's low half as written
    }
  }
  return n;
}
// GANUPI: the zoom a drawzoom_ row's draws take for a shape: its extra height on a taller screen, its extra width on a wider one
static inline double asp_draw_zoom_k(double shape) {
  return shape <= 0 ? 1.0 : shape < ASP_K169 ? ASP_K169 / shape : shape / ASP_K169;
}
#endif
