/* Hand-written tests of the COM bridge (proxies, Win64 args, conversions) with fake host objects. GPL-3.0 */
#include "hle_all.h"
#include "com_bridge.h"
#include "t.h"
#include <wchar.h>
#include <pthread.h>
#include "bridge.h"

static CPU *cpu(void) { return &(rt_self() ? rt_self() : rt_thread_init_current(1 << 20))->cpu; }
#define P(x) ((uint64_t)(uintptr_t)(x))

static const BrIface *iface(const char *n) { const BrIface *i = br_iface_by_name(n); if (!i) { fprintf(stderr, "no iface %s\n", n); exit(2); } return i; }
/* Índice do método M na vtable de I (pela lista plana br_method_names). */
static int midx(const char *I, const char *M)
{
    char full[128]; snprintf(full, sizeof full, "%s::%s", I, M);
    int first = -1; size_t l = strlen(I);
    for (int k = 0; k < BR_NMETHODS; k++) {
        if (first < 0 && !strncmp(br_method_names[k], I, l) && br_method_names[k][l] == ':') first = k;
        if (first >= 0 && !strcmp(br_method_names[k], full)) return k - first;
    }
    fprintf(stderr, "no method %s\n", full); exit(2);
}
static uint64_t vcall(uint64_t proxy, const char *I, const char *M, int n, const uint64_t *args)
{
    uint64_t a[16]; a[0] = proxy; for (int k = 0; k < n; k++) a[k + 1] = args[k];
    return rt_call_guest(cpu(), rd64(rd64(proxy) + 8ull * (uint64_t)midx(I, M)), n + 1, a);
}

/* Objeto do host falso: vptr para uma vtable C no layout Itanium (sem destrutor virtual). */
typedef struct { void **vt; int refs; } Fake;
static void *g_vt[256];
static struct { void *self, *dsv; uint32_t flags; float depth; uint8_t stencil; void *srv[4]; uint32_t nsrv; } g_rec;
static uint32_t f_addref(Fake *s) { return (uint32_t)++s->refs; }
static uint32_t f_release(Fake *s) { return (uint32_t)--s->refs; }
static void f_cdsv(Fake *s, void *dsv, uint32_t flags, float depth, uint8_t st) { g_rec.self = s; g_rec.dsv = dsv; g_rec.flags = flags; g_rec.depth = depth; g_rec.stencil = st; }
static void f_pssrv(Fake *s, uint32_t start, uint32_t n, void *const *v) { (void)s; (void)start; g_rec.nsrv = n; for (uint32_t k = 0; k < n && k < 4; k++) g_rec.srv[k] = v[k]; }
typedef struct { wchar_t Description[128]; uint32_t VendorId, DeviceId, SubSysId, Revision; size_t Ded, DedSys, Shared; uint32_t LuidLo; int32_t LuidHi; } HostAdapterDesc;
static int32_t f_getdesc(Fake *s, HostAdapterDesc *d) { (void)s; memset(d, 0, sizeof *d); wcscpy(d->Description, L"lavapipe"); d->VendorId = 0x10005; d->Ded = 1u << 30; return 0; }
static Fake g_other = { g_vt, 1 };
static int32_t f_qi(Fake *s, const uint8_t *riid, void **pp)
{
    (void)s;
    if (!memcmp(riid, iface("IDXGIAdapter")->iid, 16)) { *pp = &g_other; return 0; }
    *pp = NULL; return (int32_t)0x80004002;
}

static void setup(void)
{
    static int done; if (done) return; done = 1;
    br_init();
    g_vt[0] = (void *)f_qi; g_vt[1] = (void *)f_addref; g_vt[2] = (void *)f_release;
    g_vt[midx("ID3D11DeviceContext", "ClearDepthStencilView")] = (void *)f_cdsv;
    g_vt[midx("ID3D11DeviceContext", "PSSetShaderResources")] = (void *)f_pssrv;
}

static void bridge_float_arg_from_xmm(void)
{
    setup();
    Fake ctx = { g_vt, 1 }, dsv = { g_vt, 1 };
    uint64_t pc = br_wrap(&ctx, iface("ID3D11DeviceContext")), pd = br_wrap(&dsv, iface("ID3D11DepthStencilView"));
    cpu()->xmm[3].f32[0] = 1.0f;
    uint64_t args[] = { pd, 0x100000001ull, 0, 0x7 };   /* flags com lixo em cima; arg 3 é o float */
    vcall(pc, "ID3D11DeviceContext", "ClearDepthStencilView", 4, args);
    CHECK(g_rec.self == &ctx && g_rec.dsv == &dsv && g_rec.flags == 1 && g_rec.depth == 1.0f && g_rec.stencil == 7);
}

static void bridge_unwraps_interface_arrays(void)
{
    setup();
    Fake ctx = { g_vt, 1 }, a = { g_vt, 1 };
    uint64_t pc = br_wrap(&ctx, iface("ID3D11DeviceContext")), pa = br_wrap(&a, iface("ID3D11ShaderResourceView"));
    uint64_t arr[2] = { pa, 0 };
    uint64_t args[] = { 0, 2, P(arr) };
    vcall(pc, "ID3D11DeviceContext", "PSSetShaderResources", 3, args);
    CHECK(g_rec.nsrv == 2 && g_rec.srv[0] == &a && g_rec.srv[1] == NULL);
}

static void bridge_proxy_identity_and_release(void)
{
    setup();
    Fake *h = malloc(sizeof *h); h->vt = g_vt; h->refs = 1;
    const BrIface *I = iface("ID3D11DeviceContext");
    uint64_t p1 = br_wrap(h, I), p2 = br_wrap(h, I);
    CHECK(p1 && p1 == p2 && br_unwrap(p1) == h);
    CHECK(vcall(p1, "ID3D11DeviceContext", "AddRef", 0, NULL) == 2);
    CHECK(vcall(p1, "ID3D11DeviceContext", "Release", 0, NULL) == 1);
    CHECK(br_wrap(h, I) == p1);
    CHECK(vcall(p1, "ID3D11DeviceContext", "Release", 0, NULL) == 0);
    h->refs = 1;                                          /* "objeto novo" no mesmo endereço */
    uint64_t p3 = br_wrap(h, I);
    CHECK(p3 != 0 && br_unwrap(p3) == h);
    CHECK(br_wrap(NULL, I) == 0 && br_unwrap(0) == NULL);
}

static void bridge_adapter_desc_is_win64_layout(void)
{
    setup();
    static void *vt[16]; vt[0] = (void *)f_qi; vt[1] = (void *)f_addref; vt[2] = (void *)f_release;
    vt[midx("IDXGIAdapter", "GetDesc")] = (void *)f_getdesc;
    Fake ad = { vt, 1 };
    uint64_t pa = br_wrap(&ad, iface("IDXGIAdapter"));
    uint8_t out[0x140]; memset(out, 0xCC, sizeof out);
    uint64_t args[] = { P(out) };
    CHECK((uint32_t)vcall(pa, "IDXGIAdapter", "GetDesc", 1, args) == 0);
    const uint16_t want[] = { 'l', 'a', 'v', 'a', 'p', 'i', 'p', 'e', 0 };
    CHECK(!memcmp(out, want, sizeof want));
    uint32_t vendor; memcpy(&vendor, out + 256, 4); CHECK(vendor == 0x10005);
    uint64_t ded; memcpy(&ded, out + 272, 8); CHECK(ded == 1u << 30);
    CHECK(out[0x130] == 0xCC);                            /* nada escrito depois de 0x130 */
}

static void bridge_out_by_riid_wraps(void)
{
    setup();
    Fake obj = { g_vt, 1 };
    uint64_t po = br_wrap(&obj, iface("ID3D11DeviceContext"));
    uint64_t out = 0xdead;
    uint64_t args[] = { P(iface("IDXGIAdapter")->iid), P(&out) };
    CHECK((uint32_t)vcall(po, "ID3D11DeviceContext", "QueryInterface", 2, args) == 0);
    CHECK(out && br_unwrap(out) == &g_other);
    uint8_t unknown[16] = { 1, 2, 3 }; out = 0xdead;
    uint64_t args2[] = { P(unknown), P(&out) };
    CHECK((uint32_t)vcall(po, "ID3D11DeviceContext", "QueryInterface", 2, args2) == 0x80004002u && out == 0);
}

static void child_bad_unwrap(void) { setup(); br_unwrap(0x1234); }
static void bridge_unknown_pointer_is_fatal(void)
{
    char out[512];
    CHECK(t_fork(child_bad_unwrap, out, sizeof out) == 3 && strstr(out, "FATAL bridge"));
}

static int32_t f_gettype(Fake *s, uint32_t *dim) { (void)s; *dim = 3; return 0; }   /* TEXTURE2D */
static void bridge_resource_alias_keeps_derived_vtbl(void)
{
    setup();
    static void *vt[64]; vt[1] = (void *)f_addref; vt[2] = (void *)f_release;
    vt[midx("ID3D11Resource", "GetType")] = (void *)f_gettype;
    Fake t = { vt, 1 }, u = { vt, 1 };
    uint64_t pt = br_wrap(&t, iface("ID3D11Texture2D"));
    CHECK(br_wrap(&t, iface("ID3D11Resource")) == pt);           /* GetResource devolve o mesmo objeto */
    CHECK(br_proxy_iface(pt) == iface("ID3D11Texture2D"));
    uint64_t pu = br_wrap(&u, iface("ID3D11Resource"));          /* primeiro visto como Resource */
    CHECK(br_proxy_iface(pu) == iface("ID3D11Texture2D"));        /* cast para Texture2D funciona */
    CHECK(br_wrap(&u, iface("ID3D11Texture2D")) == pu);
}

static void bridge_knows_iunknown(void) { setup(); CHECK(br_iface_by_name("IUnknown") != NULL); }

/* Release até 0 enquanto outra thread cria um objeto novo no mesmo endereço: o proxy da outra thread
 * não pode ser o antigo que o Release libera. */
static Fake *g_race_h; static uint64_t g_race_p;
static void *race_wrap(void *x) { (void)x; g_race_p = br_wrap(g_race_h, iface("ID3D11Buffer")); return NULL; }
static uint32_t f_release_race(Fake *s)
{
    if (--s->refs) return (uint32_t)s->refs;
    pthread_t th; pthread_create(&th, NULL, race_wrap, NULL);
    usleep(100000);                                               /* a outra thread tenta embrulhar agora */
    s->refs = 1;                                                  /* "objeto novo" no mesmo endereço */
    pthread_detach(th);
    return 0;
}
static void child_race(void)
{
    setup();
    static void *vt[64]; vt[1] = (void *)f_addref; vt[2] = (void *)f_release_race;
    g_race_h = malloc(sizeof(Fake)); g_race_h->vt = vt; g_race_h->refs = 1;
    uint64_t p = br_wrap(g_race_h, iface("ID3D11Buffer"));
    vcall(p, "ID3D11Buffer", "Release", 0, NULL);
    for (int k = 0; k < 100 && !g_race_p; k++) usleep(10000);
    void *h = br_unwrap(g_race_p);                                 /* FATAL se é o proxy liberado */
    exit(h == g_race_h ? 0 : 1);
}
static void bridge_release_race_keeps_new_proxy(void)
{
    char out[512];
    int st = t_fork(child_race, out, sizeof out);
    CHECK(st == 0);
    if (st) fprintf(stderr, "%s", out);
}

int main(void)
{
    RUN(bridge_float_arg_from_xmm);
    RUN(bridge_unwraps_interface_arrays);
    RUN(bridge_proxy_identity_and_release);
    RUN(bridge_adapter_desc_is_win64_layout);
    RUN(bridge_out_by_riid_wraps);
    RUN(bridge_unknown_pointer_is_fatal);
    RUN(bridge_resource_alias_keeps_derived_vtbl);
    RUN(bridge_knows_iunknown);
    RUN(bridge_release_race_keeps_new_proxy);
    DONE();
}
