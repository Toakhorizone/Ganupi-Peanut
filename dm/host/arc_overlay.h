// PEANUTS: mods' loose files inside a Monolith archive (ARH1 index `<name>.arh` + data `<name>.ard`: Xenoblade Chronicles 2 and 3, Definitive Edition).
// These games open two files and read everything else through the index, so a mod's loose romfs/bdat/... or romfs/chr/... is never asked for by its path. On a console
// such mods come with a loader plugin that hooks the game's own reads. Here the index the game reads is patched in memory instead: the entry of every path a mod folder
// has points past the archive's end, stored uncompressed, and reads there are served from the mod's file (hle_fs.c). The game's files are only read.
//
// A mod folder may hold a file for one archive only, `<archive name>/<path>` (bf3_dlc04/bdat/gb/game/menu.bdat): it wins over the plain path in that archive. The base
// game and its add-ons carry different versions of the same path, and tables that are read by row number must fit their own version.
//
// Index layout (as dm/gfx/tools/shader_split.py arh_entries reads it): a 48-byte header, an XOR'ed table of path suffixes, an XOR'ed double-array trie, and 24-byte
// entries {u64 offset, u32 stored size, u32 expanded size (0: stored plain), u32 flags (2: an XBC1 wrapper), u32 id}. Only entries change, so the index keeps its size.
#pragma once
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ARC_ALIGN ((uint64_t)1 << 20)   // the mods' files start on a 1 MiB boundary past the archive: a read rounded down to a block never starts in the archive
#define ARC_PATH 1024
typedef struct { char *rel, *host; uint64_t size; int root; } arc_loose;          // rel: "/bdat/..." below the mod folder
typedef struct { arc_loose *v; size_t n, cap; int oom; } arc_index;               // sorted by rel, the first folder's file only
typedef struct { uint64_t off, size; const char *host; } arc_file;
typedef struct { uint8_t *arh; size_t arh_n; uint64_t ard_n, end; arc_file *f; size_t nf, total; } arc_ext;   // arh: the patched index; f sorted by off

static inline uint32_t arc_u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static int arc_cmp(const void *a, const void *b) {
    const arc_loose *x = a, *y = b; int c = strcmp(x->rel, y->rel);
    return c ? c : (x->root > y->root) - (x->root < y->root);
}
static void arc_walk(arc_index *ix, const char *dir, size_t base, int root, int depth) {
    DIR *d = depth < 32 ? opendir(dir) : NULL; if (!d) return;
    struct dirent *e;
    while (!ix->oom && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[ARC_PATH]; struct stat st;
        if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p || stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { arc_walk(ix, p, base, root, depth + 1); continue; }
        if (!S_ISREG(st.st_mode)) continue;
        if (ix->n == ix->cap) {
            size_t c = ix->cap ? ix->cap * 2 : 1024; arc_loose *v = realloc(ix->v, c * sizeof *v);
            if (!v) { ix->oom = 1; break; }
            ix->v = v; ix->cap = c;
        }
        char *h = strdup(p); if (!h) { ix->oom = 1; break; }
        ix->v[ix->n++] = (arc_loose){h + base, h, (uint64_t)st.st_size, root};
    }
    closedir(d);
}
// Every file of the ':'-separated folders, the first folder that has a path winning
static void arc_index_make(arc_index *ix, const char *roots) {
    memset(ix, 0, sizeof *ix); int r = 0;
    while (roots && *roots) {
        size_t n = strcspn(roots, ":"); char dir[ARC_PATH];
        if (n && n < sizeof dir) {
            memcpy(dir, roots, n); dir[n] = 0; while (n > 1 && dir[n - 1] == '/') dir[--n] = 0;
            arc_walk(ix, dir, n, r++, 0);
        }
        roots += strcspn(roots, ":"); if (*roots) roots++;
    }
    if (ix->n) qsort(ix->v, ix->n, sizeof *ix->v, arc_cmp);
    size_t o = 0;
    for (size_t i = 0; i < ix->n; i++) { if (o && !strcmp(ix->v[o - 1].rel, ix->v[i].rel)) free(ix->v[i].host); else ix->v[o++] = ix->v[i]; }
    ix->n = o;
}
static const arc_loose *arc_index_find(const arc_index *ix, const char *rel) {
    size_t a = 0, b = ix->n;
    while (a < b) { size_t m = a + (b - a) / 2; int c = strcmp(ix->v[m].rel, rel); if (!c) return &ix->v[m]; if (c < 0) a = m + 1; else b = m; }
    return NULL;
}
static void arc_ext_free(arc_ext *x) { if (x) { free(x->arh); free(x->f); free(x); } }
// The archive `name` (its file name without .arh) with the mods' files in it. NULL with *why set when the index cannot be used, NULL with *why NULL when no mod has a file of it
static arc_ext *arc_patch(const uint8_t *d, size_t n, uint64_t ard_n, const char *name, const arc_index *ix, const char **why) {
    *why = NULL;
    if (n < 48 || memcmp(d, "arh1", 4)) { *why = "not an ARH1 index"; return NULL; }
    uint32_t count = arc_u32(d + 8), so = arc_u32(d + 12), sn = arc_u32(d + 16), no = arc_u32(d + 20), nn = arc_u32(d + 24), fo = arc_u32(d + 28), fn = arc_u32(d + 32);
    if ((uint64_t)nn != (uint64_t)count * 8 || so > n || sn > n - so || no > n || nn > n - no || fo > n || (uint64_t)fn * 24 > n - fo || !count || sn < 6) { *why = "its tables are out of bounds"; return NULL; }
    uint32_t key = arc_u32(d + 36) ^ 0xf3f35353u; uint8_t kb[4]; memcpy(kb, &key, 4);
    uint8_t *s = malloc(sn), *nd = malloc(nn); arc_ext *x = calloc(1, sizeof *x);
    if (x) { x->arh = malloc(n); x->f = malloc((fn ? fn : 1) * sizeof *x->f); }
    if (!s || !nd || !x || !x->arh || !x->f) { *why = "out of memory"; goto fail; }
    memcpy(x->arh, d, n); x->arh_n = n; x->ard_n = ard_n; x->end = (ard_n + ARC_ALIGN - 1) & ~(ARC_ALIGN - 1); x->total = fn;
    // whole 32-bit words are XOR'ed, a last partial word stays plain
    for (uint32_t i = 0; i < sn; i++) s[i] = d[so + i] ^ (i < (sn & ~3u) ? kb[i & 3] : 0);
    for (uint32_t i = 0; i < nn; i++) nd[i] = d[no + i] ^ kb[i & 3];
    size_t nlen = strlen(name);
    for (uint32_t i = 0; i < count; i++) {
        int32_t nxt = (int32_t)arc_u32(nd + 8 * (size_t)i), prev = (int32_t)arc_u32(nd + 8 * (size_t)i + 4);
        if (nxt >= 0 || prev < 0) continue;   // not the end of a path
        uint32_t off = (uint32_t)-(int64_t)nxt; const uint8_t *e = off < sn ? memchr(s + off, 0, sn - off) : NULL;
        if (!e || (size_t)(s + sn - e) < 5) { *why = "a path's end is out of bounds"; goto fail; }
        uint32_t id = arc_u32(e + 1); size_t sl = (size_t)(e - (s + off));
        // the characters from the leaf up to the root, written backwards; room in front for "/<name>"
        char buf[ARC_PATH + 300]; size_t p = ARC_PATH; int bad = 0;
        for (uint32_t cur = i; cur;) {
            int32_t par = (int32_t)arc_u32(nd + 8 * (size_t)cur + 4);
            if (par < 0 || (uint32_t)par >= count || !p) { bad = 1; break; }
            uint32_t ch = cur ^ arc_u32(nd + 8 * (size_t)par); if (!ch || ch > 127) { bad = 1; break; }
            buf[--p] = (char)ch; cur = (uint32_t)par;
        }
        if (bad) { *why = "a path's trie is damaged"; goto fail; }
        if (sl >= sizeof buf - ARC_PATH || id >= fn) continue;   // longer than any path of these games
        memcpy(buf + ARC_PATH, s + off, sl); buf[ARC_PATH + sl] = 0;
        const arc_loose *l = NULL;
        if (nlen + 1 <= p) { char *q = buf + p - nlen - 1; char *own = q; *q++ = '/'; memcpy(q, name, nlen); l = arc_index_find(ix, own); }
        if (!l) l = arc_index_find(ix, buf + p);
        if (!l || !l->size || l->size > UINT32_MAX) continue;
        uint8_t *en = x->arh + fo + 24 * (size_t)id;
        if (arc_u32(en + 20) != id) {   // entries are stored in the order of their ids; if ever not, look for it
            uint32_t j = 0; while (j < fn && arc_u32(x->arh + fo + 24 * (size_t)j + 20) != id) j++;
            if (j == fn) continue;
            en = x->arh + fo + 24 * (size_t)j;
        }
        uint32_t size = (uint32_t)l->size, zero = 0, flags = arc_u32(en + 16) & ~2u;
        if (x->nf == fn) { *why = "more paths than entries"; goto fail; }
        memcpy(en, &x->end, 8); memcpy(en + 8, &size, 4); memcpy(en + 12, &zero, 4); memcpy(en + 16, &flags, 4);
        x->f[x->nf++] = (arc_file){x->end, l->size, l->host};
        x->end = (x->end + l->size + 15) & ~(uint64_t)15;
    }
    free(s); free(nd);
    if (!x->nf) { arc_ext_free(x); return NULL; }
    return x;
fail:
    free(s); free(nd); arc_ext_free(x); return NULL;
}
// Bytes past the archive's end, from the mods' files (the gaps read as zeros). *got: bytes given, short only at the end. 0 when a mod's file cannot be read (errno set). The
// destination is written with memcpy, never by the kernel: it may be a page the graphics layer write-protects
static int arc_read(const arc_ext *x, uint64_t off, uint8_t *buf, size_t sz, size_t *got) {
    *got = 0; if (off >= x->end) return 1;
    if (sz > x->end - off) sz = (size_t)(x->end - off);
    size_t a = 0, b = x->nf;   // the first file that ends after off
    while (a < b) { size_t m = a + (b - a) / 2; if (x->f[m].off + x->f[m].size <= off) a = m + 1; else b = m; }
    uint64_t at = off, stop = off + sz; uint8_t *tmp = NULL; int ok = 1;
    while (at < stop) {
        if (a == x->nf || x->f[a].off >= stop) { memset(buf + (at - off), 0, (size_t)(stop - at)); break; }
        const arc_file *f = &x->f[a++];
        if (at < f->off) { memset(buf + (at - off), 0, (size_t)(f->off - at)); at = f->off; }
        uint64_t end = f->off + f->size < stop ? f->off + f->size : stop;
        int fd = open(f->host, O_RDONLY | O_CLOEXEC);
        if (fd < 0 || (!tmp && !(tmp = malloc(65536)))) { ok = 0; if (fd >= 0) close(fd); break; }
        while (at < end) {
            ssize_t r = pread(fd, tmp, end - at < 65536 ? (size_t)(end - at) : 65536, (off_t)(at - f->off));
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) { if (!r) errno = EIO; ok = 0; break; }   // shorter than when the index was made
            memcpy(buf + (at - off), tmp, (size_t)r); at += (uint64_t)r;
        }
        int e = errno; close(fd); errno = e;
        if (!ok) break;
    }
    int e = errno; free(tmp); errno = e;
    if (ok) *got = sz;
    return ok;
}
