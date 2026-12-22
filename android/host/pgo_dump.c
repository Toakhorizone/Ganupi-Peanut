// GANUPI: only in the build that records the compiler's profile (-PnxPgo=gen, android/host/CMakeLists.txt): the game's process ends with _exit, which writes no profile, so a
// thread writes it every 5 seconds to <the app's files>/pgo/nxhost.profraw. How a profile is made: peanuts-docs/development/android/PGO.md
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int __llvm_profile_write_file(void);
void __llvm_profile_set_filename(const char *);
static char g_path[256], g_tmp[264];
static void *dump_main(void *a) {
    (void)a; pthread_setname_np(pthread_self(), "pgo-dump");
    for (;;) { sleep(5); unlink(g_tmp); if (!__llvm_profile_write_file()) rename(g_tmp, g_path); }   // (the runtime appends to a file it wrote before: every write starts a new one)
    return NULL;
}
__attribute__((constructor)) static void pgo_start(void) {
    char pkg[128] = ""; FILE *f = fopen("/proc/self/cmdline", "re");
    if (!f) return;
    size_t n = fread(pkg, 1, sizeof pkg - 1, f); fclose(f); pkg[n] = 0; pkg[strcspn(pkg, ":")] = 0;   // the package without its process name
    snprintf(g_path, sizeof g_path, "/sdcard/Android/data/%s/files/pgo", pkg); mkdir(g_path, 0770);
    strncat(g_path, "/nxhost.profraw", sizeof g_path - strlen(g_path) - 1);
    snprintf(g_tmp, sizeof g_tmp, "%s.tmp", g_path); __llvm_profile_set_filename(g_tmp);
    pthread_t t; if (!pthread_create(&t, NULL, dump_main, NULL)) pthread_detach(t);
}
