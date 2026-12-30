#include "vkreport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan_core.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const char *ALL_EXTS[] = { "VK_KHR_swapchain", "VK_EXT_robustness2", "VK_EXT_transform_feedback" };

static void full_caps(VkrCaps *c) {
  memset(c, 0, sizeof *c);
  c->vk_ok = 1;
  c->api_version = VK_MAKE_API_VERSION(0, 1, 3, 0);
  size_t n; const char *const *names = vkr_feature_names(&n);
  c->features = calloc(n, sizeof *c->features); c->n_features = n;
  for (size_t i = 0; i < n; i++) { c->features[i].name = names[i]; c->features[i].supported = 1; }
  c->n_dev_exts = 3; c->dev_exts = calloc(3, sizeof(char*));
  for (int i = 0; i < 3; i++) c->dev_exts[i] = strdup(ALL_EXTS[i]);
}

static int has(const VkrCheck *k, const char *s) {
  for (size_t i = 0; i < k->n_missing; i++) if (!strcmp(k->missing[i], s)) return 1;
  return 0;
}

static void check_passes_on_full_caps(void) {
  VkrCaps c; full_caps(&c);
  VkrCheck k = vkr_check_dxvk(&c);
  CHECK(k.pass == 1); CHECK(k.n_missing == 0);
  vkr_check_free(&k); vkr_free(&c);
}

static void check_reports_missing_features(void) {
  VkrCaps c; full_caps(&c);
  for (size_t i = 0; i < c.n_features; i++) if (!strcmp(c.features[i].name, "nullDescriptor")) c.features[i].supported = 0;
  free(c.dev_exts[1]); c.dev_exts[1] = c.dev_exts[2]; c.n_dev_exts = 2; /* remove VK_EXT_robustness2 */
  VkrCheck k = vkr_check_dxvk(&c);
  CHECK(k.pass == 0); CHECK(k.n_missing == 2);
  CHECK(has(&k, "nullDescriptor")); CHECK(has(&k, "VK_EXT_robustness2"));
  vkr_check_free(&k); vkr_free(&c);
}

static void check_informational_not_required(void) {
  VkrCaps c; full_caps(&c);
  for (size_t i = 0; i < c.n_features; i++) if (!strncmp(c.features[i].name, "fl11_", 5)) c.features[i].supported = 0;
  VkrCheck k = vkr_check_dxvk(&c);
  CHECK(k.pass == 1);
  vkr_check_free(&k); vkr_free(&c);
}

static void collect_on_lavapipe(void) {
  setenv("VK_ICD_FILENAMES", "/opt/lavapipe/lvp_icd.json", 1);
  VkrCaps c; int r = vkr_collect(&c);
  CHECK(r == 0); CHECK(c.vk_ok == 1);
  CHECK(strstr(c.device_name, "llvmpipe") != NULL);
  CHECK(VK_API_VERSION_MAJOR(c.api_version) == 1 && VK_API_VERSION_MINOR(c.api_version) >= 3);
  VkrCheck k = vkr_check_dxvk(&c);
  for (size_t i = 0; i < k.n_missing; i++) fprintf(stderr, "  lavapipe missing: %s\n", k.missing[i]);
  vkr_check_free(&k); vkr_free(&c);
}

static void collect_handles_instance_failure(void) {
  setenv("VK_ICD_FILENAMES", "/nonexistent.json", 1);
  setenv("VK_DRIVER_FILES", "/nonexistent.json", 1);
  VkrCaps c; int r = vkr_collect(&c);
  CHECK(r != 0); CHECK(c.vk_ok == 0); CHECK(c.vk_result != 0);
  vkr_free(&c);
  unsetenv("VK_DRIVER_FILES");
}

static void json_roundtrip_keys(void) {
  VkrCaps c; full_caps(&c); strcpy(c.device_name, "Mali \"G720\"");
  VkrCheck k = vkr_check_dxvk(&c);
  char *buf = malloc(65536);
  int n = vkr_to_json(&c, &k, buf, 65536);
  CHECK(n > 0 && n < 65536);
  CHECK(strstr(buf, "\"dxvk_pass\":") != NULL);
  CHECK(strstr(buf, "\"dxvk_missing\":[") != NULL);
  CHECK(strstr(buf, "Mali \\\"G720\\\"") != NULL);
  free(buf); vkr_check_free(&k); vkr_free(&c);
}

int main(void) {
  struct { const char *n; void (*f)(void); } t[] = {
    {"check_passes_on_full_caps", check_passes_on_full_caps},
    {"check_reports_missing_features", check_reports_missing_features},
    {"check_informational_not_required", check_informational_not_required},
    {"collect_on_lavapipe", collect_on_lavapipe},
    {"collect_handles_instance_failure", collect_handles_instance_failure},
    {"json_roundtrip_keys", json_roundtrip_keys},
  };
  int total = sizeof t / sizeof t[0], bad = 0;
  for (int i = 0; i < total; i++) { int before = fails; t[i].f(); int ok = fails == before; bad += !ok; printf("%s %s\n", ok ? "PASS" : "FAIL", t[i].n); }
  printf("%d/%d passed\n", total - bad, total);
  return bad ? 1 : 0;
}
