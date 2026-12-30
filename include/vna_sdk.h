#ifndef VNA_SDK_H
#define VNA_SDK_H

#define VNA_SDK_VERSION "0.8.0-sdk-0.1.0"
#define VNA_SDK_ABI_VERSION 1u

/*
 * VNA firmware user SDK aggregate header (SV4401A / SV6301A).
 * Includes the three SDK domains reorganized as:
 *   1. Operating system (os/os_api.h + RT-Thread + ELF loader)
 *   2. LVGL      (lvgl.h)
 *   3. VNA       (vna/vna_api.h + touchstone_parser.h)
 *
 * Internal firmware types (trace_t / properties_t) are not exposed.
 * Compile applications with -include gcc_compat.h (see tools/sdk.py).
 */

#include "os/os_api.h"
#include "lvgl.h"
#include "touchstone_parser.h"
#include "vna/vna_api.h"
#include "vna/vna_std.h"

#endif /* VNA_SDK_H */
