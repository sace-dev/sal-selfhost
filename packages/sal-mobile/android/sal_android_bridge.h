#ifndef SAL_MOBILE_ANDROID_BRIDGE_H
#define SAL_MOBILE_ANDROID_BRIDGE_H

#define VK_USE_PLATFORM_ANDROID_KHR 1

#include <android/asset_manager.h>
#include <android/native_window.h>
#include <stdint.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Exact 48-byte C ABI layout matching stdlib::gpu::GpuFrameInput and sal-web. */
typedef struct SalGpuFrameInput {
  float time_seconds;
  float delta_seconds;
  int32_t width;
  int32_t height;
  float pointer_horizontal;
  float pointer_vertical;
  uint32_t pointer_down;
  int32_t key_code;
  float gamepad_horizontal;
  float gamepad_vertical;
  int32_t frame_index;
  uint32_t reserved_flags;
} SalGpuFrameInput;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(SalGpuFrameInput) == 48, "SalGpuFrameInput must be 48 bytes");
#endif

typedef struct SalVulkanAndroidContext {
  ANativeWindow *native_window;
  AAssetManager *asset_manager;
  VkInstance vk_instance;
  VkSurfaceKHR vk_surface;
  int32_t surface_width;
  int32_t surface_height;
  uint32_t api_version;
  const char *bundle_id;
  const char *shader_directory;
} SalVulkanAndroidContext;

typedef struct SalAppState *SalAppHandle;

void sal_vk_register_external_surface(VkInstance instance, VkSurfaceKHR surface);
SalAppHandle sal_app_init_android(const SalVulkanAndroidContext *context);
int32_t sal_app_frame_android(SalAppHandle app, const SalGpuFrameInput *input);
void sal_app_resize_android(SalAppHandle app, int32_t width, int32_t height);
void sal_app_pause_android(SalAppHandle app);
void sal_app_resume_android(SalAppHandle app);
void sal_app_shutdown_android(SalAppHandle app);

#ifdef __cplusplus
}
#endif

#endif /* SAL_MOBILE_ANDROID_BRIDGE_H */
