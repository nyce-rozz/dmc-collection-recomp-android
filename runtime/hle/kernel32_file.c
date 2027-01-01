/* KERNEL32: arquivos. GPL-3.0 */
#define _GNU_SOURCE
#include "hle_all.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <fnmatch.h>
#include <sys/stat.h>

typedef struct { int fd; } RtFile;

uint32_t rt_errno_to_win(int e)
{
    switch (e) {
    case ENOENT: case ENOTDIR: return 2;   /* ERROR_FILE_NOT_FOUND (3 para diretório, mas o jogo só compara != 0) */
    case EACCES: case EPERM: return 5;     /* ERROR_ACCESS_DENIED */
    case EEXIST: return 183;               /* ERROR_ALREADY_EXISTS */
    case ENOSPC: return 112;               /* ERROR_DISK_FULL */
    default: return 31;                    /* ERROR_GEN_FAILURE */
    }
}

static uint64_t open_host(const char *win, uint32_t access, uint32_t disposition)
{
    char *host = rt_path_to_host(win);
    if (!host) { rt_set_last_error(3); return INVALID_HANDLE_VALUE; }   /* ERROR_PATH_NOT_FOUND */
    int rd = !!(access & 0x80000000u) || !(access & 0x40000000u), wr = !!(access & 0x40000000u);
    int fl = rd && wr ? O_RDWR : wr ? O_WRONLY : O_RDONLY;
    switch (disposition) {
    case 1: fl |= O_CREAT | O_EXCL; break;       /* CREATE_NEW */
    case 2: fl |= O_CREAT | O_TRUNC; break;      /* CREATE_ALWAYS */
    case 3: break;                               /* OPEN_EXISTING */
    case 4: fl |= O_CREAT; break;                /* OPEN_ALWAYS */
    case 5: fl |= O_TRUNC; break;                /* TRUNCATE_EXISTING */
    default: free(host); rt_set_last_error(87); return INVALID_HANDLE_VALUE;
    }
    int fd = open(host, fl | O_CLOEXEC, 0644);
    free(host);
    if (fd < 0) { rt_set_last_error(rt_errno_to_win(errno)); return INVALID_HANDLE_VALUE; }
    RtFile *f = malloc(sizeof *f); f->fd = fd;
    rt_set_last_error(0);
    return rt_handle_new(RH_FILE, f);
}

static void h_CreateFileA(CPU *c) { RET(open_host((const char *)(uintptr_t)ARG(0), (uint32_t)ARG(1), (uint32_t)ARG(4))); }

static void h_CreateFile2(CPU *c)
{
    char *w = rt_u16_to_utf8(ARG(0), -1);
    RET(open_host(w, (uint32_t)ARG(1), (uint32_t)ARG(3)));
    free(w);
}

static RtFile *file(CPU *c, uint64_t h)
{
    RtFile *f = rt_handle_get(h, RH_FILE);
    if (!f) rt_set_last_error(6);                 /* ERROR_INVALID_HANDLE */
    (void)c;
    return f;
}

static void h_ReadFile(CPU *c)
{
    RtFile *f = file(c, ARG(0));
    if (ARG(4)) rt_fatal("k32", "ReadFile with OVERLAPPED");
    if (!f) { RET(0); return; }
    uint8_t *buf = (uint8_t *)(uintptr_t)ARG(1); uint32_t n = (uint32_t)ARG(2), got = 0;
    while (got < n) {
        ssize_t r = read(f->fd, buf + got, n - got);
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) { rt_set_last_error(rt_errno_to_win(errno)); RET(0); return; }
        if (r == 0) break;
        got += (uint32_t)r;
    }
    if (ARG(3)) wr32(ARG(3), got);
    RET(1);
}

static void h_SetFilePointer(CPU *c)
{
    RtFile *f = file(c, ARG(0));
    if (!f) { RET(0xFFFFFFFFu); return; }
    int64_t dist = (int32_t)(uint32_t)ARG(1);
    if (ARG(2)) dist = (int64_t)(((uint64_t)rd32(ARG(2)) << 32) | (uint32_t)ARG(1));
    int wh = (uint32_t)ARG(3) == 0 ? SEEK_SET : (uint32_t)ARG(3) == 1 ? SEEK_CUR : SEEK_END;
    off_t r = lseek(f->fd, (off_t)dist, wh);
    if (r < 0) { rt_set_last_error(131); RET(0xFFFFFFFFu); return; }   /* ERROR_NEGATIVE_SEEK */
    if (ARG(2)) wr32(ARG(2), (uint32_t)((uint64_t)r >> 32));
    rt_set_last_error(0);
    RET((uint32_t)r);
}

static int fsize(RtFile *f, struct stat *st) { return fstat(f->fd, st); }

static void h_GetFileSize(CPU *c)
{
    RtFile *f = file(c, ARG(0)); struct stat st;
    if (!f || fsize(f, &st)) { RET(0xFFFFFFFFu); return; }
    if (ARG(1)) wr32(ARG(1), (uint32_t)((uint64_t)st.st_size >> 32));
    RET((uint32_t)st.st_size);
}

static void h_GetFileInformationByHandleEx(CPU *c)
{
    RtFile *f = file(c, ARG(0)); struct stat st;
    if ((uint32_t)ARG(1) != 1) rt_fatal("k32", "GetFileInformationByHandleEx class %u", (uint32_t)ARG(1));
    if (!f || fsize(f, &st) || ARG(3) < 24) { RET(0); return; }
    uint64_t p = ARG(2);
    wr64(p, ((uint64_t)st.st_size + 4095) & ~4095ull);     /* AllocationSize */
    wr64(p + 8, (uint64_t)st.st_size);                     /* EndOfFile */
    wr32(p + 16, (uint32_t)st.st_nlink);
    wr8(p + 20, 0); wr8(p + 21, S_ISDIR(st.st_mode));
    RET(1);
}

typedef struct { int unused; } RtFind;

static void h_FindFirstFileA(CPU *c)
{
    const char *pat = (const char *)(uintptr_t)ARG(0);
    uint64_t out = ARG(1);
    const char *sep = strrchr(pat, '\\'), *sep2 = strrchr(pat, '/');
    if (sep2 > sep) sep = sep2;
    char dirw[512]; const char *mask = sep ? sep + 1 : pat;
    snprintf(dirw, sizeof dirw, "%.*s", sep ? (int)(sep - pat) : 0, pat);
    char *dir = rt_path_to_host(sep ? dirw : ".");
    DIR *d = dir ? opendir(dir) : NULL;
    struct dirent *e = NULL;
    while (d && (e = readdir(d)))
        if (!fnmatch(mask, e->d_name, FNM_CASEFOLD)) break;
    if (!e) { if (d) closedir(d); free(dir); rt_set_last_error(2); RET(INVALID_HANDLE_VALUE); return; }
    char full[1024]; struct stat st;
    snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
    int ok = !stat(full, &st);
    memset((void *)(uintptr_t)out, 0, 320);
    wr32(out, ok && S_ISDIR(st.st_mode) ? 0x10 : 0x80);
    if (ok) { wr32(out + 28, (uint32_t)((uint64_t)st.st_size >> 32)); wr32(out + 32, (uint32_t)st.st_size); }
    snprintf((char *)(uintptr_t)(out + 44), 260, "%s", e->d_name);
    closedir(d); free(dir);
    RET(rt_handle_new(RH_FIND, calloc(1, sizeof(RtFind))));
}

static void h_FindClose(CPU *c)
{
    void *f = rt_handle_get(ARG(0), RH_FIND);
    if (!f) { rt_set_last_error(6); RET(0); return; }
    rt_handle_close(ARG(0)); free(f); RET(1);
}

static void h_CreateDirectoryW(CPU *c)
{
    char *w = rt_u16_to_utf8(ARG(0), -1), *host = rt_path_to_host(w);
    free(w);
    if (!host) { rt_set_last_error(3); RET(0); return; }
    int r = mkdir(host, 0755);
    free(host);
    if (r) { rt_set_last_error(rt_errno_to_win(errno)); RET(0); return; }
    RET(1);
}

/* CloseHandle fecha qualquer tipo. */
extern int rt_k32_close_sync(uint64_t h);
static void h_CloseHandle(CPU *c)
{
    uint64_t h = ARG(0);
    if (h == RT_CURRENT_PROCESS || h == RT_CURRENT_THREAD) { RET(1); return; }
    RtFile *f = rt_handle_get(h, RH_FILE);
    if (f) { close(f->fd); free(f); rt_handle_close(h); RET(1); return; }
    if (rt_k32_close_sync(h)) { RET(1); return; }
    rt_set_last_error(6); RET(0);
}

void rt_k32_register_file(void)
{
    const char *K = "KERNEL32.dll";
    REG(K, CreateFileA); REG(K, CreateFile2); REG(K, ReadFile); REG(K, SetFilePointer);
    REG(K, GetFileSize); REG(K, GetFileInformationByHandleEx); REG(K, FindFirstFileA);
    REG(K, FindClose); REG(K, CreateDirectoryW); REG(K, CloseHandle);
}
