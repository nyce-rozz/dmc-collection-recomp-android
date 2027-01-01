// Hand-written converters for DXGI structs whose layout differs between Win64 and the host:
// WCHAR is 2 bytes on Windows and wchar_t (4 bytes) in DXVK native. Offsets are the Win64 ones. GPL-3.0
#include <cstdint>
#include <cstring>
#include <dxgi1_6.h>
#include "bridge.h"

static_assert(sizeof(WCHAR) == 4, "this converter assumes a 4-byte wchar_t on the host");

static void put32(uint64_t g, size_t off, uint32_t v) { std::memcpy(reinterpret_cast<void *>(g + off), &v, 4); }
static void put64(uint64_t g, size_t off, uint64_t v) { std::memcpy(reinterpret_cast<void *>(g + off), &v, 8); }
static void wstr(uint64_t g, size_t off, const WCHAR *s, size_t cap) { br_wchar_to_u16(g + off, reinterpret_cast<const uint32_t *>(s), cap); }

// Win64: Description[128] @0, VendorId @256, DeviceId @260, SubSysId @264, Revision @268,
// DedicatedVideoMemory @272, DedicatedSystemMemory @280, SharedSystemMemory @288, AdapterLuid @296 (0x130 bytes).
template <class D> static void adapter_common(uint64_t g, const D *h)
{
    wstr(g, 0, h->Description, 128);
    put32(g, 256, h->VendorId); put32(g, 260, h->DeviceId); put32(g, 264, h->SubSysId); put32(g, 268, h->Revision);
    put64(g, 272, h->DedicatedVideoMemory); put64(g, 280, h->DedicatedSystemMemory); put64(g, 288, h->SharedSystemMemory);
    put32(g, 296, h->AdapterLuid.LowPart); put32(g, 300, static_cast<uint32_t>(h->AdapterLuid.HighPart));
}

extern "C" void br_conv_DXGI_ADAPTER_DESC_out(uint64_t g, const DXGI_ADAPTER_DESC *h) { adapter_common(g, h); }
// DESC1: Flags @304 (0x138 bytes). DESC2: Flags @304, GraphicsPreemption @308, ComputePreemption @312 (0x140).
extern "C" void br_conv_DXGI_ADAPTER_DESC1_out(uint64_t g, const DXGI_ADAPTER_DESC1 *h) { adapter_common(g, h); put32(g, 304, h->Flags); put32(g, 308, 0); }
extern "C" void br_conv_DXGI_ADAPTER_DESC2_out(uint64_t g, const DXGI_ADAPTER_DESC2 *h)
{
    adapter_common(g, h); put32(g, 304, h->Flags);
    put32(g, 308, static_cast<uint32_t>(h->GraphicsPreemptionGranularity)); put32(g, 312, static_cast<uint32_t>(h->ComputePreemptionGranularity));
    put32(g, 316, 0);
}

// Win64 DXGI_OUTPUT_DESC: DeviceName[32] @0, DesktopCoordinates (RECT) @64, AttachedToDesktop @80,
// Rotation @84, Monitor @88 (96 bytes).
extern "C" void br_conv_DXGI_OUTPUT_DESC_out(uint64_t g, const DXGI_OUTPUT_DESC *h)
{
    wstr(g, 0, h->DeviceName, 32);
    put32(g, 64, static_cast<uint32_t>(h->DesktopCoordinates.left)); put32(g, 68, static_cast<uint32_t>(h->DesktopCoordinates.top));
    put32(g, 72, static_cast<uint32_t>(h->DesktopCoordinates.right)); put32(g, 76, static_cast<uint32_t>(h->DesktopCoordinates.bottom));
    put32(g, 80, static_cast<uint32_t>(h->AttachedToDesktop)); put32(g, 84, static_cast<uint32_t>(h->Rotation));
    put64(g, 88, reinterpret_cast<uint64_t>(h->Monitor));
}
