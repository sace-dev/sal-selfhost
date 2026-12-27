#include "sal_android_bridge.h"
#include <android/input.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <string.h>
#include <time.h>
#define SAL_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "SalMobile", __VA_ARGS__)
#ifndef SAL_ANDROID_BUNDLE_ID
#define SAL_ANDROID_BUNDLE_ID "org.sallang.app"
#endif
typedef struct SalAndroidHost {
  struct android_app *android_app;
  VkInstance vk_instance;
  VkSurfaceKHR vk_surface;
  SalAppHandle sal_app;
  int32_t width, height, active;
  double start_seconds, previous_seconds;
  SalGpuFrameInput frame_input;
} SalAndroidHost;
static double sal_monotonic_seconds(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
static float sal_clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static void sal_term_vulkan_window(SalAndroidHost *host) {
  host->active = 0;
  if (host->sal_app) { sal_app_shutdown_android(host->sal_app); host->sal_app = NULL; }
  if (host->vk_surface && host->vk_instance) {
    vkDestroySurfaceKHR(host->vk_instance, host->vk_surface, NULL); host->vk_surface = VK_NULL_HANDLE;
  }
  if (host->vk_instance) { vkDestroyInstance(host->vk_instance, NULL); host->vk_instance = VK_NULL_HANDLE; }
}
static int sal_init_vulkan_window(SalAndroidHost *host) {
  if (!host->android_app->window) return -1;
  VkApplicationInfo ai = {0};
  ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO; ai.pApplicationName = SAL_ANDROID_BUNDLE_ID;
  ai.pEngineName = "SAL-G3-Vulkan13"; ai.apiVersion = VK_API_VERSION_1_3;
  const char *exts[2] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME };
  VkInstanceCreateInfo ci = {0};
  ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO; ci.pApplicationInfo = &ai;
  ci.enabledExtensionCount = 2; ci.ppEnabledExtensionNames = exts;
  if (vkCreateInstance(&ci, NULL, &host->vk_instance) != VK_SUCCESS) { SAL_LOGE("vkCreateInstance failed"); return -1; }
  VkAndroidSurfaceCreateInfoKHR si = {0};
  si.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR; si.window = host->android_app->window;
  if (vkCreateAndroidSurfaceKHR(host->vk_instance, &si, NULL, &host->vk_surface) != VK_SUCCESS) {
    SAL_LOGE("vkCreateAndroidSurfaceKHR failed"); sal_term_vulkan_window(host); return -1;
  }
  host->width = ANativeWindow_getWidth(host->android_app->window);
  host->height = ANativeWindow_getHeight(host->android_app->window);
  if (host->width < 1) host->width = 1;
  if (host->height < 1) host->height = 1;
  sal_vk_register_external_surface(host->vk_instance, host->vk_surface);
  SalVulkanAndroidContext ctx = {
    host->android_app->window, host->android_app->activity->assetManager, host->vk_instance, host->vk_surface,
    host->width, host->height, VK_API_VERSION_1_3, SAL_ANDROID_BUNDLE_ID, "shaders"
  };
  host->sal_app = sal_app_init_android(&ctx);
  host->start_seconds = host->previous_seconds = sal_monotonic_seconds();
  host->active = 1;
  return 0;
}
static void sal_handle_app_cmd(struct android_app *app, int32_t cmd) {
  SalAndroidHost *host = (SalAndroidHost *)app->userData;
  if (!host) return;
  if (cmd == APP_CMD_INIT_WINDOW) sal_init_vulkan_window(host);
  else if (cmd == APP_CMD_TERM_WINDOW || cmd == APP_CMD_DESTROY) sal_term_vulkan_window(host);
  else if (cmd == APP_CMD_WINDOW_RESIZED && host->sal_app && app->window) {
    host->width = ANativeWindow_getWidth(app->window); host->height = ANativeWindow_getHeight(app->window);
    sal_app_resize_android(host->sal_app, host->width, host->height);
  } else if (cmd == APP_CMD_PAUSE || cmd == APP_CMD_LOST_FOCUS) {
    host->active = 0; if (host->sal_app) sal_app_pause_android(host->sal_app);
  } else if ((cmd == APP_CMD_RESUME || cmd == APP_CMD_GAINED_FOCUS) && host->sal_app) {
    host->active = 1; sal_app_resume_android(host->sal_app);
  }
}
static int32_t sal_handle_input(struct android_app *app, AInputEvent *ev) {
  SalAndroidHost *host = (SalAndroidHost *)app->userData;
  if (!host || !ev) return 0;
  int32_t kind = AInputEvent_getType(ev);
  if (kind == AINPUT_EVENT_TYPE_MOTION) {
    int32_t act = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK;
    host->frame_input.pointer_horizontal = sal_clamp01(AMotionEvent_getX(ev, 0) / (float)(host->width > 0 ? host->width : 1));
    host->frame_input.pointer_vertical = sal_clamp01(AMotionEvent_getY(ev, 0) / (float)(host->height > 0 ? host->height : 1));
    if (act == AMOTION_EVENT_ACTION_DOWN || act == AMOTION_EVENT_ACTION_MOVE) host->frame_input.pointer_down = 1U;
    else if (act == AMOTION_EVENT_ACTION_UP || act == AMOTION_EVENT_ACTION_CANCEL) host->frame_input.pointer_down = 0U;
    return 1;
  }
  if (kind == AINPUT_EVENT_TYPE_KEY) {
    host->frame_input.key_code = (AKeyEvent_getAction(ev) == AKEY_EVENT_ACTION_DOWN) ? AKeyEvent_getKeyCode(ev) : 0;
    return 1;
  }
  return 0;
}
void android_main(struct android_app *state) {
  SalAndroidHost host = {0}; host.android_app = state; host.width = 1; host.height = 1;
  host.frame_input.pointer_horizontal = 0.5f; host.frame_input.pointer_vertical = 0.5f;
  state->userData = &host; state->onAppCmd = sal_handle_app_cmd; state->onInputEvent = sal_handle_input;
  while (!state->destroyRequested) {
    int events = 0; struct android_poll_source *src = NULL; int timeout_ms = host.active ? 0 : -1;
    while (ALooper_pollOnce(timeout_ms, NULL, &events, (void **)&src) >= 0) {
      if (src) src->process(state, src);
      if (state->destroyRequested) break;
      timeout_ms = 0;
    }
    if (!state->destroyRequested && host.active && host.sal_app) {
      double now = sal_monotonic_seconds(); float dt = (float)(now - host.previous_seconds);
      if (dt < 1.0f / 240.0f) dt = 1.0f / 240.0f;
      host.previous_seconds = now; host.frame_input.time_seconds = (float)(now - host.start_seconds);
      host.frame_input.delta_seconds = dt; host.frame_input.width = host.width; host.frame_input.height = host.height;
      (void)sal_app_frame_android(host.sal_app, &host.frame_input); host.frame_input.frame_index += 1;
    }
  }
  sal_term_vulkan_window(&host);
}
