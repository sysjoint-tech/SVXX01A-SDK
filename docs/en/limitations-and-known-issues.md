# Usage Limitations and Known Issues

> [中文版](../限制与已知问题.md)

This document lists limitations and known issues to be aware of when writing applications with this SDK. For detailed interface parameters and return values, see the [API Reference](api/common-and-conventions.md).

## 1. Resource Quick Reference

| Item | Limit or default value | Scope |
|---|---|---|
| ELF file size | 2 MiB (2,097,152 bytes) | Per file, including debug information |
| ELF path | Up to 127 bytes, excluding the string terminator | Absolute path after the loader removes the optional `0:` prefix, counted in bytes |
| Module slots | 50 | Shared system-wide; loaded modules that have not been unloaded also occupy slots |
| Startup arguments | Up to 8 | Arguments after the `elf_run` path, starting at `argv[0]` |
| Main thread stack | 64 KiB by default; application declaration range 2 to 1024 KiB | The manager can override a valid declaration, with a setting range of 64 to 1024 KiB |
| Dynamic memory | Depends on heap space available at runtime | Check allocation results from `rt_malloc()` and similar functions, and release acquired resources on failure |
| Measurement subscriptions | 8 total | Shared by all applications; whole-frame and point-by-point subscriptions share the slots |
| Key handlers | 8 | Shared system-wide, independent of measurement subscriptions |
| MSH log buffer | 16 KiB | Shared by all applications; replay additionally requires 16 KiB plus 1 byte of temporary memory |

## 2. Application File and Loading Limitations

- A single ELF file must not exceed 2 MiB.
- The device can load at most 50 ELF modules simultaneously, and the same path cannot be loaded repeatedly. The number of applications that can run simultaneously is also limited by resources such as available memory.
- `elf_run` accepts at most 8 arguments (`argc/argv`).
- The ELF must be 32-bit, little-endian, ARM format; use the SDK build script to generate it, and do not manually modify ELF files.
- The App Manager, `RUN ELF`, and `elf_run` in MSH require the application to provide `main()`; applications with only `module_init()` are supported only for automatic loading at startup and are intended only for one-time initialization.
- Automatic loading at startup runs only once during the startup phase: `/user/app.elf` and `/app.elf` are checked in that order, and the device must be restarted after replacing a file; the same path is not loaded repeatedly.
- The device does not execute ELF constructors/destructors and does not rely on `atexit`. Do not use `__attribute__((constructor))`, `__attribute__((destructor))`, or automatic construction of C++ global objects.
- Compatibility between ELFs built with older SDK versions and new firmware is not guaranteed (old interfaces may have changed or been removed); rebuild with the current SDK.
- The App Manager's application library path is `0:/python/apps/<application name>/`. `app.elf` is the recommended ELF name, and `app_icon.bmp` is the optional icon; applications started by the App Manager must provide `main()`.

## 3. Language and Standard Library Limitations

- Check declarations against the supplied headers and external symbols against the [export list](../exported_symbols.txt), and observe interface usage limitations. Macros and inline functions may be implemented by headers. The domain-specific reference does not individually list every RT-Thread, LVGL, and libc interface.
- `malloc` / `free` / `calloc` / `realloc` are unavailable. Use `rt_malloc` / `rt_calloc` / `rt_realloc` / `rt_free`.
- Memory allocated with `rt_malloc_align()` must be freed with `rt_free_align()` and must not be passed to `rt_free()`.
- Some libc/POSIX functions are unavailable, such as `atoi`, `qsort`, `access`, `sleep`, and `strdup`. A declaration in a toolchain header does not mean the device provides an implementation; check the export list.
- Headers may contain declarations not exported by the firmware. For example, this package does not provide `rt_mb_*`, `rt_mp_*`, or `lv_log_*`; `rt_mq_*` can be used for message passing. If the device reports `undefined symbol` while loading, check the [export list](../exported_symbols.txt) and the [troubleshooting table](build-and-linking.md#8-troubleshooting-by-stage).
- The current SDK does not support direct use of `stdin`, `stdout`, or `stderr`. On the current firmware, `printf()` compiles but its output is not displayed in MSH. Use `rt_kprintf()` only to assist debugging; it is not recommended in production programs. See the [Debugging Guide](debugging.md) for details.
- Access `errno` through `_rt_errno()`.
- C++ exceptions, RTTI, thread-local storage (`__thread`), and global objects that depend on automatic construction/destruction are not supported.
- The firmware's LVGL / RT-Thread configuration and interface conventions cannot be changed through a custom `lv_conf.h` or `rtconfig.h`.
- The following limitations apply to newlib-nano formatting functions and cannot be used to infer the formats supported by `rt_kprintf()`. newlib-nano does not support the `%lld` length modifier. To format a 64-bit integer, split it into 32-bit integers for separate output, or convert it to a decimal string. Support for floating-point formats such as `%f` is limited; if the output is abnormal, converting the floating-point number to an integer before printing is recommended.

## 4. UI, Concurrency, and Lifecycle Limitations

- Multiple managed applications share the instrument. The original backlight and attenuation values are recorded separately when an application first changes them, and values still controlled by applications are restored only when the last session exits. Read-only sessions do not write these two settings back. Applications must save and restore the sweep span, mode, point count, and similar settings themselves. Run only one application that modifies measurement configuration at a time to avoid overwriting one another's settings.
- LVGL is not thread-safe. A user thread must hold `mutex_lvgl` before calling any LVGL interface; do not call potentially blocking interfaces such as `vna_meas_wait_data()`, `vna_sweep_wait_applied()`, or `vna_data_export_csv()` while holding `mutex_lvgl`.
- The firmware has already initialized and scheduled LVGL. Users must not call initialization or refresh functions such as `lv_init`, each module's `*_core_init`, `lv_refr_init`, `lv_indev_init`, `lv_mem_init`, or `lv_task_handler`.
- Do not delete, clear, or reuse the device's original UI objects; operations such as changing the sweep point count or frequency may still access these objects.
- When an application exits, the device is responsible only for switching back to the host screen; it does not delete local windows, new screens, or other controls created by the application. The application must delete them itself in `app_exit()` or before `main()` returns, and must avoid duplicate deletion.
- A non-modal UI must not use a full-screen, clickable transparent overlay, because it would intercept touch events for controls underneath.
- Worker threads, `lv_task`, animations, timers, key handlers, callbacks, and dynamic memory are not automatically reclaimed when an application ends; the application must clean them up itself.
- Whole-frame and point-by-point subscriptions use separate handles, with at most 8 subscriptions across all applications; when an application is unloaded, its subscriptions are automatically cleaned up and executing callbacks are awaited.
- Locking, printing, blocking, and operating LVGL are prohibited in whole-frame, point-by-point, and key callbacks. Point-by-point callbacks must not call any VNA interface. To unsubscribe, set a flag and let the application thread perform the unsubscription.
- Array pointers in the whole-frame data callback parameter `vna_data_span_t` are valid only during the callback; copy them immediately if they need to be retained. Calling `vna_meas_wait_data()`, `vna_sweep_wait_applied()`, or `vna_data_export_csv()` inside the callback returns `VNA_ERR_STATE`.
- New applications should call `app_elf_stop_requested()` in the main loop and return from `main` when it returns nonzero. Use bounded waits and terminate worker threads promptly. Repeated requests during cleanup do not call `app_exit` again. If an application that references this interface never checks the stop flag, its task remains running.

## 5. Measurement and Parameter Limitations

- Currently displayed data and measured frames may use different frequency points. Use `app_display_get_points()` to query the displayed data length, and use `info.expanded_points` from the same snapshot for measured data.
- During calibration, confirm that each calibration standard is connected before proceeding, and use `app_cal_start()` to check whether the request is accepted. Save only after calculation is complete and error terms have been applied; see [Calibration Workflow](api/calibration.md#4-comprehensive-example) for details.
- `vna_sweep_set_freq()` returns `VNA_ERR_RANGE` when the center frequency is outside the range. Other modes follow their own clamping rules; see [Sweep](api/sweep.md#vna_sweep_set_freq) for details.
- A successful single trigger clears notifications from the current thread's existing whole-frame subscription. Pause sweeping first and wait for it to take effect, record the frame number and configuration number, and check the new frame after triggering. With multiple concurrent controllers, a notification alone cannot establish ownership.
- `vna_meas_wait_data()` accepts only a whole-frame subscription handle; passing a point-by-point handle returns `VNA_ERR_PARAM`. It returns success immediately if a notification is pending; otherwise, it waits for a complete frame to be published. A timeout returns `VNA_ERR_TIMEOUT`; `timeout_ms` of `0xFFFFFFFF` means waiting indefinitely, which may never complete while sweeping is paused; calling it inside a callback, in interrupt context, or while uninitialized returns `VNA_ERR_STATE`.
- `vna_data_copy_freq()` / `vna_data_copy_measured()` copy expanded data (`expanded_points` items). If capacity is insufficient, they return `VNA_ERR_RANGE` and return the required count in `*count`.
- The `channel` of `vna_data_copy_measured()` and `vna_data_get_complex()` supports only `0` (S11) and `1` (S21); other values return `VNA_ERR_PARAM`. The index of `vna_data_get_complex()` is bounded by `expanded_points`, and an out-of-range index returns `VNA_ERR_RANGE`.
- Use `vna_data_copy_snapshot()` for consistent cross-column reads of a measured frame. Separate reads may span frames. Importing Touchstone switches the displayed data, while HAL and CSV still use the most recent measured frame.
- `vna_data_export_csv()` is a synchronous, blocking file interface with fixed columns `freq_hz,s11_re,s11_im,s21_re,s21_im`, outputting one row per expanded data item, with numeric format `%.9g` and line ending `\r\n`; a path beginning with `/` maps to the TF card root directory (for example, `/trace.csv` corresponds to `0:/trace.csv`). Calling it while holding `mutex_lvgl` is prohibited, as is calling it in a data callback, point-by-point callback, or interrupt; it returns `VNA_ERR_STATE` when no data has been published, `VNA_ERR_IO` on open/write failure, and `VNA_ERR_PARAM` for an empty or excessively long path.
- The power/attenuation setting range depends on actual device capabilities and can be read through `atten_min` / `atten_max` from `vna_get_caps()`; out-of-range values are automatically clamped to the boundaries.
- The backlight setting range is 2 ~ 100; out-of-range values are automatically clamped to the boundaries.

## 6. Stack and Priority Limitations

- The application main thread has a default stack of 65536 bytes and a default priority of 29.
- Custom stack `dlmodule_thread_stacksize` supports 2048 ~ 1048576 bytes. An explicit 8 KiB takes effect, while an out-of-range declaration causes loading to fail. The manager's stack setting overrides a valid declaration. At least 64 KiB is recommended; leave more stack space when using FreeType fonts or deep function calls.
- Priorities of 29 ~ 30 are recommended. Lower numeric values mean higher priority; values below 29 may preempt UI refresh and data acquisition tasks. 31 is the system idle level and cannot be used as a valid custom value.
- The App Manager's `ELF Tasks → Set` stack configuration accepts integer values from 64 to 1024 KiB and affects only applications subsequently started by the App Manager; an excessively large stack consumes available memory more quickly.
- Main thread exit does not mean worker threads and resources have been reclaimed; before running the application again, ensure that the previous run has exited and completed cleanup.

## 7. Crash Recovery and Debugging Limitations

- If an exception occurs while the main thread holds a lock, the module still has kernel objects, or the application references LVGL, the device may reset. See the [Debugging Guide](debugging.md) for details.
- Function name resolution in crash reports applies only to the application's own functions; addresses in device firmware are displayed as `(firmware)`.
- The crash recovery path does not call `app_exit()` and cannot be relied upon for resource cleanup after a crash.
- After an automatically loaded application crashes, if the marker is saved successfully, automatic loading is skipped once at the next startup (using the `/elf_autoload.hold` marker) to avoid repeated restarts; the crash report is written on a best-effort basis to `/elf_crash.txt` in the TF card root directory.
- `exit` in MSH is rejected while a managed session exists; stop the application first or wait for it to exit.
- `elf_log` uses a 16 KiB RAM ring buffer shared by all applications, replays the most recent 40 lines by default, and supports at most 200 lines. Old content is overwritten when full, and restarting or running `elf_log clear` clears the buffer. Replay additionally requires 16 KiB plus 1 byte of temporary memory.
- To record normal application output, enter MSH before starting the application. Replay does not include the MSH prompt, command echo, or help lists, and may include output from other background threads. For startup and interrupt logs, see UART0. See the [Debugging Guide](debugging.md) for details.
- The App Manager's `ELF Tasks` page can stop the selected task or all running tasks.
