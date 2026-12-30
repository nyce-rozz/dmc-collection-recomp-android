/* vkreport: coleta de capacidades Vulkan. GPL-3.0 */
#include "vkreport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

static int has_ext(VkExtensionProperties *e, uint32_t n, const char *name) {
  for (uint32_t i = 0; i < n; i++) if (!strcmp(e[i].extensionName, name)) return 1;
  return 0;
}

int vkr_collect(VkrCaps *out) {
  memset(out, 0, sizeof *out);
  VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "dmc3-diag", 1, "none", 0, VK_API_VERSION_1_3 };
  VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, NULL, 0, &app, 0, NULL, 0, NULL };
  VkInstance inst = VK_NULL_HANDLE;
  VkResult r = vkCreateInstance(&ici, NULL, &inst);
  if (r != VK_SUCCESS) { out->vk_result = r; return 1; }

  uint32_t ndev = 0;
  r = vkEnumeratePhysicalDevices(inst, &ndev, NULL);
  if (r != VK_SUCCESS || ndev == 0) {
    out->vk_result = r != VK_SUCCESS ? r : VK_ERROR_INITIALIZATION_FAILED;
    vkDestroyInstance(inst, NULL); return 1;
  }
  VkPhysicalDevice *devs = calloc(ndev, sizeof *devs);
  vkEnumeratePhysicalDevices(inst, &ndev, devs);
  VkPhysicalDevice pd = devs[0];
  for (uint32_t i = 0; i < ndev; i++) {
    VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(devs[i], &p);
    if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU || p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) { pd = devs[i]; break; }
  }
  free(devs);

  uint32_t next = 0;
  vkEnumerateDeviceExtensionProperties(pd, NULL, &next, NULL);
  VkExtensionProperties *exts = calloc(next ? next : 1, sizeof *exts);
  vkEnumerateDeviceExtensionProperties(pd, NULL, &next, exts);
  out->n_dev_exts = next;
  out->dev_exts = calloc(next ? next : 1, sizeof(char *));
  for (uint32_t i = 0; i < next; i++) out->dev_exts[i] = strdup(exts[i].extensionName);

  VkPhysicalDeviceDriverProperties drv = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
  VkPhysicalDeviceProperties2 props = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &drv };
  vkGetPhysicalDeviceProperties2(pd, &props);
  out->api_version = props.properties.apiVersion;
  out->vendor_id = props.properties.vendorID;
  out->device_id = props.properties.deviceID;
  snprintf(out->device_name, sizeof out->device_name, "%s", props.properties.deviceName);
  snprintf(out->driver_name, sizeof out->driver_name, "%s", drv.driverName);
  snprintf(out->driver_info, sizeof out->driver_info, "%s", drv.driverInfo);

  VkPhysicalDeviceRobustness2FeaturesEXT rob = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT };
  VkPhysicalDeviceTransformFeedbackFeaturesEXT xfb = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT };
  VkPhysicalDeviceVulkan13Features v13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
  VkPhysicalDeviceVulkan12Features v12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &v13 };
  VkPhysicalDeviceVulkan11Features v11 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &v12 };
  VkPhysicalDeviceFeatures2 f2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &v11 };
  void **tail = &v13.pNext;
  if (has_ext(exts, next, "VK_EXT_robustness2")) { *tail = &rob; tail = &rob.pNext; }
  if (has_ext(exts, next, "VK_EXT_transform_feedback")) { *tail = &xfb; tail = &xfb.pNext; }
  if (out->api_version < VK_API_VERSION_1_3) v12.pNext = NULL; /* struct 1.3 inválida em device 1.2 */
  if (out->api_version < VK_API_VERSION_1_2) v11.pNext = NULL;
  vkGetPhysicalDeviceFeatures2(pd, &f2);
  free(exts);

  const VkPhysicalDeviceFeatures *c = &f2.features;
  struct { const char *n; VkBool32 v; } map[] = {
    {"robustBufferAccess", c->robustBufferAccess}, {"multiDrawIndirect", c->multiDrawIndirect},
    {"shaderDrawParameters", v11.shaderDrawParameters}, {"vulkanMemoryModel", v12.vulkanMemoryModel},
    {"hostQueryReset", v12.hostQueryReset}, {"timelineSemaphore", v12.timelineSemaphore},
    {"synchronization2", v13.synchronization2}, {"dynamicRendering", v13.dynamicRendering},
    {"maintenance4", v13.maintenance4}, {"robustBufferAccess2", rob.robustBufferAccess2},
    {"nullDescriptor", rob.nullDescriptor}, {"depthBiasClamp", c->depthBiasClamp},
    {"depthClamp", c->depthClamp}, {"dualSrcBlend", c->dualSrcBlend},
    {"fillModeNonSolid", c->fillModeNonSolid}, {"fullDrawIndexUint32", c->fullDrawIndexUint32},
    {"geometryShader", c->geometryShader}, {"imageCubeArray", c->imageCubeArray},
    {"independentBlend", c->independentBlend}, {"multiViewport", c->multiViewport},
    {"occlusionQueryPrecise", c->occlusionQueryPrecise}, {"sampleRateShading", c->sampleRateShading},
    {"shaderClipDistance", c->shaderClipDistance}, {"shaderCullDistance", c->shaderCullDistance},
    {"shaderImageGatherExtended", c->shaderImageGatherExtended}, {"textureCompressionBC", c->textureCompressionBC},
    {"samplerMirrorClampToEdge", v12.samplerMirrorClampToEdge},
    {"shaderDemoteToHelperInvocation", v13.shaderDemoteToHelperInvocation},
    {"transformFeedback", xfb.transformFeedback}, {"geometryStreams", xfb.geometryStreams},
    {"fl11_tessellationShader", c->tessellationShader}, {"fl11_drawIndirectFirstInstance", c->drawIndirectFirstInstance},
    {"fl11_fragmentStoresAndAtomics", c->fragmentStoresAndAtomics},
    {"fl11_vertexPipelineStoresAndAtomics", c->vertexPipelineStoresAndAtomics},
  };
  size_t nn; const char *const *names = vkr_feature_names(&nn);
  out->features = calloc(nn, sizeof *out->features);
  out->n_features = nn;
  for (size_t i = 0; i < nn; i++) {
    out->features[i].name = names[i];
    for (size_t j = 0; j < sizeof map / sizeof map[0]; j++)
      if (!strcmp(map[j].n, names[i])) out->features[i].supported = map[j].v ? 1 : 0;
  }
  vkDestroyInstance(inst, NULL);
  out->vk_ok = 1;
  return 0;
}

/* JSON com escape de aspas, barras e controles. Retorna o tamanho ou -1 se não couber. */
typedef struct { char *b; size_t len, pos; int over; } Out;
static void put(Out *o, const char *s) { while (*s) { if (o->pos + 1 < o->len) o->b[o->pos] = *s; else o->over = 1; o->pos++; s++; } }
static void put_str(Out *o, const char *s) {
  put(o, "\"");
  for (; *s; s++) {
    char t[8];
    if (*s == '"' || *s == '\\') { t[0] = '\\'; t[1] = *s; t[2] = 0; }
    else if ((unsigned char)*s < 0x20) snprintf(t, sizeof t, "\\u%04x", *s);
    else { t[0] = *s; t[1] = 0; }
    put(o, t);
  }
  put(o, "\"");
}

int vkr_to_json(const VkrCaps *caps, const VkrCheck *chk, char *buf, size_t len) {
  Out o = { buf, len, 0, 0 };
  char tmp[64];
  put(&o, "{\"vk_ok\":"); put(&o, caps->vk_ok ? "true" : "false");
  snprintf(tmp, sizeof tmp, ",\"vk_result\":%d", caps->vk_result); put(&o, tmp);
  put(&o, ",\"device_name\":"); put_str(&o, caps->device_name);
  put(&o, ",\"driver_name\":"); put_str(&o, caps->driver_name);
  put(&o, ",\"driver_info\":"); put_str(&o, caps->driver_info);
  snprintf(tmp, sizeof tmp, ",\"api_version\":\"%u.%u.%u\"", VK_API_VERSION_MAJOR(caps->api_version),
           VK_API_VERSION_MINOR(caps->api_version), VK_API_VERSION_PATCH(caps->api_version)); put(&o, tmp);
  snprintf(tmp, sizeof tmp, ",\"vendor_id\":%u,\"device_id\":%u", caps->vendor_id, caps->device_id); put(&o, tmp);
  put(&o, ",\"features\":{");
  for (size_t i = 0; i < caps->n_features; i++) {
    if (i) put(&o, ",");
    put_str(&o, caps->features[i].name); put(&o, caps->features[i].supported ? ":true" : ":false");
  }
  put(&o, "},\"extensions\":[");
  for (size_t i = 0; i < caps->n_dev_exts; i++) { if (i) put(&o, ","); put_str(&o, caps->dev_exts[i]); }
  put(&o, "],\"dxvk_pass\":"); put(&o, chk->pass ? "true" : "false");
  put(&o, ",\"dxvk_missing\":[");
  for (size_t i = 0; i < chk->n_missing; i++) { if (i) put(&o, ","); put_str(&o, chk->missing[i]); }
  put(&o, "]}");
  if (len) buf[o.pos < len ? o.pos : len - 1] = 0;
  return o.over ? -1 : (int)o.pos;
}

void vkr_free(VkrCaps *caps) {
  for (size_t i = 0; i < caps->n_dev_exts; i++) free(caps->dev_exts[i]);
  free(caps->dev_exts); free(caps->features);
  memset(caps, 0, sizeof *caps);
}
