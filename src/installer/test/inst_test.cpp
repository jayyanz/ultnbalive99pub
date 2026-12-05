/*
 * inst_test - runs the installer's engine (installer/inst_engine.inc) on Linux, for the cloud test.
 *
 *   inst_test SOURCE PATCH DEST RELEASE_DIR DATA_DIR shipped|patch [DEMO2000|- [DEMO2001|-]]
 *
 * SOURCE, PATCH: as the installer takes them (a folder, an image file or a .cue; EA's
 * nbalive99patch_english.exe). RELEASE_DIR holds our release files and DATA_DIR the roster data
 * files: on Windows both are built into the installer, here they stand in for it (the file list
 * is made from RELEASE_DIR). Prints the log; exit code 0 if the install finished. Not part of a
 * release.
 */
#include "nba99_cxx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

NBA99_C_BEGIN
#include "sha256.inc"
#include "viv.inc"
#include "inflate.inc"
#include "zipread.inc"
#include "isoread.inc"
#include "rosterdb.inc"
#include "freeagents.inc"
#include "filefix.inc"
#include "speechfix.inc"
#include "jordanbase.inc"
#include "cabread.inc"
#include "refpack.inc"
#include "jordan2000.inc"
#include "headconv.inc"
#include "../third_party/utkencode/utk.h"
#include "../third_party/utkencode/utkenc.inc"
#include "jordanspeech.inc"
#include "../inst_fs.inc"
#include "../inst_engine.inc"

static const char *g_data_dir, *g_rel_dir;
static unsigned char *g_cache[3];
static size_t g_cache_n[3];
static char g_list[8192];
static unsigned char *g_files[64];
static size_t g_files_n[64];

static int list_cb(const char *name, int is_dir, void *ctx)
{
    char rel[FS_MAXPATH], full[FS_MAXPATH];
    const char *pre = (const char *)ctx;
    fs_join(rel, sizeof rel, pre, name);
    if (is_dir) { fs_join(full, sizeof full, g_rel_dir, rel); fs_list(full, list_cb, rel); }
    else { strcat(g_list, rel); strcat(g_list, "\r\n"); }
    return 1;
}

static void tlog(inst_job *j, const char *line) { (void)j; printf("%s\n", line); }
static const unsigned char *tdata(inst_job *j, const char *name, size_t *n)
{
    int k = !strcmp(name, "nba99_jordan.dat") ? 0 : !strcmp(name, "nba99_cutplayers.dat") ? 1 :
            !strcmp(name, "nba99_jordan_allstar.dat") ? 2 : -1;
    char p[FS_MAXPATH];
    if (!strcmp(name, INST_OURS_LIST)) {
        if (!g_list[0]) fs_list(g_rel_dir, list_cb, (void *)"");
        *n = strlen(g_list);
        return (const unsigned char *)g_list;
    }
    if (k < 0) {
        char line[FS_MAXPATH];
        int i;
        for (i = 0; i < 64 && inst_ours_name(j, i, line, sizeof line); i++)
            if (inst_same(line, name)) {
                if (!g_files[i]) { fs_join(p, sizeof p, g_rel_dir, line); g_files[i] = fs_read(p, &g_files_n[i]); }
                *n = g_files_n[i];
                return g_files[i];
            }
        return NULL;
    }
    if (!g_cache[k]) { snprintf(p, sizeof p, "%s/%s", g_data_dir, name); g_cache[k] = fs_read(p, &g_cache_n[k]); }
    *n = g_cache_n[k];
    return g_cache[k];
}

int main(int argc, char **argv)
{
    static inst_job j;
    if (argc < 7 || argc > 9) { printf("usage: inst_test SOURCE PATCH DEST RELEASE_DIR DATA_DIR shipped|patch [DEMO2000|- [DEMO2001|-]]\n"); return 2; }
    if (argc > 7 && strcmp(argv[7], "-")) strcpy(j.demo2000, argv[7]);
    if (argc > 8 && strcmp(argv[8], "-")) strcpy(j.demo2001, argv[8]);
    strcpy(j.source, argv[1]); strcpy(j.patch, argv[2]); strcpy(j.dest, argv[3]);
    g_rel_dir = argv[4]; g_data_dir = argv[5];
    j.set = !strcmp(argv[6], "patch");
    j.log = tlog; j.data = tdata;
    return inst_run(&j) ? 0 : 1;
}
NBA99_C_END
