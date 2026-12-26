// GANUPI: a profile's changes of the game's data (romfs_edits.h) through hle_fs.c, as a game opens its files. It runs on the device (the host is for Android arm64):
//   make -C dm/host/tests GAME=<title ID> NDK=<the NDK's folder> build/t_romfs_edits_device, then adb push it to /data/local/tmp and run it there
//   t_romfs_edits_device                                  made-up files in $TMPDIR (else /data/local/tmp)
//   t_romfs_edits_device <romfs folder> <table> <want>    a game's own files: each file of the table read whole against <want>/<path> (uncompressed); exit status 0 when all are the same
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../hle_fs.c"
#include "nup_fixture_zst.h"
struct dm_flags g_flag; uint64_t g_t0_ns; uint64_t now_ns(void) { return 0; }   // stubs, as in t_nup_dump.c
void dm_guest_write_prepare(void *a, size_t n) { (void)a; (void)n; }
static int bad;
#define CHECK(c, ...) do { int c_ = (c); if (!c_) bad++; printf("  %s ", c_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); } while (0)
static void put(const char *p, const void *b, size_t n) { FILE *f = fopen(p, "wb"); if (!f || fwrite(b, 1, n, f) != n) { perror(p); exit(2); } fclose(f); }
static int is(const char *path, const char *want) { size_t n = 0; uint8_t *b = re_read(path, &n); int r = b && n == strlen(want) && !memcmp(b, want, n); free(b); return r; }
static int table(const char *p, const char *t) { put(p, t, strlen(t)); g_re.nf = 0; re_load(); return g_re.nf; }
static int game(char **v) {
    char l[8192], p[2048]; int all = 0, good = 0; setenv("DM_ROMFS", v[1], 1); setenv("DM_ROMFS_EDITS", v[2], 1); h_fs_MountRom("rom", NULL, 0);
    FILE *t = fopen(v[2], "r"); if (!t) return 2;
    while (fgets(l, sizeof l, t)) {
        if (strncmp(l, "file\t", 5)) continue;
        char *q = l + 5; q[strcspn(q, "\t")] = 0; all++; size_t n = 0, wn = 0; snprintf(p, sizeof p, "rom:/%s", q); uint8_t *b = re_read(p, &n), *z = b;
        if (b && strstr(q, ".zs")) b = re_unzs(z, n, NULL, 0, &n);
        snprintf(p, sizeof p, "%s/%s", v[3], q); FILE *w = fopen(p, "rb"); uint8_t *wb = malloc(32 << 20); if (w) { wn = fread(wb, 1, 32 << 20, w); fclose(w); }
        if (b && n == wn && !memcmp(b, wb, n)) good++; else printf("  FAIL %s (%zu bytes, wanted %zu)\n", q, n, wn);
        if (b != z) free(b);
        free(z); free(wb);
    }
    printf("%d of %d files as wanted\n", good, all); return !all || good != all;
}
int main(int c, char **v) {
    if (c == 4) return game(v);
    const char *td = getenv("TMPDIR"); char root[1024], d[1100], o[1100], t[1100], p[1200]; snprintf(root, sizeof root, "%s/t_re.XXXXXX", td && *td ? td : "/data/local/tmp"); if (!mkdtemp(root)) { perror(root); return 2; }
    snprintf(d, sizeof d, "%s/rom", root); mkdir(d, 0755); snprintf(o, sizeof o, "%s/mod", root); mkdir(o, 0755); snprintf(t, sizeof t, "%s/edits.tsv", root);
    snprintf(p, sizeof p, "%s/a", d); put(p, "only-base", 9); snprintf(p, sizeof p, "%s/b", d); put(p, "base", 4); snprintf(p, sizeof p, "%s/z.zs", d); put(p, nup_zst, sizeof nup_zst); snprintf(p, sizeof p, "%s/a", o); put(p, "mod", 3);
    setenv("DM_ROMFS", d, 1); setenv("DM_ROMFS_EDITS", t, 1); unsetenv("DM_ROMFS_OVERLAY"); uint64_t h; int64_t sz = 0;
    pthread_once(&g_re_once, re_load);   // (no table yet: said once)
    CHECK(table(t, "# a comment\nfile\ta\t9\n0x0\t6f6e6c79\t4f4e\n0x5\t-\t2b2b\n0x8\t65\t-\nfile\tz.zs\t102000\r\n0x5\t30\t58\nfile\tb\t4\n0x0\t58\t59\nfile\tnone\t1\n0x0\t58\t59\n") == 4, "the table is read");
    h_fs_MountRom("rom", NULL, 0);
    CHECK(is("rom:/a", "ON-++bas"), "a change, an insertion and a deletion in one file");
    CHECK(h_fs_OpenFile(&h, "rom:/a", MODE_READ) == RES_OK && h_fs_GetFileSize(&sz, h) == RES_OK && sz == 8 && h_fs_GetFileOpenMode(h) == MODE_READ, "with its new size"); h_fs_CloseFile(h);
    CHECK(is("rom:/b", "base"), "other bytes than the rows': served as it is");
    CHECK(h_fs_OpenFile(&h, "rom:/none", MODE_READ) == RES_PATH_NOT_FOUND, "a file the game lacks stays missing");
    size_t n = 0, an = 0; uint8_t *z = re_read("rom:/z.zs", &n), *a = z ? re_unzs(z, n, NULL, 0, &an) : NULL;
    CHECK(a && an == 102000 && !memcmp(a, "line X0000 of", 13) && !memcmp(a + 34, "line 00001 of", 13), "a zstd file is a zstd frame again, its size in it, with the change");
    g_nmnt = 0; setenv("DM_ROMFS_OVERLAY", o, 1); h_fs_MountRom("rom", NULL, 0); CHECK(is("rom:/a", "mod") && is("rom:/b", "base"), "a mod's file is left alone");
    CHECK(!table(t, "file\ta\t9\n0x9\t6f\t4f\n") && !table(t, "file\ta\t9\n0x4\t2d\t4f\n0x4\t2d\t4f\n") && !table(t, "0x0\t6f\t4f\n") && !table(t, "file\ta\t9\n0x0\t6\t4f\n"), "a row past the end, one over another, one without a file, half a byte: no edits at all");
    snprintf(p, sizeof p, "rm -r '%s'", root); if (system(p)) perror(p);
    printf("%s\n", bad ? "FAILED" : "all ok"); return !!bad;
}
