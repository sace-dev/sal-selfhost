#ifndef SAL_METAL_BRIDGE_COMMON_H
#define SAL_METAL_BRIDGE_COMMON_H

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "metal_bridge_handles.inc"

static inline NSString *sal_mtl_string(const char *pointer, int64_t length) {
  if (pointer == NULL || length <= 0) {
    return @"";
  }
  return [[NSString alloc] initWithBytes:pointer length:(NSUInteger)length encoding:NSUTF8StringEncoding];
}

int64_t sal_mtl_create_system_default_device(void) {
  @autoreleasepool {
    return sal_mtl_retain_kind(MTLCreateSystemDefaultDevice(), SAL_MTL_KIND_DEVICE);
  }
}

int64_t sal_mtl_create_default_device(void) {
  return sal_mtl_create_system_default_device();
}

void sal_mtl_release_device(int64_t device) {
  @autoreleasepool { (void)sal_mtl_release_kind(device, SAL_MTL_KIND_DEVICE); }
}

bool sal_mtl_device_has_unified_memory(int64_t device) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    return dev != nil && [dev hasUnifiedMemory];
  }
}

int64_t sal_mtl_device_name_length(int64_t device) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    const char *utf8 = dev != nil ? [[dev name] UTF8String] : NULL;
    return utf8 != NULL ? (int64_t)strlen(utf8) : 0;
  }
}

int64_t sal_mtl_device_name_byte(int64_t device, int64_t index) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    const char *utf8 = dev != nil ? [[dev name] UTF8String] : NULL;
    if (utf8 == NULL || index < 0 || index >= (int64_t)strlen(utf8)) {
      return 0;
    }
    return (int64_t)(uint8_t)utf8[index];
  }
}

int64_t sal_mtl_device_new_command_queue(int64_t device) {
  @autoreleasepool {
    id<MTLDevice> dev = (id<MTLDevice>)sal_mtl_borrow_kind(device, SAL_MTL_KIND_DEVICE);
    return dev != nil ? sal_mtl_retain_kind([dev newCommandQueue], SAL_MTL_KIND_COMMAND_QUEUE) : 0;
  }
}

int64_t sal_mtl_create_command_queue(int64_t device) {
  return sal_mtl_device_new_command_queue(device);
}

void sal_mtl_release_command_queue(int64_t commandQueue) {
  @autoreleasepool { (void)sal_mtl_release_kind(commandQueue, SAL_MTL_KIND_COMMAND_QUEUE); }
}

#endif
