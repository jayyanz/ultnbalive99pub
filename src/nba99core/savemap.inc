/* ------------------------------------------------------------------------- */
/* Shared save slots (0.6.0): the rest of the game's file calls on           */
/* saves\DEFAULT                                                             */
/*                                                                           */
/* CreateFileA, GetFileAttributesA and FindFirstFileA already pass names     */
/* through save_redirect (nba99core.cpp). The game also copies, makes,       */
/* deletes, moves and sets attributes on save files (NBACopyFile 0x401340 is */
/* CopyFileA; the Watcom runtime's mkdir, remove and rename are              */
/* CreateDirectoryA, DeleteFileA, RemoveDirectoryA and MoveFileA): those go  */
/* through the hooks below, put in front of the speech-in-memory ones        */
/* (spchmem.inc) so that both apply.                                         */
/* ------------------------------------------------------------------------- */
typedef BOOL (WINAPI *sm_CopyFileA_fn)(LPCSTR, LPCSTR, BOOL);
typedef BOOL (WINAPI *sm_MoveFileA_fn)(LPCSTR, LPCSTR);
typedef BOOL (WINAPI *sm_OnePath_fn)(LPCSTR);
typedef BOOL (WINAPI *sm_CreateDirectoryA_fn)(LPCSTR, LPSECURITY_ATTRIBUTES);
typedef BOOL (WINAPI *sm_SetFileAttributesA_fn)(LPCSTR, DWORD);
static sm_CopyFileA_fn sm_CopyFileA;
static sm_MoveFileA_fn sm_MoveFileA;
static sm_OnePath_fn sm_DeleteFileA, sm_RemoveDirectoryA;
static sm_CreateDirectoryA_fn sm_CreateDirectoryA;
static sm_SetFileAttributesA_fn sm_SetFileAttributesA;
static LONG g_sm_logged;

/* name, or its redirected form in buf */
static const char *sm_map(const char *name, char *buf, size_t cap, const char *call)
{
    if (!save_redirect(name, buf, cap)) return name;
    if (NBA99_DEBUG && InterlockedIncrement(&g_sm_logged) <= 20) LOG("saves: %s %s -> %s", call, name, buf);
    return buf;
}

static BOOL WINAPI h_sm_CopyFileA(LPCSTR a, LPCSTR b, BOOL fail)
{
    char x[MAX_PATH], y[MAX_PATH];
    return sm_CopyFileA(sm_map(a, x, sizeof x, "copy from"), sm_map(b, y, sizeof y, "copy to"), fail);
}
static BOOL WINAPI h_sm_MoveFileA(LPCSTR a, LPCSTR b)
{
    char x[MAX_PATH], y[MAX_PATH];
    return sm_MoveFileA(sm_map(a, x, sizeof x, "move from"), sm_map(b, y, sizeof y, "move to"));
}
static BOOL WINAPI h_sm_DeleteFileA(LPCSTR a)
{
    char x[MAX_PATH];
    return sm_DeleteFileA(sm_map(a, x, sizeof x, "delete"));
}
static BOOL WINAPI h_sm_RemoveDirectoryA(LPCSTR a)
{
    char x[MAX_PATH];
    return sm_RemoveDirectoryA(sm_map(a, x, sizeof x, "remove folder"));
}
static BOOL WINAPI h_sm_CreateDirectoryA(LPCSTR a, LPSECURITY_ATTRIBUTES sa)
{
    char x[MAX_PATH];
    return sm_CreateDirectoryA(sm_map(a, x, sizeof x, "make folder"), sa);
}
static BOOL WINAPI h_sm_SetFileAttributesA(LPCSTR a, DWORD at)
{
    char x[MAX_PATH];
    return sm_SetFileAttributesA(sm_map(a, x, sizeof x, "attributes"), at);
}

static void savemap_setup(HMODULE exe)
{
    int n = 0;
#define SM_HOOK(fn, def) \
    sm_##fn = (sm_##fn##_fn)iat_hook(exe, "KERNEL32.dll", #fn, (void *)h_sm_##fn); \
    if (sm_##fn) n++; else sm_##fn = def;
    SM_HOOK(CopyFileA, CopyFileA)
    SM_HOOK(MoveFileA, MoveFileA)
    SM_HOOK(CreateDirectoryA, CreateDirectoryA)
    SM_HOOK(SetFileAttributesA, SetFileAttributesA)
#undef SM_HOOK
    sm_DeleteFileA = (sm_OnePath_fn)iat_hook(exe, "KERNEL32.dll", "DeleteFileA", (void *)h_sm_DeleteFileA);
    if (sm_DeleteFileA) n++; else sm_DeleteFileA = DeleteFileA;
    sm_RemoveDirectoryA = (sm_OnePath_fn)iat_hook(exe, "KERNEL32.dll", "RemoveDirectoryA", (void *)h_sm_RemoveDirectoryA);
    if (sm_RemoveDirectoryA) n++; else sm_RemoveDirectoryA = RemoveDirectoryA;
    LOG("saves: %d of 6 file calls hooked for the roster set's DEFAULT (plus CreateFileA, GetFileAttributesA, FindFirstFileA)", n);
}
