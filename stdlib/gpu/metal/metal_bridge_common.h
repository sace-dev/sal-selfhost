#ifndef SAL_METAL_BRIDGE_COMMON_H
#define SAL_METAL_BRIDGE_COMMON_H

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static inline int64_t sal_mtl_retain(id object) {
  return object != nil ? (int64_t)(intptr_t)CFBridgingRetain(object) : 0;
}

static inline void sal_mtl_release(int64_t handle) {
  if (handle != 0) {
    (void)CFBridgingRelease((CFTypeRef)(intptr_t)handle);
  }
}

static inline id sal_mtl_borrow(int64_t handle) {
  return handle != 0 ? (__bridge id)(void *)(intptr_t)handle : nil;
}

static inline NSString *sal_mtl_string(const char *pointer, int64_t length) {
  if (pointer == NULL || length <= 0) {
    return @"";
  }
  return [[NSString alloc] initWithBytes:pointer length:(NSUInteger)length encoding:NSUTF8StringEncoding];
}

int64_t sal_mtl_create_system_default_device(void) {
  @autoreleasepool {
    return sal_mtl_retain(MTLCreateSystemDefaultDevice());
  }
}

int64_t sal_mtl_create_default_device(void) {
  return sal_mtl_create_system_default_device();
}

void sal_mtl_release_device(int64_t device) {
  @autoreleasepool { sal_mtl_release(device); }
}

bool sal_mtl_device_has_unified_memory(int64_t device) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow(device);
    return dev != nil && [dev hasUnifiedMemory];
  }
}

int64_t sal_mtl_device_name_length(int64_t device) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow(device);
    const char *utf8 = dev != nil ? [[dev name] UTF8String] : NULL;
    return utf8 != NULL ? (int64_t)strlen(utf8) : 0;
  }
}

int64_t sal_mtl_device_name_byte(int64_t device, int64_t index) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow(device);
    const char *utf8 = dev != nil ? [[dev name] UTF8String] : NULL;
    if (utf8 == NULL || index < 0 || index >= (int64_t)strlen(utf8)) {
      return 0;
    }
    return (int64_t)(uint8_t)utf8[index];
  }
}

int64_t sal_mtl_device_new_command_queue(int64_t device) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow(device);
    return dev != nil ? sal_mtl_retain([dev newCommandQueue]) : 0;
  }
}

int64_t sal_mtl_create_command_queue(int64_t device) {
  return sal_mtl_device_new_command_queue(device);
}

void sal_mtl_release_command_queue(int64_t commandQueue) {
  @autoreleasepool { sal_mtl_release(commandQueue); }
}

#endif
