#include <stdint.h>
#include <stdlib.h>

#if defined(__ANDROID__)
#define VK_USE_PLATFORM_ANDROID_KHR 1
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>
#else
typedef void ANativeWindow;
typedef void AAssetManager;
typedef struct VkInstance_T *VkInstance;
typedef uint64_t VkSurfaceKHR;
#endif

typedef struct SalGpuFrameInput {
  float time_seconds; float delta_seconds; int32_t width; int32_t height;
  float pointer_horizontal; float pointer_vertical; uint32_t pointer_down; int32_t key_code;
  float gamepad_horizontal; float gamepad_vertical; int32_t frame_index; uint32_t reserved_flags;
} SalGpuFrameInput;
_Static_assert(sizeof(SalGpuFrameInput) == 48, "SalGpuFrameInput must be 48 bytes");

typedef struct SalVulkanAndroidContext {
  ANativeWindow *native_window; AAssetManager *asset_manager; VkInstance vk_instance; VkSurfaceKHR vk_surface;
  int32_t surface_width; int32_t surface_height; uint32_t api_version; const char *bundle_id; const char *shader_directory;
} SalVulkanAndroidContext;
typedef struct SalAppState *SalAppHandle;

/* Compiled SAL program entry point emitted by `sal3 emit llvm`. */
extern int64_t sal_fn_main(void);

#if defined(__GNUC__) || defined(__clang__)
#define SAL_MOBILE_WEAK __attribute__((weak))
#else
#define SAL_MOBILE_WEAK
#endif

/* Optional SAL mobile surface callbacks (override by exporting from SAL). */
SAL_MOBILE_WEAK int64_t sal_mobile_on_init(
    uint64_t vk_instance, uint64_t vk_surface,
    int32_t width, int32_t height, float scale_factor) {
  (void)vk_instance; (void)vk_surface; (void)width; (void)height; (void)scale_factor;
  return sal_fn_main();
}

SAL_MOBILE_WEAK int32_t sal_mobile_on_frame(
    uint64_t vk_instance, uint64_t vk_surface, const SalGpuFrameInput *input) {
  (void)vk_instance; (void)vk_surface; (void)input;
  return 0;
}

struct SalAppState {
  ANativeWindow *native_window;
  VkInstance vk_instance;
  VkSurfaceKHR vk_surface;
  int32_t width;
  int32_t height;
  int32_t paused;
  int32_t entry_status;
  int32_t frame_count;
};

static VkInstance g_sal_vk_instance = (VkInstance)0;
static VkSurfaceKHR g_sal_vk_surface = (VkSurfaceKHR)0;

void sal_vk_register_external_surface(VkInstance instance, VkSurfaceKHR surface) {
  g_sal_vk_instance = instance;
  g_sal_vk_surface = surface;
}

SalAppHandle sal_app_init_android(const SalVulkanAndroidContext *context) {
  struct SalAppState *state = (struct SalAppState *)calloc(1U, sizeof(struct SalAppState));
  if (!state) return NULL;
  if (context) {
    state->native_window = context->native_window;
    state->vk_instance = context->vk_instance ? context->vk_instance : g_sal_vk_instance;
    state->vk_surface = context->vk_surface ? context->vk_surface : g_sal_vk_surface;
    state->width = context->surface_width > 0 ? context->surface_width : 1;
    state->height = context->surface_height > 0 ? context->surface_height : 1;
  } else {
    state->vk_instance = g_sal_vk_instance;
    state->vk_surface = g_sal_vk_surface;
    state->width = 1;
    state->height = 1;
  }
  state->entry_status = (int32_t)sal_mobile_on_init(
      (uint64_t)(uintptr_t)state->vk_instance, (uint64_t)state->vk_surface,
      state->width, state->height, 1.0f);
  return state;
}

int32_t sal_app_frame_android(SalAppHandle app, const SalGpuFrameInput *input) {
  if (!app) return -1;
  if (input) {
    if (input->width > 0) app->width = input->width;
    if (input->height > 0) app->height = input->height;
  }
  app->frame_count += 1;
  int32_t frame_status = sal_mobile_on_frame(
      (uint64_t)(uintptr_t)app->vk_instance, (uint64_t)app->vk_surface, input);
  return frame_status != 0 ? frame_status : app->entry_status;
}

void sal_app_resize_android(SalAppHandle app, int32_t width, int32_t height) {
  if (!app) return;
  if (width > 0) app->width = width;
  if (height > 0) app->height = height;
}
void sal_app_pause_android(SalAppHandle app) { if (app) app->paused = 1; }
void sal_app_resume_android(SalAppHandle app) { if (app) app->paused = 0; }
void sal_app_shutdown_android(SalAppHandle app) { free(app); }
