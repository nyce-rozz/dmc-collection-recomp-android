/* Requisitos do DXVK v2.6.2, copiados do código-fonte (tag v2.6.2, commit 9d6f54a). GPL-3.0
 * "required" = o DXVK pede VK_TRUE sem condição; sem isso a criação do device D3D11 falha.
 * "fl11_*"   = informativo: decide se o aparelho chega ao feature level 11_0.          */
#include "vkreport.h"
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan_core.h>

typedef struct { const char *name; int required; } Req;

static const Req FEATURES[] = {
  /* src/dxvk/dxvk_adapter.cpp, DxvkAdapter::createDevice */
  { "robustBufferAccess", 1 },             /* L327 */
  { "multiDrawIndirect", 1 },              /* L330 */
  { "shaderDrawParameters", 1 },           /* L331 */
  { "vulkanMemoryModel", 1 },              /* L338 */
  { "hostQueryReset", 1 },                 /* L345 */
  { "timelineSemaphore", 1 },              /* L354 */
  { "synchronization2", 1 },               /* L372 */
  { "dynamicRendering", 1 },               /* L373 */
  { "maintenance4", 1 },                   /* L378 (exceto drivers AMD) */
  { "robustBufferAccess2", 1 },            /* L428 */
  { "nullDescriptor", 1 },                 /* L430 */
  /* src/d3d11/d3d11_device.cpp, D3D11Device::GetDeviceFeatures ("Required for feature level 10_1") */
  { "depthBiasClamp", 1 },                 /* L1942 */
  { "depthClamp", 1 },                     /* L1943 */
  { "dualSrcBlend", 1 },                   /* L1944 */
  { "fillModeNonSolid", 1 },               /* L1945 */
  { "fullDrawIndexUint32", 1 },            /* L1946 */
  { "geometryShader", 1 },                 /* L1947 */
  { "imageCubeArray", 1 },                 /* L1948 */
  { "independentBlend", 1 },               /* L1949 */
  { "multiViewport", 1 },                  /* L1950 */
  { "occlusionQueryPrecise", 1 },          /* L1951 */
  { "sampleRateShading", 1 },              /* L1953 */
  { "shaderClipDistance", 1 },             /* L1955 */
  { "shaderCullDistance", 1 },             /* L1956 */
  { "shaderImageGatherExtended", 1 },      /* L1957 */
  { "textureCompressionBC", 1 },           /* L1958 */
  { "samplerMirrorClampToEdge", 1 },       /* L1960 */
  { "shaderDemoteToHelperInvocation", 1 }, /* L1962 */
  { "transformFeedback", 1 },              /* L1967 */
  { "geometryStreams", 1 },                /* L1968 */
  /* Informativos: feature level 11_0 (d3d11_device.cpp L1974-1980) */
  { "fl11_tessellationShader", 0 },
  { "fl11_drawIndirectFirstInstance", 0 },
  { "fl11_fragmentStoresAndAtomics", 0 },
  { "fl11_vertexPipelineStoresAndAtomics", 0 },
};
#define N_FEATURES (sizeof FEATURES / sizeof FEATURES[0])

/* src/dxvk/dxvk_extensions.h: DxvkExtMode::Required (L314, L330) + transform feedback (D3D11 L1967) */
static const char *REQ_EXTS[] = { "VK_KHR_swapchain", "VK_EXT_robustness2", "VK_EXT_transform_feedback" };
#define N_REQ_EXTS (sizeof REQ_EXTS / sizeof REQ_EXTS[0])

/* src/dxvk/dxvk_device_filter.cpp L39: apiVersion < 1.3 => adaptador ignorado */
#define MIN_API VK_MAKE_API_VERSION(0, 1, 3, 0)

const char *const *vkr_feature_names(size_t *count) {
  static const char *names[N_FEATURES];
  for (size_t i = 0; i < N_FEATURES; i++) names[i] = FEATURES[i].name;
  *count = N_FEATURES;
  return names;
}

static int feature_supported(const VkrCaps *c, const char *name) {
  for (size_t i = 0; i < c->n_features; i++)
    if (!strcmp(c->features[i].name, name)) return c->features[i].supported;
  return 0;
}

static int ext_supported(const VkrCaps *c, const char *name) {
  for (size_t i = 0; i < c->n_dev_exts; i++) if (!strcmp(c->dev_exts[i], name)) return 1;
  return 0;
}

VkrCheck vkr_check_dxvk(const VkrCaps *caps) {
  VkrCheck k = { 0, NULL, 0 };
  k.missing = calloc(N_FEATURES + N_REQ_EXTS + 2, sizeof(char *));
  if (!caps->vk_ok) { k.missing[k.n_missing++] = "Vulkan indisponível"; return k; }
  if (caps->api_version < MIN_API) k.missing[k.n_missing++] = "apiVersion>=1.3";
  for (size_t i = 0; i < N_REQ_EXTS; i++)
    if (!ext_supported(caps, REQ_EXTS[i])) k.missing[k.n_missing++] = REQ_EXTS[i];
  for (size_t i = 0; i < N_FEATURES; i++)
    if (FEATURES[i].required && !feature_supported(caps, FEATURES[i].name)) k.missing[k.n_missing++] = FEATURES[i].name;
  k.pass = k.n_missing == 0;
  return k;
}

void vkr_check_free(VkrCheck *chk) { free((void *)chk->missing); chk->missing = NULL; chk->n_missing = 0; }
