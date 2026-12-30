/* vkreport: coleta capacidades Vulkan e confere os requisitos do DXVK 2.6.2. GPL-3.0 */
#ifndef VKREPORT_H
#define VKREPORT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { const char *name; int supported; } VkrFeatureBit;

typedef struct VkrCaps {
  int vk_ok;
  int32_t vk_result;
  uint32_t api_version;
  char device_name[256];
  char driver_name[256];
  char driver_info[256];
  uint32_t vendor_id, device_id;
  char **dev_exts;
  size_t n_dev_exts;
  VkrFeatureBit *features;
  size_t n_features;
} VkrCaps;

typedef struct { int pass; const char **missing; size_t n_missing; } VkrCheck;

/* Nomes de recursos que o relatório conhece (requisitos + informativos fl11_*). */
const char *const *vkr_feature_names(size_t *count);

int vkr_collect(VkrCaps *out);
VkrCheck vkr_check_dxvk(const VkrCaps *caps);
int vkr_to_json(const VkrCaps *caps, const VkrCheck *chk, char *buf, size_t len);
void vkr_check_free(VkrCheck *chk);
void vkr_free(VkrCaps *caps);

#ifdef __cplusplus
}
#endif
#endif
