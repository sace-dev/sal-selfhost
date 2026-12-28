cmake_minimum_required(VERSION 3.22.1)
project(sal_android_host LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Android NativeActivity glue library from the NDK.
add_library(native_app_glue STATIC
  "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c"
)
target_include_directories(native_app_glue PUBLIC
  "${ANDROID_NDK}/sources/android/native_app_glue"
)

# Prebuilt SAL native static library cross-compiled per Android ABI (arm64-v8a / x86_64).
set(SAL_APP_LIB_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../jniLibs/${ANDROID_ABI}/libsal_app.a")
add_library(sal_app STATIC IMPORTED)
set_target_properties(sal_app PROPERTIES IMPORTED_LOCATION "${SAL_APP_LIB_PATH}")

# Shared host library loaded by Android NativeActivity (android.app.lib_name = sal_android_host).
add_library(sal_android_host SHARED
  sal_android_main.c
  sal_android_bridge.c
)

target_compile_definitions(sal_android_host PRIVATE
  VK_USE_PLATFORM_ANDROID_KHR=1
)

# Preserve ANativeActivity_onCreate entrypoint from native_app_glue.
set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -u ANativeActivity_onCreate")

find_library(VULKAN_LIB vulkan)
find_library(ANDROID_LIB android)
find_library(LOG_LIB log)

target_link_libraries(sal_android_host
  PRIVATE
    sal_app
    native_app_glue
    "${VULKAN_LIB}"
    "${ANDROID_LIB}"
    "${LOG_LIB}"
)
