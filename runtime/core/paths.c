/* C:\DMC3\... -> $DMC3_GAME_DIR, C:\DMC3\save\... -> $DMC3_SAVE_DIR, sem diferenciar maiúsculas. GPL-3.0 */
#define _GNU_SOURCE
#include "rt.h"
#include <dirent.h>
#include <stdlib.h>
#include <strings.h>

static int eat_prefix(const char **p, const char *word)   /* word seguido de separador ou fim */
{
    size_t n = strlen(word);
    if (strncasecmp(*p, word, n)) return 0;
    char c = (*p)[n];
    if (c && c != '\\' && c != '/') return 0;
    *p += n;
    return 1;
}

char *rt_path_to_host(const char *w)
{
    if (!w) return NULL;
    const char *p = w;
    if (((p[0] | 0x20) >= 'a' && (p[0] | 0x20) <= 'z') && p[1] == ':') {
        if ((p[0] | 0x20) != 'c' || (p[2] != '\\' && p[2] != '/')) return NULL;
        p += 3;
        if (!eat_prefix(&p, "DMC3")) return NULL;
    }
    /* componentes normalizados */
    char *copy = strdup(p), *comp[256]; int n = 0;
    for (char *q = copy; *q; q++) if (*q == '\\') *q = '/';
    for (char *save, *t = strtok_r(copy, "/", &save); t; t = strtok_r(NULL, "/", &save)) {
        if (!strcmp(t, ".")) continue;
        if (!strcmp(t, "..")) { if (!n) { free(copy); return NULL; } n--; continue; }
        if (n == 256) { free(copy); return NULL; }
        comp[n++] = t;
    }
    const char *root = getenv("DMC3_GAME_DIR"); int first = 0;
    if (n && !strcasecmp(comp[0], "save")) { root = getenv("DMC3_SAVE_DIR"); first = 1; }
    if (!root) root = ".";
    size_t cap = strlen(root) + strlen(p) + 2;
    char *out = malloc(cap + 256); strcpy(out, root);
    int missing = 0;
    for (int i = first; i < n; i++) {
        const char *name = comp[i];
        if (!missing) {
            DIR *d = opendir(out); struct dirent *e; const char *hit = NULL;
            if (d) {
                while ((e = readdir(d))) if (!strcasecmp(e->d_name, comp[i])) { hit = e->d_name; break; }
            }
            strcat(out, "/"); strcat(out, hit ? hit : name);
            if (!hit) missing = 1;
            if (d) closedir(d);
        } else { strcat(out, "/"); strcat(out, name); }
    }
    free(copy);
    return out;
}
