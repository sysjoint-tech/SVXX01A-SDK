#ifndef VNA_GCC_COMPAT_H
#define VNA_GCC_COMPAT_H

#if defined(__GNUC__) && !defined(__CC_ARM)
#ifndef _ARMABI
#define _ARMABI
#endif
#ifndef __int64
#define __int64 long long
#endif
#ifndef __int32
#define __int32 int
#endif
#ifndef __int16
#define __int16 short
#endif
#ifndef __int8
#define __int8 char
#endif
#ifndef __align
#define __align(n)              __attribute__((aligned(n)))
#endif
#ifndef __packed
#define __packed                __attribute__((packed))
#endif
#ifndef __weak
#define __weak                  __attribute__((weak))
#endif
#ifndef __forceinline
#define __forceinline           inline __attribute__((always_inline))
#endif
#ifndef __inline
#define __inline                inline
#endif
#ifndef __nop
#define __nop()                 __asm__ __volatile__("nop")
#endif
#ifndef __value_in_regs
#define __value_in_regs
#endif
#ifndef __fabs
#define __fabs(x)               __builtin_fabs(x)
#endif
#endif

#endif /* VNA_GCC_COMPAT_H */
