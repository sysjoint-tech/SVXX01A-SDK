# Common and Conventions

> [中文版](../../api/公共与约定.md)

> **Example Usage**　Except for complete applications containing `main()`, all code below consists of API snippets. Place the required functions in your own application, call them from an appropriate thread, and add initialization, error handling, and exit cleanup. For applications that can be built independently, see the [examples directory](../../../examples/README.md).

> Printing in this series of examples is intended only for observing API return values. On the current firmware, `printf()` compiles but does not display output in MSH. Use `rt_kprintf()` only for auxiliary debugging; it is not recommended for production programs. See the [Debugging Guide](../debugging.md) for details.

This document describes the common conventions for the standard VNA APIs: how to include header files, error codes, common data types, constants, configuration application and threading rules, and APIs for querying version, state, capabilities, and device information.

The API reference is divided into seven documents by functional area. Start with this document and read the others as needed:

- Common and Conventions (this document): error codes, common types, version/state/capability queries, device model, and serial number
- [Sweep](sweep.md): sweep point count, frequency, IF bandwidth, averaging, attenuation, and run control
- [Measurement and Data](measurement-and-data.md): single measurements, data subscriptions, data reads, and expanded-data global arrays
- [Calibration](calibration.md): calibration acquisition, completion/reset, electrical delay, and cal kit files
- [Traces, Markers, and Ports](traces-markers-and-ports.md): traces, markers, and port extensions
- [Data Files](data-files.md): Touchstone file loading, CSV export, and screenshots
- [System and UI](system-and-ui.md): RTC, storage, ELF loading, UI takeover, fonts, and key input

For the package version, ABI, and matching firmware, see [Versioning and Compatibility](../versioning-and-compatibility.md).

## 1. Header Files and Coding Style

Include the aggregate header directly when writing an application:

```c
#include "vna_sdk.h"
```

`vna_sdk.h` includes all public headers for the operating system, LVGL, and VNA domains. If the application uses only the `vna_*` standard APIs, you may instead include only:

```c
#include "vna/vna_std.h"
```

Note: `vna/vna_std.h` declares only the `vna_*` standard APIs. Device model and serial number (`get_moudle_name`, `app_get_sn`), file import (`s1p_decoder`, `s2p_decoder`), and APIs for calibration, traces, markers, port extensions, keys, RTC, fonts, and other functions are declared in `vna/vna_api.h`. When using these APIs, include `vna_sdk.h`, or include both `vna/vna_std.h` and `vna/vna_api.h`.

For compilation and ELF generation, see the [Build and Linking Guide](../build-and-linking.md). For application entry, exit, and threading conventions, see [Running and Loading](../running-and-loading.md).

## 2. Error Codes

All standard `vna_*` APIs return `int`: **0 indicates success, and a negative value indicates failure**. The header file `vna/vna_std.h` defines the following error codes:

| Error Code | Value | Meaning | Common Scenarios |
|---|---:|---|---|
| `VNA_OK` | 0 | Success | The call completed successfully |
| `VNA_ERR_PARAM` | -1 | Invalid parameter | A null pointer was passed, a mode number is out of bounds, a handle is invalid, or the subscription is not of the required type |
| `VNA_ERR_RANGE` | -2 | Value outside the allowed range | Point count, IFBW setting, or averaging count is out of range; buffer capacity is insufficient; data index is out of bounds |
| `VNA_ERR_STATE` | -3 | Not allowed in the current state | The device has not finished initialization; a blocking API was called from interrupt context or a data callback; no measurement data has been published yet |
| `VNA_ERR_BUSY` | -4 | Request is being processed | A single measurement was triggered again before the previous one completed |
| `VNA_ERR_TIMEOUT` | -5 | Wait timed out | Waiting for new data or for configuration application exceeded the specified time |
| `VNA_ERR_NOT_FOUND` | -6 | Not found | Reserved error code; none of the APIs covered in this documentation currently return it |
| `VNA_ERR_IO` | -7 | File read/write failure | Failed to open, write, or close a CSV file |
| `VNA_ERR_NOMEM` | -8 | Insufficient resources | All 8 measurement subscription slots shared by applications are in use |
| `VNA_ERR_UNSUPPORTED` | -9 | Unsupported | Reserved error code; none of the APIs covered in this documentation currently return it |
| `VNA_ERR_AGAIN` | -10 | Retry | Reserved error code; none of the APIs covered in this documentation currently return it |

The error codes above apply only to the standard `vna_*` APIs. Other APIs in `vna/vna_api.h` have different return conventions; refer to the relevant functional document. For example, `get_moudle_name` has no return value; `app_get_sn` returns 1 (success) or 0 (failure); `s1p_decoder` / `s2p_decoder` return the number of loaded points (greater than 0 indicates success) or 0 (failure); and `cal_save` / `cal_recall` return 0 for success and a value other than 0 for failure.

## 3. Common Data Types

### 3.1 Basic Conventions

The maximum frequency of both device models exceeds 4,294,967,295 Hz, the largest value representable by a 32-bit unsigned integer. Use `uint64_t` for frequencies and intermediate calculations, and add the `ULL` suffix to constants. When debugging with `rt_kprintf()`, you can first divide by `1000ULL`, cast to `unsigned int`, and label the result as kHz. When Hz precision must be preserved, output the integer MHz portion and the six-digit remainder below 1 MHz separately.

| Item | Convention |
|---|---|
| Frequency | Unit: Hz; set/get APIs use `uint64_t`; lower limit: 50 kHz (50000 Hz); for the upper limit by model, see the end of Section 3.4 |
| Sweep point count | `uint16_t`, allowed range: 101 ~ 1001 |
| Channel number | `0` = S11, `1` = S21 |
| Data index | Indexing starts at 0. Measured frames use `index < info.expanded_points`; when the point count is 0, no index is valid. Use `app_display_get_points()` to query display data. The two must not be used interchangeably |
| Timeout | Unit: milliseconds (ms) |
| Subscription handle | `vna_sub_t` (`int`); values greater than 0 are valid, and `0` is invalid |

### 3.2 Device Capabilities: `vna_caps_t`

Populated by `vna_get_caps()`:

| Field | Type | Meaning |
|---|---|---|
| `points_min` / `points_max` | `uint32_t` | Minimum/maximum allowed sweep point count (currently 101 / 1001) |
| `atten_min` / `atten_max` | `uint32_t` | Allowed attenuation setting range; subject to actual device capabilities |
| `traces_max` | `uint32_t` | Maximum number of traces (4) |
| `markers_max` | `uint32_t` | Maximum number of markers (8) |
| `channels` | `uint32_t` | Number of measurement channels (2, corresponding to S11/S21) |
| `cal_actions` | `uint32_t` | Bitmap of supported calibration actions; see `VNA_CAL_ACTION_*` for bit values |
| `reserved[4]` | `uint32_t` | Reserved fields; currently always 0 |

### 3.3 Operating State: `vna_state_t`

Populated by `vna_get_state()`:

| Field | Type | Meaning |
|---|---|---|
| `running` | `uint32_t` | Whether continuous sweeping is enabled: 1 enabled, 0 paused |
| `single_pending` | `uint32_t` | Whether a single-measurement request is still pending: 1 yes, 0 no |
| `cal_busy` | `uint32_t` | 1 while calibration data is being acquired or calibration coefficients are being calculated and applied; 0 when idle. Idle alone does not indicate that the previous command succeeded. |
| `cal_status` | `uint32_t` | Bitmap of the device's current calibration status; the low 4 bits can be checked with `VNA_CAL_ACTION_LOAD/OPEN/SHORT/THRU`; `VNA_CAL_STATUS_APPLIED` (mask `0x0100`) indicates that error terms have been applied; the remaining bits are internal device state |
| `cfg_gen` | `uint32_t` | Configuration sequence number after the most recent successful configuration submission; increments with each configuration change |
| `applied_cfg_gen` | `uint32_t` | Configuration sequence number that has taken effect at an acquisition frame boundary |
| `data_seq` | `uint32_t` | Sequence number of the most recently published measurement data frame; 0 if no data has been published |
| `points` | `uint16_t` | Current sweep point count |
| `start_hz` / `stop_hz` | `uint64_t` | Current sweep start/stop frequency (Hz) |

When `applied_cfg_gen >= cfg_gen` (compared as unsigned sequence numbers), the most recently submitted configuration has taken effect.

### 3.4 Common Constants

| Constant | Value | Meaning |
|---|---|---|
| `VNA_API_VERSION` | `0x00010001` | Standard API version (major version 1, minor version 1) |
| `VNA_SWEEP_CFG_VERSION` | `1` | Sweep configuration structure version |
| `VNA_SWEEP_MIN_POINTS` / `VNA_SWEEP_MAX_POINTS` | `101` / `1001` | Allowed sweep point count range |
| `VNA_TRACES_MAX` / `VNA_MARKERS_MAX` | `4` / `8` | Maximum number of traces / markers |
| `VNA_IFBW_MIN` / `VNA_IFBW_MAX` | `0` / `6` | IFBW setting range |
| `VNA_IFBW_COUNT` | `7` | Number of IFBW settings |
| `VNA_IFBW_12_5KHZ` ~ `VNA_IFBW_30HZ` | `0` ~ `6` | IFBW setting constants, corresponding in order to 12.5 kHz, 6.25 kHz, 3.12 kHz, 1 kHz, 300 Hz, 100 Hz, and 30 Hz; see [Sweep](sweep.md) for the mapping table |
| `VNA_AVG_MIN` / `VNA_AVG_MAX` | `1` / `25` | Allowed averaging count range |
| `VNA_ATTEN_MIN_SV4401A` / `VNA_ATTEN_MAX_SV4401A` | `12` / `42` | Attenuation setting range for SV4401A; at runtime, use `atten_min` / `atten_max` from `vna_get_caps()` |
| `VNA_ATTEN_MIN_SV6301A` / `VNA_ATTEN_MAX_SV6301A` | `10` / `40` | Attenuation setting range for SV6301A; at runtime, use `atten_min` / `atten_max` from `vna_get_caps()` |
| `VNA_FREQ_START/STOP/CENTER/SPAN/CW` | `0/1/2/3/4` | Frequency operation types (used by `vna_sweep_set_freq` / `vna_sweep_get_freq`) |
| `VNA_FREQ_MODE_START_STOP/CENTER_SPAN/CW` | `0/1/2` | Frequency modes (start-stop / center-span / CW) |
| `VNA_CAL_ACTION_LOAD/OPEN/SHORT/THRU` | `1<<0` ~ `1<<3` | Calibration action bit values used to interpret `vna_caps_t.cal_actions` and `vna_state_t.cal_status` |
| `VNA_EVT_CFG_CHANGED` ~ `VNA_EVT_PORT_EXT_CHANGED` | `1` ~ `9` | Event number constants; not returned through public APIs in the current version. Use subscription callbacks, `vna_meas_wait_data`, and the sequence-number fields of `vna_get_state` to detect changes |

Frequency range: `vna_caps_t` does not contain the frequency range. The range is 50 kHz ~ 4.4 GHz for SV4401A and 50 kHz ~ 6.3 GHz for SV6301A. Read the model string with `get_moudle_name()` and determine the upper limit from the model.

## 4. Configuration Application, Data Updates, and Threading Conventions

### 4.1 Configuration Submission and Application

- When any `vna_sweep_set_*` API or `vna_sweep_set_cfg` returns `VNA_OK`, it means the **configuration has been accepted and recorded**, not that it has already been applied to the next acquisition.
- The device applies a new configuration at an acquisition frame boundary. To confirm application, call `vna_sweep_wait_applied(timeout_ms)`, or compare `cfg_gen` with `applied_cfg_gen` from `vna_get_state()`.
- Configuration getter APIs return the most recently submitted configuration values, including submissions that have not yet taken effect.
- While sweeping is paused (`running = 0`), configuration is still applied quickly in the background. A single measurement (`vna_meas_trigger_single`) can also complete one measurement frame while sweeping is paused.

### 4.2 Data Publication and Notification

- Each time the device completes a valid acquisition frame, it publishes a new set of data and increments `data_seq`.
- Use either or both notification methods:
  - Full-frame subscription callback: receive a view of one frame in the callback registered with `vna_meas_subscribe_data`;
  - Wait API: call `vna_meas_wait_data` from an application thread to wait for publication of the next frame.
- The wait API only reports that a new frame has been published. The `data` argument of the full-frame subscription callback provides read-only views of the frequency and S11/S21 base measured data (`points` points) for that frame, valid only during the callback. For expanded data or multiple columns from the same frame, use `vna_data_copy_snapshot` in [Measurement and Data](measurement-and-data.md). Individual columns can also be read with `vna_data_get_info`, `vna_data_copy_freq`, `vna_data_copy_measured`, and `vna_data_get_complex` (all expanded data; separate calls may span frames).
- If application processing is slow, publication of multiple frames may be coalesced into one notification. To process every frame, count frames in the callback or compare `data_seq`.

### 4.3 Thread and Callback Restrictions

1. Standard APIs should be called from task/thread context. Do not call them from interrupt service routines.
2. Full-frame and per-point data subscription callbacks run in the device acquisition context and must be short and fast: only count, set flags, or copy small amounts of data. Do not call LVGL, print, perform file operations, wait with blocking, or call any API that may acquire a lock. For the operating restrictions of each callback type, see the [Callback and Thread Reference](../running-and-loading.md#callback-and-thread-reference).
3. Calling `vna_meas_wait_data`, `vna_sweep_wait_applied`, or `vna_data_export_csv` from a full-frame data callback returns `VNA_ERR_STATE`. No VNA API may be called from a per-point callback.
4. Read-only data pointers in callback parameters (`freq_hz`, `s11`, and `s21` of `vna_data_span_t`) are valid only while the callback is executing. Copy the data immediately inside the callback if it must be retained. `user` is the same pointer passed when subscribing.
5. Setting `timeout_ms` of `vna_meas_wait_data` to `0xFFFFFFFF` means wait indefinitely. The application must be able to exit normally, so a finite timeout and an exit-condition check are recommended. `vna_sweep_wait_applied` has no special "wait forever" value; pass a finite timeout.
6. `vna_meas_wait_data`, `vna_sweep_wait_applied`, and `vna_data_export_csv` may wait or block for a long time. Do not call them while holding the LVGL mutex `mutex_lvgl`. `vna_data_export_csv` performs synchronous file I/O and must also not be called from a data callback or interrupt.
7. Unless otherwise stated in an API entry, pointer parameters must not be `NULL` (for example, `user` of subscription APIs may be `NULL`, and column arrays of `vna_data_copy_snapshot` may be `NULL` to skip those columns). Output structures are provided by the caller, and the API writes only the fields listed in each entry.
8. Use the same control thread to modify sweep configuration (`vna_sweep_set_*`, `vna_sweep_set_cfg`) and trigger single measurements (`vna_meas_trigger_single`), preventing configurations from overwriting one another and avoiding ambiguity over which single request is being observed.

## 5. Version, State, and Capability Queries

### vna_api_version

Reads the standard API version.

**Signature**

```c
int vna_api_version(uint32_t *version);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `version` | Output | Receives the current standard API version, which is `VNA_API_VERSION` (currently `0x00010001`) |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `version` is `NULL` |

**Usage Restrictions and Notes**

- This API does not depend on acquisition state and can be called at any time during application initialization.
- The version is encoded as a 16-bit major version plus a 16-bit minor version. For example, `0x00010001` means major version 1 and minor version 1.

**Example**

```c
#include "vna_sdk.h"

void example_vna_api_version(void)
{
    uint32_t version = 0;
    int rc = vna_api_version(&version);
    if (rc == VNA_OK) {
        rt_kprintf("api version: %u.%u\n",
                   (unsigned int)(version >> 16),
                   (unsigned int)(version & 0xFFFFu));
    } else {
        rt_kprintf("vna_api_version failed: %d\n", rc);
    }
}
```

### vna_get_state

Reads a snapshot of the current operating state.

**Signature**

```c
int vna_get_state(vna_state_t *state);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `state` | Output | Receives the operating-state snapshot; see Section 3.3 for field meanings |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `state` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- This API reads the run control, single-request state, configuration sequence number, data sequence number, point count, and frequencies in one operation, making it suitable for polling from an application thread.
- `single_pending` becomes 1 after a single-measurement request is submitted and is cleared to 0 when that acquisition ends; it is also cleared on failure. It can be queried repeatedly while a single measurement is in progress.
- `data_seq` equal to 0 means that no measurement data has been published since the device started.
- Do not call this API from an interrupt or data callback.

**Example**

```c
#include "vna_sdk.h"

void example_vna_get_state(void)
{
    vna_state_t st;
    int rc = vna_get_state(&st);
    if (rc == VNA_OK) {
        rt_kprintf("running=%u single_pending=%u points=%u\n",
                   (unsigned int)st.running,
                   (unsigned int)st.single_pending,
                   (unsigned int)st.points);
        rt_kprintf("cfg_gen=%u applied_cfg_gen=%u data_seq=%u\n",
                   (unsigned int)st.cfg_gen,
                   (unsigned int)st.applied_cfg_gen,
                   (unsigned int)st.data_seq);
    } else {
        rt_kprintf("vna_get_state failed: %d\n", rc);
    }
}
```

### vna_get_caps

Reads the capability ranges of the current device.

**Signature**

```c
int vna_get_caps(vna_caps_t *caps);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `caps` | Output | Receives capability information; see Section 3.2 for field meanings |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `caps` is `NULL` |

**Usage Restrictions and Notes**

- When writing a program, query `points_min`, `points_max`, `atten_min`, and `atten_max` first rather than hard-coding values beyond the device's capabilities.
- `vna_caps_t` does not contain the frequency range; see the end of Section 3.4 for frequency ranges. Read `atten_min` / `atten_max` for the attenuation setting range.
- `cal_actions` is a bitmap. Use `(caps.cal_actions & VNA_CAL_ACTION_OPEN) != 0` to determine whether a calibration action is supported.

**Example**

```c
#include "vna_sdk.h"

void example_vna_get_caps(void)
{
    vna_caps_t caps;
    int rc = vna_get_caps(&caps);
    if (rc == VNA_OK) {
        rt_kprintf("points %u..%u atten %u..%u traces=%u markers=%u\n",
                   (unsigned int)caps.points_min, (unsigned int)caps.points_max,
                   (unsigned int)caps.atten_min, (unsigned int)caps.atten_max,
                   (unsigned int)caps.traces_max, (unsigned int)caps.markers_max);
    } else {
        rt_kprintf("vna_get_caps failed: %d\n", rc);
    }
}
```

### get_moudle_name

Reads the model name string of the current device.

**Signature**

```c
void get_moudle_name(char *buf);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `buf` | Output | Caller-provided character buffer; receives the device model name terminated by `\0` and must be at least 8 bytes |

**Return Values and Error Codes**

No return value. No operation is performed if the parameter is `NULL`.

**Usage Restrictions and Notes**

- The current firmware writes the device model string; other firmware or builds may write `"UNKNOWN"`.
- The buffer must be at least 8 bytes (7 characters plus the terminator); using `char model[16]` or larger is recommended.
- The function name is spelled `get_moudle_name` (moudle); use the same spelling as the header file when calling it.

**Example**

```c
#include "vna_sdk.h"

void example_get_moudle_name(void)
{
    char model[16];
    model[0] = '\0';
    get_moudle_name(model);
    rt_kprintf("model: %s\n", model);
}
```

### app_get_sn

Reads the device serial number string.

**Signature**

```c
int app_get_sn(char *buf, int len);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `buf` | Output | Caller-provided character buffer; on success, receives the serial number terminated by `\0` |
| `len` | Input | Total buffer size in bytes; at least 15 bytes |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `1` | Read succeeded |
| `0` | Invalid parameters (`buf` is `NULL` or `len < 15`), or the read failed / serial-number data is invalid; a valid buffer is set to an empty string |

**Usage Restrictions and Notes**

- The serial number contains 14 characters (format `1V...`), so at least 15 bytes are required including the terminator; a buffer of 32 bytes or larger is recommended.
- Reading the serial number through this API takes a relatively long time. Read it once at startup and save it; do not call the API in high-frequency loops or callbacks.
- The accompanying firmware returns 0 for buffers smaller than 15 bytes. If a valid pointer and positive length are provided, an empty string is written on failure. Earlier builds may truncate the serial number and still return 1, so always provide sufficient space.

**Example**

```c
#include "vna_sdk.h"

void example_app_get_sn(void)
{
    char sn[32];
    if (app_get_sn(sn, (int)sizeof(sn)) == 1) {
        rt_kprintf("sn: %s\n", sn);
    } else {
        rt_kprintf("read serial number failed\n");
    }
}
```
