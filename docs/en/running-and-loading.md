# Running and Loading

> [中文版](../运行与加载说明.md)

This document explains how applications are started on the device, entry conventions, UI and threading rules, considerations for measurement data callbacks, and which resources an application must clean up at exit. Before using a device for the first time, complete [Quick Start](quick-start.md).

## 1. Startup Methods and Entry

**Normal lifecycle of a managed application**

```text
Manager, menu, MSH, or automatic loading at startup
    ↓
Load the ELF and resolve symbols ── Failure → Check the loader error; the application did not start
    ↓
Start the application thread and enter main()
    ↓
Run the main loop ← External stop requests are detected by app_elf_stop_requested()
    ↓
Finish worker threads and return from main()
    ↓
Call the optional app_exit() to complete resource cleanup
    ↓
The system reclaims the managed module and releases UI takeover
```

The diagram above applies to managed applications with `main()`. For startup initialization programs containing only `module_init()`, see Section 1.3. Abnormal exit may skip cleanup; see [Exit and Resource Ownership](#5-exit-and-resource-ownership) for details. When manually loading a submodule, the caller is responsible for [unloading the submodule](api/system-and-ui.md#app_elf_exec).

### 1.1 App Manager (Recommended)

Both PikaPython and ELF applications are installed by folder. Place each application in its own folder, with its entry and icon at the top level; other resources can be placed in subdirectories.

```text
0:/user/
├── MyFirstApp/
│   ├── app.elf
│   ├── app_icon.bmp
│   └── data/
└── Calculator/
    ├── main.py
    └── app_icon.bmp
```

A 64×64-pixel, 24-bit BMP named `app_icon.bmp` is recommended for the icon. If the icon is missing, cannot be decoded, or is wider or taller than 64 pixels, the card displays a default icon. ELF packages preferably use `app.elf`, but `.elf` files with other names are also supported. Put only one entry in a package; avoid including both `main.py` and an ELF.

1. Under “Script Features → App Manager”, switch to the target category. Use `+ Add ELF` for ELF and `+ Add App` for PikaPython.
2. Enter the application folder, such as `0:/user/MyFirstApp`, and click Confirm. The manager copies the entire folder to `0:/python/apps/MyFirstApp`, preserving file names and subdirectories.
3. Close the progress window after copying is complete, and click the application card to start it. When the application exits, you return to the App Manager.

You can also place the entire package directly in the application library at `0:/python/apps/<application name>/`. The application is discovered automatically when the manager opens. Selecting an application folder already in the library again updates its category and icon while preserving its custom display name. To run a single ELF file directly, use “Script Features → Run ELF” (the English menu is `RUN ELF`) or `elf_run` in MSH.

- An ELF started by the App Manager must provide `main()`.
- The `ELF Tasks` page can display and stop running tasks, and can also set the main thread stack for applications subsequently started by the App Manager (an integer from 64 to 1024 KiB, affecting only subsequently started applications).
- Multiple managed applications share the instrument. The original backlight and attenuation values are recorded separately when an application first changes them, and values still controlled by applications are restored only when the last session exits. Read-only sessions do not write these two settings back. Applications must save and restore the sweep span, mode, point count, and similar settings themselves. Run only one application that modifies measurement configuration at a time to avoid overwriting one another's settings.
- If startup fails, you can use `app_elf_last_error()` in your code to obtain the most recent error message.

**Updating and uninstalling.** The manager runs the copy in the application library. A folder with the same name does not overwrite an existing application. First confirm in `ELF Tasks` that the task has exited, and then replace the executable and resources in the application library. To keep two versions, give the new package a different folder name before importing it. Press and hold a card, select `Uninstall`, and confirm to delete the entire installation directory, including data written there by the application. Back up any files you need to keep first. A card that points to a directory outside the library through `Change Path` provides only `Remove Link` and does not delete the source files.

### 1.2 Run ELF (Menu)

On the device, open “Script Features → Run ELF” and select a single ELF file on the TF card to run it directly. This method also requires the application to provide `main()`; see the entry selection table at the end of this section for entry conventions.

### 1.3 Boot-Time Autoloading

At startup, the device checks `/user/app.elf` and `/app.elf` on the TF card in that order and uses the first file that exists:

1. Check that the file does not exceed 2 MiB and is ELF32, little-endian, ARM format;
2. Load the application and resolve the interfaces it references; if this fails, do not take over the UI and print an error message to the console;
3. Take over the UI after successful loading;
4. If the application provides `main`, create a thread to execute `main(0, NULL)`;
5. If it provides only `int module_init(void)`, the application thread calls it only once. The starter waits for it to return and for cleanup and unloading to finish. A return value of 0 indicates success.
6. If there is no automatic loading file, the device retains its original startup behavior.

Automatic loading runs only once at startup. After replacing the file, you must restart the device; the same path cannot be loaded repeatedly.

### 1.4 Command-Line Execution (MSH)

Enter `msh` at the device command line, and then use `elf_run` to run an ELF on the TF card. Use `elf_ps` and `elf_stop` to view and stop applications. Command-line execution also requires the application to provide `main()`. When debugging, enter MSH before starting the application and use `rt_kprintf()` to view diagnostic information. Debug printing is not recommended in production programs. Run `elf_log` to replay the most recent 40 lines; `elf_log clear` clears the log buffer shared by all applications. See the [Debugging Guide](debugging.md) for details.

Arguments after the path start at `argv[0]`, with at most 8 items, and are traversed according to `argc`. With no arguments, `main(0, NULL)` is called.

### 1.5 Entry Selection

| Entry combination | Behavior |
|---|---|
| Only `main` | Recommended method; runs in a separate thread |
| Both `main` and `module_init` | Only `main` is executed automatically; `module_init` is not called additionally |
| Only `module_init` | Supported only for automatic loading at startup; intended for one-time initialization, with `app_exit()` called immediately after return, so unsuitable for long-running applications |
| Neither | Startup fails |

Long-running applications should use `main` and provide a clear exit condition.

## 2. UI and Threading Rules

While an application has taken over the UI, the device's original UI task remains responsible for periodic LVGL processing and necessary refreshes. Main UI chart refreshing can be controlled with `app_chart_set_refresh_enable()` and is enabled by default; legacy UI key handling can be controlled with `app_input_set_legacy_key_enable()` and is disabled by default during takeover.

### 2.1 LVGL Usage Requirements

- The firmware has already initialized and is running LVGL. User code **must not** call initialization or refresh processing functions such as `lv_init`, each module's `*_core_init`, `lv_refr_init`, `lv_indev_init`, `lv_mem_init`, or `lv_task_handler`.
- Before operating any LVGL interface, a user thread must hold the global mutex `mutex_lvgl`:

```c
rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER);
/* Call LVGL interfaces here */
rt_mutex_release(mutex_lvgl);
```

- Do not call interfaces that may wait or block for a long time, such as `vna_meas_wait_data()`, `vna_sweep_wait_applied()`, or `vna_data_export_csv()`, while holding `mutex_lvgl`.
- Do not operate LVGL directly in key callbacks, whole-frame data callbacks, or point-by-point data callbacks; callbacks should only record state or copy necessary data, and the application thread should then acquire the lock and update the UI.
- Do not delete, clear, or reuse the device's original UI objects; the firmware may still be using them.

### Callback and Thread Reference

| Execution context | LVGL operations | Printing, files, and waiting | Recommended practice |
|---|---|---|---|
| Application thread | Operate while holding `mutex_lvgl` | Release the UI lock first, use debug printing only for troubleshooting, and use bounded timeouts for waits | Process data passed from callbacks, configure sweeps, unsubscribe, and reclaim resources |
| LVGL event callback | Briefly update widgets during LVGL processing | Avoid printing, and do not read or write files or wait in a blocking manner | Record UI operations and hand time-consuming work to the application thread |
| Panel key callback | Prohibited | Prohibited | Record the key value or set a flag; do not call interfaces that may acquire locks |
| Whole-frame callback | Prohibited | Prohibited | Count events or copy a small amount of data; do not retain callback array pointers or unsubscribe inside the callback |
| Point-by-point callback | Prohibited | Prohibited | Only assign values, count events, or copy necessary data; locking and calling any VNA interface are prohibited |

### 2.2 Local Windows and New Screens

Creating local windows or floating controls on the current screen is recommended. A non-modal UI must not create a full-screen, clickable transparent overlay, because it would block touch events for controls underneath.

Screen resolution depends on the device model and may be 800×480 or 1024×600; the coordinate origin is at the upper-left corner of the local screen, with x extending rightward and y downward. Before laying out the UI, you can read the current screen width and height with `lv_obj_get_width(lv_scr_act())` / `lv_obj_get_height(lv_scr_act())` while holding `mutex_lvgl`.

You can also create a new screen:

```c
lv_obj_t *scr = lv_obj_create(RT_NULL, RT_NULL);
lv_disp_load_scr(scr);
```

**Note:** when an application exits, the device is responsible only for switching back to the host screen from before takeover; it does not delete local windows, new screens, or other controls created by the application. The application must hold `mutex_lvgl` in `app_exit()` (or before `main()` returns) to delete objects it created, and must avoid duplicate deletion.

## 3. Key Handling

Using `app_input_add_key_handler()` to register key handlers is recommended. There are at most 8 handlers system-wide, called in registration order:

```c
static int my_key_handler(uint32_t key_id, uint32_t event_id, void *user)
{
    (void)user;
    if (event_id == APP_KEY_EVENT_LONG && (key_id == APP_KEY_CTRL || key_id == APP_KEY_FN))
    {
        /* Long press CTRL or FN: set the exit flag; the application thread performs cleanup */
        return 1;
    }
    return 0;
}

int kid = app_input_add_key_handler(my_key_handler, RT_NULL);
```

- A nonzero return value from a handler consumes the event and stops subsequent dispatch; returning 0 passes the event onward.
- The callback runs in the key task and should return as soon as possible. It must not block and must not operate LVGL directly.
- Before exiting, call `app_input_remove_key_handler()` with the returned ID.

Key IDs and event IDs (macros are defined in `os/app_elf.h`; use the macros rather than numeric values):

| Parameter | Macros and values |
|---|---|
| `key_id` | `APP_KEY_CTRL`=0, `APP_KEY_LEFT`=1, `APP_KEY_RIGHT`=2, `APP_KEY_FN`=3 (FN is SCREENSHOT) |
| `event_id` | `APP_KEY_EVENT_CLICK`=0, `APP_KEY_EVENT_DOUBLE`=1, `APP_KEY_EVENT_LONG`=2 |

`APP_KEY_COUNT` (4) and `APP_KEY_EVENT_COUNT` (3) are the numbers of key and event values, respectively.

The legacy single callback `app_input_set_key_callback()` remains available. It is called after all appended handlers and, when non-NULL, consumes all key events not consumed by preceding handlers. New applications should use `app_input_add_key_handler()`.

## 4. VNA Data and Measurement

All applications share 8 subscription slots. When using both subscription types at the same time, save their handles separately, and let the application thread handle unsubscription. See [Measurement Workflow](api/measurement-and-data.md#1-usage-overview) for details.

- `vna_meas_subscribe_data()`: subscribes to whole-frame data publication callbacks and returns an independent handle. The callback is invoked after data publication; the frequency and complex-number pointers in the callback parameter `const vna_data_span_t *` are valid only during the callback, so copy them immediately if subsequent processing is needed. Do not call waiting or blocking interfaces such as `vna_meas_wait_data()`, `vna_sweep_wait_applied()`, or `vna_data_export_csv()` inside the callback.
- `vna_meas_subscribe_point()` returns S11 and S21 point by point, calibrated according to the current settings. S11 also includes the electrical delay and port extension compensation currently in effect. Point-by-point data does not include averaging or hold. The callback must return extremely quickly; locking, printing, blocking, and calling LVGL or VNA interfaces are prohibited.
- `vna_meas_wait_data(handle, timeout_ms)` accepts only a whole-frame subscription handle; passing a point-by-point handle returns `VNA_ERR_PARAM`. It returns success immediately if a notification is pending; otherwise, it waits for a complete frame to be published. A timeout returns `VNA_ERR_TIMEOUT`; when `timeout_ms` is `0xFFFFFFFF`, it waits indefinitely (and may wait forever while sweeping is paused). Calling it inside a callback, in interrupt context, or in an uninitialized state returns `VNA_ERR_STATE`. Each subscriber has independent notification state.
- `vna_meas_trigger_single()`: asynchronously submits one measurement request and returns immediately; it returns `VNA_ERR_BUSY` if a request is already pending. A successful trigger clears old notifications for the current thread's whole-frame subscription. A single measurement requires pausing first and waiting for the configuration to take effect; after receiving a notification, check `data_seq` and `cfg_gen`.
- `vna_meas_unsubscribe()`: releases a subscription handle in the application thread. Unsubscribing does not wait for a callback that has already started to finish, so ensure that resources accessed by the callback remain valid. When the application is unloaded, the system automatically cleans up all of that application's subscriptions and waits for executing callbacks to finish.

A single `vna_data_*` read call guarantees only its own consistency. To read frequency, S11, and S21 together, use `vna_data_copy_snapshot()`. Callback array lengths use the base point count, while copy interfaces use the expanded point count; see [Measurement and Data](api/measurement-and-data.md) for details.

The global arrays `expanded_measured` and `expanded_frequencies` can still be read, but they are read-only data and new code must not write to them; the `vna_data_*` interfaces above are recommended for reading data.

Use `app_backlight_set()` / `app_backlight_get()` for backlight, with a valid range of 2 ~ 100. Use `vna_sweep_set_atten()` / `vna_sweep_get_atten()` for power/attenuation settings. The range depends on actual device capabilities (readable through `atten_min` / `atten_max` from `vna_get_caps()`), and out-of-range values are automatically clamped to the boundaries.

## 5. Exit and Resource Ownership

New applications should call `app_elf_stop_requested()` in the main loop and return from `main` when it returns nonzero. Use bounded waits and terminate worker threads promptly. Repeated requests during cleanup do not call `app_exit` again. If an application that references this interface never checks the stop flag, its task remains running.

For an old application that does not reference the stop interface, the loader waits approximately 500 ms and then attempts to take over cleanup using a thread with the same stack size. Cleanup is deferred while the main thread holds a mutex; if the mutex is still held after approximately 2.5 seconds, the task is retained and a retry is suggested. Old applications that reference LVGL and lack a cleanup hook must exit on their own. Worker threads that have not exited delay unloading. Check `elf_ps` to confirm that the task has disappeared before starting it again.

Providing a cleanup function is recommended:

```c
void app_exit(void)
{
    /* Stop worker threads, remove key handlers and callbacks, delete this application's UI objects, and free memory */
}
```

| Exit path | Is `app_exit()` called? | Device responsibility | Application responsibility |
|---|---|---|---|
| `main()` returns normally | Once after the main thread returns | Restore the host screen, release UI takeover, and unload the ELF | Release this application's resources in the cleanup function |
| Stop requested by `elf_stop` or the manager | Once after the main thread responds and returns | Wait for cleanup to complete before unloading | Check the stop flag in the main loop, notify worker threads, and wait for them to finish |
| Application main thread crashes | Not called | Perform fault recovery according to the [Debugging Guide](debugging.md) | Do not rely on the crash path for cleanup |
| Crash in a worker thread, callback, or interrupt | Cleanup opportunity not guaranteed | May trigger a watchdog reset | Focus on prevention and prompt resource reclamation |

- Do not call `app_ui_release()` in `app_exit()`; sessions started by the App Manager handle UI takeover uniformly.
- Applications must reclaim their own resources: threads, timers, and kernel objects they created, `lv_task`, animations, callbacks, key handlers, local windows, new screens, and memory allocated with `rt_malloc` and similar functions.
- The device does not automatically delete controls added by an application to the host screen, nor does it automatically stop worker threads created by an application.

## 6. Troubleshooting

For the serial command line, runtime logs, crash reports, and automatic loading protection mechanism, see the [Debugging Guide](debugging.md); for application file size, memory, standard library, and measurement limitations, see [Usage Limitations and Known Issues](limitations-and-known-issues.md).
