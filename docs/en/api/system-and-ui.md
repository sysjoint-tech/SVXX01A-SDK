# System and UI

> [中文版](../../api/系统与界面.md)

> **Example Usage**　Except for complete applications containing `main()`, all code below consists of API fragments. Place the required functions in your own application, call them from an appropriate thread, and add initialization, error handling, and exit cleanup. For independently buildable applications, see the [examples directory](../../../examples/README.md).

This document describes APIs related to the device system and UI: device model and serial number, RTC date and time, working directory and TF card capacity, ELF module loading and execution, UI takeover and chart refresh/backlight, FreeType fonts, and key and touch input (including simulated input). The APIs are declared in `os/app_elf.h`, `vna/vna_api.h`, and `os/os_api.h`, and are available by including `vna_sdk.h`.

For general conventions, see [Common APIs and Conventions](common-and-conventions.md). For application entry, exit, and threading conventions, see [Running and Loading](../running-and-loading.md). For known limitations, see [Limitations and Known Issues](../limitations-and-known-issues.md). For LVGL widget usage, see the official LVGL documentation.

The only complete descriptions of the device model API `get_moudle_name` and serial number API `app_get_sn` are in [Common APIs and Conventions](common-and-conventions.md#get_moudle_name); they are not repeated in this document.

## 1. Usage Overview

### System Information, RTC, and Storage

- Use `app_rtc_get()` / `app_rtc_set()` to read/write the RTC calendar through the `rtc_data_t` structure.
- Use `setcwd()` to change the file system's current working directory (globally effective); use `get_tf_info()` to read TF card capacity (in KiB).

### ELF Module Loading and Execution

- `app_elf_load()` loads the ELF file at the specified path as a module and returns a handle; `app_elf_exec()` creates a thread for the module and asynchronously executes its `main(argc, argv)`; after the module finishes, call `app_elf_unload()` to release the handle.
- Use `app_elf_last_error()` to read the reason for a load failure.
- File requirements: ELF32, little-endian, ARM architecture, `ET_DYN` or `ET_REL` type, and no larger than 2 MiB (`APP_ELF_MAX_FILE_SIZE`). The path must be absolute and may include the `0:` prefix (such as `"0:/user/child.elf"` or `"/user/child.elf"`). The same path cannot be loaded repeatedly. At most 50 modules can be loaded simultaneously (`APP_ELF_MAX_MODULES`).
- Managed applications launched through the device UI (application manager, autoload, serial session, etc.) are loaded/executed by the system, which automatically releases UI takeover and module resources on exit. Handles need to be managed manually only when calling `app_elf_load()` / `app_elf_exec()` yourself.
- A module may optionally export the cleanup hook `void app_exit(void)`: the system calls it once after the module's `main()` returns. Delete LVGL objects created by the application, unregister key handlers/callbacks, and free dynamic memory here.

**Error Codes (`APP_ELF_*`)**

| Macro | Value | Meaning |
|---|---:|---|
| `APP_ELF_OK` | 0 | Success |
| `APP_ELF_ERR_PARAM` | -1 | Invalid parameter (handle/argument count/callback pointer, etc.) |
| `APP_ELF_ERR_LOAD` | -2 | Loading-related failure (insufficient memory, thread creation/start failure, unload failure, etc.) |
| `APP_ELF_ERR_SYMBOL` | -3 | The `main` symbol was not found in the module |
| `APP_ELF_ERR_BUSY` | -4 | The module is running, or the loader is busy |
| `APP_ELF_ERR_TOO_LARGE` | -5 | The ELF file exceeds 2 MiB |
| `APP_ELF_ERR_UNSUPPORTED` | -6 | Unsupported ELF format (not ELF32/not little-endian/not ARM/wrong type, etc.) |
| `APP_ELF_ERR_TIMEOUT` | -7 | Timeout (reserved error code; not used by the APIs in this document) |
| `APP_ELF_ERR_FULL` | -8 | Resources are full (for example, the number of key handlers has reached 8) |
| `APP_ELF_ERR_CRASH` | -9 | Module crashed (reserved error code; not used by the APIs in this document) |
| `APP_ELF_ERR_STOPPED` | -10 | Module was stopped (reserved error code; not used by the APIs in this document) |

**Loader Limits and Default Values**

| Macro | Value | Meaning |
|---|---:|---|
| `APP_ELF_MAX_MODULES` | 50 | Maximum number of simultaneously loaded modules |
| `APP_ELF_MAX_KEY_HANDLERS` | 8 | Maximum number of modular key handlers |
| `APP_ELF_MAX_FILE_SIZE` | 2 MiB | Maximum size of a single ELF file |
| `APP_ELF_ARG_MAX` | 8 | Maximum number of arguments accepted by `app_elf_exec()` |
| `APP_ELF_DEFAULT_STACK` | 65536 | Default module-thread stack size (bytes) |
| `APP_ELF_MIN_STACK` / `APP_ELF_MAX_STACK` | 2048 / 1048576 | Allowed stack-size range (bytes) |
| `APP_ELF_STACK_OPT_MIN` / `APP_ELF_STACK_OPT_MAX` | 65536 / 1048576 | Optional stack-size configuration range (64 KiB ~ 1 MiB) |
| `APP_ELF_DEFAULT_PRIORITY` | `RT_THREAD_PRIORITY_MAX - 3` | Default module-thread priority (a smaller value means a higher priority) |
| `APP_ELF_AUTOLOAD_PATH1` / `APP_ELF_AUTOLOAD_PATH2` | `"/user/child.elf"` / `"/app.elf"` | Paths searched in sequence during boot-time autoloading (the first one that exists is loaded) |

**Key and Event Numbers (`APP_KEY_*`)**

| Macro | Value | Meaning |
|---|---:|---|
| `APP_KEY_CTRL` | 0 | CTRL key |
| `APP_KEY_LEFT` | 1 | LEFT key |
| `APP_KEY_RIGHT` | 2 | RIGHT key |
| `APP_KEY_FN` | 3 | FN key (that is, SCREENSHOT) |
| `APP_KEY_COUNT` | 4 | Number of key-number values |
| `APP_KEY_EVENT_CLICK` | 0 | Single click |
| `APP_KEY_EVENT_DOUBLE` | 1 | Double click |
| `APP_KEY_EVENT_LONG` | 2 | Long press |
| `APP_KEY_EVENT_COUNT` | 3 | Number of event-number values |

### UI Takeover and Display

- `app_ui_takeover()` and `app_ui_release()` are paired by count. The system handles pairing for managed sessions. Takeover does not delete other modules' bindings.
- Takeover does not automatically create or switch screens: the application must create its own LVGL objects and load a screen. It must delete the objects it created before exiting (releasing takeover does not delete application-created objects).
- **All LVGL operations must be performed while holding the global mutex `mutex_lvgl`** (`rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER)` / `rt_mutex_release(mutex_lvgl)`). Do not sleep, wait for a sweep, or perform file operations while holding the lock; see [Running and Loading](../running-and-loading.md) for details.
- `app_chart_set_refresh_enable()` / `app_chart_get_refresh_enable()` control the main-UI chart refresh switch (enabled by default; when disabled during takeover, main-UI charts are no longer refreshed). `app_backlight_set()` / `app_backlight_get()` set and read backlight brightness (2 ~ 100).

### FreeType Fonts

- The firmware initializes the font engine at startup (font file `0:/system/Alibaba-PuHuiTi-Medium.ttf`, maximum font faces `max_faces=16`) and creates 7 global font objects; see [Section 2](#global-font-objects) for the list.
- Applications can use these global fonts directly (for example, `style.text.font = &freetype_font_16;`) and **normally do not need to call `lv_freetype_init()` again**.
- If a custom size is truly required, call `lv_freetype_font_init()`. However, each new font consumes one font-face resource (the system's 7 global fonts and all custom fonts share 16 faces), and there is no public release API. Reuse the global fonts whenever possible.

### Keys and Input

- Panel-key `key_id`: `APP_KEY_CTRL` (0) = CTRL, `APP_KEY_LEFT` (1) = LEFT, `APP_KEY_RIGHT` (2) = RIGHT, `APP_KEY_FN` (3) = FN/SCREENSHOT. Event `event_id`: `APP_KEY_EVENT_CLICK` (0) = CLICK (single click), `APP_KEY_EVENT_DOUBLE` (1) = DOUBLE (double click), `APP_KEY_EVENT_LONG` (2) = LONG (long press). See the `APP_KEY_*` constant table above for the macro definitions; use the macros instead of numeric values.
- Two application key-registration methods:
  - Modular handlers via `app_input_add_key_handler()`: multiple handlers can be registered (up to 8, `APP_ELF_MAX_KEY_HANDLERS`) and are called in registration order. A nonzero callback return consumes the event and stops dispatch; returning 0 continues dispatch. Success returns a handler ID for removal with `app_input_remove_key_handler()`; `app_input_clear_key_handlers()` clears all handlers registered by this module.
  - Legacy callback via `app_input_set_key_callback()`: only one exists at a time, and a later registration overwrites the previous one. The callback type has no return value. When non-`NULL`, it is called for events not consumed by any handler and consumes the event.
- Dispatch order: modular handlers (in registration order) → legacy callback → if the event is still unconsumed and the legacy-key switch is enabled (`app_input_get_legacy_key_enable()` returns 1), dispatch to the main UI's original key logic; if the legacy-key switch is disabled, the event is discarded. The legacy-key switch defaults to disabled when the UI is first taken over, and defaults to enabled in the normal state and after a non-takeover release.
- Key callbacks run in the system key-dispatch context and **must return quickly**: only set flags, send messages, or increment counters. Do not call LVGL, print, perform file operations, wait in a blocking manner, or call any API that might acquire a lock.
- Simulated input: `key_set_sim_level()` simulates panel-key levels (passing through the same scan and dispatch path as real keys, making it suitable for ELF application testing); `key_clear_sim_level()` / `key_clear_all_sim_levels()` restore hardware reading. `sim_touch_put()` injects coordinates and press/release state through a separate simulated touch device. `key_robot_post_event()` only posts an event to the PikaPython key-hook queue and does not pass through ELF `app_input_*` handlers or the legacy callback.
- `app_key_get_state()` only reads an internal key-state snapshot and always returns 0. It is suitable for debugging observation; do not use it to identify a specific key.

**API Summary**

| API | Purpose |
|---|---|
| `app_rtc_get` / `app_rtc_set` | Read/set the RTC date and time |
| `app_battery_get` | Read remaining battery percentage and charging state |
| `setcwd` | Change the file system's current working directory |
| `get_tf_info` | Read total and used TF card capacity (KiB) |
| `app_elf_load` | Load an ELF module and return a handle |
| `app_elf_is_running` | Query whether a child program is still running or cleaning up |
| `app_elf_stop_requested` | Check in the main thread whether a stop request has been received |
| `app_elf_exec` | Asynchronously execute the module's `main()` |
| `app_elf_unload` | Unload a module and release its handle |
| `app_elf_last_error` | Read the most recent loader error message |
| `app_ui_takeover` / `app_ui_release` | Take over/release the UI (paired by count) |
| `app_ui_is_taken_over` | Query whether the UI has been taken over |
| `app_chart_set_refresh_enable` / `app_chart_get_refresh_enable` | Set/read the main-UI chart refresh switch |
| `app_backlight_set` / `app_backlight_get` | Set/read backlight brightness |
| `lv_freetype_init` | Initialize the FreeType font engine (already done at startup) |
| `lv_freetype_font_init` | Create a font object with a custom size |
| `app_input_set_key_callback` | Set the legacy key callback |
| `app_input_add_key_handler` / `app_input_remove_key_handler` / `app_input_clear_key_handlers` | Add/remove/clear modular key handlers |
| `app_input_set_legacy_key_enable` / `app_input_get_legacy_key_enable` | Set/read the legacy key-processing switch |
| `key_set_sim_level` / `key_clear_sim_level` / `key_clear_all_sim_levels` | Simulate and clear key levels |
| `key_robot_post_event` | Post a PikaPython key-hook event |
| `sim_touch_put` | Inject simulated touch coordinates and state |
| `app_key_get_state` | Read a key-state snapshot |

## 2. Public Types and Global Objects

### `rtc_data_t`

| Field | Type | Meaning |
|---|---|---|
| `sec` | `uint8_t` | Seconds (0 ~ 59) |
| `minute` | `uint8_t` | Minutes (0 ~ 59) |
| `houres` | `uint8_t` | Hours (0 ~ 23); the field name is spelled `houres` |
| `day` | `uint8_t` | Day (1 ~ 31) |
| `month` | `uint8_t` | Month (1 ~ 12) |
| `week` | `uint8_t` | Day of week (1 ~ 7, where 1 is Monday and 7 is Sunday) |
| `year` | `uint8_t` | Year offset (0 ~ 99, corresponding to 2000 ~ 2099) |
| `resv` | `uint8_t` | Reserved byte; always 0 when read, and set it to 0 when writing |

### Key Callback Types

```c
typedef void (*app_key_cb_t)(uint32_t key_id, uint32_t event_id, void *user);
typedef int (*app_key_handler_t)(uint32_t key_id, uint32_t event_id, void *user);
```

| Type | Meaning |
|---|---|
| `app_key_cb_t` | Legacy key callback; has no return value, and being called consumes the event |
| `app_key_handler_t` | Modular key handler; a nonzero return consumes the event and stops subsequent calls, while 0 continues dispatch |

### Global Font Objects

| Global object | Type | Font size (pixels) |
|---|---|---|
| `freetype_font_10` | `lv_font_t` | 10 |
| `freetype_font_16` | `lv_font_t` | 16 |
| `freetype_font_18` | `lv_font_t` | 18 |
| `freetype_font_20` | `lv_font_t` | 20 |
| `freetype_font_24` | `lv_font_t` | 24 |
| `freetype_font_32` | `lv_font_t` | 32 |
| `freetype_font_64` | `lv_font_t` | 64 |

The global fonts above are created by the system at startup and require no application initialization. They can be used directly in LVGL styles, for example `style.text.font = &freetype_font_16;` (hold `mutex_lvgl` when modifying a style).

### LVGL Mutex `mutex_lvgl`

`extern rt_mutex_t mutex_lvgl;` is the global LVGL mutex shared by the system UI and user applications. Creation, modification, and deletion of any LVGL object/style, screen switching, and operations that drive LVGL timers/refreshing must all be performed while holding this lock:

```c
if (mutex_lvgl != RT_NULL) rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER);
/* Operate on LVGL here. */
if (mutex_lvgl != RT_NULL) rt_mutex_release(mutex_lvgl);
```

Do not call APIs that may block while holding the lock (such as waiting for a sweep, file I/O, or `rt_thread_mdelay`).

## 3. System Information, Time, and Storage

### app_battery_get

Read the most recent battery sampling result, consistent with the charge level shown on the main UI. It can still be read after main-UI refreshing is disabled.

```c
int app_battery_get(int *charging);
```

- The return value is the estimated remaining battery percentage, in the range 1～100. If no valid voltage sample is available yet, `-1` is returned.
- `charging` may be `NULL`. When a valid pointer is supplied, the function writes the charging-detection state: `1` means charging was detected, and `0` means it was not.
- The system samples the battery approximately every 500 ms. Reading once per second from an application thread is recommended.

```c
int charging = 0;
int percent = app_battery_get(&charging);
if (percent >= 0)
    rt_kprintf("Battery %d%% %s\n", percent, charging ? "charging" : "");
```

### app_rtc_get

Read the current RTC date and time.

**Signature**

```c
int app_rtc_get(rtc_data_t *data);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `data` | Output | Receives the current date and time; see the `rtc_data_t` description for field meanings. `resv` is written as 0 |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Read successfully |
| `-1` | Failure: `data` is `NULL`, the RTC device does not exist, or a read control operation failed |

**Usage Restrictions and Notes**

- The returned `week` is 1 ~ 7 (Monday ~ Sunday), and `year` is an offset from 2000 (0 ~ 99).
- Call from an application thread; do not read repeatedly in a high-frequency loop.

**Example**

```c
#include "vna_sdk.h"

void example_app_rtc_get(void)
{
    rtc_data_t t;
    if (app_rtc_get(&t) == 0) {
        rt_kprintf("20%02u-%02u-%02u %02u:%02u:%02u week=%u\n",
                   (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
                   (unsigned)t.houres, (unsigned)t.minute, (unsigned)t.sec,
                   (unsigned)t.week);
    }
}
```

### app_rtc_set

Set the RTC date and time.

**Signature**

```c
int app_rtc_set(rtc_data_t *data);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `data` | Input | Date and time to set; see the `rtc_data_t` description for field meanings. Set `resv` to 0 |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Set successfully |
| `-1` | Failure: `data` is `NULL`, the RTC device does not exist, or a write control operation failed |

**Usage Restrictions and Notes**

- This API does not validate numeric ranges. Before writing, ensure that `month` is 1 ~ 12, `day` is valid for the month, `houres` is 0 ~ 23, `minute` is 0 ~ 59, `sec` is 0 ~ 59, `week` is 1 ~ 7 (7 means Sunday), and `year` is 0 ~ 99 (corresponding to 2000 ~ 2099).
- Out-of-range values may be rejected by the driver or produce an unexpected date. It is recommended to first read with `app_rtc_get()`, modify the result, and then write it back so that all fields remain complete.
- Call from an application thread; do not call from a periodic callback or interrupt.

**Example**

```c
#include "vna_sdk.h"

void example_app_rtc_set(void)
{
    rtc_data_t t;
    t.sec = 0;
    t.minute = 0;
    t.houres = 12;
    t.day = 24;
    t.month = 12;
    t.week = 4; /* 2026-12-24 is a Thursday. */
    t.year = 26;
    t.resv = 0;
    if (app_rtc_set(&t) == 0) {
        rt_kprintf("rtc set to 2026-12-24 12:00:00\n");
    } else {
        rt_kprintf("rtc set failed\n");
    }
}
```

### setcwd

Change the file system's current working directory.

**Signature**

```c
void setcwd(char *buf);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `buf` | Input | Working-directory path to set, for example `"/user"` |

**Return Values and Error Codes**

No return value and no error code.

**Usage Restrictions and Notes**

- This only changes the global working directory in the RT-Thread DFS/POSIX layer, used by file APIs that accept relative paths. It does not check whether the directory exists or create it.
- The DFS working directory is shared system-wide and affects threads that use DFS relative paths. The companion firmware explicitly resolves DFS relative paths for CSV export. Touchstone and calibration APIs that directly use FatFs are not controlled by `setcwd()`. Use absolute paths with file APIs whenever possible, or restore the previous directory promptly after setting it (for example, restore `"/"`).
- `buf` must not be `NULL`. Overlong paths are truncated (the length limit is not exposed by the API); ensure that the path length is reasonable before setting it.

**Example**

```c
#include "vna_sdk.h"

void example_setcwd(void)
{
    char dir[] = "/user";
    char root[] = "/";
    setcwd(dir);
    rt_kprintf("cwd changed\n");
    setcwd(root);
}
```

### get_tf_info

Read the total and used TF card capacity.

**Signature**

```c
void get_tf_info(uint64_t *total, uint64_t *usd);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `total` | Output | Receives total capacity in KiB (1024 bytes) |
| `usd` | Output | Receives used capacity in KiB (the parameter name `usd` is a historical firmware spelling) |

**Return Values and Error Codes**

No return value and no error code.

**Usage Restrictions and Notes**

- Both output pointers must be non-`NULL` (the function does not perform internal `NULL` checks).
- If reading fails (for example, because the TF card is not mounted), the output parameters are not modified and retain their values from before the call. Initialize the variables to 0 before calling; if total capacity remains 0, check the TF card state. Used capacity of 0 alone does not indicate a read failure.
- Capacities are in KiB. Divide by 1024 to convert to MiB, or by 1024 × 1024 to convert to GiB.
- This requires file-system access and should be called from an application thread.

**Example**

```c
#include "vna_sdk.h"

void example_get_tf_info(void)
{
    uint64_t total = 0;
    uint64_t used = 0;
    get_tf_info(&total, &used);
    rt_kprintf("TF total=%u MiB, used=%u MiB\n",
               (unsigned int)(total / 1024u), (unsigned int)(used / 1024u));
}
```

## 4. ELF Module Loading and Execution

The manual loading example uses `/user/child.elf`. Place test files outside autoload paths to avoid unexpected execution after a reboot. For the paths checked at startup, see [Boot-Time Autoloading](../running-and-loading.md#13-boot-time-autoloading).

### app_elf_load

Load the ELF file at the specified path as a module and return a handle (load only; do not execute).

**Signature**

```c
void *app_elf_load(const char *path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `path` | Input | Absolute ELF file path, for example `"0:/user/child.elf"` or `"/user/child.elf"`. The `0:` volume prefix is optional; after removing the volume prefix, the path must begin with `/`. Maximum length is 127 bytes (excluding the terminator; multibyte characters count by their actual number of bytes) |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| Non-`NULL` | Loaded successfully; returns a module handle (an opaque pointer that can be passed to `app_elf_exec()`, `app_elf_is_running()`, and `app_elf_unload()`; do not dereference or free it) |
| `NULL` | Load failed; use `app_elf_last_error()` to read the specific reason |

**Usage Restrictions and Notes**

- The file must be ELF32, little-endian, ARM architecture, and `ET_DYN` or `ET_REL` type, no larger than 2 MiB; it must exist and be readable.
- The same path cannot be loaded repeatedly (loading again returns `NULL`, with an error message saying the module is already loaded); at most 50 modules can be loaded simultaneously.
- A relative path, empty path, oversized file, unsupported format, or module symbol-resolution failure all return `NULL`; check `app_elf_last_error()`.
- This function only loads the module and does not create an execution thread. Call `app_elf_exec()` next to run it.
- Loading requires file I/O and the loader lock. Call from an application thread, not from a data callback or interrupt, or while holding the LVGL mutex.

**Example**

```c
#include "vna_sdk.h"

void example_app_elf_load(void)
{
    void *handle = app_elf_load("0:/user/child.elf");
    if (handle == RT_NULL) {
        rt_kprintf("load failed: %s\n", app_elf_last_error());
        return;
    }
    rt_kprintf("module loaded\n");
    (void)app_elf_unload(handle);
}
```

### app_elf_exec

Create a thread for a loaded module and asynchronously execute its `main(argc, argv)`.

**Signature**

```c
int app_elf_exec(void *handle, int argc, char *argv[]);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `handle` | Input | Module handle returned by `app_elf_load()` |
| `argc` | Input | Number of arguments passed to `main`, in the range `0` ~ `APP_ELF_ARG_MAX` (8) |
| `argv` | Input | Argument array; must be non-`NULL` when `argc > 0`. Each element is a NUL-terminated string (a `NULL` element is treated as an empty string). Contents are copied, so the original buffers can be freed/modified after the call |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `APP_ELF_OK` (0) | Successfully created the module thread and began asynchronous execution of `main()`; this function returns immediately |
| `APP_ELF_ERR_PARAM` (-1) | `handle` is invalid, `argc` is out of range, or `argc > 0` while `argv` is `NULL` |
| `APP_ELF_ERR_SYMBOL` (-3) | The `main` symbol was not found in the module (the entry symbol is checked at execution time, not by `app_elf_load()`) |
| `APP_ELF_ERR_BUSY` (-4) | The module is already running, or the loader is busy |
| `APP_ELF_ERR_LOAD` (-2) | The loader is not initialized, argument memory allocation failed, or module thread creation/start failed |

**Usage Restrictions and Notes**

- Asynchronous execution: returning `APP_ELF_OK` only means that the thread has started, not that `main()` has finished. Do not modify the module file or unload the handle while the module is running.
- Only modules exporting a `main` symbol are supported, with the entry signature `int main(int argc, char **argv)`.
- The module thread defaults to a 65536-byte stack and priority `APP_ELF_DEFAULT_PRIORITY`. To adjust them, define the global constants `const rt_uint32_t dlmodule_thread_stacksize` (2048 ~ 1048576 bytes) and `const rt_uint16_t dlmodule_thread_priority` (29 ~ 30 recommended) in the source file; see [Section 6 of the Build and Linking Guide](../build-and-linking.md#6-main-thread-stack-and-priority) for the syntax. Applications should conserve stack space (use static or heap allocation for large buffers).
- Call from an application thread, not from a data callback or interrupt, or while holding `mutex_lvgl`.
- After `main()` returns, the system calls the module's optional exported hook `void app_exit(void)` once (if the module exports that symbol). Delete LVGL objects created by the application, unregister key bindings, and free memory in `app_exit()`.
- On failure, use `app_elf_last_error()` to read an English error description. If no further execution is needed after a failure, call `app_elf_unload()` to release the handle.
- Managed applications launched through the device UI/autoload have their lifecycle managed by the system and normally do not need to call this API themselves.

**Example**

The following function is called by the parent application's main thread while not holding `mutex_lvgl`, and is only suitable for child modules that **can finish on their own within a finite time**. When the parent application receives a stop request, it stops launching new tasks; child modules that have already started must still complete cleanup. The parent application's stop flag is not automatically passed to child modules.

```c
#include "vna_sdk.h"

int run_child(void)
{
    if (app_elf_stop_requested())
        return APP_ELF_ERR_BUSY;

    void *h = app_elf_load("/user/child.elf");
    if (h == RT_NULL)
        return APP_ELF_ERR_LOAD;

    char *args[] = {"one", "two"};
    int start_rc = app_elf_exec(h, 2, args);
    if (start_rc == APP_ELF_OK) {
        while (app_elf_is_running(h))
            rt_thread_mdelay(50);
    }

    /* Keep the handle until the loader finishes reclaiming worker threads. */
    int unload_rc;
    do {
        unload_rc = app_elf_unload(h);
        if (unload_rc == APP_ELF_ERR_BUSY)
            rt_thread_mdelay(50);
    } while (unload_rc == APP_ELF_ERR_BUSY);

    return unload_rc == APP_ELF_OK ? start_rc : unload_rc;
}
```

- Unload a loaded module even when startup fails. If unloading returns `APP_ELF_ERR_BUSY`, retain the handle, delay briefly, and retry. Other unload errors should be handled by the caller; do not continue using a handle that may already be invalid.
- `run_child()` returns the startup or unload status and cannot obtain the child module's exit code. In the example, if the parent application has already received a stop request before startup, the function returns `APP_ELF_ERR_BUSY` directly.
- If the child module or its worker threads cannot finish on their own, the loop above waits forever. Long-running child modules should provide a cooperative stop mechanism. The parent application should retain the handle in its main loop, check for stop requests, and notify the child module to exit, returning only after unloading is complete. During debugging, you can also use `elf_ps` in MSH to identify the child module number and then `elf_stop` to request a stop.

### app_elf_is_running and app_elf_stop_requested

- `int app_elf_is_running(void *handle)` returns 1 while the application thread is running or cleaning up, and 0 otherwise (including for an invalid handle). Even when it returns 0, worker threads may not yet have been reclaimed. Use the return value of `app_elf_unload()` to determine the unload result.
- `int app_elf_stop_requested(void)` is called by the application main thread. It returns 1 after a stop request has been received and 0 otherwise. The main thread is responsible for notifying auxiliary threads. See [main.c](../../../app/main.c) for a template example.
- Manual loading does not automatically take over the UI or manage instrument settings. On unload, the system cleans up the module's measurement subscriptions and waits for in-flight callbacks to finish; **key handlers and legacy callbacks are not reclaimed automatically**, so remove them explicitly in `app_exit()`. `APP_ELF_ERR_BUSY` is returned if worker threads still exist. Call from a normal thread; do not unload from inside a callback or while holding a lock.

### app_elf_unload

Unload a loaded ELF module and release its handle.

**Signature**

```c
int app_elf_unload(void *handle);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `handle` | Input | Module handle returned by `app_elf_load()` |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `APP_ELF_OK` (0) | Unloaded successfully; the handle is invalid and its slot is released, and the same path can be loaded again later |
| `APP_ELF_ERR_PARAM` (-1) | Invalid handle (already unloaded, never loaded, or not a handle returned by this loader) |
| `APP_ELF_ERR_BUSY` (-4) | The module is still running, worker threads have not been reclaimed, unloading is in progress, the loader is busy, or the function was called from a restricted callback |
| `APP_ELF_ERR_LOAD` (-2) | The loader is not initialized, or the underlying unload operation failed |

**Usage Restrictions and Notes**

- Unload only after the module has stopped running; attempting to unload itself from a module thread returns `APP_ELF_ERR_BUSY`.
- Before unloading, ensure that the application has deleted its LVGL objects, removed key handlers and callbacks, and freed dynamic memory in `app_exit()` or its exit flow. Unloading itself does not call `app_exit()` or delete UI objects created by the application.
- Do not continue using the handle after a successful unload. The error message from `app_elf_last_error()` may be cleared after a successful operation.
- Managed applications launched through the device UI manager are unloaded automatically by the system and do not need to call this API themselves.

**Example**

```c
#include "vna_sdk.h"

void example_app_elf_unload(void)
{
    void *handle = app_elf_load("0:/user/child.elf");
    if (handle == RT_NULL) {
        rt_kprintf("load failed: %s\n", app_elf_last_error());
        return;
    }
    int rc = app_elf_unload(handle);
    if (rc == APP_ELF_OK) {
        rt_kprintf("module unloaded\n");
    } else {
        rt_kprintf("unload failed: %d (%s)\n", rc, app_elf_last_error());
    }
}
```

### app_elf_last_error

Read the error description from the most recent loader operation.

**Signature**

```c
const char *app_elf_last_error(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

Returns a pointer to a static error-description string (in English, such as invalid path, file too large, unsupported format, module already loaded, or already running); when there is no error, it may be an empty string.

**Usage Restrictions and Notes**

- The returned pointer refers to the loader's internal static buffer. **Do not free it** or retain it for a long time. Subsequent calls to loader APIs overwrite the buffer contents; use or copy it immediately after a failure.
- Only loader APIs (`app_elf_load()`, `app_elf_exec()`, `app_elf_unload()`, etc.) update this error message.

**Example**

```c
#include "vna_sdk.h"

void example_app_elf_last_error(void)
{
    void *handle = app_elf_load("0:/user/not_exist.elf");
    if (handle == RT_NULL) {
        rt_kprintf("loader error: %s\n", app_elf_last_error());
    } else {
        (void)app_elf_unload(handle);
    }
}
```

## 5. UI Takeover and Display

### app_ui_takeover

Take over UI display (counted). The first takeover records the current main-UI screen and disables legacy key processing, so the main UI's key logic no longer automatically receives unconsumed keys.

**Signature**

```c
int app_ui_takeover(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

Always returns `APP_ELF_OK` (0).

**Usage Restrictions and Notes**

- Takeover is counted: every `app_ui_takeover()` must be paired with one `app_ui_release()`.
- The first takeover saves the host screen, disables legacy key processing, and enables chart refresh. Subsequent takeovers only increment the count. Key bindings are cleaned up per module on unload.
- Takeover itself **does not** create or switch screens; the application must create its own LVGL objects and load a screen, and all LVGL operations must hold `mutex_lvgl`.
- For applications launched in a managed manner, such as through the device application manager or autoload, the system automatically calls takeover and release. **Do not** call them again inside the application, or the count imbalance will prevent the main UI from being restored after exit.
- During takeover, the main UI does not process drawing requests other than chart refresh. On application exit, delete the LVGL objects you created in `app_exit()`.

**Example**

```c
#include "vna_sdk.h"

void example_app_ui_takeover(void)
{
    if (app_ui_takeover() == APP_ELF_OK) {
        rt_kprintf("taken over=%d\n", app_ui_is_taken_over());
        (void)app_ui_release();
        rt_kprintf("taken over=%d\n", app_ui_is_taken_over());
    }
}
```

### app_ui_release

Release UI takeover (counted). When the final release reduces the count to zero, the main-UI screen recorded at the first takeover is restored and legacy key processing is enabled.

**Signature**

```c
int app_ui_release(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

Always returns `APP_ELF_OK` (0).

**Usage Restrictions and Notes**

- Use in pairs with `app_ui_takeover()`; calling when the count is already 0 does not cause an error (and does not repeat restoration).
- When the count reaches zero, the main-UI screen is restored, and legacy key processing and chart refresh are re-enabled. Modules that are still running retain their own key handlers.
- **This does not delete LVGL objects created by the application**; the application must delete its own screens and widgets in `app_exit()` or its exit flow, or their memory will remain allocated.
- The system automatically calls release once after a managed application exits; do not call it again in `app_exit()`. If the application calls `app_ui_takeover()` itself, it must pair that call with this function itself.

**Example**

```c
#include "vna_sdk.h"

void example_app_ui_release(void)
{
    if (app_ui_takeover() == APP_ELF_OK) {
        /* Release only the takeover level added by this application. */
        int rc = app_ui_release();
        rt_kprintf("release rc=%d, taken=%d\n", rc, app_ui_is_taken_over());
    }
}
```

### app_ui_is_taken_over

Query whether the UI is currently taken over by an application.

**Signature**

```c
int app_ui_is_taken_over(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `1` | Currently taken over (takeover count greater than 0) |
| `0` | Not taken over |

**Usage Restrictions and Notes**

- This only indicates whether a takeover exists and does not identify which module took over.
- It can be used in application logic to determine whether a release is needed or to check state.

**Example**

```c
#include "vna_sdk.h"

void example_app_ui_is_taken_over(void)
{
    rt_kprintf("interface taken over=%d\n", app_ui_is_taken_over());
}
```

### app_chart_set_refresh_enable

Set the instrument main UI's measurement-display refresh switch, independently of continuous sweeping and the ELF's own UI.

**Signature**

```c
int app_chart_set_refresh_enable(int enable);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `enable` | Input | Nonzero allows main-UI chart refresh; `0` disables it |

**Return Values and Error Codes**

Always returns `0`.

**Usage Restrictions and Notes**

- Enabled by default (1); restored to enabled on the first UI takeover and on the final release.
- When disabled, main-UI measurement-display refresh is paused while sweeping can continue. When re-enabled with the main UI visible, the frequency band, point count, calibration state, IFBW, power, averaging, and traces are synchronized automatically.
- Actual chart refresh also requires the main-UI screen to be the currently displayed screen; chart drawing does not execute while an application occupies the screen.
- This switch is global and affects other applications and the main UI. Applications should restore it to enabled on exit (or rely on takeover release to restore it automatically).

**Example**

```c
#include "vna_sdk.h"

void example_app_chart_set_refresh_enable(void)
{
    (void)app_chart_set_refresh_enable(0);
    rt_kprintf("chart refresh=%d\n", app_chart_get_refresh_enable());
    (void)app_chart_set_refresh_enable(1);
}
```

### app_chart_get_refresh_enable

Read the main-UI chart refresh switch state.

**Signature**

```c
int app_chart_get_refresh_enable(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `1` | Chart refresh is enabled |
| `0` | Chart refresh is disabled |

**Usage Restrictions and Notes**

- The return value only indicates the switch state; it does not mean that the UI is currently refreshing charts (no refresh occurs while the main UI is not visible).

**Example**

```c
#include "vna_sdk.h"

void example_app_chart_get_refresh_enable(void)
{
    rt_kprintf("chart refresh enabled=%d\n", app_chart_get_refresh_enable());
}
```

### app_backlight_set

Set screen backlight brightness.

**Signature**

```c
int app_backlight_set(uint8_t percent);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `percent` | Input | Backlight brightness percentage, valid range 2 ~ 100; values below 2 are treated as 2, and values above 100 as 100 |

**Return Values and Error Codes**

Always returns `APP_ELF_OK` (0).

**Usage Restrictions and Notes**

- Changes backlight brightness immediately and saves it to the system configuration.
- A system preset reset restores the backlight to the default brightness (approximately 50%). After a managed application launched through the device application manager calls this API, the system restores the pre-run brightness on exit (when multiple managed applications share the UI, the value still controlled by the application is restored when the last session exits). Automatic restoration is not guaranteed for applications launched in other ways; read the original value with `app_backlight_get()` first and restore it in `app_exit()`.
- Call from an application thread; do not call from an interrupt or data callback.

**Example**

```c
#include "vna_sdk.h"

void example_app_backlight_set(void)
{
    (void)app_backlight_set(60);
    rt_kprintf("backlight now %d%%\n", app_backlight_get());
}
```

### app_backlight_get

Read the current screen backlight brightness.

**Signature**

```c
int app_backlight_get(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

Returns the current backlight brightness percentage (2 ~ 100).

**Usage Restrictions and Notes**

- Returns the backlight configuration value stored in the system, consistent with the most recently set brightness.

**Example**

```c
#include "vna_sdk.h"

void example_app_backlight_get(void)
{
    rt_kprintf("backlight=%d%%\n", app_backlight_get());
}
```

## 6. FreeType Fonts

The system initializes FreeType and creates 7 global fonts at startup (see [Section 2](#global-font-objects) for the list). Applications can reference these global fonts directly, for example (hold `mutex_lvgl` when setting a style):

```c
#include "vna_sdk.h"

static lv_style_t s_font_style;

void example_use_global_font(lv_obj_t *label)
{
    if (mutex_lvgl != RT_NULL) rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER);
    lv_style_copy(&s_font_style, &lv_style_plain);
    s_font_style.text.font = &freetype_font_16;
    lv_obj_set_style(label, &s_font_style);
    if (mutex_lvgl != RT_NULL) rt_mutex_release(mutex_lvgl);
}
```

### lv_freetype_init

Initialize the FreeType font engine and cache management, and specify the font file.

**Signature**

```c
int lv_freetype_init(uint8_t max_faces, const char *font_path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `max_faces` | Input | Maximum number of font faces that cache management allows to be open simultaneously; should be no less than the total number of faces created later (the system uses 16 at startup) |
| `font_path` | Input | Font file path, for example `"0:/system/Alibaba-PuHuiTi-Medium.ttf"` or `"/system/Alibaba-PuHuiTi-Medium.ttf"` (when beginning with `0:`, the volume prefix is removed, and the remainder must begin with `/` and be nonempty) |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Success (FreeType's `FT_Err_Ok`) |
| Nonzero | FreeType error code: library initialization/cache creation failed, or the font file could not be opened, its size was invalid, memory was insufficient, the path was invalid, etc. |

**Usage Restrictions and Notes**

- **The system has already called this function at startup** (`max_faces=16`, with the font path fixed at `0:/system/Alibaba-PuHuiTi-Medium.ttf`); normal applications **must not call it again**.
- Calling it again repeats FreeType library and cache initialization and may affect the display of system fonts that have already been created. If the font file is already open, the `font_path` supplied on a subsequent call does not take effect.
- The current SDK provides no public API for shutting down/deinitializing fonts.

### lv_freetype_font_init

Initialize a custom `lv_font_t` font object with the specified font size.

**Signature**

```c
int lv_freetype_font_init(lv_font_t *font, uint16_t font_size);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `font` | Output | Caller-provided `lv_font_t` object whose callbacks and metrics are populated by the function. It must be a static, global, or heap object with a sufficiently long lifetime and must be zero before initialization |
| `font_size` | Input | Font height in pixels; 10 ~ 64 is commonly used |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Success (`FT_Err_Ok`) |
| Nonzero | FreeType error code: the font engine or font file has not been initialized, memory is insufficient, opening a font face failed, setting the pixel size failed, etc. |

**Usage Restrictions and Notes**

- `lv_freetype_init()` must first open the font file. This has already been done by the local firmware at startup, so the font can be used directly.
- Each call creates a new font face and allocates internal structures, and **there is no public release API**. The system's 7 global fonts and all custom fonts share the limit of 16 font faces. Accordingly, at most 9 more custom fonts can be created; exceeding this returns nonzero, and creating too many can cause abnormal system-font display. Reuse the `freetype_font_*` global fonts whenever possible.
- `font` cannot be a local variable on the stack (it becomes invalid after the function returns). Declaring it as `static lv_font_t my_font;` is recommended (static storage is automatically initialized to 0).
- This involves FreeType and LVGL state. Call it during application startup while holding `mutex_lvgl` to avoid concurrency with UI refresh; do not call from an interrupt or data callback.

**Example**

```c
#include "vna_sdk.h"

static lv_font_t s_custom_font;

static lv_style_t s_custom_style;

void example_lv_freetype_font_init(lv_obj_t *label)
{
    int rc;
    if (mutex_lvgl != RT_NULL) rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER);
    rc = lv_freetype_font_init(&s_custom_font, 28);
    if (rc == 0) {
        lv_style_copy(&s_custom_style, &lv_style_plain);
        s_custom_style.text.font = &s_custom_font;
        lv_obj_set_style(label, &s_custom_style);
    }
    if (mutex_lvgl != RT_NULL) rt_mutex_release(mutex_lvgl);
    rt_kprintf("custom font init rc=%d\n", rc);
}
```

## 7. Keys and Input

The APIs in this section only affect bindings registered by this application. Call them from the application main thread, not from an interrupt or key callback. For `key_id` and `event_id` values, see [Section 1](#keys-and-input).

### app_input_set_key_callback

Set the legacy key callback (no return value; when non-`NULL`, it consumes all key events not consumed by key handlers).

**Signature**

```c
int app_input_set_key_callback(app_key_cb_t cb, void *user);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cb` | Input | Callback function pointer; `NULL` clears the current callback (only a callback registered by this application can be cleared) |
| `user` | Input | User pointer passed through to the callback unchanged; ignored when `cb` is `NULL` |

**Return Values and Error Codes**

Always returns `APP_ELF_OK` (0).

**Usage Restrictions and Notes**

- Only one legacy callback exists at a time, and a later registration overwrites the previous one. When `NULL` is passed, the current callback is cleared only if it belongs to this application; otherwise, the original callback remains unchanged.
- This callback comes after modular handlers in key dispatch: when all modular handlers return 0 (not consumed), the legacy callback is called and consumes the event, so it is not passed to the main UI's legacy key logic.
- The callback signature is `void cb(uint32_t key_id, uint32_t event_id, void *user)`.
- The callback runs in the system key-dispatch context and must return quickly: only set flags, send messages, or increment counters. Do not call LVGL, print with `rt_kprintf` or similar functions, perform file operations, wait in a blocking manner, or call any API that might acquire a lock.
- Legacy callbacks are not reclaimed automatically when the application ends. Call `app_input_set_key_callback(RT_NULL, RT_NULL)` in `app_exit()` to clear the callback explicitly.

**Example**

```c
#include "vna_sdk.h"

static void example_legacy_key_cb(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)key_id;
    (void)event_id;
    (void)user;
}

void example_app_input_set_key_callback(void)
{
    int rc = app_input_set_key_callback(example_legacy_key_cb, RT_NULL);
    rt_kprintf("set key callback rc=%d\n", rc);
    (void)app_input_set_key_callback(RT_NULL, RT_NULL);
}
```

### app_input_add_key_handler

Add a modular key handler for the current module.

**Signature**

```c
int app_input_add_key_handler(app_key_handler_t handler, void *user);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `handler` | Input | Handler callback; a nonzero return consumes the event and stops subsequent dispatch, while 0 continues dispatch |
| `user` | Input | User pointer passed through to the callback |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| Greater than 0 | Success; returns a handler ID (positive integer) for `app_input_remove_key_handler()` |
| `APP_ELF_ERR_PARAM` (-1) | `handler` is `NULL` |
| `APP_ELF_ERR_FULL` (-8) | No handler slots remain (system-wide maximum of 8, `APP_ELF_MAX_KEY_HANDLERS`) |

**Usage Restrictions and Notes**

- Multiple modules can register simultaneously. Handlers are called in registration order, and any handler returning nonzero consumes the event and stops subsequent calls. The legacy callback is called only when no handler consumes the event.
- The callback signature is `int handler(uint32_t key_id, uint32_t event_id, void *user)`.
- The callback runs in the system key-dispatch context and must return quickly. Do not operate LVGL, print, read/write files, or wait in a blocking manner.
- Handlers can be safely added or removed during processing. Key handlers are not reclaimed automatically when the application ends; remove them explicitly in `app_exit()` using the returned IDs (or call `app_input_clear_key_handlers()`).
- Handler IDs increase globally and become invalid after removal. Do not save and reuse an ID that has been removed.

**Example**

```c
#include "vna_sdk.h"

static int example_key_handler(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)event_id;
    (void)user;
    if (key_id == APP_KEY_CTRL) {
        return 1; /* Consume the CTRL key. */
    }
    return 0;
}

void example_app_input_add_key_handler(void)
{
    int id = app_input_add_key_handler(example_key_handler, RT_NULL);
    if (id > 0) {
        rt_kprintf("key handler registered, id=%d\n", id);
    } else {
        rt_kprintf("add key handler failed: %d\n", id);
    }
}
```

### app_input_remove_key_handler

Remove the specified key handler registered by the current module.

**Signature**

```c
int app_input_remove_key_handler(int id);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `id` | Input | Handler ID returned by `app_input_add_key_handler()` |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `APP_ELF_OK` (0) | Removed successfully |
| `APP_ELF_ERR_PARAM` (-1) | `id <= 0`, the handler does not exist, or the handler was not registered by the current module |

**Usage Restrictions and Notes**

- Only handlers registered by this application can be removed; handlers belonging to other applications cannot be removed.
- The ID becomes invalid after removal. Calling this API from a handler callback to remove itself is also safe.

**Example**

```c
#include "vna_sdk.h"

static int example_remove_key_handler_fn(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)event_id;
    (void)user;
    return (key_id == APP_KEY_CTRL) ? 1 : 0;
}

void example_app_input_remove_key_handler(void)
{
    int id = app_input_add_key_handler(example_remove_key_handler_fn, RT_NULL);
    if (id > 0) {
        int rc = app_input_remove_key_handler(id);
        rt_kprintf("remove key handler rc=%d\n", rc);
    }
}
```

### app_input_clear_key_handlers

Clear all key handlers registered by the current module.

**Signature**

```c
int app_input_clear_key_handlers(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

Always returns `APP_ELF_OK` (0).

**Usage Restrictions and Notes**

- Only clears handlers registered by this application and does not affect other applications' handlers.
- Does not clear the legacy callback. To clear this application's legacy callback, call `app_input_set_key_callback(RT_NULL, RT_NULL)`.
- Call this in `app_exit()` as a cleanup step; key handlers are not reclaimed automatically when the application ends.

**Example**

```c
#include "vna_sdk.h"

void example_app_input_clear_key_handlers(void)
{
    (void)app_input_clear_key_handlers();
    rt_kprintf("key handlers cleared\n");
}
```

### app_input_set_legacy_key_enable

Set whether unconsumed application key events may continue to the main UI's legacy key-processing logic.

**Signature**

```c
int app_input_set_legacy_key_enable(int enable);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `enable` | Input | Nonzero allows legacy key processing (default behavior); `0` disables it (unconsumed events are discarded directly) |

**Return Values and Error Codes**

Always returns `APP_ELF_OK` (0).

**Usage Restrictions and Notes**

- Defaults: enabled (1) in the normal state; automatically disabled (0) when the takeover count changes from 0 to 1; restored to enabled (1) when it changes back from 1 to 0.
- This switch is global and affects all applications and the main UI. After taking over the UI, an application normally leaves it disabled (the default). If the application changes it, restore its previous value in `app_exit()` (read it first with `app_input_get_legacy_key_enable()`).

**Example**

```c
#include "vna_sdk.h"

void example_app_input_set_legacy_key_enable(void)
{
    (void)app_input_set_legacy_key_enable(0);
    rt_kprintf("legacy key enable=%d\n", app_input_get_legacy_key_enable());
    (void)app_input_set_legacy_key_enable(1);
}
```

### app_input_get_legacy_key_enable

Read the legacy key-processing switch state.

**Signature**

```c
int app_input_get_legacy_key_enable(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `1` | Unconsumed keys are allowed to pass to the main UI's legacy key logic |
| `0` | Disallowed; unconsumed keys are discarded |

**Usage Restrictions and Notes**

- The return value only indicates the switch state. Whether a main-UI key operation is actually triggered also depends on whether an application has registered handlers/callbacks that consume events.

**Example**

```c
#include "vna_sdk.h"

void example_app_input_get_legacy_key_enable(void)
{
    rt_kprintf("legacy key enable=%d\n", app_input_get_legacy_key_enable());
}
```

### key_set_sim_level

Set a simulated panel-key level (simulate a press or restore hardware reading).

**Signature**

```c
void key_set_sim_level(int key_id, int level);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `key_id` | Input | Key number: `APP_KEY_CTRL` (0), `APP_KEY_LEFT` (1), `APP_KEY_RIGHT` (2), `APP_KEY_FN` (3, that is, SCREENSHOT); out-of-range values are ignored |
| `level` | Input | Greater than 0 simulates a press (overriding hardware reading); `0` cancels simulation and restores hardware key reading |

**Return Values and Error Codes**

No return value.

**Usage Restrictions and Notes**

- The simulated level passes through the same scanning, debouncing, single-click/double-click/long-press detection, and dispatch path as a real physical key, ultimately reaching the `app_input_*` handlers/legacy callback or (when legacy keys are enabled and the event was not consumed) the main-UI key logic.
- The device scans keys approximately every 10 ms. After simulating a press, promptly clear it with `key_clear_sim_level()` or `key_clear_all_sim_levels()`, or the key will behave as if held down continuously, potentially triggering a long-press event and affecting real keys.
- The event type produced by simulation depends on hold duration and the interval between two presses: a short press followed by release produces CLICK; two press/release cycles completed within the detection interval produce DOUBLE; and holding longer than the detection threshold produces LONG. The specific detection thresholds are not exposed by the API. During debugging, record the actual `event_id` in a key handler, print it with `rt_kprintf()` from an application thread, and then adjust the simulation duration. Do not print inside a key callback.
- This is the most direct way to test key functionality in an ELF application. `key_robot_post_event()` only triggers PikaPython key hooks and does not enter the ELF key-dispatch chain.
- Call from an application thread, not from an interrupt, key callback, or data callback. Calling `key_clear_all_sim_levels()` in `app_exit()` for cleanup is recommended.

**Example**

```c
#include "vna_sdk.h"

void example_key_set_sim_level(void)
{
    key_set_sim_level(APP_KEY_LEFT, 1); /* Simulate pressing the LEFT key. */
    rt_thread_mdelay(120);              /* Hold long enough for the key task to detect it. */
    key_set_sim_level(APP_KEY_LEFT, 0); /* Release and restore hardware reading. */
    rt_kprintf("simulated LEFT key\n");
}
```

### key_clear_sim_level

Clear the simulated level for the specified key and restore hardware reading for that key.

**Signature**

```c
void key_clear_sim_level(int key_id);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `key_id` | Input | Key number `0` ~ `3` (`APP_KEY_CTRL` ~ `APP_KEY_FN`, with the same meanings as for `key_set_sim_level()`); out-of-range values are ignored |

**Return Values and Error Codes**

No return value.

**Usage Restrictions and Notes**

- Only clears the specified key's simulated state; other keys' simulated states remain unchanged.
- If the key is not in a simulated state, the call has no side effects.

**Example**

```c
#include "vna_sdk.h"

void example_key_clear_sim_level(void)
{
    key_set_sim_level(APP_KEY_FN, 1);
    rt_thread_mdelay(50);
    key_clear_sim_level(APP_KEY_FN);
    rt_kprintf("FN simulated level cleared\n");
}
```

### key_clear_all_sim_levels

Clear simulated levels for all panel keys.

**Signature**

```c
void key_clear_all_sim_levels(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

No return value.

**Usage Restrictions and Notes**

- Clears the simulated levels of all 4 keys simultaneously and restores hardware reading for all keys.
- Call this on application exit (`app_exit()`) to prevent residual simulated state from affecting subsequent operations.

**Example**

```c
#include "vna_sdk.h"

void example_key_clear_all_sim_levels(void)
{
    key_set_sim_level(APP_KEY_CTRL, 1);
    rt_thread_mdelay(50);
    key_clear_all_sim_levels();
    rt_kprintf("all simulated key levels cleared\n");
}
```

### key_robot_post_event

Post a key event to the PikaPython key-hook queue.

**Signature**

```c
void key_robot_post_event(int key_id, int event);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `key_id` | Input | Key number `0` ~ `3` (`APP_KEY_CTRL`, `APP_KEY_LEFT`, `APP_KEY_RIGHT`, `APP_KEY_FN`) |
| `event` | Input | Event number: `APP_KEY_EVENT_CLICK` (0), `APP_KEY_EVENT_DOUBLE` (1), `APP_KEY_EVENT_LONG` (2) |

**Return Values and Error Codes**

No return value.

**Usage Restrictions and Notes**

- The event is placed in a queue. After the system removes it, it **only invokes PikaPython key hooks** (for scripted key hooks). It **does not** enter ELF `app_input_add_key_handler()` handlers, the `app_input_set_key_callback()` legacy callback, or the main UI's legacy key logic. To simulate keys in an ELF application, use `key_set_sim_level()`.
- Events are discarded when the queue is full. Pass only valid ranges for `key_id` and `event` (`0` ~ `3` and `0` ~ `2`, that is, `APP_KEY_CTRL` ~ `APP_KEY_FN` and `APP_KEY_EVENT_CLICK` ~ `APP_KEY_EVENT_LONG`); behavior outside these ranges is undefined.
- Call from an application thread, not from an interrupt or data callback.

**Example**

```c
#include "vna_sdk.h"

void example_key_robot_post_event(void)
{
    key_robot_post_event(APP_KEY_CTRL, APP_KEY_EVENT_CLICK); /* Post a CTRL click event to the PikaPython hook. */
    rt_kprintf("robot key event posted\n");
}
```

### sim_touch_put

Inject simulated touch-input coordinates and press/release state.

**Signature**

```c
void sim_touch_put(uint16_t x, uint16_t y, uint16_t isPressed);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `x` | Input | Screen horizontal coordinate (pixels, origin at the upper-left corner) |
| `y` | Input | Screen vertical coordinate (pixels, origin at the upper-left corner) |
| `isPressed` | Input | `1` means pressed (DOWN), and `0` means released (UP) |

**Return Values and Error Codes**

No return value.

**Usage Restrictions and Notes**

- Simulated touch writes to a separate LVGL pointer input device, independent of both the real touchscreen and USB touch, and does not generate panel-key events.
- Coordinates use the screen's actual pixels: screen resolution may be 800×480 or 1024×600 (depending on the device model). Use `lv_obj_get_width(lv_scr_act())` / `lv_obj_get_height(lv_scr_act())` to read the current screen width and height (hold `mutex_lvgl` before reading). Coordinates outside the screen cannot hit widgets.
- Press (`1`) first and then release (`0`). Calling only press does not release automatically; the pressed state remains. Consecutive calls with `isPressed=1` while changing coordinates can simulate dragging.
- LVGL reads coordinates on its UI refresh cycle. When clicking a widget, wait at least one refresh cycle after pressing before releasing (`rt_thread_mdelay(50)` or longer is recommended), or the click may not be detected.
- Call from an application thread and control timing through application logic. Be sure to send a `0` release before exiting to avoid a residual pressed state.

**Example**

```c
#include "vna_sdk.h"

void example_sim_touch_put(void)
{
    /* Example coordinates are the center of an 800x480 screen; convert for other resolutions. */
    sim_touch_put(400, 240, 1);
    rt_thread_mdelay(60);
    sim_touch_put(400, 240, 0);
    rt_kprintf("simulated touch tap\n");
}
```

### app_key_get_state

Read the current key-state snapshot (pressed state and a debug key value).

**Signature**

```c
int app_key_get_state(int *pressed, int *value);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `pressed` | Output | May be `NULL`; when non-`NULL`, receives `1` (currently pressed) or `0` (not pressed) |
| `value` | Output | May be `NULL`; when non-`NULL`, receives the current key value (the numeric value is not guaranteed to be stable and is for debugging observation only; do not use it to identify a specific key) |

**Return Values and Error Codes**

Always returns `0`.

**Usage Restrictions and Notes**

- Only reads the most recently sampled state snapshot. It does not change simulated key levels or consume key events; `pressed`/`value` may be affected by simulated levels (`key_set_sim_level()`).
- Do not identify a specific key from the numeric `value`; use callbacks such as `app_input_add_key_handler()` to identify keys.
- Can be called from an application thread or debugging code.

**Example**

```c
#include "vna_sdk.h"

void example_app_key_get_state(void)
{
    int pressed = 0;
    int value = 0;
    (void)app_key_get_state(&pressed, &value);
    rt_kprintf("key pressed=%d value=%d\n", pressed, value);
}
```

## 8. Comprehensive Example

Read device information and time, register a key handler, and exit on an FN long press or a stop request:

```c
#include "vna_sdk.h"

static volatile int s_exit_requested = 0;

static int example_overview_key_handler(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)user;
    if (key_id == APP_KEY_FN && event_id == APP_KEY_EVENT_LONG) {
        s_exit_requested = 1;
        return 1;
    }
    return 0;
}

void example_system_overview(void)
{
    char model[16];
    char sn[32];
    rtc_data_t t;
    uint64_t total = 0;
    uint64_t used = 0;
    int handler_id;
    int old_backlight;

    get_moudle_name(model);
    rt_kprintf("model=%s\n", model);
    if (app_get_sn(sn, (int)sizeof(sn)) == 1) {
        rt_kprintf("sn=%s\n", sn);
    }
    if (app_rtc_get(&t) == 0) {
        rt_kprintf("time 20%02u-%02u-%02u %02u:%02u:%02u\n",
                   (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
                   (unsigned)t.houres, (unsigned)t.minute, (unsigned)t.sec);
    }
    get_tf_info(&total, &used);
    rt_kprintf("TF total=%u KiB, free=%u KiB\n",
               (unsigned int)total, (unsigned int)(total - used));

    handler_id = app_input_add_key_handler(example_overview_key_handler, RT_NULL);
    if (handler_id <= 0) {
        rt_kprintf("add key handler failed: %d\n", handler_id);
        return;
    }
    rt_kprintf("handler_id=%d\n", handler_id);
    old_backlight = app_backlight_get();
    (void)app_backlight_set(60);

    /* Also check for stop requests: exit when the application manager or elf_stop requests a stop. */
    while (!s_exit_requested && !app_elf_stop_requested()) {
        rt_thread_mdelay(50);
    }

    (void)app_input_remove_key_handler(handler_id);
    key_clear_all_sim_levels();
    (void)app_backlight_set((uint8_t)old_backlight);
    rt_kprintf("system example exit\n");
}
```

## 9. Worker Threads and File Reading

The following example is divided into startup, polling, and cleanup phases. `rt_thread_mdelay()` accepts milliseconds, while the timeout parameters of `rt_sem_take()` and `rt_mutex_take()` use system ticks and can be converted with `rt_tick_from_millisecond()`.

The worker thread signals after completing its final file operation and does not access the shared context afterward. A timeout means that the caller has not yet received the completion signal; at that point, the semaphore must not be deleted and the thread context must not be discarded. The worker thread returns on its own, and the system reclaims the started dynamic thread.

```c
#include "vna_sdk.h"

static struct {
    rt_thread_t worker;
    rt_sem_t done;
    volatile int stop;
    int result;
} reader;

static void read_first(void *arg)
{
    (void)arg;
    reader.result = -1;
    int fd = open("/user/sample.txt", O_RDONLY);
    if (fd >= 0) {
        unsigned char value;
        if (!reader.stop && read(fd, &value, 1) == 1)
            reader.result = value;
        close(fd);
    }
    rt_sem_release(reader.done);
}

int run_reader(void)
{
    if (reader.done)
        return -1;
    reader.stop = 0;
    reader.done = rt_sem_create("rd_done", 0, RT_IPC_FLAG_FIFO);
    if (!reader.done)
        return -1;
    reader.worker = rt_thread_create("reader", read_first, RT_NULL, 8192, 29, 10);
    if (!reader.worker || rt_thread_startup(reader.worker) != RT_EOK) {
        if (reader.worker)
            rt_thread_delete(reader.worker);
        reader.worker = RT_NULL;
        rt_sem_delete(reader.done);
        reader.done = RT_NULL;
        return -1;
    }
    for (unsigned polls = 0; ; ++polls) {
        if (app_elf_stop_requested() || polls >= 40)
            reader.stop = 1;
        if (rt_sem_take(reader.done, rt_tick_from_millisecond(50)) == RT_EOK)
            break;
    }
    reader.worker = RT_NULL;
    rt_sem_delete(reader.done);
    reader.done = RT_NULL;
    return reader.stop ? -1 : reader.result;
}
```

Called by the application main thread. A return value from 0 to 255 is the first byte, and -1 indicates failure or cancellation. Cancellation is requested after approximately 2 seconds, but resources can be reclaimed only after the worker thread finishes. The stop flag cannot interrupt a file operation that is already blocked, so 2 seconds is not a hard upper bound on the function's return time. For a more complete threading and file example, see [os_demo.c](../../../examples/os_demo.c).
