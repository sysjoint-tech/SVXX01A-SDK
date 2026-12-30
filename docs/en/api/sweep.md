# Sweep

> [中文版](../../api/扫描.md)

> **Example Usage**　Except for complete applications containing `main()`, all code below consists of API snippets. Place the required functions in your own application, call them from an appropriate thread, and add initialization, error handling, and exit cleanup. For applications that can be built independently, see the [examples directory](../../../examples/README.md).

This document describes APIs related to sweep configuration: sweep point count, frequency (start-stop / center-span / CW), intermediate frequency bandwidth (IFBW), averaging count, attenuation setting, sweep run control, and waiting for configuration application.

All sweep configuration APIs are declared in `vna/vna_std.h`; include `vna_sdk.h` to use them. First read [Common and Conventions](common-and-conventions.md) for common error codes, common types, and threading conventions.

Calling context: call all `vna_sweep_*` APIs from an application thread, not from an interrupt or data callback. `vna_sweep_wait_applied()` blocks; do not call it while holding `mutex_lvgl`.

## 1. Usage Overview

A complete sweep configuration procedure typically consists of the following steps:

1. Read the current complete configuration with `vna_sweep_get_cfg()` (recommended), or call individual `vna_sweep_get_*` / `vna_sweep_set_*` APIs as needed.
2. Modify and submit the configuration:
   - To change multiple parameters, modify the structure and call `vna_sweep_set_cfg()` to validate all parameters and apply them in one operation;
   - To change a single parameter, directly call the corresponding `vna_sweep_set_*` API.
3. When sweep configuration is modified, the device aborts sweep frames whose configuration is outdated and applies the new settings before the next frame starts. When chart refresh on the main UI is enabled and visible, the new settings are displayed synchronously (see `app_chart_set_refresh_enable()` for the refresh control). Per-point callbacks that have already been issued are not revoked.
4. A setter returning `VNA_OK` only indicates that the configuration has been accepted. Call `vna_sweep_wait_applied(timeout_ms)` when you must ensure that it has been applied.
5. Enable continuous sweeping with `vna_sweep_set_run(1)` (`0` pauses). For single measurements, see [Measurement and Data](measurement-and-data.md).
6. The device does not automatically restore sweep configuration. Save the original configuration with `vna_sweep_get_cfg()` before modifying it, and write it back with `vna_sweep_set_cfg()` and wait for application before exiting.

**Configuration Parameter Quick Reference:**

| Parameter | Allowed Range | Corresponding APIs |
|---|---|---|
| Sweep point count | 101 ~ 1001 | `vna_sweep_get_points` / `vna_sweep_set_points` or `vna_sweep_set_cfg` |
| Frequency range | SV4401A: 50 kHz ~ 4.4 GHz; SV6301A: 50 kHz ~ 6.3 GHz (`set_cfg` returns `VNA_ERR_RANGE` for out-of-range values; `set_freq` returns `VNA_ERR_RANGE` for an out-of-range center frequency; other modes clamp to their ranges) | `vna_sweep_get_freq` / `vna_sweep_set_freq` / `vna_sweep_set_cfg` |
| IFBW setting | `VNA_IFBW_MIN` ~ `VNA_IFBW_MAX` (0 ~ 6, `VNA_IFBW_COUNT` = 7 settings in total) | `vna_sweep_get_ifbw` / `vna_sweep_set_ifbw` |
| Averaging count | 1 ~ 25 | `vna_sweep_get_avg` / `vna_sweep_set_avg` |
| Attenuation setting | Subject to actual device capabilities (read `atten_min` / `atten_max` from `vna_get_caps()`) | `vna_sweep_get_atten` / `vna_sweep_set_atten` |
| Sweep run control | 0 (paused) / 1 (continuous sweep) | `vna_sweep_get_run` / `vna_sweep_set_run` |

**Frequency range:** `vna_caps_t` does not contain the frequency range. The range is 50 kHz ~ 4.4 GHz for SV4401A and 50 kHz ~ 6.3 GHz for SV6301A. Read the model string with `get_moudle_name()` (buffer of at least 8 bytes) and determine the upper limit from the model. `vna_sweep_set_cfg()` returns `VNA_ERR_RANGE` for out-of-range values. `vna_sweep_set_freq()` reports an error for an out-of-range center frequency; other modes clamp to their respective ranges.

**IFBW settings and corresponding bandwidths (setting constants are defined in `vna/vna_std.h`):**

| Setting | Constant | Bandwidth |
|---:|---|---:|
| 0 | `VNA_IFBW_12_5KHZ` | 12.5 kHz |
| 1 | `VNA_IFBW_6_25KHZ` | 6.25 kHz |
| 2 | `VNA_IFBW_3_12KHZ` | 3.12 kHz |
| 3 | `VNA_IFBW_1KHZ` | 1 kHz |
| 4 | `VNA_IFBW_300HZ` | 300 Hz |
| 5 | `VNA_IFBW_100HZ` | 100 Hz |
| 6 | `VNA_IFBW_30HZ` | 30 Hz |

**Frequency operation types (`mode` parameter of `vna_sweep_get_freq` / `vna_sweep_set_freq`):**

| Constant | Value | Meaning |
|---|---:|---|
| `VNA_FREQ_START` | 0 | Start frequency |
| `VNA_FREQ_STOP` | 1 | Stop frequency |
| `VNA_FREQ_CENTER` | 2 | Center frequency (switches to center-span mode) |
| `VNA_FREQ_SPAN` | 3 | Sweep span (switches to center-span mode) |
| `VNA_FREQ_CW` | 4 | CW frequency (switches to CW mode, with equal start and stop frequencies) |

**Frequency modes (`vna_sweep_cfg_t.freq_mode`):**

| Constant | Value | Meaning |
|---|---:|---|
| `VNA_FREQ_MODE_START_STOP` | 0 | Start-stop frequency mode |
| `VNA_FREQ_MODE_CENTER_SPAN` | 1 | Center frequency + span mode |
| `VNA_FREQ_MODE_CW` | 2 | CW mode |

**Bulk configuration structure: `vna_sweep_cfg_t`**

| Field | Type | Meaning and Constraints |
|---|---|---|
| `size` | `uint16_t` | The caller must set this to `sizeof(vna_sweep_cfg_t)` |
| `version` | `uint16_t` | The caller must set this to `VNA_SWEEP_CFG_VERSION` (currently 1) |
| `points` | `uint16_t` | Sweep point count, 101 ~ 1001 |
| `freq_mode` | `uint32_t` | `VNA_FREQ_MODE_*` (0 ~ 2) |
| `start_hz` / `stop_hz` | `uint64_t` | Start/stop frequency (Hz); must be within the device frequency range, with `start_hz <= stop_hz` |
| `ifbw_index` | `uint8_t` | IFBW setting, `VNA_IFBW_MIN` ~ `VNA_IFBW_MAX` (0 ~ 6); see the setting table for values |
| `avg_factor` | `int32_t` | Averaging count, 1 ~ 25 |
| `atten_index` | `int32_t` | Attenuation setting; the absolute value of a negative number is taken and then clamped to the actual device range |
| `run_enabled` | `uint8_t` | Sweep run control, 0 or 1 |
| `reserved[3]` | `uint8_t` | Reserved fields; set to 0 |

`start_hz` / `stop_hz` always represent the actual sweep interval; `freq_mode` only records the current frequency editing method. In center-span mode, center frequency = `(start_hz + stop_hz) / 2` and span = `stop_hz - start_hz`. CW mode requires `start_hz == stop_hz`.

## 2. API Reference

### vna_sweep_get_cfg

Reads the current complete sweep configuration.

**Signature**

```c
int vna_sweep_get_cfg(vna_sweep_cfg_t *cfg);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cfg` | Output | Receives the current configuration, with `size = sizeof(vna_sweep_cfg_t)` and `version = VNA_SWEEP_CFG_VERSION` filled in automatically |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `cfg` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The returned values are from the most recently submitted configuration and may include modifications that have not yet taken effect. To determine whether they have taken effect, call `vna_sweep_wait_applied()` or compare `applied_cfg_gen` with `cfg_gen` from `vna_get_state()` (`applied_cfg_gen >= cfg_gen` indicates application).
- Call this API before modifying the configuration, and then change only the required fields to avoid omitting other fields.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_get_cfg(void)
{
    vna_sweep_cfg_t cfg;
    int rc = vna_sweep_get_cfg(&cfg);
    if (rc == VNA_OK) {
        rt_kprintf("points=%u mode=%u ifbw=%u avg=%d atten=%d run=%u\n",
                   (unsigned int)cfg.points, (unsigned int)cfg.freq_mode,
                   (unsigned int)cfg.ifbw_index, (int)cfg.avg_factor,
                   (int)cfg.atten_index, (unsigned int)cfg.run_enabled);
    } else {
        rt_kprintf("vna_sweep_get_cfg failed: %d\n", rc);
    }
}
```

### vna_sweep_set_cfg

Submits a complete sweep configuration in one operation. Nothing is written until all fields pass validation; no configuration is modified on failure.

**Signature**

```c
int vna_sweep_set_cfg(const vna_sweep_cfg_t *cfg);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cfg` | Input | New configuration; see the `vna_sweep_cfg_t` table above for field constraints |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Configuration accepted (subsequently applied at an acquisition frame boundary) |
| `VNA_ERR_PARAM` | `cfg` is `NULL`; `size` is not equal to `sizeof(vna_sweep_cfg_t)`; `version` is not `VNA_SWEEP_CFG_VERSION`; `freq_mode` is not 0 ~ 2; `run_enabled` is not 0/1 |
| `VNA_ERR_RANGE` | `points` is not within 101 ~ 1001; `ifbw_index` > `VNA_IFBW_MAX` (6); `avg_factor` is not within 1 ~ 25; `start_hz` / `stop_hz` is outside the device frequency range, or `start_hz > stop_hz` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- Validation returns the corresponding error code as soon as it finds the first invalid item, without modifying any field.
- No range error is reported for `atten_index`: the absolute value of a negative number is taken first, and the result is then clamped to the actual device range (readable through `atten_min` / `atten_max` from `vna_get_caps()`).
- `freq_mode` is checked only for a valid enumeration value; `start_hz` / `stop_hz` are not checked for consistency with the mode. In CW mode (`VNA_FREQ_MODE_CW`), you must ensure that `start_hz == stop_hz`.
- The recommended approach is to read the current configuration with `vna_sweep_get_cfg()` and modify it, keeping `size`, `version`, and unmodified fields correct.
- After successful submission, use `vna_sweep_wait_applied()` to wait for application.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_set_cfg(void)
{
    vna_sweep_cfg_t cfg;
    if (vna_sweep_get_cfg(&cfg) != VNA_OK) {
        return;
    }
    cfg.points = 201;
    cfg.freq_mode = VNA_FREQ_MODE_START_STOP;
    cfg.start_hz = 1000000ULL;
    cfg.stop_hz = 100000000ULL;
    cfg.ifbw_index = VNA_IFBW_6_25KHZ;
    cfg.avg_factor = 4;
    cfg.atten_index = 20;
    cfg.run_enabled = 1;
    if (vna_sweep_set_cfg(&cfg) == VNA_OK) {
        (void)vna_sweep_wait_applied(1000);
    }
}
```

### vna_sweep_get_points

Reads the current sweep point count.

**Signature**

```c
int vna_sweep_get_points(uint16_t *points);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `points` | Output | Receives the current sweep point count |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `points` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The returned value is the most recently submitted point count. The previous frame currently being acquired may still use the old point count; wait for application before calculating indices based on the new point count.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_get_points(void)
{
    uint16_t points = 0;
    if (vna_sweep_get_points(&points) == VNA_OK) {
        rt_kprintf("points=%u\n", (unsigned int)points);
    }
}
```

### vna_sweep_set_points

Sets the sweep point count.

**Signature**

```c
int vna_sweep_set_points(uint16_t points);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `points` | Input | Sweep point count; allowed range: 101 ~ 1001 |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Configuration accepted (applied at an acquisition frame boundary) |
| `VNA_ERR_RANGE` | `points` is less than 101 or greater than 1001 |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- A point-count change rebuilds the frequency data when the configuration takes effect; the next acquisition frame is delivered with the new point count.
- Changing the point count does not reset the averaging accumulation state. Call `vna_sweep_reset_avg()` when averaging must restart.
- If changing the point count together with frequency, submit them together with `vna_sweep_set_cfg()`, or call `vna_sweep_wait_applied()` after modification.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_set_points(void)
{
    int rc = vna_sweep_set_points(201);
    if (rc == VNA_OK) {
        rc = vna_sweep_wait_applied(1000);
    }
    rt_kprintf("set points rc=%d\n", rc);
}
```

### vna_sweep_get_freq

Reads the current frequency parameter by operation type.

**Signature**

```c
int vna_sweep_get_freq(int mode, uint64_t *hz);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `mode` | Input | `VNA_FREQ_START` (start), `VNA_FREQ_STOP` (stop), `VNA_FREQ_CENTER` (center), `VNA_FREQ_SPAN` (span), `VNA_FREQ_CW` (CW) |
| `hz` | Output | Receives the corresponding frequency/span value in Hz |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `hz` is `NULL`, or `mode` is not within 0 ~ 4 |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- Center frequency is calculated as `(start_hz + stop_hz) / 2`, and span as `stop_hz - start_hz`.
- In CW mode (`start_hz == stop_hz`), reading `VNA_FREQ_START`, `VNA_FREQ_STOP`, `VNA_FREQ_CENTER`, or `VNA_FREQ_CW` returns that frequency, and `VNA_FREQ_SPAN` is 0.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_get_freq(void)
{
    uint64_t start_hz = 0;
    uint64_t stop_hz = 0;
    if (vna_sweep_get_freq(VNA_FREQ_START, &start_hz) == VNA_OK &&
        vna_sweep_get_freq(VNA_FREQ_STOP, &stop_hz) == VNA_OK) {
        rt_kprintf("start=%u kHz stop=%u kHz\n",
                   (unsigned int)(start_hz / 1000ULL),
                   (unsigned int)(stop_hz / 1000ULL));
    }
}
```

### vna_sweep_set_freq

Sets frequency by operation type. Except for `VNA_FREQ_CENTER`, values outside the device frequency range are clamped automatically.

**Signature**

```c
int vna_sweep_set_freq(int mode, uint64_t hz);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `mode` | Input | `VNA_FREQ_START`, `VNA_FREQ_STOP`, `VNA_FREQ_CENTER`, `VNA_FREQ_SPAN`, `VNA_FREQ_CW` |
| `hz` | Input | Target frequency or span in Hz |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Configuration accepted (applied at an acquisition frame boundary) |
| `VNA_ERR_PARAM` | `mode` is not within 0 ~ 4 |
| `VNA_ERR_RANGE` | `VNA_FREQ_CENTER` is outside the frequency range of the current model; no configuration was submitted |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- Behavior of each mode (see "Frequency range" above for device upper limits):
  - `VNA_FREQ_START`: switches to start-stop mode; the input is clamped to `[50 kHz, device frequency upper limit]`. If the new start frequency is higher than the current stop frequency, the stop frequency is raised to equal the start frequency.
  - `VNA_FREQ_STOP`: switches to start-stop mode; the input is clamped to `[50 kHz, device frequency upper limit]`. If the new stop frequency is lower than the current start frequency, the start frequency is lowered to equal the stop frequency.
  - `VNA_FREQ_CENTER`: switches to center-span mode; attempts to preserve the current span, reducing the span if necessary to keep the interval within range. **The center frequency should be within range**: an out-of-range center frequency returns `VNA_ERR_RANGE` and leaves the original configuration unchanged. If uncertain, use `vna_sweep_set_cfg()` to set the start and stop frequencies instead.
  - `VNA_FREQ_SPAN`: switches to center-span mode; the span is clamped to `[1 kHz, maximum span]`, and the center frequency is shifted automatically to keep the interval within range.
  - `VNA_FREQ_CW`: switches to CW mode; the frequency is clamped to `[50 kHz, device frequency upper limit]`, and start frequency = stop frequency = that value.
- Frequencies are calculated in integer Hz. For an odd span, the center frequency is the floor of the mean of the two endpoints, and the stop frequency exceeds the start frequency by the full specified span. For example, with a center of 1,000,000 Hz and a span of 1,001 Hz, the endpoints are 999,500 and 1,000,501 Hz.
- When switching frequency bands, submit both endpoint frequencies at once with `vna_sweep_set_cfg()` to avoid an intermediate state changing the other endpoint.
- After a successful return, call `vna_sweep_wait_applied()` when needed to wait for application.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_set_freq(void)
{
    /* Set 1 MHz ~ 100 MHz: set stop first, then start, to avoid out-of-range adjustment in the intermediate state. */
    (void)vna_sweep_set_freq(VNA_FREQ_STOP, 100000000ULL);
    int rc = vna_sweep_set_freq(VNA_FREQ_START, 1000000ULL);
    if (rc == VNA_OK) {
        rc = vna_sweep_wait_applied(1000);
    }
    rt_kprintf("set freq rc=%d\n", rc);
}
```

### vna_sweep_get_ifbw

Reads the current intermediate frequency bandwidth (IFBW) setting.

**Signature**

```c
int vna_sweep_get_ifbw(uint8_t *ifbw);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `ifbw` | Output | Receives the current setting index (`VNA_IFBW_MIN` ~ `VNA_IFBW_MAX`, 0 ~ 6) |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `ifbw` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The returned value is a setting index, not a value in Hz. See the quick-reference table for the mapping between settings and bandwidths.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_get_ifbw(void)
{
    uint8_t ifbw = VNA_IFBW_MIN;
    if (vna_sweep_get_ifbw(&ifbw) == VNA_OK) {
        rt_kprintf("ifbw index=%u\n", (unsigned int)ifbw);
    }
}
```

### vna_sweep_set_ifbw

Sets the intermediate frequency bandwidth (IFBW) setting.

**Signature**

```c
int vna_sweep_set_ifbw(uint8_t ifbw);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `ifbw` | Input | Setting index, `VNA_IFBW_MIN` ~ `VNA_IFBW_MAX` (0 ~ 6); `VNA_IFBW_*` setting constants may be used |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Configuration accepted (applied at an acquisition frame boundary) |
| `VNA_ERR_RANGE` | `ifbw` is greater than `VNA_IFBW_MAX` (6) |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- A lower setting provides a wider bandwidth and faster sweep, but more noise; setting `VNA_IFBW_30HZ` (6, 30 Hz) is the slowest.
- Changing the bandwidth does not reset the averaging accumulation state. Call `vna_sweep_reset_avg()` when averaging must restart.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_set_ifbw(void)
{
    int rc = vna_sweep_set_ifbw(VNA_IFBW_6_25KHZ);
    if (rc == VNA_OK) {
        rc = vna_sweep_wait_applied(1000);
    }
    rt_kprintf("set ifbw rc=%d\n", rc);
}
```

### vna_sweep_get_avg

Reads the current averaging count.

**Signature**

```c
int vna_sweep_get_avg(int *avg);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `avg` | Output | Receives the current averaging count (1 ~ 25) |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `avg` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The returned value is the configured averaging count, not the averaging progress accumulated for the current frame.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_get_avg(void)
{
    int avg = 0;
    if (vna_sweep_get_avg(&avg) == VNA_OK) {
        rt_kprintf("avg=%d\n", avg);
    }
}
```

### vna_sweep_set_avg

Sets the averaging count and resets the current averaging accumulation state.

**Signature**

```c
int vna_sweep_set_avg(int avg);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `avg` | Input | Averaging count, 1 ~ 25 |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Configuration accepted (applied at an acquisition frame boundary) |
| `VNA_ERR_RANGE` | `avg` is less than 1 or greater than 25 |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- Successful submission requests a reset of averaging accumulation; the next acquisition restarts accumulation.
- If frequency or point count is modified at the same time, call `vna_sweep_reset_avg()` separately after the configuration takes effect to ensure that averaging restarts from the new configuration.
- An averaging count of 1 disables averaging, and each frame is output directly.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_set_avg(void)
{
    int rc = vna_sweep_set_avg(4);
    if (rc == VNA_OK) {
        rc = vna_sweep_wait_applied(1000);
    }
    rt_kprintf("set avg rc=%d\n", rc);
}
```

### vna_sweep_reset_avg

Clears the current averaging accumulation state and restarts averaging.

**Signature**

```c
int vna_sweep_reset_avg(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Reset request accepted |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- Only the accumulation state is reset; the averaging count setting is not modified.
- The reset takes effect at the next acquisition frame boundary; use `vna_sweep_wait_applied()` for confirmation if needed.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_reset_avg(void)
{
    int rc = vna_sweep_reset_avg();
    rt_kprintf("reset avg rc=%d\n", rc);
}
```

### vna_sweep_get_atten

Reads the current attenuation setting.

**Signature**

```c
int vna_sweep_get_atten(int *atten);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `atten` | Output | Receives the current attenuation setting (positive value; range subject to actual device capabilities and readable through `vna_get_caps()`) |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `atten` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The returned value is the attenuation setting, corresponding to the power setting `-atten` dBm displayed on the device UI (for example, a return value of 12 corresponds to -12 dBm on the UI).
- The actual range is determined by `atten_min` / `atten_max` from `vna_get_caps()`.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_get_atten(void)
{
    int atten = 0;
    if (vna_sweep_get_atten(&atten) == VNA_OK) {
        rt_kprintf("atten=%d\n", atten);
    }
}
```

### vna_sweep_set_atten

Sets the attenuation setting.

**Signature**

```c
int vna_sweep_set_atten(int atten);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `atten` | Input | Attenuation setting; the absolute value of a negative value is taken first, and the result is then clamped to the actual device range |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Configuration accepted (applied at an acquisition frame boundary) |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- This API does not report an error for an out-of-range value; instead, it automatically clamps the value to the actual device range (readable through `atten_min` / `atten_max` from `vna_get_caps()`). For example, passing -20 or 20 both specify 20, and passing 5 is clamped to the lower limit.
- `vna_sweep_get_atten()` returns the clamped configuration value. Call `vna_sweep_wait_applied()` when application must be confirmed.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_set_atten(void)
{
    int rc = vna_sweep_set_atten(20);
    if (rc == VNA_OK)
        rc = vna_sweep_wait_applied(1000);
    if (rc == VNA_OK) {
        int actual = 0;
        (void)vna_sweep_get_atten(&actual);
        rt_kprintf("atten set to %d\n", actual);
    }
}
```

### vna_sweep_get_run

Reads the continuous-sweep run control.

**Signature**

```c
int vna_sweep_get_run(int *running);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `running` | Output | Receives the run state: 1 continuous sweep enabled, 0 paused |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `running` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The returned value is the most recently submitted run-control configuration. To determine whether it has taken effect, compare `applied_cfg_gen` with `cfg_gen` from `vna_get_state()` (`applied_cfg_gen >= cfg_gen` indicates application).

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_get_run(void)
{
    int running = 0;
    if (vna_sweep_get_run(&running) == VNA_OK) {
        rt_kprintf("running=%d\n", running);
    }
}
```

### vna_sweep_set_run

Enables or pauses continuous sweeping.

**Signature**

```c
int vna_sweep_set_run(int running);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `running` | Input | 1 = enable continuous sweeping; 0 = pause continuous sweeping |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Configuration accepted (applied at an acquisition frame boundary) |
| `VNA_ERR_PARAM` | `running` is not 0 or 1 |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- After continuous sweeping is paused (`0`), `vna_meas_trigger_single()` can still trigger a single-measurement frame.
- To read data statically, pause continuous sweeping first and then read the most recent frame.
- This API modifies only the sweep run control and does not change other sweep configuration.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_set_run(void)
{
    int rc = vna_sweep_set_run(1);
    if (rc == VNA_OK) {
        rc = vna_sweep_wait_applied(1000);
    }
    rt_kprintf("set run rc=%d\n", rc);
}
```

### vna_sweep_wait_applied

Waits for the most recently submitted sweep configuration to take effect.

**Signature**

```c
int vna_sweep_wait_applied(uint32_t timeout_ms);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `timeout_ms` | Input | Maximum wait time in milliseconds; there is no special "wait forever" value, so pass a finite value |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | The most recently submitted configuration has taken effect |
| `VNA_ERR_TIMEOUT` | The configuration did not take effect within `timeout_ms` |
| `VNA_ERR_STATE` | Called from a data callback or interrupt context, or the device has not finished initialization |

**Usage Restrictions and Notes**

- This API waits for the latest configuration sequence number submitted at the time of the call. While continuous sweeping is running, the configuration is applied when the next frame starts and marked as applied when that frame ends.
- While sweeping is paused, the configuration is applied quickly in the background and marked as applied directly, without producing a new data frame.
- When `timeout_ms = 0`, the current state is checked only once: `VNA_OK` is returned if the configuration has already taken effect; otherwise, `VNA_ERR_TIMEOUT` is returned immediately.
- Do not call this API from a data callback, per-point callback, or interrupt.

**Example**

```c
#include "vna_sdk.h"

void example_vna_sweep_wait_applied(void)
{
    if (vna_sweep_set_points(301) == VNA_OK) {
        int rc = vna_sweep_wait_applied(1000);
        if (rc == VNA_OK) {
            rt_kprintf("configuration applied\n");
        } else {
            rt_kprintf("wait applied failed: %d\n", rc);
        }
    }
}
```

## 3. Comprehensive Example

The following program configures the sweep for 1 MHz ~ 100 MHz, 201 points, IFBW setting `VNA_IFBW_6_25KHZ` (1, 6.25 kHz), averaging count 4, and attenuation setting 20, then enables continuous sweeping:

```c
#include "vna_sdk.h"

void example_sweep_full_setup(void)
{
    vna_sweep_cfg_t cfg;
    if (vna_sweep_get_cfg(&cfg) != VNA_OK) {
        return;
    }
    cfg.points = 201;
    cfg.freq_mode = VNA_FREQ_MODE_START_STOP;
    cfg.start_hz = 1000000ULL;
    cfg.stop_hz = 100000000ULL;
    cfg.ifbw_index = VNA_IFBW_6_25KHZ;
    cfg.avg_factor = 4;
    cfg.atten_index = 20;
    cfg.run_enabled = 1;
    if (vna_sweep_set_cfg(&cfg) != VNA_OK) {
        rt_kprintf("configure failed\n");
        return;
    }
    if (vna_sweep_wait_applied(1000) != VNA_OK) {
        rt_kprintf("apply timeout\n");
    }
}
```
