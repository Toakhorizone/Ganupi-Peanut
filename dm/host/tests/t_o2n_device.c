// GANUPI: the host's reader of a packed RomFS of Ounce2NX (o2n_pack.h) through hle_fs.c, as a game uses it. It runs on the device (the host is for Android arm64):
//   make -C dm/host/tests GAME=<title ID> NDK=<the NDK's folder> build/t_o2n_device, then adb push it to /data/local/tmp and run it there
//   t_o2n_device                                 a made-up pack in $TMPDIR (else /data/local/tmp): files that cross parts, empty ones, listings, incomplete packs
//   t_o2n_device <pack>                          every file of a pack read whole; a .zs file has to begin with zstd's magic, a .webm with Matroska's
//   t_o2n_device <romfs.o2n-pack> <file>.nup     every file of a game's pack against the same version's .nup, read on the device; exit status 0 when all are the same
// dm/tools/tests/test_o2n_pack.py checks the reader alone on a PC
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../hle_fs.c"
struct dm_flags g_flag; uint64_t g_t0_ns; uint64_t now_ns(void) { return 0; }   // stubs, as in t_nup_dump.c
void dm_guest_write_prepare(void *a, size_t n) { (void)a; (void)n; }

static romfs_img *P, *N; static uint32_t *par; static _Atomic uint64_t next = 1, files, bytes, bad, cross;
static int rel(uint64_t k, char *out, size_t n) { uint64_t st[64]; int d = 0; for (; k; k = par[k]) st[d++] = k; size_t at = 0; while (d--) at += snprintf(out + at, n - at, "/%.*s", P->e[st[d]].nlen, P->names + P->e[st[d]].name); return (int)at; }
static void *run(void *u) { (void)u; size_t cap = 4 << 20; uint8_t *a = malloc(cap), *b = malloc(cap); char p[2048], why[200];
    for (uint64_t k; (k = next++) < P->n;) { const img_ent *x = &P->e[k]; if (!x->type) continue; rel(k, p, sizeof p);
        int64_t j = img_find(N, p); if (j < 0 || !N->e[j].type || (!(N->e[j].flags & IMG_ENT_ZSTD) && N->e[j].b != x->b)) { bad++; continue; }
        const uint8_t *z = NULL; if (N->e[j].flags & IMG_ENT_ZSTD) { if (N->e[j].b != x->b || !(z = nup_z_get(N, N->e[j].a, why, sizeof why))) { bad++; continue; } }
        int ok = 1; for (uint64_t o = 0; ok && o < x->b; o += cap) { size_t n = x->b - o < cap ? x->b - o : cap;
            ok = o2n_read(P, a, n, x->a + o) && (z ? !memcmp(a, z + o, n) : romfs_image_read(N->fd, b, n, (off_t)(N->e[j].a + o)) && !memcmp(a, b, n)); }
        if (z) nup_z_put(N, N->e[j].a);
        o2n_parts *q = P->aux; for (uint32_t i = 0; i + 1 < q->n; i++) if (x->a < q->end[i] && x->a + x->b > q->end[i]) cross++;
        if (!ok) bad++; files++; bytes += x->b; }
    return NULL; }
static int compare(char **argv) {
 if (!(P = img_open(argv[1])) || !(N = img_open(argv[2]))) return 1;
    par = calloc(P->n, 4); for (uint64_t k = 0; k < P->n; k++) if (!P->e[k].type) for (uint64_t j = 0; j < P->e[k].b; j++) par[P->e[k].a + j] = (uint32_t)k;
    uint64_t nf = 0; for (uint64_t k = 0; k < N->n; k++) nf += N->e[k].type; pthread_t t[4]; for (int i = 0; i < 4; i++) pthread_create(&t[i], NULL, run, NULL); for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    printf("files %llu of %llu in the .nup, %.2f GB, different or missing %llu, crossing parts %llu\n", (unsigned long long)files, (unsigned long long)nf, bytes / 1e9, (unsigned long long)bad, (unsigned long long)cross); return bad != 0; 
}

static int whole(const char *path) {
    if (!(P = img_open(path))) return 1;
    size_t cap = 16 << 20; uint8_t *b = malloc(cap); uint64_t zs = 0, webm = 0, wrong = 0;
    for (uint64_t k = 1; k < P->n; k++) {
        const img_ent *x = &P->e[k]; const char *n = P->names + x->name; if (!x->type) continue;
        for (uint64_t o = 0; o < x->b; o += cap) if (!o2n_read(P, b, x->b - o < cap ? x->b - o : cap, x->a + o)) { bad++; break; } else if (!o && x->b >= 4) {
            if (x->nlen > 3 && !memcmp(n + x->nlen - 3, ".zs", 3)) { zs++; wrong += !!memcmp(b, "\x28\xb5\x2f\xfd", 4); }
            if (x->nlen > 5 && !memcmp(n + x->nlen - 5, ".webm", 5)) { webm++; wrong += !!memcmp(b, "\x1a\x45\xdf\xa3", 4); } }
        files++; bytes += x->b; }
    o2n_parts *q = P->aux;
    printf("files %llu, folders %llu, %.2f GB in %u parts; not read %llu; .zs %llu, .webm %llu, with another beginning %llu\n", (unsigned long long)files, (unsigned long long)(P->n - files), bytes / 1e9, q->n,
           (unsigned long long)bad, (unsigned long long)zs, (unsigned long long)webm, (unsigned long long)wrong);
    return bad || wrong;
}

static int g_fail;
#define CHECK(c, ...) do { int ok_ = !!(c); printf("  %s ", ok_ ? "ok" : "FAILED"); printf(__VA_ARGS__); putchar('\n'); g_fail += !ok_; } while (0)
static int read_fs(const char *path, char *out, size_t cap) {
    uint64_t h; size_t n = 0; if (h_fs_OpenFile(&h, path, MODE_READ) != RES_OK) return 0;
    int ok = h_fs_ReadFile(&n, h, 0, out, cap - 1) == RES_OK; h_fs_CloseFile(h); out[n] = 0; return ok;
}
int main(int argc, char **argv) {
    if (argc == 3) return compare(argv);
    if (argc == 2) return whole(argv[1]);
    char root[1024], got[64]; snprintf(root, sizeof root, "%s/t_o2n.XXXXXX", getenv("TMPDIR") ?: "/data/local/tmp"); if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
    // parts of 16 bytes: /data/a = "hello, two parts!!" (crosses), /data/a-b empty, /data/c = "xy", /none an empty directory
    {   char pd[1100], f0[1200]; snprintf(pd, sizeof pd, "%s/romfs.o2n-pack", root); mkdir(pd, 0755);
        uint8_t data[34] = "hello, two parts!!"; memcpy(data + 32, "xy", 2); uint8_t ix[256] = "O2NRPAK1"; size_t at = 0x18 + 3 * 8;
        uint32_t n[2] = {4, 3}; uint64_t total = 34, part[3] = {16, 16, 2}; memcpy(ix + 8, n, 8); memcpy(ix + 16, &total, 8); memcpy(ix + 24, part, 24);
        struct { const char *path; uint64_t off, size; uint16_t flags; } it[4] = {{"data/a", 0, 18, 0}, {"data/a-b", 32, 0, 0}, {"data/c", 32, 2, 0}, {"none", 0, 0, 1}};
        for (int i = 0; i < 4; i++) { at = (at + 7) & ~(size_t)7; uint16_t l = (uint16_t)strlen(it[i].path); memcpy(ix + at, &it[i].off, 8); memcpy(ix + at + 8, &it[i].size, 8); memcpy(ix + at + 16, &it[i].flags, 2); memcpy(ix + at + 18, &l, 2); memcpy(ix + at + 20, it[i].path, l); at += 20 + l; }
        for (int i = 0; i < 3; i++) { snprintf(f0, sizeof f0, "%s/%d", pd, i); FILE *f = fopen(f0, "wb"); fwrite(data + 16 * i, 1, part[i], f); fclose(f); }
        romfs_img *m = img_open(pd); CHECK(!m, "without its index the pack is not complete");
        snprintf(f0, sizeof f0, "%s/index", pd); FILE *f = fopen(f0, "wb"); fwrite(ix, 1, at, f); fclose(f);
        setenv("DM_ROMFS", pd, 1); CHECK(h_fs_MountRom("rom", NULL, 0) == RES_OK && g_mnt[0].img && o2n_is_image(g_mnt[0].img), "mounts as an image");
        uint64_t h; size_t got_n = 0; int64_t sz = 0, cnt = 0; char b[32] = {0}; DirectoryEntry de[4];
        CHECK(h_fs_OpenFile(&h, "rom:/data/a", MODE_READ) == RES_OK && h_fs_GetFileSize(&sz, h) == RES_OK && sz == 18 && h_fs_ReadFile(&got_n, h, 0, b, 30) == RES_OK && got_n == 18 && !memcmp(b, "hello, two parts!!", 18), "a file that crosses parts reads whole (%zu)", got_n);
        CHECK(h_fs_ReadFile(&got_n, h, 15, b, 2) == RES_OK && got_n == 2 && !memcmp(b, "s!", 2) && h_fs_ReadFile(&got_n, h, 17, b, 9) == RES_OK && got_n == 1 && *b == '!', "over the seam, and behind it"); h_fs_CloseFile(h);
        CHECK(read_fs("rom:/data/c", got, sizeof got) && !strcmp(got, "xy"), "a file of the last part");
        CHECK(h_fs_OpenFile(&h, "rom:/data/a-b", MODE_READ) == RES_OK && h_fs_ReadFile(&got_n, h, 0, b, 4) == RES_OK && !got_n, "an empty file"); h_fs_CloseFile(h);
        CHECK(h_fs_OpenFile(&h, "rom:/index", MODE_READ) == RES_PATH_NOT_FOUND && h_fs_OpenFile(&h, "rom:/data/A", MODE_READ) == RES_PATH_NOT_FOUND, "neither the pack's own files nor another case is found");
        CHECK(h_fs_OpenDirectory(&h, "rom:/data", DIRMODE_DIR | DIRMODE_FILE) == RES_OK && h_fs_ReadDirectory(&cnt, de, h, 4) == RES_OK && cnt == 3 && !strcmp(de[0].name, "a") && de[0].size == 18 && !strcmp(de[1].name, "a-b") && !strcmp(de[2].name, "c"), "lists a, a-b, c"); h_fs_CloseDirectory(h);
        CHECK(h_fs_OpenDirectory(&h, "rom:/none", DIRMODE_DIR | DIRMODE_FILE) == RES_OK && h_fs_DirCount(&cnt, h) == RES_OK && !cnt, "an empty directory"); h_fs_CloseDirectory(h);
        g_nmnt = 0; snprintf(f0, sizeof f0, "%s/2", pd); truncate(f0, 1); CHECK(!(m = img_open(pd)), "a part that is too short is refused");
    }
    { char c[1100]; snprintf(c, sizeof c, "rm -r '%s'", root); system(c); }
    puts(g_fail ? "FAILED" : "all passed"); return g_fail != 0;
}
