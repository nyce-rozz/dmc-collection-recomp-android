#!/usr/bin/env bash
# Testa o gerador da ponte COM (D3D11/DXGI → DXVK native). GPL-3.0
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
out="$root/build/bridge"; inc="$root/third_party/dxvk/include/native"
pass=0; total=0
t() { total=$((total+1)); if eval "$2"; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1"; fi; }
python3 -I "$root/tools/gen_com_bridge.py" "$out" > "$out.log" 2>&1 || { echo "FAIL generator ran"; tail -5 "$out.log"; exit 1; }
c="$out/com_bridge.c"
t methods_device   'grep -q "\"ID3D11Device\", *43," "$c"'
t methods_context  'grep -q "\"ID3D11DeviceContext\", *115," "$c"'
t methods_swap     'grep -q "\"IDXGISwapChain\", *18," "$c"'
t iid_device       'grep -q "ID3D11Device.*0xdb,0x6d,0x6f,0xdb,0x77,0xac,0x88,0x4e,0x82,0x53,0x81,0x9d,0xf9,0xbb,0xf1,0x40" "$c"'
t float_in_xmm3    'awk "/^static void T_ID3D11DeviceContext_ClearDepthStencilView\\(/,/^}/" "$c" | grep -q "xmm\[3\]"'
t core_supported   '! grep -E "^UNSUPPORTED (ID3D11Device|ID3D11DeviceContext|IDXGISwapChain|IDXGIFactory|IDXGIAdapter|IDXGIOutput)::" "$out.log" | grep -v "ID3D11Device::OpenSharedResource "'
t compiles         'cc -std=gnu11 -c -w -DRECOMP_HOST_HOOKS -I "$root/runtime/core" -I "$root/runtime/gfx" -I "$root/build/pcrecomp-src/runtime/recomp64_cpu" -I "$root/build/lift/gen" -I "$inc/windows" -I "$inc/directx" -I "$inc" "$c" -o "$out/com_bridge.o"'
t compiles_host    'c++ -std=c++17 -c -w -I "$inc/windows" -I "$inc/directx" -I "$inc" "$out/com_bridge_host.cpp" -o "$out/com_bridge_host.o"'
t iunknown_parsed   'grep -q "\"IUnknown\", *3," "$c"'
t all_vtbls_parsed  '! grep -q "^MISSED" "$out.log"'
t handle_is_loud     'grep -q "^UNSUPPORTED IDXGISwapChain2::GetFrameLatencyWaitableObject" "$out.log"'
t present_hooks      '[ "$(grep -c "br_after_present(" "$c")" -ge 9 ]'
echo "$pass/$total passed"
[ "$pass" = "$total" ] && echo "PASS gen_bridge"
