/* Ponte COM: partes escritas à mão (além do que com_bridge.h gera). GPL-3.0 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
typedef struct BrIface BrIface;
#else
#include "com_bridge.h"
#endif
void br_init_once(void);
const BrIface *br_proxy_iface(uint64_t proxy);
void br_wchar_to_u16(uint64_t dst, const uint32_t *src, size_t cap);
void br_print_stats(void);
#ifdef __cplusplus
}
#endif
