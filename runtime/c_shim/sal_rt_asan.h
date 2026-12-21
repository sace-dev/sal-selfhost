#ifndef SAL_RT_ASAN_H
#define SAL_RT_ASAN_H

#ifdef __SANITIZE_ADDRESS__
#define SAL_ADDRESS_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SAL_ADDRESS_SANITIZER 1
#endif
#endif
#ifdef SAL_ADDRESS_SANITIZER
#include <sanitizer/asan_interface.h>
#endif

#endif
