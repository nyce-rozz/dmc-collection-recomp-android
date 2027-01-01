/* Registro nome -> handler, e a resolução import a import. GPL-3.0 */
#define _GNU_SOURCE
#include "hle.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#pragma weak recomp_imports

typedef struct { const char *dll, *name; RtHleFn fn; int stop; } Entry;
static Entry *g_reg; static size_t g_nreg, g_capreg;

typedef struct { RtHleFn fn; const char *dll, *name; int stop; } Slot;
static Slot *g_slots; static uint32_t g_nslots;
static __thread int32_t t_cur = -1;
static int g_trace = -1;

static void add(const char *dll, const char *name, RtHleFn fn, int stop)
{
    for (size_t i = 0; i < g_nreg; i++)
        if (!strcasecmp(g_reg[i].dll, dll) && !strcmp(g_reg[i].name, name)) {
            g_reg[i].fn = fn; g_reg[i].stop = stop; return;
        }
    if (g_nreg == g_capreg) {
        g_capreg = g_capreg ? 2 * g_capreg : 256;
        g_reg = realloc(g_reg, g_capreg * sizeof *g_reg);
    }
    g_reg[g_nreg++] = (Entry){ dll, name, fn, stop };
}

void rt_hle_register(const char *dll, const char *name, RtHleFn fn) { add(dll, name, fn, 0); }

static void h_unimplemented(CPU *c)
{
    (void)c;
    rt_fatal("import", "unimplemented %s", rt_hle_current_name());
}

static void h_stop(CPU *c)
{
    (void)c;
    const Slot *s = &g_slots[t_cur];
    const char *dot = strrchr(s->dll, '.');
    int n = dot && !strcasecmp(dot, ".dll") ? (int)(dot - s->dll) : (int)strlen(s->dll);
    printf("STOP %.*s!%s\n", n, s->dll, s->name);
    fflush(stdout); fflush(stderr);
    exit(s->stop);
}

void rt_hle_stop(const char *dll, const char *name, int code) { add(dll, name, h_stop, code); }

int rt_hle_resolve(const hle_import_t *imports, uint32_t count)
{
    free(g_slots);
    g_slots = calloc(count ? count : 1, sizeof *g_slots); g_nslots = count;
    int missing = 0;
    for (uint32_t i = 0; i < count; i++) {
        Slot *s = &g_slots[i];
        s->dll = imports[i].dll; s->name = imports[i].name; s->fn = h_unimplemented;
        for (size_t k = 0; k < g_nreg; k++)
            if (!strcasecmp(g_reg[k].dll, s->dll) && !strcmp(g_reg[k].name, s->name)) {
                s->fn = g_reg[k].fn; s->stop = g_reg[k].stop; break;
            }
        missing += s->fn == h_unimplemented;
    }
    return missing;
}

int rt_hle_resolve_all(void)
{
    if (!recomp_imports) rt_fatal("import", "no generated import table linked");
    return rt_hle_resolve(recomp_imports, HLE_COUNT);
}

const char *rt_hle_current_name(void)
{
    static __thread char buf[160];
    if (t_cur < 0) return "?";
    snprintf(buf, sizeof buf, "%s!%s", g_slots[t_cur].dll, g_slots[t_cur].name);
    return buf;
}

int rt_hle_is_unresolved(uint32_t index) { return index < g_nslots && g_slots[index].fn == h_unimplemented; }

void rt_hle_call(CPU *c, uint32_t index)
{
    if (index >= g_nslots) rt_fatal("import", "sentinel %u outside the import table (%u)", index, g_nslots);
    if (g_trace < 0) { const char *e = getenv("RT_TRACE"); g_trace = e && *e && *e != '0'; }
    int32_t prev = t_cur;
    t_cur = (int32_t)index;
    if (g_trace) fprintf(stderr, "HLE %s!%s\n", g_slots[index].dll, g_slots[index].name);
    g_slots[index].fn(c);
    t_cur = prev;
    c->rsp += 8;                      /* o "ret" do import */
}
