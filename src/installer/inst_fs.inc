/*
 * inst_fs.inc - the few file system calls the installer needs, on Windows and (for the cloud
 * test) on Linux.
 *
 * Paths use '\' throughout. Reading, writing and copying go through stdio (msvcrt); folders,
 * listing and renaming through Win32 calls Windows 95 already had (CreateDirectoryA,
 * GetFileAttributesA, FindFirstFileA, MoveFileA, DeleteFileA). The Linux side turns '\' into '/'
 * and matches every path component ignoring case, as Windows does, so the test lays files out
 * the way a Windows install would (EA's patch names folders in lower case, the disc in upper).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS_MAXPATH 520
typedef int (*fs_list_cb)(const char *name, int is_dir, void *ctx);

#ifdef _WIN32
static const char *fs_native(const char *p, char *buf) { (void)buf; return p; }
static int fs_attr(const char *p) { DWORD a = GetFileAttributesA(p); return a == (DWORD)-1 ? 0 : (a & FILE_ATTRIBUTE_DIRECTORY) ? 2 : 1; }
static int fs_mkdir1(const char *p) { return CreateDirectoryA(p, NULL) || fs_attr(p) == 2; }
static int fs_rename(const char *a, const char *b) { return MoveFileA(a, b) != 0; }
/* clears read-only first: files copied off a CD by hand (the README install) are often read-only */
static int fs_delete(const char *p) { SetFileAttributesA(p, FILE_ATTRIBUTE_NORMAL); return DeleteFileA(p) != 0; }
static int fs_list(const char *dir, fs_list_cb cb, void *ctx)
{
    WIN32_FIND_DATAA fd;
    char pat[FS_MAXPATH];
    HANDLE h;
    _snprintf(pat, sizeof pat, "%s\\*", dir); pat[sizeof pat - 1] = 0;
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return fs_attr(dir) == 2;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        if (!cb(fd.cFileName, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, ctx)) break;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return 1;
}
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <strings.h>
/* the real path: '\' to '/', each existing component matched ignoring case */
static const char *fs_native(const char *p, char *buf)
{
    size_t n = 0;
    const char *s = p;
    buf[0] = 0;
    while (*s) {
        char part[256];
        size_t k = 0;
        DIR *d;
        struct dirent *e;
        if (*s == '\\' || *s == '/') { if (n + 1 < FS_MAXPATH) buf[n++] = '/'; buf[n] = 0; s++; continue; }
        while (*s && *s != '\\' && *s != '/' && k < sizeof part - 1) part[k++] = *s++;
        part[k] = 0;
        d = opendir(n ? buf : ".");
        if (d) {
            while ((e = readdir(d)) != NULL) if (!strcasecmp(e->d_name, part)) { strcpy(part, e->d_name); break; }
            closedir(d);
        }
        if (n + k < FS_MAXPATH) { memcpy(buf + n, part, k); n += k; buf[n] = 0; }
    }
    return buf;
}
static int fs_attr(const char *p) { char b[FS_MAXPATH]; struct stat st; if (stat(fs_native(p, b), &st)) return 0; return S_ISDIR(st.st_mode) ? 2 : 1; }
static int fs_mkdir1(const char *p) { char b[FS_MAXPATH]; return mkdir(fs_native(p, b), 0755) == 0 || fs_attr(p) == 2; }
static int fs_rename(const char *a, const char *c) { char b1[FS_MAXPATH], b2[FS_MAXPATH]; if (fs_attr(c)) return 0; return rename(fs_native(a, b1), fs_native(c, b2)) == 0; }
static int fs_delete(const char *p) { char b[FS_MAXPATH]; return unlink(fs_native(p, b)) == 0; }
static int fs_list(const char *dir, fs_list_cb cb, void *ctx)
{
    char b[FS_MAXPATH], full[FS_MAXPATH];
    DIR *d = opendir(fs_native(dir, b));
    struct dirent *e;
    if (!d) return 0;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(full, sizeof full, "%s\\%s", dir, e->d_name);
        if (!cb(e->d_name, fs_attr(full) == 2, ctx)) break;
    }
    closedir(d);
    return 1;
}
#endif

static FILE *fs_open(const char *p, const char *mode) { char b[FS_MAXPATH]; return fopen(fs_native(p, b), mode); }

/* makes a folder and every folder above it */
static int fs_mkdirs(const char *path)
{
    char b[FS_MAXPATH];
    size_t i, n = strlen(path);
    if (n >= sizeof b) return 0;
    memcpy(b, path, n + 1);
    while (n > 1 && b[n - 1] == '\\') b[--n] = 0;
    for (i = 1; i < n; i++) {
        if (b[i] != '\\' || b[i - 1] == ':' || b[i - 1] == '\\') continue;   /* "C:\", "\\server" */
        b[i] = 0;
        if (!fs_attr(b)) fs_mkdir1(b);           /* may fail for a share's root; the last step tells */
        b[i] = '\\';
    }
    return fs_attr(b) == 2 || fs_mkdir1(b);
}

static unsigned char *fs_read(const char *path, size_t *n)
{
    FILE *f = fs_open(path, "rb");
    long len;
    unsigned char *b;
    *n = 0;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) || (len = ftell(f)) < 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    b = (unsigned char *)malloc((size_t)len + 1);
    if (b && fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[len] = 0; *n = (size_t)len; }
    return b;
}

/* writes a file whole: to <path>.new first, then renamed over the old one */
static int fs_write(const char *path, const void *p, size_t n)
{
    char tmp[FS_MAXPATH];
    FILE *f;
    int ok;
    if (strlen(path) + 5 > sizeof tmp) return 0;
    strcpy(tmp, path); strcat(tmp, ".new");
    f = fs_open(tmp, "wb");
    if (!f) return 0;
    ok = fwrite(p, 1, n, f) == n;
    if (fclose(f)) ok = 0;
    if (ok && fs_attr(path) == 1 && !fs_delete(path)) ok = 0;
    if (ok && !fs_rename(tmp, path)) ok = 0;
    if (!ok) fs_delete(tmp);
    return ok;
}

/* the folder part of a path (up to the last '\'), "" if none */
static void fs_parent(const char *path, char *out, size_t cap)
{
    const char *s = strrchr(path, '\\');
    size_t n = s ? (size_t)(s - path) : 0;
    if (n >= cap) n = cap - 1;
    memcpy(out, path, n); out[n] = 0;
}

static int fs_join(char *out, size_t cap, const char *a, const char *b)
{
    size_t na = strlen(a), nb = strlen(b);
    int sep = na && nb && a[na - 1] != '\\';
    if (na + (size_t)sep + nb + 1 > cap) { out[0] = 0; return 0; }
    memcpy(out, a, na);
    if (sep) out[na++] = '\\';
    memcpy(out + na, b, nb + 1);
    for (; *out; out++) if (*out == '/') *out = '\\';
    return 1;
}
