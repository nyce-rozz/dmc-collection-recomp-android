#!/usr/bin/env bash
# Confere que todo import do dmc3.exe tem handler HLE (lista os que faltam).
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
gen="$root/build/lift/gen"; b="$root/build/host/rt"
[ -f "$gen/recomp_imports.c" ] || { echo "SKIP (sem lift; rode tools/lift.sh)"; exit 77; }
cmake -S "$root/runtime" -B "$b" -G Ninja -DCMAKE_C_COMPILER=clang >/dev/null && cmake --build "$b" --target rt >/dev/null || { echo "FAIL build"; exit 1; }
src="$b/coverage_main.c"
cat > "$src" <<'C'
#include "hle_all.h"
#include <stdio.h>
int main(void)
{
    rt_register_all();
    int n = rt_hle_resolve_all();
    for (uint32_t i = 0; i < HLE_COUNT; i++)
        if (rt_hle_is_unresolved(i)) printf("  missing %s!%s\n", recomp_imports[i].dll, recomp_imports[i].name);
    printf("unresolved: %d of %d\n", n, HLE_COUNT);
    return n != 0;
}
C
pr="$root/build/pcrecomp-src/runtime/recomp64_cpu"
clang -DRECOMP_HOST_HOOKS -I"$root/runtime/core" -I"$root/runtime/hle" -I"$pr" -I"$gen" "$src" "$gen/recomp_imports.c" "$b/librt.a" -lpthread -lm -o "$b/coverage" || { echo "FAIL link"; exit 1; }
"$b/coverage" && echo "PASS import_coverage"
