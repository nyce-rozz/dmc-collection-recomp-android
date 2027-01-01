#define _GNU_SOURCE
#include "rt.h"
#include "t.h"
#include "test_pe.h"
#define TEST_PE17_PATH TEST_PE_PATH "17"
#include <sys/mman.h>

static void loader_maps_at_preferred_base(void)
{
    RtImage img;
    CHECK(rt_load_image(TEST_PE_PATH, TEST_PE_BASE, &img) == 0);
    CHECK(img.base == TEST_PE_BASE && img.delta == 0 && g_image_delta == 0);
    CHECK(img.size == TEST_PE_SIZE);
    CHECK(img.entry == TEST_PE_BASE + TEST_PE_TEXT_RVA);
    CHECK(memcmp((void *)(uintptr_t)(img.base + TEST_PE_TEXT_RVA), test_pe_text, 16) == 0);
    const uint8_t *bss = (const uint8_t *)(uintptr_t)(img.base + TEST_PE_DATA_RVA + 0x400);
    int zero = 1; for (int i = 0; i < 0x100; i++) zero &= bss[i] == 0;
    CHECK(zero);
    CHECK(*(uint64_t *)(uintptr_t)(img.base + TEST_PE_RELOC_TARGET_RVA) == TEST_PE_BASE + TEST_PE_TEXT_RVA);
    CHECK(*(uint64_t *)(rt_peb() + PEB_IMAGE_BASE) == img.base);
    rt_unload_image(&img);
}

static void loader_relocates_when_base_taken(void)
{
    void *blocker = mmap((void *)(uintptr_t)TEST_PE_BASE, TEST_PE_SIZE, PROT_READ,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    CHECK(blocker == (void *)(uintptr_t)TEST_PE_BASE);
    RtImage img;
    CHECK(rt_load_image(TEST_PE_PATH, TEST_PE_BASE, &img) == 0);
    CHECK(img.delta != 0 && img.base == TEST_PE_BASE + (uint64_t)img.delta);
    CHECK(g_image_delta == img.delta);
    CHECK(*(uint64_t *)(uintptr_t)(img.base + TEST_PE_RELOC_TARGET_RVA) == img.base + TEST_PE_TEXT_RVA);
    CHECK(img.n_tls_callbacks == 1 && img.tls_callbacks[0] == img.base + TEST_PE_TLS_CB_RVA);
    CHECK(img.tls_index_va == img.base + TEST_PE_TLS_INDEX_RVA);
    rt_unload_image(&img);
    munmap(blocker, TEST_PE_SIZE);
}

static void bind_writes_sentinels(void)
{
    RtImage img;
    CHECK(rt_load_image(TEST_PE_PATH, TEST_PE_BASE, &img) == 0);
    CHECK(rt_bind_imports(&img, test_pe_imports, TEST_PE_NIMPORTS) == 0);
    for (uint32_t i = 0; i < TEST_PE_NIMPORTS; i++)
        CHECK(*(uint64_t *)(uintptr_t)(test_pe_imports[i].slot + img.delta) == HLE_SENTINEL(i));
    rt_unload_image(&img);
}

static void bind_rejects_unknown_slot(void)
{
    RtImage img;
    CHECK(rt_load_image(TEST_PE_PATH, TEST_PE_BASE, &img) == 0);
    CHECK(rt_bind_imports(&img, test_pe_imports, TEST_PE_NIMPORTS - 1) == -1);
    rt_unload_image(&img);
}

static void tls_directory_parsed(void)
{
    RtImage img;
    CHECK(rt_load_image(TEST_PE_PATH, TEST_PE_BASE, &img) == 0);
    CHECK(img.n_tls_callbacks == 1);
    CHECK(img.tls_callbacks[0] == TEST_PE_BASE + TEST_PE_TLS_CB_RVA);
    CHECK(img.tls_raw_start == TEST_PE_BASE + TEST_PE_TLS_RAW_RVA);
    CHECK(img.tls_raw_end - img.tls_raw_start == 16 && img.tls_zero_fill == 0x10);
    rt_unload_image(&img);
}

static void child_many_tls(void) { RtImage img; rt_load_image(TEST_PE17_PATH, TEST_PE_BASE, &img); }
static void too_many_tls_callbacks_is_fatal(void)
{
    char out[512];
    CHECK(t_fork(child_many_tls, out, sizeof out) == 3 && strstr(out, "FATAL loader"));
}

int main(void)
{
    RUN(loader_maps_at_preferred_base);
    RUN(loader_relocates_when_base_taken);
    RUN(bind_writes_sentinels);
    RUN(bind_rejects_unknown_slot);
    RUN(tls_directory_parsed);
    RUN(too_many_tls_callbacks_is_fatal);
    DONE();
}
