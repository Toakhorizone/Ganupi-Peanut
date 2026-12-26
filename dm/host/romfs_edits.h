// GANUPI: a game's data changes from its profile (dm/games/<title>/romfs_edits.tsv), written into the player's own files as the game opens them. No game file is shipped, none is changed on
// the storage, and no mod folder is needed. Included by hle_fs.c. DM_ROMFS_EDITS is the table's path (the launcher passes the one in its assets); unset or 0: none.
//   file <TAB> <RomFS path, no leading slash> <TAB> <size, uncompressed for a .zs>
//   <offset, hex> <TAB> <original bytes, hex, - for none> <TAB> <new bytes, hex, - for none>     (rows of the file above, ascending, not overlapping; offsets are in the original)
//   dict <TAB> <RomFS path of a .zs SARC that holds the game's zstd dictionaries>
// A file's rows apply together or not at all: another size, or one original byte that is not there (a mod's file, another version, a file changed before), serves the file as it is
#include <sys/mman.h>
typedef struct { uint32_t off, on, nn; const uint8_t *o, *n; } re_row;
typedef struct { const char *path; size_t size; re_row *r; int nr; _Atomic int told; } re_file;
static struct { char *text; re_file *f; int nf; const char *dict; } g_re;
static pthread_once_t g_re_once = PTHREAD_ONCE_INIT; static __thread int g_re_busy;
struct ZSTD_DCtx_s *ZSTD_createDCtx(void); size_t ZSTD_freeDCtx(struct ZSTD_DCtx_s *);
size_t ZSTD_decompress_usingDict(struct ZSTD_DCtx_s *, void *, size_t, const void *, size_t, const void *, size_t);
unsigned ZSTD_getDictID_fromFrame(const void *, size_t);

static int re_hex(char *s, uint8_t **out) {   // the bytes of a hex field, written over its text; -1 = not one
    if (!strcmp(s, "-")) { *out = (uint8_t *)s; return 0; }
    int n = 0; uint8_t *d = (uint8_t *)s;
    for (; s[2 * n]; n++) { char t[3] = {s[2 * n], s[2 * n + 1], 0}, *e; if (!t[1]) return -1; long v = strtol(t, &e, 16); if (*e || t[0] == '-' || t[0] == '+' || t[0] == ' ') return -1; d[n] = (uint8_t)v; }
    *out = d; return n ? n : -1;
}
static void re_load(void) {
    const char *p = getenv("DM_ROMFS_EDITS"); if (!p || !*p || !strcmp(p, "0")) return;
    FILE *f = fopen(p, "rb"); if (!f) { LOG("[RED] game data edits: cannot open %s: none are made", p); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); char *t = n > 0 && n < (8 << 20) ? malloc((size_t)n + 1) : NULL;
    int ok = t && fread(t, 1, (size_t)n, f) == (size_t)n; fclose(f); if (!ok) { free(t); LOG("[RED] game data edits: cannot read %s: none are made", p); return; }
    t[n] = 0; int lines = 1; for (long i = 0; i < n; i++) lines += t[i] == '\n';
    re_file *fs = calloc((size_t)lines, sizeof *fs); re_row *rs = calloc((size_t)lines, sizeof *rs); int nf = 0, nr = 0, ln = 0; const char *dict = NULL;
    for (char *s = t, *e; fs && rs && *s; s = e) {
        e = s + strcspn(s, "\n"); if (*e) *e++ = 0; ln++; s[strcspn(s, "\r")] = 0;
        if (!*s || *s == '#') continue;
        char *b = strchr(s, '\t'), *c = NULL, *q; if (b) { *b++ = 0; c = strchr(b, '\t'); if (c) *c++ = 0; }
        if (b && !c && !strcmp(s, "dict")) { dict = b; continue; }
        if (c && !strcmp(s, "file")) { fs[nf++] = (re_file){.path = b, .size = strtoull(c, NULL, 0), .r = rs + nr}; continue; }
        uint32_t off = c ? (uint32_t)strtoul(s, &q, 16) : 0; uint8_t *ob, *nb; int on, nn;
        re_file *l = nf ? &fs[nf - 1] : NULL; re_row *pr = l && l->nr ? &l->r[l->nr - 1] : NULL;
        if (!c || *q || !l || (on = re_hex(b, &ob)) < 0 || (nn = re_hex(c, &nb)) < 0 || (pr && off < pr->off + pr->on) || off > l->size || (size_t)on > l->size - off) {
            LOG("[RED] game data edits: line %d of %s is not a row: none are made", ln, p); free(fs); free(rs); free(t); return;
        }
        rs[nr++] = (re_row){off, (uint32_t)on, (uint32_t)nn, ob, nb}; l->nr++;
    }
    if (!fs || !rs) { free(fs); free(rs); free(t); return; }
    g_re.text = t; g_re.f = fs; g_re.dict = dict; g_re.nf = nf; LOG("game data edits: %d in %d file(s), from the profile (DM_ROMFS_EDITS)", nr, nf);
}
static int re_applies(const re_file *f, const uint8_t *a, size_t n) {
    if (n != f->size) return 0;
    for (int i = 0; i < f->nr; i++) if (memcmp(a + f->r[i].off, f->r[i].o, f->r[i].on)) return 0;
    return 1;
}
static uint8_t *re_apply(const re_file *f, const uint8_t *a, size_t n, size_t *out) {
    size_t add = 0; for (int i = 0; i < f->nr; i++) add += f->r[i].nn;
    uint8_t *o = malloc(n + add + 1); size_t w = 0, at = 0; if (!o) return NULL;
    for (int i = 0; i < f->nr; i++) { const re_row *r = &f->r[i]; memcpy(o + w, a + at, r->off - at); w += r->off - at; memcpy(o + w, r->n, r->nn); w += r->nn; at = (size_t)r->off + r->on; }
    memcpy(o + w, a + at, n - at); *out = w + n - at; return o;
}
static uint8_t *re_read(const char *path, size_t *n) {   // a whole file as the game would read it
    uint64_t h = 0; int64_t sz = 0; size_t got = 0; uint8_t *b = NULL;
    if (h_fs_OpenFile(&h, path, MODE_READ) != RES_OK) return NULL;
    if (h_fs_GetFileSize(&sz, h) == RES_OK && sz > 0 && sz < (1ll << 30) && (b = malloc((size_t)sz)) && (h_fs_ReadFile(&got, h, 0, b, (size_t)sz) != RES_OK || got != (size_t)sz)) { free(b); b = NULL; }
    h_fs_CloseFile(h); *n = (size_t)sz; return b;
}
static uint8_t *re_unzs(const uint8_t *z, size_t zn, const uint8_t *dict, size_t dn, size_t *n) {
    unsigned long long an = ZSTD_getFrameContentSize(z, zn); if (!an || an >= (1ull << 30)) return NULL;
    uint8_t *a = malloc((size_t)an); struct ZSTD_DCtx_s *c = ZSTD_createDCtx();
    if (a && c && ZSTD_decompress_usingDict(c, a, (size_t)an, z, zn, dict, dn) != (size_t)an) { free(a); a = NULL; }
    if (c) ZSTD_freeDCtx(c); else { free(a); a = NULL; }
    *n = (size_t)an; return a;
}
// The dictionary with this number, a pointer into the pack's files (a SARC: 'SARC', the data's offset at 0xC; 'SFAT' at 0x14, its count at 0x1A, 16-byte nodes from 0x20 with begin and end)
static const uint8_t *re_dict(const uint8_t *s, size_t n, unsigned id, size_t *dn) {
    uint32_t data, cnt, b, e, m, i2; if (n < 0x20 || memcmp(s, "SARC", 4) || memcmp(s + 0x14, "SFAT", 4)) return NULL;
    memcpy(&data, s + 0xC, 4); cnt = (uint32_t)s[0x1A] | (uint32_t)s[0x1B] << 8;
    for (uint32_t i = 0; i < cnt && 0x30 + 16ull * i <= n; i++) {
        memcpy(&b, s + 0x28 + 16 * i, 4); memcpy(&e, s + 0x2C + 16 * i, 4); if (e < b || e - b < 8 || (uint64_t)data + e > n) continue;
        memcpy(&m, s + data + b, 4); memcpy(&i2, s + data + b + 4, 4); if (m == 0xEC30A437u && i2 == id) { *dn = e - b; return s + data + b; }
    }
    return NULL;
}
// An anonymous file holding these bytes, as they are or as a zstd frame of raw blocks; -1 = none
static int re_serve(const uint8_t *a, size_t n, int zs) {
    int fd = lb_anon_fd(); if (fd < 0) return -1;
    uint8_t hd[13] = {0x28, 0xb5, 0x2f, 0xfd, 0xe0}; for (int i = 0; i < 8; i++) hd[5 + i] = (uint8_t)((unsigned long long)n >> (8 * i));   // single segment, an 8-byte content size (the game reads it)
    int ok = !zs || write(fd, hd, 13) == 13;
    for (size_t at = 0; ok && at < n;) {
        size_t len = zs && n - at > 131072 ? 131072 : n - at; uint32_t b = (uint32_t)(len << 3) | (at + len == n); uint8_t bh[3] = {(uint8_t)b, (uint8_t)(b >> 8), (uint8_t)(b >> 16)};
        ok = !zs || write(fd, bh, 3) == 3;
        for (size_t put = 0; ok && put < len;) { ssize_t k = write(fd, a + at + put, len - put); if (k <= 0) ok = 0; else put += (size_t)k; }
        at += len;
    }
    if (!ok || fd >= (int)sizeof g_fmode) { close(fd); return -1; }
    return fd;
}
static int romfs_edits_open(const char *path, int mode) {   // -1: not a file of the table, or served as it is
    pthread_once(&g_re_once, re_load);
    if (!g_re.nf || g_re_busy || !path || (mode & (MODE_WRITE | MODE_APPEND))) return -1;
    const char *c = strchr(path, ':'); if (!c) return -1; for (c++; *c == '/'; c++) {}
    int i = 0; while (i < g_re.nf && strcmp(g_re.f[i].path, c)) i++;
    if (i == g_re.nf) return -1;
    g_re_busy = 1; int fd = -1; size_t n = 0, an = 0, on = 0, pl = strlen(c); int zs = pl > 3 && !strcmp(c + pl - 3, ".zs"); re_file *f = &g_re.f[i]; const char *why = "cannot be read";
    uint8_t *z = re_read(path, &n), *a = z, *o = NULL; an = n;
    if (z && zs) {
        unsigned id = ZSTD_getDictID_fromFrame(z, n); uint8_t *dz = NULL, *ds = NULL; const uint8_t *d = NULL; size_t dzn = 0, dsn = 0, dn = 0;
        if (id && g_re.dict) { char dp[512]; snprintf(dp, sizeof dp, "%.*s:/%s", (int)(strchr(path, ':') - path), path, g_re.dict); dz = re_read(dp, &dzn); if (dz) ds = re_unzs(dz, dzn, NULL, 0, &dsn); if (ds) d = re_dict(ds, dsn, id, &dn); }
        a = id && !d ? NULL : re_unzs(z, n, d, dn, &an); why = "does not decompress"; free(dz); free(ds);
    }
    if (a) {
        for (why = "is not the file its edits are for"; i < g_re.nf; i++) if (!strcmp(g_re.f[i].path, c) && re_applies(&g_re.f[i], a, an)) break;
        if (i < g_re.nf) { f = &g_re.f[i]; why = "could not be made"; if ((o = re_apply(f, a, an, &on))) fd = re_serve(o, on, zs); }
    }
    if (!atomic_exchange(&f->told, 1)) { if (fd >= 0) LOG("game data edits: %s served with %d edit(s)", path, f->nr); else LOG("game data edits: %s %s: served as it is", path, why); }
    if (a != z) free(a);
    free(z); free(o); g_re_busy = 0; return fd;
}
