# Versioning and Compatibility

> [中文版](../版本与兼容性.md)

This package version is `0.8.0-sdk-0.1.0`, using the naming format `<compatible firmware version>-sdk-<SDK version>`.

The same firmware version number may correspond to multiple builds. First check the device model, firmware version, and delivery batch. The following example uses `vna_api_version()` to query the VNA standard API version; it cannot determine whether LVGL, the operating system, or other extension interfaces are compatible. Enter MSH before running to view debug output. If the versions do not match, rebuild using the matching SDK.

```c
#include "vna_sdk.h"
int main(int argc, char **argv)
{
    uint32_t version = 0;
    (void)argc;
    (void)argv;
    if (vna_api_version(&version) != VNA_OK)
        return -1;
    rt_kprintf("VNA API = 0x%08x\n", (unsigned)version);
    return version == VNA_API_VERSION ? 0 : -1;
}
```



## Release History

| SDK Version     | VNA API      | Firmware Version | Build Date       |
|:---------------:|:------------:|:-------------:|:----------:|
| 0.8.0-sdk-0.1.0 | `0x00010001` | V0.8.0        | 2026-12-29 |



## Initial Release 0.8.0-sdk-0.1.0

There are no earlier SDK versions, so there are no change records. For changes in later versions, see the [Changelog](changelog.md).

- The [export list](../exported_symbols.txt) lists 1089 dynamic symbols provided by both models. Function signatures and types are defined by the supplied headers; see [Limitations](limitations-and-known-issues.md) for calling conditions. Macros and inline functions do not necessarily have separate symbols. The domain-specific reference focuses on device interfaces and does not individually list RT-Thread, LVGL, and standard library functions. For threading, file, and UI examples, see [os_demo.c](../../examples/os_demo.c) and [lvgl_demo.c](../../examples/lvgl_demo.c).

