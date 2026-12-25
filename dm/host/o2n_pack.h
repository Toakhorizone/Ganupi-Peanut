// GANUPI: a packed RomFS of Ounce2NX (<version>/romfs.o2n-pack/ in place of <version>/romfs/) as a RomFS image, read where it is: nothing is unpacked or copied.
// The folder holds the files' data one after the other, uncompressed, in parts "0", "1", ... below 4 GiB (a file may cross from one part into the next), and "index"
// (little endian): "O2NRPAK1", u32 entries, u32 parts, u64 bytes of data, u64 size of each part, then per entry, 8-byte aligned, u64 offset, u64 size, u16 flags
// (1: an empty folder), u16 path length, path (UTF-8, from the RomFS's root, no slash at either end). The packer writes the index last: a folder without it is
// not complete. The format is Ounce2NX's (github.com/traumzip/Ounce2NX, MIT; include/o2n/romfs.h "A packed RomFS", tools/host/o2n_romfs_pack.py); this reader is our own.
// The second form it reads: <version>/romfs/romfs.img.o2n-parts*/ ("0", "1", ...), a whole RomFS image as the console has it, cut into parts of one size (the last one
// shorter) with no index: the image's own header, folder and file tables name the files. Mario Kart World's port for the Switch 1 keeps its data so.
// The image is a romfs_img like DMROMFS1's (the same tree, sorted the same way), its fd O2N_FD: a file's a is its offset in the data, read by o2n_read or, for a
// loop of its own, through o2n_part. The Python tools read the same folder in dm/tools/romfs.py (O2nPack), the launcher in O2nPack.java
#pragma once
#include "romfs_image.h"
#include <stdio.h>

#define O2N_FD (-3)           // romfs_img.fd of such an image (-2 is the dumps', peanuts_nsp.c)
#define O2N_MAX_PARTS 64
#define O2N_IMAGE "romfs.img.o2n-parts"   // how the name of the second form's folder begins
#define O2N_MAX_ENTRIES (1u << 20)
#define O2N_INDEX_MAX (512u << 20)
typedef struct { uint32_t n; int fd[O2N_MAX_PARTS]; uint64_t end[O2N_MAX_PARTS]; } o2n_parts;   // end: where the part ends in the data

static inline int o2n_is_image(const romfs_img *m) { return m && m->fd == O2N_FD; }

// Whether a path is such a folder: by its name (an incomplete one too, so opening it can say what is wrong), else by its index's magic (an add-on's link)
static int o2n_is_pack(const char *path) {
    struct stat st; char p[1200]; size_t n = strlen(path);
    while (n > 1 && path[n - 1] == '/') n--;
    if (n + 8 > sizeof p || stat(path, &st) || !S_ISDIR(st.st_mode)) return 0;
    if (n > 9 && !memcmp(path + n - 9, ".o2n-pack", 9)) return 1;
    size_t b = n; while (b && path[b - 1] != '/') b--;
    if (n - b >= sizeof O2N_IMAGE - 1 && !memcmp(path + b, O2N_IMAGE, sizeof O2N_IMAGE - 1)) return 1;
    snprintf(p, sizeof p, "%.*s/index", (int)n, path);
    int fd = open(p, O_RDONLY | O_CLOEXEC); char h[8]; if (fd < 0) return 0;
    int ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && romfs_image_read(fd, h, 8, 0) && !memcmp(h, "O2NRPAK1", 8);
    close(fd); return ok;
}
// The part that holds byte *at of the data: its descriptor, *at then the offset in it and *len cut at its end
static int o2n_part(const romfs_img *m, int64_t *at, size_t *len) {
    const o2n_parts *x = m->aux; uint32_t k = 0;
    while (k + 1 < x->n && (uint64_t)*at >= x->end[k]) k++;
    uint64_t start = k ? x->end[k - 1] : 0, room = x->end[k] > (uint64_t)*at ? x->end[k] - (uint64_t)*at : 0;
    if (*len > room) *len = (size_t)room;
    *at -= (int64_t)start; return x->fd[k];
}
// As romfs_image_read, over the parts
static int o2n_read(const romfs_img *m, void *buf, size_t size, uint64_t off) {
    for (size_t got = 0; got < size;) {
        int64_t at = (int64_t)(off + got); size_t n = size - got; int fd = o2n_part(m, &at, &n);
        if (!n) { errno = EINVAL; return 0; }
        if (!romfs_image_read(fd, (char *)buf + got, n, (off_t)at)) return 0;
        got += n;
    }
    return 1;
}
static void o2n_free(void *aux) { o2n_parts *x = aux; if (!x) return; for (uint32_t k = 0; k < x->n; k++) if (x->fd[k] >= 0) close(x->fd[k]); free(x); }

// A path of the index. Sorted folder by folder: the slash before every other byte, so a folder's entries stand together and its children in the order of their names
typedef struct { const char *path; uint16_t len, dir; uint64_t off, size; } o2n_item;
static int o2n_item_cmp(const void *pa, const void *pb) {
    const o2n_item *a = pa, *b = pb; size_t n = a->len < b->len ? a->len : b->len;
    for (size_t i = 0; i < n; i++) if (a->path[i] != b->path[i]) {
        int x = a->path[i] == '/' ? 0 : (uint8_t)a->path[i], y = b->path[i] == '/' ? 0 : (uint8_t)b->path[i];
        return x - y;
    }
    return (a->len > b->len) - (a->len < b->len);
}
static uint32_t o2n_u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t o2n_u64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
// The second form's files as items, from the image's own tables: the header (u64 its size 0x50, then offset and size of the folders' hash table, the folder table, the
// files' hash table and the file table, and where the data begins), a folder {u32 parent, sibling, first folder, first file, hash next, name length, name} and a file
// {u32 parent, sibling, u64 offset, size, u32 hash next, name length, name}, each 4-byte aligned. *d keeps the paths. 0 with why
static int o2n_image_items(o2n_parts *x, const char *dir, uint8_t **d, o2n_item **it, uint32_t *count, char *why, size_t wn) {
    romfs_img tmp = {.aux = x}; uint8_t h[0x50], *dt = NULL, *ft = NULL; uint32_t *no = NULL, (*fo)[2] = NULL; struct stat st; char p[1300]; int ok = 0; uint64_t sum = 0, first = 0, last = 0;
    #define O2N_NO(...) do { snprintf(why, wn, __VA_ARGS__); goto out; } while (0)
    for (uint32_t k = 0; k < O2N_MAX_PARTS; k++) x->fd[k] = -1;
    for (uint32_t k = 0; k <= O2N_MAX_PARTS; k++) {
        snprintf(p, sizeof p, "%s/%u", dir, k); int fd = open(p, O_RDONLY | O_CLOEXEC);
        if (fd < 0) break;
        if (k == O2N_MAX_PARTS || fstat(fd, &st) || !S_ISREG(st.st_mode)) { close(fd); O2N_NO("its part %u cannot be read", k); }
        x->fd[k] = fd; x->n = k + 1; x->end[k] = sum += (uint64_t)st.st_size;
        if (!k) first = (uint64_t)st.st_size; else if (last != first || (uint64_t)st.st_size > first) O2N_NO("its part %u has another size than its first: unpacking or copying it did not finish", last != first ? k - 1 : k);
        last = (uint64_t)st.st_size;
    }
    if (!x->n || sum < sizeof h || !o2n_read(&tmp, h, sizeof h, 0) || o2n_u64(h) != 0x50) O2N_NO("its part 0 is not there or no RomFS image");
    uint64_t da = o2n_u64(h + 24), dn = o2n_u64(h + 32), fa = o2n_u64(h + 56), fn = o2n_u64(h + 64), data = o2n_u64(h + 72);
    if (dn < 24 || dn > O2N_INDEX_MAX || fn > O2N_INDEX_MAX || data > (uint64_t)INT64_MAX || da > (uint64_t)INT64_MAX || fa > (uint64_t)INT64_MAX) O2N_NO("its part 0 is no RomFS image");
    if (da + dn > sum || fa + fn > sum || data > sum) O2N_NO("it has %llu of at least %llu bytes: unpacking or copying it did not finish", (unsigned long long)sum, (unsigned long long)(da + dn > fa + fn ? da + dn : fa + fn));
    if (!(dt = malloc(dn)) || !(ft = malloc(fn + 1)) || !(no = calloc(dn / 4 + 1, 4)) || !(fo = calloc(dn / 24 + 1, sizeof *fo))) O2N_NO("out of memory");   // no: a folder's number + 1 by its place; fo: {place, bytes of its path}
    if (!o2n_read(&tmp, dt, dn, da) || !o2n_read(&tmp, ft, fn, fa)) O2N_NO("its tables cannot be read");
    uint32_t nd = 0, nf = 0, empty = 0; size_t bytes = 0;
    for (uint64_t at = 0; at + 24 <= dn; nd++) {   // the folders in the order they stand: a parent before its folders
        uint32_t up = o2n_u32(dt + at), len = o2n_u32(dt + at + 20), mine = 0;
        if (len > dn - at - 24 || len >= 0x300 || (!nd) != !len || up / 4 > dn / 4 || up % 4 || (nd && !no[up / 4])) O2N_NO("its folder table is damaged (%u)", nd);
        if (nd) { uint32_t u = fo[no[up / 4] - 1][1]; mine = u + (u ? 1 : 0) + len; if (mine >= 0x300) O2N_NO("its folder table is damaged (%u)", nd); }
        fo[nd][0] = (uint32_t)at; fo[nd][1] = mine; no[at / 4] = nd + 1;
        if (nd && o2n_u32(dt + at + 8) == ~0u && o2n_u32(dt + at + 12) == ~0u) { empty++; bytes += mine + 1; }
        at += 24 + (((uint64_t)len + 3) & ~3ull);
    }
    for (uint64_t at = 0; at + 32 <= fn; nf++) {
        uint32_t up = o2n_u32(ft + at), len = o2n_u32(ft + at + 28); uint64_t off = o2n_u64(ft + at + 8), size = o2n_u64(ft + at + 16);
        if (!len || len > fn - at - 32 || len >= 0x300 || up / 4 > dn / 4 || up % 4 || !no[up / 4] || off > sum - data || size > sum - data - off || nf >= O2N_MAX_ENTRIES) O2N_NO("its file table is damaged (%u)", nf);
        bytes += fo[no[up / 4] - 1][1] + 1 + len + 1; at += 32 + (((uint64_t)len + 3) & ~3ull);
    }
    if (!(nf + empty) || !(*d = malloc(bytes)) || !(*it = calloc(nf + empty, sizeof **it))) O2N_NO("it has no files, or out of memory");
    size_t used = 0; uint32_t k = 0;
    for (uint64_t f = 0, at = 0, e = 1; k < nf + empty; ) {   // each path: its name, and its folders' names in front of it
        const uint8_t *name; uint32_t len, up; o2n_item *i = &(*it)[k];
        if (f < nf) { name = ft + at + 32; len = o2n_u32(ft + at + 28); up = o2n_u32(ft + at); i->off = data + o2n_u64(ft + at + 8); i->size = o2n_u64(ft + at + 16); at += 32 + (((uint64_t)len + 3) & ~3ull); f++; }
        else { while (o2n_u32(dt + fo[e][0] + 8) != ~0u || o2n_u32(dt + fo[e][0] + 12) != ~0u) e++; name = dt + fo[e][0] + 24; len = o2n_u32(dt + fo[e][0] + 20); up = o2n_u32(dt + fo[e][0]); i->dir = 1; e++; }
        uint32_t u = fo[no[up / 4] - 1][1], all = u + (u ? 1 : 0) + len; char *o = (char *)*d + used;
        if (all >= 0x300) O2N_NO("its file table is damaged (a path of %u bytes)", all);
        memcpy(o + all - len, name, len);
        for (uint32_t w = up, end = all - len; w; w = o2n_u32(dt + w)) { uint32_t l = o2n_u32(dt + w + 20); o[--end] = '/'; end -= l; memcpy(o + end, dt + w + 24, l); }
        for (uint32_t c = all - len; c < all; c++) if (!o[c] || o[c] == '/') O2N_NO("its file table is damaged (a name)");
        i->path = o; i->len = (uint16_t)all; used += all; k++;
    }
    *count = nf + empty; ok = 1;
out:
    #undef O2N_NO
    free(dt); free(ft); free(no); free(fo); return ok;
}
// NULL (why says what is wrong, in words) for a folder that is not a complete pack. romfs_image_close closes what this opened
static romfs_img *o2n_open(const char *dir, char *why, size_t wn) {
    char p[1300]; uint8_t *d = NULL; romfs_img *m = NULL; o2n_parts *x = NULL; o2n_item *it = NULL; uint64_t (*run)[3] = NULL; int fd; struct stat st; uint32_t count, nparts; size_t names = 0, most = 1;   // most: every slash a folder of its own
    #define O2N_BAD(...) do { snprintf(why, wn, __VA_ARGS__); goto bad; } while (0)
    size_t dl = strlen(dir); while (dl > 1 && dir[dl - 1] == '/') dl--;
    size_t db = dl; while (db && dir[db - 1] != '/') db--;
    if (dl - db >= sizeof O2N_IMAGE - 1 && !memcmp(dir + db, O2N_IMAGE, sizeof O2N_IMAGE - 1)) {
        if (!(x = calloc(1, sizeof *x))) O2N_BAD("out of memory");
        if (!o2n_image_items(x, dir, &d, &it, &count, why, wn)) goto bad;
        for (uint32_t k = 0; k < count; k++) { names += it[k].len; most++; for (size_t c = 0; c < it[k].len; c++) most += it[k].path[c] == '/'; }
        goto tree;
    }
    snprintf(p, sizeof p, "%s/index", dir);
    if ((fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) O2N_BAD("it has no index file: unpacking or copying it did not finish");
    if (fstat(fd, &st) || st.st_size < 0x18 || st.st_size > (off_t)O2N_INDEX_MAX || !(d = malloc((size_t)st.st_size)) || !romfs_image_read(fd, d, (size_t)st.st_size, 0)) {
        close(fd); O2N_BAD("its index cannot be read"); }
    close(fd);
    size_t size = (size_t)st.st_size; uint64_t total, sum = 0;
    memcpy(&count, d + 8, 4); memcpy(&nparts, d + 12, 4); memcpy(&total, d + 16, 8);
    if (memcmp(d, "O2NRPAK1", 8) || !nparts || nparts > O2N_MAX_PARTS || !count || count > O2N_MAX_ENTRIES || size < 0x18 + 8 * (size_t)nparts) O2N_BAD("its index is damaged (header)");
    if (!(x = calloc(1, sizeof *x))) O2N_BAD("out of memory");
    x->n = nparts; for (uint32_t k = 0; k < nparts; k++) x->fd[k] = -1;
    for (uint32_t k = 0; k < nparts; k++) {
        uint64_t s; memcpy(&s, d + 0x18 + 8 * k, 8);
        if (!s || s > UINT32_MAX) O2N_BAD("its index is damaged (part sizes)");
        x->end[k] = sum += s;
        snprintf(p, sizeof p, "%s/%u", dir, k);
        if ((x->fd[k] = open(p, O_RDONLY | O_CLOEXEC)) < 0 || fstat(x->fd[k], &st)) O2N_BAD("its part %u is missing: unpacking or copying it did not finish", k);
        if ((uint64_t)st.st_size != s) O2N_BAD("its part %u has %llu of %llu bytes: unpacking or copying it did not finish", k, (unsigned long long)st.st_size, (unsigned long long)s);
    }
    if (sum != total) O2N_BAD("its index is damaged (part sizes)");
    if (!(it = malloc(count * sizeof *it))) O2N_BAD("out of memory");
    size_t at = 0x18 + 8 * (size_t)nparts;
    for (uint32_t k = 0; k < count; k++) {
        o2n_item *i = &it[k]; uint16_t flags; at = (at + 7) & ~(size_t)7;
        if (at + 20 > size) O2N_BAD("its index is damaged (entry %u)", k);
        memcpy(&i->off, d + at, 8); memcpy(&i->size, d + at + 8, 8); memcpy(&flags, d + at + 16, 2); memcpy(&i->len, d + at + 18, 2);
        i->path = (const char *)d + at + 20; i->dir = flags & 1; at += 20;
        if (!i->len || i->len >= 0x300 || i->len > size - at || flags > 1 || i->size > total || i->off > total - i->size) O2N_BAD("its index is damaged (entry %u)", k);
        at += i->len; names += i->len; most++;
        for (size_t c = 0, b = 0; c <= i->len; c++) {   // no empty, "." or ".." component, no NUL
            if (c < i->len && i->path[c] != '/') { if (!i->path[c]) O2N_BAD("its index is damaged (entry %u)", k); continue; }
            if (c == b || (c - b == 1 && i->path[b] == '.') || (c - b == 2 && i->path[b] == '.' && i->path[b + 1] == '.')) O2N_BAD("its index is damaged (entry %u)", k);
            b = c + 1; if (c < i->len) most++;
        }
    }
tree:
    qsort(it, count, sizeof *it, o2n_item_cmp);
    // the tree, folders breadth first as in a DMROMFS1 image: run[k] = the items of folder k and how much of their paths leads to it
    if (names > UINT32_MAX || !(m = calloc(1, sizeof *m)) || !(m->e = calloc(1, most * sizeof(img_ent) + names)) || !(run = malloc(most * sizeof *run))) O2N_BAD("out of memory");
    char *pool = (char *)(m->e + most); uint32_t used = 0; uint64_t n = 1;
    m->names = pool; run[0][0] = 0; run[0][1] = count; run[0][2] = 0;
    for (uint64_t k = 0; k < n; k++) {
        if (m->e[k].type) continue;
        m->e[k].a = n;
        for (uint64_t i = run[k][0], hi = run[k][1], skip = run[k][2]; i < hi;) {
            const char *c = it[i].path + skip; size_t len = 0, left = it[i].len - skip; while (len < left && c[len] != '/') len++;
            uint64_t j = i + 1; int leaf = len == left;
            while (j < hi && it[j].len - skip >= len && !memcmp(it[j].path + skip, c, len) && (it[j].len - skip == len || it[j].path[skip + len] == '/')) j++;
            if (leaf && j != i + 1) O2N_BAD("its index is damaged (%.*s is there twice)", (int)it[i].len, it[i].path);
            img_ent *e = &m->e[n]; memcpy(pool + used, c, len); e->name = used; e->nlen = (uint16_t)len; used += (uint32_t)len;
            if (leaf && !it[i].dir) { e->type = 1; e->a = it[i].off; e->b = it[i].size; }
            else { run[n][0] = leaf ? j : i; run[n][1] = j; run[n][2] = skip + len + 1; }   // an empty folder: no items
            n++; i = j;
        }
        m->e[k].b = n - m->e[k].a;
    }
    m->n = n; m->fd = O2N_FD; m->aux = x; m->aux_free = o2n_free;
    free(run); free(it); free(d); return m;
bad:
    #undef O2N_BAD
    free(run); free(it); free(d); o2n_free(x); if (m) { free(m->e); free(m); }
    errno = EINVAL; return NULL;
}
