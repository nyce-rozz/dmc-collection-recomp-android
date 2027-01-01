#define _GNU_SOURCE
#include "rt.h"
#include "t.h"
#include <stdlib.h>
#include <sys/stat.h>

static void handles_kinds_and_close(void)
{
    int a, b;
    uint64_t h1 = rt_handle_new(RH_FILE, &a), h2 = rt_handle_new(RH_EVENT, &b);
    CHECK(h1 && h2 && h1 != h2 && h1 % 4 == 0 && h1 >= 0x100);
    CHECK(rt_handle_get(h1, RH_FILE) == &a);
    CHECK(rt_handle_get(h1, RH_EVENT) == NULL);
    CHECK(rt_handle_get(h2, RH_EVENT) == &b);
    CHECK(rt_handle_close(h1) == 0);
    CHECK(rt_handle_get(h1, RH_FILE) == NULL);
    CHECK(rt_handle_close(h1) == -1);
    CHECK(rt_handle_close(0x7) == -1);
    rt_handle_close(h2);
}

static void utf16_roundtrip_bmp_and_surrogates(void)
{
    uint16_t buf[32];
    const char *s = "Dante \xF0\x9F\x97\xA1 ç";
    size_t n = rt_utf8_to_u16(s, (uint64_t)(uintptr_t)buf, 32);
    CHECK(n == 10);                                    /* "Dante " 6 + par 2 + " " + ç */
    CHECK(buf[6] == 0xD83D && buf[7] == 0xDDE1 && buf[9] == 0x00E7 && buf[10] == 0);
    CHECK(rt_u16len((uint64_t)(uintptr_t)buf) == 10);
    char *back = rt_u16_to_utf8((uint64_t)(uintptr_t)buf, -1);
    CHECK(back && strcmp(back, s) == 0);
    free(back);
    back = rt_u16_to_utf8((uint64_t)(uintptr_t)buf, 5);
    CHECK(back && strcmp(back, "Dante") == 0);
    free(back);
    CHECK(rt_utf8_to_u16("abcdef", (uint64_t)(uintptr_t)buf, 4) == 3 && buf[3] == 0); /* trunca com NUL */
}

static char game[256], save[256];
static void setup(void)
{
    if (game[0]) return;
    strcpy(game, "/tmp/rt_paths_XXXXXX"); CHECK(mkdtemp(game) != NULL);
    char p[512];
    snprintf(p, sizeof p, "%s/native", game); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/native/rom", game); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/native/rom/Foo.ARC", game); fclose(fopen(p, "w"));
    snprintf(save, sizeof save, "%s-save", game); mkdir(save, 0755);
    setenv("DMC3_GAME_DIR", game, 1); setenv("DMC3_SAVE_DIR", save, 1);
}

static int is(char *got, const char *dir, const char *rest)
{
    char want[512]; snprintf(want, sizeof want, "%s%s", dir, rest);
    int ok = got && strcmp(got, want) == 0;
    if (!ok) fprintf(stderr, "  got %s want %s\n", got ? got : "(null)", want);
    free(got); return ok;
}

static void path_resolve_case_and_separators(void)
{
    setup();
    CHECK(is(rt_path_to_host("C:\\DMC3\\NATIVE\\ROM\\foo.arc"), game, "/native/rom/Foo.ARC"));
    CHECK(is(rt_path_to_host("c:/dmc3/native/rom/FOO.arc"), game, "/native/rom/Foo.ARC"));
    CHECK(is(rt_path_to_host("native\\rom\\foo.arc"), game, "/native/rom/Foo.ARC"));
    CHECK(is(rt_path_to_host(".\\native\\.\\x\\..\\rom\\foo.arc"), game, "/native/rom/Foo.ARC"));
    CHECK(is(rt_path_to_host("C:\\DMC3"), game, ""));
    CHECK(is(rt_path_to_host("C:\\DMC3\\Save\\slot.sav"), save, "/slot.sav"));
}

static void path_outside_roots_is_null(void)
{
    setup();
    CHECK(rt_path_to_host("D:\\x") == NULL);
    CHECK(rt_path_to_host("C:\\Windows\\x") == NULL);
    CHECK(rt_path_to_host("C:\\DMC3x\\a") == NULL);
    CHECK(rt_path_to_host("..\\..\\etc\\passwd") == NULL);
}

static void path_new_file_under_existing_dir(void)
{
    setup();
    CHECK(is(rt_path_to_host("C:\\DMC3\\Native\\New.txt"), game, "/native/New.txt"));
}

int main(void)
{
    RUN(handles_kinds_and_close);
    RUN(utf16_roundtrip_bmp_and_surrogates);
    RUN(path_resolve_case_and_separators);
    RUN(path_outside_roots_is_null);
    RUN(path_new_file_under_existing_dir);
    DONE();
}
