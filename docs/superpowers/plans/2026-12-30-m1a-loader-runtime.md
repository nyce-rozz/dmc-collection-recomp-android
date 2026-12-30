# M1a · Loader, dispatch e runtime Win64 até o D3D11 — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The lifted `dmc3.exe` runs on Linux x86-64 as a native program. It goes through the CRT startup and the game's own initialization, and stops cleanly at its first `D3D11CreateDeviceAndSwapChain` call, with exit code 42 and an import trace. No window or graphics yet: those are M1b.

**Architecture:** The pcrecomp x86-64 lifter (`disasm64` → `generate64` → `lift64_cpu`) turns the unpacked exe into C, compiled against pcrecomp's `cpu64.h`. Everything around that C is ours:
- A loader maps the PE at its preferred base (`0x140000000`) and fills each IAT slot with `HLE_SENTINEL(i)`.
- `dispatch()` sends a guest address to a lifted function or, for a sentinel, to an HLE handler.
- A per-thread fake TEB backs the guest's `gs` accesses.
- Thread, handle, path and UTF-16 helpers support the handlers.
- HLE handlers answer each imported function, using the Win64 calling convention read from the `CPU` struct.

The plan was written from a real lift of the supported build: 21,210 functions, 0 lift errors, 310 `RECOMP_TODO` sites and 222 IAT slots (`docs/recon/2026-12-30-dmc3-recon.md`).

**Tech Stack:** C11, CMake + Ninja, Python 3 (pcrecomp tools, pefile, capstone), pcrecomp at commit `a21419f` (MIT), clang (host x86-64) and NDK r28 clang (aarch64 compile check).

**Spec:** `docs/superpowers/specs/2026-12-30-dmc3-hd-android-recomp-design.md` covers milestone M1. This plan is its first half; M1b (window, D3D11 bridge to DXVK, first frame) gets its own plan.

## Global Constraints

- **License:** GPL-3.0 for our code. pcrecomp is MIT: it stays a submodule plus patches, and its license and NOTICE are kept.
- **No game bytes and no lifted C in git:**
  - The game is read only from `game/work/dmc3_unpacked.exe`, produced by `tools/unpack-steamstub.sh`.
  - Lifted C goes to `build/lift/gen/`, which is ignored.
  - Run `python3 third_party/pcrecomp/tools/audit_repo.py .` before each commit that touches `runtime/` or `tools/`. It must report nothing.
- **Fail loudly, never emulate:** an import with no handler, a dispatch miss and an executed `RECOMP_TODO` must each print `FATAL <kind> <detail>` and exit with code 3. No interpreter fallback (spec anti-goal).
- **Exit codes:**
  - 0: normal exit.
  - 3: fatal runtime error.
  - 42: `STOP d3d11!D3D11CreateDeviceAndSwapChain` (the M1a gate).
- **`cpuid` profile:** report a baseline x86-64 CPU (SSE, SSE2, SSE3 only) with no SSSE3, SSE4.1, SSE4.2, POPCNT, LZCNT, AVX or AVX2. With that answer, the CRT never takes the AVX, SSE4.x or LZCNT paths the lifter cannot translate. `xgetbv` returns 0.
- **Guest strings:** every W API takes and returns UTF-16LE, never host `wchar_t`.
- **Portability:** everything under `runtime/` must also compile for `aarch64-linux-android29`, with no inline x86 asm and no glibc-only APIs (`tools/test-aarch64-compile.sh`).
- **Paths:**
  - The guest sees the game at `C:\DMC3\` and its saves at `C:\DMC3\save\`.
  - The host resolves names case-insensitively under `$DMC3_GAME_DIR` (the user's game folder) and `$DMC3_SAVE_DIR`.

## Review Focus

1. **A W API receives a path with mixed case or `/` and `\` separators.** It must resolve to the same host file. → test `path_resolve_case_and_separators` (Task 5).
2. **A guest thread starts while the main thread is inside an HLE handler.** Each thread needs its own `CPU`, TEB and guest stack, and a CRITICAL_SECTION must exclude across them. → test `threads_have_own_teb_and_cs_excludes` (Task 6).
3. **A guest callback is called with more than 4 arguments, or with a misaligned `rsp`** (`_initterm`, TLS callbacks, thread start). `rsp` must come back unchanged and be 16-byte aligned at the call. → test `call_guest_alignment_and_stack_args` (Task 4).
4. **The preferred base `0x140000000` is already taken.** The loader must relocate, and `GVA()` must see the delta. → test `loader_relocates_when_base_taken` (Task 3).
5. **The CRT asks `cpuid` for AVX or SSE4.2, or calls `xgetbv`.** It must get "no". → test `cpuid_profile_denies_avx_sse4` (Task 2).

---

### Task 1: pcrecomp submodule, lifter patches, `tools/lift.sh`

**Files:**
- Create: `third_party/pcrecomp` (submodule at `a21419f`)
- Create: `patches/pcrecomp/0001-lift64-bswap.patch`, `patches/pcrecomp/0002-lift64-int29-fastfail.patch`, `patches/pcrecomp/0003-cpu64-host-hooks.patch`
- Create: `tools/lift.sh`, `tools/test-lift.sh`

**Interfaces:**
- Produces:
  - `tools/lift.sh`: copies `third_party/pcrecomp` to `build/pcrecomp-src`, applies `patches/pcrecomp/*.patch`, then runs `disasm64.py` and `generate64.py --split 400` on `game/work/dmc3_unpacked.exe` into `build/lift/gen/`.
  - It writes `build/lift/gen/recomp_meta.json`, the file the tests read.
- Patch 0003 changes `cpu64.h` so that `#ifdef RECOMP_HOST_HOOKS`:
  - `rd_gs64/rd_gs32/wr_gs64/wr_gs32` call `uint64_t rt_gs_read(uint64_t off, int size)` and `void rt_gs_write(uint64_t off, uint64_t v, int size)`;
  - `do_cpuid(c)` calls `void rt_cpuid(CPU *c)`;
  - whatever `lift64_cpu` emits for `xgetbv` calls `void rt_xgetbv(CPU *c)`. Read its emitter to see which form it uses.
  - Without the macro, upstream behavior is unchanged.
- Patch 0001: `bswap r32/r64` lowers to `SET32(r, __builtin_bswap32(R32(r)))` / `SET64(r, __builtin_bswap64(r))`. No flags are touched.
- Patch 0002: `int 0x29` lowers to `rt_fastfail(c, R32(c->rcx))` (the `__fastfail` code is in ecx). Any other `int N` stays a `RECOMP_TODO`. `int3` lowers to `rt_int3(c)`.

- [ ] **Step 1:** Add the submodule. Write `tools/test-lift.sh` (the failing test). It skips with exit 77 if `game/work/dmc3_unpacked.exe` is missing. It runs `tools/lift.sh` and asserts:
  - `lift_errors == 0` in `recomp_meta.json`;
  - `functions >= 21000`;
  - `grep -c 'RECOMP_TODO([^)]*"bswap'` over `build/lift/gen/*.c` is 0;
  - `grep -c 'RECOMP_TODO([^)]*"int 0x29'` is 0;
  - `grep -c 'rt_fastfail(c'` is ≥ 1;
  - `grep -c 'rd_gs64'` is ≥ 1 (proves the hook macro sees it).
- [ ] **Step 2:** Run it. Expected: FAIL (no `tools/lift.sh`).
- [ ] **Step 3:** Write the three patches against `a21419f` and `tools/lift.sh`.
- [ ] **Step 4:** Run `tools/test-lift.sh`. Expected: `6/6 passed`.
- [ ] **Step 5:** Commit "lift: pcrecomp submodule, bswap/int29/host-hook patches, lift driver".

### Task 2: Host CPU hooks: TEB, `cpuid`, `xgetbv`, fastfail

**Files:**
- Create: `runtime/CMakeLists.txt` (static lib `rt`, `target_compile_definitions(rt PUBLIC RECOMP_HOST_HOOKS)`, include `build/pcrecomp-src/runtime/recomp64_cpu`)
- Create: `runtime/core/rt.h` (the shared runtime header), `runtime/core/teb.c`, `runtime/core/cpuhooks.c`
- Test: `runtime/tests/test_cpuhooks.c` (ctest `rt_cpuhooks`)

**Interfaces:**
- Produces, in `rt.h`:
  - `typedef struct RtThread { CPU cpu; uint8_t *teb; uint64_t stack_base, stack_limit; uint32_t tid; } RtThread;`
  - `RtThread *rt_self(void);`: thread-local; NULL off guest threads.
  - `RtThread *rt_thread_init_current(uint64_t stack_size);`: allocates the guest stack (mmap, guard page below) and the TEB. Sets `cpu.rsp = stack_base - 8` (aligned like a Win64 thread entry).
  - TEB layout used (offsets into a 0x2000-byte zeroed block):
    - `+0x08` StackBase, `+0x10` StackLimit;
    - `+0x30` Self;
    - `+0x40` ClientId.UniqueProcess, `+0x48` ClientId.UniqueThread;
    - `+0x58` ThreadLocalStoragePointer;
    - `+0x60` PEB;
    - `+0x68` LastErrorValue.
  - `uint64_t rt_gs_read(uint64_t off, int size); void rt_gs_write(uint64_t off, uint64_t v, int size);`
  - `void rt_cpuid(CPU *c); void rt_xgetbv(CPU *c);`
  - `_Noreturn void rt_fatal(const char *kind, const char *fmt, ...);`: prints `FATAL <kind> <detail>` to stderr and calls `_exit(3)`.
  - `void rt_fastfail(CPU *c, uint32_t code);`: `rt_fatal("fastfail", "code %u at 0x%llx", ...)`.
  - `void rt_int3(CPU *c);`: same with kind `int3`.
  - `RECOMP_TODO(va, text)`: defined before `cpu64.h`, as `rt_fatal("todo", "0x%llx %s", va, text)`.
- The `cpuid` values (vendor `"GenuineIntel"`):
  - leaf 0: `eax=1`.
  - leaf 1: `eax=0x000306C3`, `ebx=0x00010800`, `ecx=0x00000001` (SSE3 only), `edx=0x078BFBFF` (no HTT).
  - leaf 0x80000000: `eax=0x80000001`.
  - leaf 0x80000001: `ecx=0`, `edx=0x20100800` (LM, NX, SYSCALL).
  - Any other leaf returns zeros.

- [ ] **Step 1: Write `test_cpuhooks.c`:**
  - `teb_self_and_stack`: after `rt_thread_init_current(1<<20)`, `rt_gs_read(0x30,8) == (uint64_t)rt_self()->teb`, `rt_gs_read(0x08,8) == stack_base` and `stack_base - rt_gs_read(0x10,8) == 1<<20`.
  - `cpuid_profile_denies_avx_sse4`: leaf 1 `ecx` has bit 0 set and bits 9/19/20/23/28 clear, and `edx` bit 26 is set. Leaf 7 is all zero. Leaf `0x80000001` `ecx` bit 5 (LZCNT) is clear. `rt_xgetbv` gives `rax=rdx=0`.
  - `fastfail_exits_3`: in a `fork()` child, `rt_fastfail(c, 7)` exits with status 3 and stderr contains `FATAL fastfail code 7`.
- [ ] **Step 2:** `cmake -S runtime -B build/host/rt -G Ninja && cmake --build build/host/rt && ctest --test-dir build/host/rt -R rt_cpuhooks`. Expected: FAIL (link errors).
- [ ] **Step 3:** Implement `teb.c` (`__thread RtThread *`, mmap stack + `PROT_NONE` guard page) and `cpuhooks.c`.
- [ ] **Step 4:** Rerun. Expected: PASS.
- [ ] **Step 5:** Commit "runtime: fake TEB, cpuid/xgetbv profile, fatal paths".

### Task 3: PE loader

**Files:**
- Create: `runtime/core/loader.c`
- Create: `tools/test/make_test_pe.py` (writes a small synthetic PE32+: `.text`, `.data` with BSS tail, `.reloc` with one DIR64, an import directory with 2 DLLs and 3 functions, and a TLS directory with one callback)
- Test: `runtime/tests/test_loader.c` (ctest `rt_loader`, driven with the path of a PE that CMake generates via `make_test_pe.py` at build time)

**Interfaces:**
- Consumes: `rt.h` (Task 2).
- Produces:
  - `typedef struct { uint64_t base, size, entry; int64_t delta; uint64_t tls_callbacks[16]; int n_tls_callbacks; uint32_t tls_index_va_rva; uint64_t tls_raw_start, tls_raw_end; } RtImage;`
  - `int rt_load_image(const char *path, uint64_t preferred_base, RtImage *out);`
    - Maps `SizeOfImage` with `mmap(MAP_FIXED_NOREPLACE)` at the preferred base. If that fails, it maps anywhere and applies DIR64 relocations by `delta`.
    - Copies the headers and each section, zero-fills the BSS tail, and maps the pages RW. Code is never executed, so no PROT_EXEC.
    - Sets `g_image_delta` (the symbol the lifted C reads).
  - `int rt_bind_imports(const RtImage *img, const hle_import_t *imports, uint32_t count);`: writes `HLE_SENTINEL(i)` into each slot `imports[i].slot + delta`. It returns -1 if a slot in the PE's import directory is missing from `imports`.
  - `int64_t g_image_delta;` is defined in `loader.c`.

- [ ] **Step 1: Write `test_loader.c`:**
  - `loader_maps_at_preferred_base`: `base == preferred`, `delta == 0`, the `.text` bytes match the file and the BSS tail is all zero.
  - `loader_relocates_when_base_taken`: reserve the preferred range with `mmap` first. Then `delta != 0`, the DIR64 slot holds `original + delta`, and `g_image_delta == delta`.
  - `bind_writes_sentinels`: after `rt_bind_imports`, every IAT slot reads `HLE_SENTINEL(i)` in table order.
  - `bind_rejects_unknown_slot`: a table missing one slot returns -1.
  - `tls_directory_parsed`: `n_tls_callbacks == 1`, and the callback VA is the one `make_test_pe.py` wrote.
- [ ] **Step 2:** Run ctest `rt_loader`. Expected: FAIL.
- [ ] **Step 3:** Implement `loader.c` (parse with plain struct reads; no pefile at runtime) and `make_test_pe.py`.
- [ ] **Step 4:** Rerun. Expected: 5/5 PASS.
- [ ] **Step 5:** Commit "runtime: PE loader with relocation, IAT sentinels, TLS directory".

### Task 4: `dispatch`, HLE call ABI, calling guest code

**Files:**
- Create: `runtime/core/dispatch.c`, `runtime/core/hle.h`, `runtime/core/hle_registry.c`
- Test: `runtime/tests/test_dispatch.c` (ctest `rt_dispatch`; brings its own tiny `recomp_dispatch_table` of hand-written lifted-style functions plus a fake `recomp_imports`)

**Interfaces:**
- Consumes: `recomp_dispatch_table`, `recomp_dispatch_count`, `recomp_imports`, `HLE_BASE/HLE_STRIDE/HLE_COUNT` (generated); `rt.h`.
- Produces:
  - `void dispatch(CPU *c, uint64_t va);` and `void dispatch_jmp(CPU *c, uint64_t va);` (the same body). Steps:
    1. Binary search the table on `va - g_image_delta`.
    2. Otherwise, if `va` is in `[HLE_BASE, HLE_BASE + HLE_COUNT*HLE_STRIDE)`, call `rt_hle_call(c, index)`.
    3. Otherwise, call `rt_dispatch_host(c, va)`: a weak hook returning 0, for M1b's host bridge.
    4. Otherwise, `rt_fatal("dispatch", "miss 0x%llx from rip 0x%llx", va, c->rip)`.
  - `hle.h`:
    - `typedef void (*RtHleFn)(CPU *c);`
    - `#define HLE_ARG(c, n) ((n) == 0 ? (c)->rcx : (n) == 1 ? (c)->rdx : (n) == 2 ? (c)->r8 : (n) == 3 ? (c)->r9 : rd64((c)->rsp + 8 + 8 * (n)))` (on entry, `[rsp]` is the return address and the shadow space is above it);
    - `#define HLE_FARG(c, n) ((c)->xmm[n].f32[0])` and `HLE_DARG` for `f64`;
    - `#define HLE_RET(c, v) do { (c)->rax = (uint64_t)(v); } while (0)`.
    - The handler must NOT pop the return address: `rt_hle_call` does `c->rsp += 8` after the handler returns, mirroring the lifted `ret`.
  - `void rt_hle_register(const char *dll, const char *name, RtHleFn fn);`: `dll` is case-insensitive.
  - `int rt_hle_resolve_all(void);`: maps each `recomp_imports[i]` to a handler and returns the number with none. An unresolved import gets a handler that calls `rt_fatal("import", "unimplemented %s!%s", dll, name)`.
  - `void rt_hle_stop(const char *dll, const char *name, int code);`: registers a handler that prints `STOP dll!name` and `exit(code)`.
  - `uint64_t rt_call_guest(CPU *c, uint64_t fn, int nargs, const uint64_t *args);`:
    1. Saves `rsp`.
    2. Sets `rsp = (rsp & ~15) - 8*max(0, nargs-4) - 0x20`, so `rsp % 16 == 0`.
    3. Writes args 4+ at `rsp + 0x20 + 8*(i-4)` and args 0-3 into rcx/rdx/r8/r9.
    4. `push64(c, RT_RETURN_MARKER)`, then `dispatch(c, fn)`.
    5. Checks `rsp` is back at the pre-push value (else `rt_fatal("abi", ...)`), restores the saved `rsp` and returns `rax`.
  - `#define RT_RETURN_MARKER 0x00000000E5E2FFF8ull`.
  - `RT_TRACE=1` makes `rt_hle_call` print `HLE dll!name` to stderr before each call.

- [ ] **Step 1: Write `test_dispatch.c`:**
  - `dispatch_finds_lifted`: a table entry runs and gets `c`.
  - `dispatch_miss_is_fatal`: forked child, exit 3, stderr has `FATAL dispatch miss 0x`.
  - `hle_args_and_return`: a registered handler sees 6 integer args placed the way a lifted `call` places them. Its `rax` comes back, and `rsp` is the caller's pre-call value plus 8 (return address popped).
  - `unimplemented_import_is_fatal`: forked, exit 3, stderr has `FATAL import unimplemented KERNEL32.dll!Foo`.
  - `call_guest_alignment_and_stack_args`: from `rsp % 16 == 8`, a 6-arg `rt_call_guest` makes the callee see `rsp % 16 == 8` at entry (after the push) and args 4 and 5 at `rsp+0x28` and `rsp+0x30`. `rsp` comes back unchanged.
  - `stop_exits_with_code`: forked, `rt_hle_stop("d3d11.dll","D3D11CreateDeviceAndSwapChain",42)` gives exit 42 and stdout has `STOP d3d11!D3D11CreateDeviceAndSwapChain`.
- [ ] **Step 2:** Run ctest `rt_dispatch`. Expected: FAIL.
- [ ] **Step 3:** Implement `dispatch.c`, `hle_registry.c` and `rt_call_guest`.
- [ ] **Step 4:** Rerun. Expected: 6/6 PASS.
- [ ] **Step 5:** Commit "runtime: dispatch, HLE call ABI, guest calls".

### Task 5: Handles, UTF-16, Windows paths

**Files:**
- Create: `runtime/core/handles.c`, `runtime/core/utf16.c`, `runtime/core/paths.c`
- Test: `runtime/tests/test_support.c` (ctest `rt_support`)

**Interfaces:**
- Produces:
  - Handle table: `typedef enum { RH_FILE=1, RH_EVENT, RH_THREAD, RH_FIND, RH_MUTEX } RtHandleKind;`
  - `uint64_t rt_handle_new(RtHandleKind k, void *obj);`: values are multiples of 4, starting at 0x100.
  - `void *rt_handle_get(uint64_t h, RtHandleKind k);`: NULL on wrong kind.
  - `int rt_handle_close(uint64_t h);`
  - Pseudo-handles: `(uint64_t)-1` is the current process and `(uint64_t)-2` is the current thread.
  - `size_t rt_u16len(uint64_t guest_ptr);`
  - `char *rt_u16_to_utf8(uint64_t guest_ptr, int64_t len /* -1 = NUL-terminated */);`: malloc'd.
  - `size_t rt_utf8_to_u16(const char *s, uint64_t guest_dst, size_t cap_units);`: returns the units written, excluding the NUL.
  - `char *rt_path_to_host(const char *win_path);`:
    - accepts `C:\DMC3\x`, `C:/DMC3/x`, relative paths (from `C:\DMC3\`) and `C:\DMC3\save\x`;
    - resolves each component case-insensitively by scanning the host directory, against `$DMC3_GAME_DIR` (or `$DMC3_SAVE_DIR` for the save prefix);
    - returns the path even when the last component does not exist (for creation);
    - returns NULL for paths outside both roots.

- [ ] **Step 1: Write `test_support.c`:**
  - `handles_kinds_and_close`.
  - `utf16_roundtrip_bmp_and_surrogates`: "Dante 🗡" goes there and back.
  - `path_resolve_case_and_separators`: a temp dir holding `native/rom/Foo.ARC` resolves from `C:\DMC3\NATIVE\ROM\foo.arc`, `c:/dmc3/native/rom/FOO.arc` and `native\rom\foo.arc`.
  - `path_outside_roots_is_null`: `D:\x` and `C:\Windows\x`.
  - `path_new_file_under_existing_dir`.
- [ ] **Step 2:** Run ctest `rt_support`. Expected: FAIL.
- [ ] **Step 3:** Implement `handles.c` (mutex-protected array), `utf16.c` and `paths.c`.
- [ ] **Step 4:** Rerun. Expected: 5/5 PASS.
- [ ] **Step 5:** Commit "runtime: handle table, UTF-16, case-insensitive Windows paths".

### Task 6: KERNEL32 handlers and guest threads

**Files:**
- Create: `runtime/hle/kernel32_file.c`, `kernel32_sync.c`, `kernel32_thread.c`, `kernel32_misc.c`
- Create: `runtime/core/thread.c`
- Test: `runtime/tests/test_kernel32.c` (ctest `rt_kernel32`; calls the handlers through `CPU` exactly as `rt_hle_call` does)

**Interfaces:**
- Consumes: Tasks 2-5.
- Produces handlers for every KERNEL32 import in the recon doc (47), registered by `void rt_register_kernel32(void);`. Their behavior:
  - **Files:**
    - `CreateFile2`, `CreateFileA`: open through `rt_path_to_host`.
    - `ReadFile`, `SetFilePointer`, `GetFileSize`, `GetFileInformationByHandleEx`: `FileStandardInfo` only.
    - `FindFirstFileA`/`FindClose`: `FindNextFile` is not imported.
    - `CreateDirectoryW`, `CloseHandle`.
    - Failures call `SetLastError` with the mapped errno (`ENOENT`→2, `EACCES`→5, `EEXIST`→183).
  - **Sync:**
    - Critical sections: `InitializeCriticalSection`, `Enter`, `Leave`, `Delete`. The guest CRITICAL_SECTION (40 bytes) stores a pointer to a host recursive `pthread_mutex_t` in its first 8 bytes.
    - Events: `CreateEventW`, `CreateEventExW`, `SetEvent`, `ResetEvent`.
    - `WaitForSingleObject` on events and threads, with a timeout.
    - `InitializeSListHead`: zeroes 16 bytes.
  - **Threads:**
    - `CreateThread` calls `rt_thread_spawn(start, param, stack)`. That creates a pthread, runs `rt_thread_init_current`, then calls `rt_call_guest(start, 1, &param)`. The thread's exit code is the guest's return value.
    - `GetCurrentThreadId`, `GetCurrentProcessId`, `SwitchToThread`, `Sleep`.
  - **Misc:**
    - `QueryPerformanceCounter/Frequency`: `CLOCK_MONOTONIC`, 10 MHz.
    - `GetSystemTimeAsFileTime`, `GetSystemTime`, `FileTimeToSystemTime`, `SystemTimeToFileTime`, `FileTimeToLocalFileTime`: local time = UTC.
    - `GetModuleHandleW(NULL)` returns the image base; any other name returns 0.
    - `GetModuleFileNameA/W` gives `C:\DMC3\dmc3.exe`.
    - `GetStartupInfoW`: zeroed struct with `cb` set.
    - `VirtualAlloc`: mmap.
    - `LocalFree`: free.
    - `MultiByteToWideChar`/`WideCharToMultiByte`: CP_ACP and CP_UTF8 both treated as UTF-8.
    - `VerifyVersionInfoW` returns TRUE; `VerSetConditionMask` returns its argument.
    - `SetUnhandledExceptionFilter` returns 0.
    - `OutputDebugStringW` writes to stderr with the prefix `[guest] `.
    - `SetLastError`/`GetLastError` use TEB `+0x68`.
    - `CreateProcessW` returns FALSE with error 2. It logs, because the Steam relaunch path must not spawn anything.

- [ ] **Step 1: Write `test_kernel32.c`** with one test per group:
  - `file_open_read_seek_size`: through `CreateFileA` with a `C:\DMC3\` path on a temp `DMC3_GAME_DIR`.
  - `file_missing_sets_error_2`.
  - `threads_have_own_teb_and_cs_excludes`: 4 guest threads (lifted-style test functions) each increment a shared counter 10,000 times inside Enter/Leave. The total is 40,000, each thread saw a different TEB self, and `WaitForSingleObject` on each thread handle returns 0.
  - `event_wait_timeout_and_signal`.
  - `qpc_monotonic_10mhz`.
  - `last_error_per_thread`.
  - `widechar_roundtrip`.
- [ ] **Step 2:** Run ctest `rt_kernel32`. Expected: FAIL.
- [ ] **Step 3:** Implement the four handler files and `thread.c`.
- [ ] **Step 4:** Rerun. Expected: 7/7 PASS.
- [ ] **Step 5:** Commit "runtime: kernel32 handlers and guest threads".

### Task 7: CRT, COM and middleware handlers, plus import coverage

**Files:**
- Create: `runtime/hle/ucrt.c` (all `api-ms-win-crt-*` imports), `vcruntime.c`, `msvcp.c`, `ole.c` (ole32 + oleaut32), `shell32.c`, `user32_headless.c`, `steam.c`, `fmod.c`, `mf.c`, `xinput.c`, `dinput8.c`, `xaudio2.c`, `d3d.c`
- Create: `runtime/hle/register_all.c` (`void rt_register_all(void);` calls every `rt_register_*`)
- Test: `runtime/tests/test_crt.c` (ctest `rt_crt`), `tools/test-import-coverage.sh`

**Interfaces:**
- Consumes: Tasks 2-6, plus pcrecomp's `eh64.c` and `eh64.h` (C++ exceptions).
- Produces the following behavior. It is exact where it matters for startup:
  - **ucrt:**
    - `_initterm` and `_initterm_e` walk `[first, last)` and call each non-null entry with `rt_call_guest`. `_initterm_e` stops at the first nonzero return and returns it.
    - `_configure_wide_argv` and `__p___argc`/`__p___wargv`: argv = `{ L"C:\\DMC3\\dmc3.exe" }`.
    - `_get_initial_wide_environment`: an empty environment.
    - `exit`/`_exit`/`_cexit`: host `exit`.
    - Heap functions use the host `malloc` family. String, math and stdio functions map to host libc. Wide stdio uses UTF-16, converted.
    - Every other ucrt import listed in the recon doc gets the obvious libc mapping. A function with no sane mapping is left unregistered, and the coverage test lists it.
  - **vcruntime:**
    - `memcpy`/`memmove`/`memset`/`memcmp`/`strstr`/`strrchr` call host libc.
    - `_CxxThrowException` goes to `eh64`'s throw entry; `__CxxFrameHandler4` and `__C_specific_handler` go through `eh64`. Read `eh64.h`: if it supports only `__CxxFrameHandler3`, register FrameHandler4 as `rt_fatal("todo", "FH4")` and note a ruling.
    - `_purecall` and `__std_terminate` call `rt_fatal`.
    - `__std_exception_copy`/`destroy` copy and free the guest `what` string.
  - **steam:**
    - `SteamAPI_RestartAppIfNecessary` returns false; `SteamInternal_SteamAPI_Init` returns true.
    - `SteamAPI_GetHSteamUser` returns 1.
    - `SteamInternal_ContextInit`, `SteamInternal_FindOrCreateUserInterface` and `SteamAPI_Shutdown` log and return 0/NULL. If the game dereferences a NULL interface, M1a fails loudly here, and the fix (a fake interface object) becomes a ruling.
  - **fmod/fmodstudio:**
    - Silent stubs: every function returns `FMOD_OK` (0).
    - Create functions write unique fake handles (heap allocations of 64 zeroed bytes).
    - `FMOD_System_GetVersion` writes 0x00020000-range values: read the version the game checks from the trace.
    - `FMOD_Sound_GetOpenState` writes `FMOD_OPENSTATE_READY` (0).
  - **mf:** `MFStartup` returns S_OK. `MFCreateSourceReaderFromURL` returns `MF_E_UNSUPPORTED_BYTESTREAM_TYPE` (0xC00D36C4), so videos are skipped in M1. The rest return E_NOTIMPL.
  - **xinput:** `XInputGetState`/`XInputSetState` return `ERROR_DEVICE_NOT_CONNECTED` (1167).
  - **dinput8:** `DirectInput8Create` returns E_FAIL (0x80004005).
  - **xaudio2:** ordinal 1 (`XAudio2Create`) returns E_FAIL. If the game requires it, that becomes a ruling.
  - **ole:** `CoInitializeEx` returns S_OK; `CoCreateInstance` returns REGDB_E_CLASSNOTREG (0x80040154) and logs the CLSID. `SysAllocString`/`SysFreeString` use real BSTR layout (length prefix).
  - **shell32:** `SHGetFolderPathW` writes `C:\DMC3\save`.
  - **user32_headless:** every USER32 import logs and returns a plausible success: a fake HWND/ATOM, 0 from `PeekMessageW`, and so on. `CreateWindowExW` returns fake HWND 0x10010. This file is replaced in M1b.
  - **d3d:** `rt_hle_stop("d3d11.dll","D3D11CreateDeviceAndSwapChain",42)`. `dxgi!CreateDXGIFactory` also stops with 42 if it is called first, and the trace shows which came first.
  - **msvcp:** `_Xout_of_range`/`_Xlength_error` call `rt_fatal("cxx", ...)` with the message.
- `tools/test-import-coverage.sh`: generates a tiny C program linked with `rt` and the generated `recomp_imports.c`. It calls `rt_register_all()` then `rt_hle_resolve_all()` and prints the unresolved imports. It passes iff the count is 0. It skips with 77 without the lift.

- [ ] **Step 1: Write `test_crt.c`:**
  - `initterm_calls_in_order_skips_null`;
  - `initterm_e_stops_on_error`;
  - `argv_is_game_exe_utf16`;
  - `bstr_layout`;
  - `fmod_create_returns_unique_handles`;
  - `mf_source_reader_unsupported`;
  - `shgetfolderpath_save`.

  Also write `tools/test-import-coverage.sh`.
- [ ] **Step 2:** Run both. Expected: FAIL.
- [ ] **Step 3:** Implement the handler files and `register_all.c`.
- [ ] **Step 4:** Rerun. Expected: `rt_crt` 7/7 PASS, coverage `unresolved: 0`.
- [ ] **Step 5:** Commit "runtime: CRT, COM and middleware handlers; full import coverage".

### Task 8: Host program, build of the lifted code, and the M1a gate

**Files:**
- Create: `host/linux/main.c`, `host/CMakeLists.txt` (target `dmc3_host`: `rt` plus every `build/lift/gen/*.c`, compiled `-O1 -w`, plus `eh64.c`)
- Create: `tools/build-host.sh`, `tools/test-m1a.sh`, `tools/test-aarch64-compile.sh`

**Interfaces:**
- Consumes: everything above.
- Produces `dmc3_host <game_dir>`. Steps:
  1. Sets `DMC3_GAME_DIR` (and `DMC3_SAVE_DIR`, default `<game_dir>/../dmc3-save`).
  2. Calls `rt_register_all()`, `rt_hle_resolve_all()`, `rt_load_image(<repo>/game/work/dmc3_unpacked.exe, 0x140000000)` and `rt_bind_imports`.
  3. Runs `rt_thread_init_current(1 MiB)` and sets up TLS: it allocates the TLS block from `tls_raw_*`, stores the pointer array at TEB `+0x58`, and writes index 0 to the TLS index slot.
  4. Calls each TLS callback with `(base, DLL_PROCESS_ATTACH=1, 0)`.
  5. Calls `rt_call_guest(entry, 0, NULL)`.
- `tools/test-m1a.sh`: skips with 77 without the game. It runs `RT_TRACE=1 timeout 120 dmc3_host "$DMC3_GAME_DIR"` and asserts:
  - exit code 42;
  - stdout has `STOP d3d11!D3D11CreateDeviceAndSwapChain` (or `STOP dxgi!CreateDXGIFactory`);
  - the trace has `HLE api-ms-win-crt-runtime-l1-1-0.dll!_initterm`, `HLE USER32.dll!RegisterClassExW` and `HLE USER32.dll!CreateWindowExW`;
  - no `FATAL` line.
- `tools/test-aarch64-compile.sh`: compiles `runtime/` and three generated TUs (`_0000`, `_0027`, the last) with the NDK aarch64 clang (`-c -w -DRECOMP_HOST_HOOKS`), with no errors.

- [ ] **Step 1:** Write `tools/test-m1a.sh` and `tools/test-aarch64-compile.sh`.
- [ ] **Step 2:** Run them. Expected: FAIL (no `dmc3_host`).
- [ ] **Step 3:** Implement `main.c`, `host/CMakeLists.txt` and `tools/build-host.sh`.
- [ ] **Step 4:** Run `tools/test-aarch64-compile.sh`. Expected: PASS.
- [ ] **Step 5:** Run `tools/test-m1a.sh`. Until it reaches the gate, take each `FATAL`, wrong result or hang in turn:
  1. Find the cause with superpowers:systematic-debugging (the `RT_TRACE` log plus the guest `rip` in the FATAL line, mapped back through `recomp_imports` and `funcs.txt`).
  2. Write a failing unit test in the task that owns the code (Tasks 2-7).
  3. Fix it and make the test pass.
  4. Commit as `fix(<area>): …`.

  A cause inside the lifter becomes a new `patches/pcrecomp/NNNN-*.patch`, with a check added to `tools/test-lift.sh`.
- [ ] **Step 6:** `tools/test-m1a.sh` passes. Expected: `PASS m1a_reaches_d3d11`.
- [ ] **Step 7:** Commit "host: dmc3_host reaches D3D11 device creation (M1a)" and add `docs/m1a-status.md`. It records the trace summary: import call counts and the order of the first 50 distinct imports. M1b starts from that list.
