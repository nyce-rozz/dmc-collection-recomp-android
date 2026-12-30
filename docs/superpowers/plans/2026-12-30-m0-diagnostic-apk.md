# M0 · APK de diagnóstico Vulkan/DXVK — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An Android ARM64 APK that the owner installs on the Poco X8 Pro (Mali-G720). It reports whether the device's Vulkan driver meets DXVK 2.6.2's requirements and draws a D3D11 triangle through DXVK native.

**Architecture:** There are two native pieces, each tested on Linux x86-64 against lavapipe before it is cross-built for Android:
- `vkreport`: a C library that collects Vulkan capabilities and checks them against DXVK's requirement list.
- `tri`: a D3D11 program on DXVK native + SDL3.

A thin SDL3 Android app runs both pieces. It shows the result on screen, saves it as JSON and lets the owner share it.

**Tech Stack:** C11/C++17, CMake, Meson (DXVK), Android NDK r28, SDK platform 35, Gradle 8.14 (`/opt/gradle`), SDL3, DXVK native 2.6.2, vkd3d-compiler (HLSL→DXBC), lavapipe (`/opt/lavapipe`), Xvfb.

**Spec:** `docs/superpowers/specs/2026-12-30-dmc3-hd-android-recomp-design.md` (milestone M0, diagnostic part only; the exe is not needed).

## Global Constraints

- License GPL-3.0 for the whole project (`LICENSE` at the root).
- Target device: Poco X8 Pro, Dimensity 8500 Ultra, Mali-G720 MC8, vendor Vulkan driver. No Turnip/adrenotools.
- ABI `arm64-v8a` only. `minSdk 29`, `targetSdk 35` (my call: Android 10+ covers the device).
- DXVK pinned to tag `v2.6.2` (the version already proven on Android by the DMC3 SE recomp).
- No game files (exe, assets, saves) in the repo or the APK. `.gitignore` blocks `*.exe`, `*.afs`, `game/`.
- Package id `io.github.dmc3hdrecomp.diag`, app name "DMC3 Diagnóstico" (my call).
- User-facing text in pt-BR.

## Review Focus

1. **The driver lacks a feature DXVK requires.** The app must not crash. It shows the missing items in red, skips the triangle and still saves the report. → test `check_reports_missing_features` (Task 2) and `tri_skips_when_check_fails` (Task 3).
2. **`vkCreateInstance`/device enumeration fails** (no loader, zero devices). The report says "Vulkan indisponível" with the VkResult. → test `collect_handles_instance_failure` (Task 2).
3. **The swapchain goes out of date** (rotation, resize, app backgrounded). The triangle loop recreates it and keeps going. → test `tri_survives_resize` (Task 3, resizes the Xvfb window mid-run).
4. **The report is written without storage permission.** It always goes to the app-specific dir (`getExternalFilesDir`). → checked in the Task 5 badging step (no `WRITE_EXTERNAL_STORAGE` permission in the manifest).
5. **The DXVK .so files depend on a library that Android lacks** (glibc-only symbols, `libSDL2`). Loading would fail on the device. → test `android_libs_needed_whitelist` (Task 4).

---

### Task 1: Repository and Android toolchain

**Files:**
- Create: `/home/user/dmc3hd-recomp/` (git repo), `LICENSE` (GPL-3.0 text), `.gitignore`, `README.md` (pt-BR, one paragraph)
- Move: `/home/user/docs/` → `dmc3hd-recomp/docs/`
- Create: `tools/setup-android-toolchain.sh`, `tools/test-toolchain.sh`

**Interfaces:**
- Produces: env file `tools/android-env.sh` exporting `ANDROID_HOME`, `ANDROID_NDK_HOME`, `NDK_TOOLCHAIN=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64`, `ANDROID_API=29`.

- [ ] **Step 1:** `git init`, move docs, add LICENSE/.gitignore/README. Commit "chore: repo skeleton, GPL-3.0, spec".
- [ ] **Step 2: Write `tools/test-toolchain.sh`** (the failing test). It sources `android-env.sh`, compiles `int main(){return 0;}` with `$NDK_TOOLCHAIN/bin/aarch64-linux-android29-clang`, and asserts that `file` output contains `ARM aarch64` and `Android`. It also asserts that `$ANDROID_HOME/platforms/android-35/android.jar` and `$ANDROID_HOME/build-tools/35.0.0/aapt2` exist.
- [ ] **Step 3:** Run `tools/test-toolchain.sh`. Expected: FAIL (no env file).
- [ ] **Step 4: Write `tools/setup-android-toolchain.sh`** (idempotent). It downloads the Android command-line tools from dl.google.com into `~/android-sdk` and runs `sdkmanager --install "ndk;28.0.13004108" "platforms;android-35" "build-tools;35.0.0" "platform-tools"` with the licenses accepted. It writes `tools/android-env.sh`. It also runs `apt-get install -y meson glslang-tools vkd3d-compiler xvfb file`.
- [ ] **Step 5:** Run setup, then `tools/test-toolchain.sh`. Expected: `OK toolchain`.
- [ ] **Step 6:** Commit "build: android toolchain setup".

### Task 2: `vkreport`, the Vulkan capability collector and DXVK requirement check

**Files:**
- Create: `diag/vkreport/vkreport.h`, `diag/vkreport/vkreport.c`, `diag/vkreport/dxvk_reqs.c`, `diag/vkreport/CMakeLists.txt`
- Test: `diag/vkreport/test_vkreport.c` (ctest)

**Interfaces:**
- Produces:
  - `typedef struct VkrCaps { int vk_ok; int32_t vk_result; uint32_t api_version; char device_name[256]; char driver_name[256]; char driver_info[256]; uint32_t vendor_id, device_id; char **dev_exts; size_t n_dev_exts; VkrFeatureBit *features; size_t n_features; } VkrCaps;` with `typedef struct { const char *name; int supported; } VkrFeatureBit;`
  - `int vkr_collect(VkrCaps *out);`: creates its own instance. It returns 0 on success, or fills `vk_ok=0` and `vk_result` on failure.
  - `typedef struct { int pass; const char **missing; size_t n_missing; } VkrCheck;` and `VkrCheck vkr_check_dxvk(const VkrCaps *caps);`: a pure function.
  - `int vkr_to_json(const VkrCaps *caps, const VkrCheck *chk, char *buf, size_t len);`: JSON keys `device_name`, `driver_name`, `driver_info`, `api_version` ("1.3.x"), `extensions` [], `dxvk_pass` bool, `dxvk_missing` [].
  - `void vkr_free(VkrCaps *caps);`
- The requirement list in `dxvk_reqs.c` is copied **verbatim** from DXVK `v2.6.2`. Sources: `src/dxvk/dxvk_adapter.cpp`, functions `checkFeatureSupport` and the required device extension list (the core features, robustness2 and the other extension features that DXVK marks as required). Each entry gets a comment with the source line. For the D3D11 feature level the game needs, also report `geometryShader` and `tessellationShader` as informational keys `fl11_*` (Mali often lacks them; this decides whether the device can reach FL 11_0).

- [ ] **Step 1: Write the failing tests** in `test_vkreport.c`:
  - `check_passes_on_full_caps`: build a `VkrCaps` with every name from the requirement list `supported=1`. Assert `vkr_check_dxvk(...).pass == 1` and `n_missing == 0`.
  - `check_reports_missing_features`: the same caps with `nullDescriptor` set to 0 and extension `VK_EXT_robustness2` removed. Assert `pass == 0` and that `missing` contains exactly `"nullDescriptor"` and `"VK_EXT_robustness2"`.
  - `collect_on_lavapipe`: run with `VK_ICD_FILENAMES` set to lavapipe's ICD json. Assert `vk_ok == 1`, `device_name` contains `"llvmpipe"` and `VK_VERSION_MAJOR(api_version)==1 && MINOR>=3`.
  - `collect_handles_instance_failure`: with `VK_ICD_FILENAMES=/nonexistent.json`, assert `vkr_collect` returns nonzero, `vk_ok==0` and `vk_result != 0`.
  - `json_roundtrip_keys`: assert that `vkr_to_json` output contains `"dxvk_pass":` and `"dxvk_missing":[` and fits in 64 KiB.
- [ ] **Step 2:** `cmake -S diag/vkreport -B build/host/vkreport && cmake --build build/host/vkreport && ctest --test-dir build/host/vkreport`. Expected: FAIL (undefined symbols).
- [ ] **Step 3:** Implement `vkreport.c` with `vkGetPhysicalDeviceFeatures2` and a `pNext` chain covering every feature struct the requirement list touches. Use `VkPhysicalDeviceDriverProperties` for the driver strings. Implement `dxvk_reqs.c` as a static table plus `vkr_check_dxvk`.
- [ ] **Step 4:** Rerun ctest. Expected: 5/5 PASS.
- [ ] **Step 5:** Commit "diag: vulkan capability report + dxvk 2.6.2 requirement check".

### Task 3: `tri`, a D3D11 triangle on DXVK native (Linux host)

**Files:**
- Create: `third_party/dxvk` (git submodule at tag `v2.6.2`), `third_party/SDL` (submodule, latest `release-3.2.x` tag)
- Create: `diag/tri/tri.h`, `diag/tri/tri.cpp`, `diag/tri/tri_main_host.cpp`, `diag/tri/shaders/tri.hlsl`, `diag/tri/CMakeLists.txt`, `tools/build-dxvk-host.sh`
- Test: `diag/tri/test_tri.sh`

**Interfaces:**
- Consumes: `vkr_collect`, `vkr_check_dxvk` (Task 2).
- Produces:
  - `typedef enum { TRI_OK=0, TRI_SKIPPED_REQS=1, TRI_FAIL_DEVICE=2, TRI_FAIL_PIXEL=3 } TriResult;`
  - `TriResult tri_run(SDL_Window *win, int frames, uint8_t out_rgba[4], char *log, size_t loglen);`: creates the D3D11 device through `D3D11CreateDeviceAndSwapChain` (DXVK native, SDL3 WSI: the window is the `HWND`). It draws a full-red (255,0,0) triangle over a black clear for `frames` frames. On every frame it handles `DXGI_ERROR_*`/size changes with `ResizeBuffers`. After the last frame it copies the backbuffer to a staging texture and reads the center pixel into `out_rgba`. `TRI_OK` iff the pixel is (255,0,0,255).
  - `TriResult tri_run_checked(SDL_Window*, int, uint8_t[4], char*, size_t);`: calls `vkr_collect` + `vkr_check_dxvk` first and returns `TRI_SKIPPED_REQS` without touching DXVK if the check fails.
  - Host CLI: `tri_host --frames N [--resize-at K] [--force-missing NAME]`. It prints `PIXEL r,g,b,a` and `RESULT <name>` and exits with the TriResult. `--force-missing` exists only for tests: it zeroes that feature in the caps before the check.
- Shaders: `tri.hlsl` has `VSMain`/`PSMain`, compiled at build time with `vkd3d-compiler -p vs_4_0` / `ps_4_0` into DXBC, embedded as byte arrays (generated headers in the build dir).

- [ ] **Step 1: Write `test_tri.sh`** (the failing test) with three cases, all under `xvfb-run -s "-screen 0 1280x720x24"` with lavapipe's ICD:
  - `tri_draws_red`: `tri_host --frames 3`. Expect exit 0 and the line `PIXEL 255,0,0,255`.
  - `tri_survives_resize`: `tri_host --frames 30 --resize-at 10` (the CLI calls `SDL_SetWindowSize` 640x360 → 1024x576 at frame 10). Expect exit 0 and `PIXEL 255,0,0,255`.
  - `tri_skips_when_check_fails`: `tri_host --frames 3 --force-missing nullDescriptor`. Expect exit 1 and `RESULT TRI_SKIPPED_REQS`.
- [ ] **Step 2:** Run it. Expected: FAIL (no binary).
- [ ] **Step 3: Write `tools/build-dxvk-host.sh`.** It runs `meson setup build/host/dxvk third_party/dxvk --buildtype=release -Dbuild_id=false` with DXVK's native options (`-Ddxvk_native_wsi=sdl3`; use the exact option name from `meson_options.txt` at v2.6.2) and installs into `build/host/prefix`. Build SDL3 with CMake into the same prefix first.
- [ ] **Step 4:** Implement `tri.cpp` and `tri_main_host.cpp`. Link `dxvk_d3d11` and `dxvk_dxgi` from the prefix, plus `vkreport` and SDL3.
- [ ] **Step 5:** Run `diag/tri/test_tri.sh`. Expected: 3/3 PASS.
- [ ] **Step 6:** Commit "diag: d3d11 triangle via dxvk native (host)".

### Task 4: Cross-build for Android arm64 (SDL3, DXVK, vkreport, tri)

**Files:**
- Create: `tools/android-aarch64.meson-cross`, `tools/build-android-natives.sh`, `diag/tri/tri_jni.cpp`
- Test: `tools/test-android-libs.sh`

**Interfaces:**
- Consumes: `android-env.sh` (Task 1), `tri_run_checked` (Task 3), `vkr_*` (Task 2).
- Produces: `build/android/jniLibs/arm64-v8a/` with `libSDL3.so`, `libdxvk_d3d11.so`, `libdxvk_dxgi.so`, `libmain.so` (SDL's entry point: `SDL_main` runs the check, calls `tri_run_checked` for 120 frames and writes the JSON via a callback) and `libc++_shared.so`.
  - The JSON gains the keys `tri_result` (enum name) and `tri_pixel` [r,g,b,a].
  - `SDL_main` writes to `SDL_GetAndroidExternalStoragePath() + "/relatorio.json"`.

- [ ] **Step 1: Write `tools/test-android-libs.sh`** (the failing test):
  - `android_libs_are_aarch64`: `readelf -h` on every .so gives `Machine: AArch64`.
  - `android_libs_needed_whitelist`: the union of `readelf -d ... NEEDED` across the .so files is ⊆ {`libc.so`, `libm.so`, `libdl.so`, `liblog.so`, `libandroid.so`, `libvulkan.so`, `libc++_shared.so`, `libSDL3.so`, `libdxvk_d3d11.so`, `libdxvk_dxgi.so`, `libOpenSLES.so`, `libaaudio.so`, `libGLESv2.so`, `libEGL.so`}. Print any extra and fail.
  - `android_libs_no_glibc_symbols`: `nm -D --undefined-only` on every .so has no symbol versioned `@GLIBC_`.
- [ ] **Step 2:** Run it. Expected: FAIL (directory missing).
- [ ] **Step 3:** Write the cross file (`c`/`cpp` = NDK `aarch64-linux-android29-clang(++)`, `ar`/`strip` = `llvm-ar`/`llvm-strip`, `system = 'android'`, `cpu_family = 'aarch64'`). Write `build-android-natives.sh`: SDL3 via its CMake + the NDK toolchain file, DXVK via meson with the cross file, then vkreport/tri/libmain via CMake with `-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=29 -DANDROID_STL=c++_shared`. If DXVK v2.6.2 needs source patches for bionic, put them in `patches/dxvk/NNNN-*.patch` and apply them in the script. Each patch gets a one-line why in its header.
- [ ] **Step 4:** Run the build, then `tools/test-android-libs.sh`. Expected: 3/3 PASS.
- [ ] **Step 5:** Commit "build: android arm64 natives for diag".

### Task 5: SDL3 Android app, APK and owner instructions

**Files:**
- Create: `android/diag/` (Gradle project based on `third_party/SDL/android-project`): `settings.gradle`, `app/build.gradle`, `app/src/main/AndroidManifest.xml`, `app/src/main/java/io/github/dmc3hdrecomp/diag/DiagActivity.java` (extends `SDLActivity`), `app/src/main/res/values/strings.xml`
- Create: `docs/m0-diagnostico.md` (pt-BR: install, run, what to send back)
- Test: `tools/test-apk.sh`

**Interfaces:**
- Consumes: `build/android/jniLibs/arm64-v8a/*` (Task 4).
- Produces: `build/out/DMC3-Diagnostico-arm64-v0.1.apk`.
  - `DiagActivity.getLibraries()` returns `{"c++_shared","SDL3","dxvk_dxgi","dxvk_d3d11","main"}`.
  - The screen shows the triangle, then a text overlay rendered by the native side: green "DXVK OK" or red "Falta: …" plus the device/driver line. The overlay is drawn with SDL3's `SDL_RenderDebugText` on a second window pass after the D3D11 run, so the screen still shows text if DXVK fails.
  - A "Compartilhar relatório" button (Java, `Intent.ACTION_SEND` with a `FileProvider` URI for `relatorio.json`).
  - Debug-signed APK.

- [ ] **Step 1: Write `tools/test-apk.sh`** (the failing test):
  - `apk_has_natives`: `unzip -l` lists `lib/arm64-v8a/` with all 5 .so files and no other ABI dir.
  - `apk_badging`: `aapt2 dump badging` shows `package: name='io.github.dmc3hdrecomp.diag'`, `minSdkVersion:'29'`, `targetSdkVersion:'35'`, and **no** `uses-permission` for `WRITE_EXTERNAL_STORAGE`/`READ_EXTERNAL_STORAGE`.
  - `apk_no_game_files`: `unzip -l` has no entry matching `\.(exe|afs|arc|sav)$`.
- [ ] **Step 2:** Run it. Expected: FAIL (no APK).
- [ ] **Step 3:** Build the Gradle project (`gradle assembleDebug` with `/opt/gradle`, jniLibs pointed at `build/android/jniLibs`) and copy the result to `build/out/` with the versioned name.
- [ ] **Step 4:** Run `tools/test-apk.sh`. Expected: 3/3 PASS.
- [ ] **Step 5:** Write `docs/m0-diagnostico.md`: how to install (allow unknown sources), that the app opens and shows a red triangle plus text, and what to send back (the shared `relatorio.json` and a screenshot). Add what each outcome means for the project:
  - DXVK OK → follow the spec unchanged.
  - Missing features → we discuss before M1.
  - Crash → send the logcat if possible; otherwise the screenshot and time.
- [ ] **Step 6:** Commit "diag: android apk + instructions".
