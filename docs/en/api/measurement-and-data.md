# Measurement and Data

> [中文版](../../api/测量与数据.md)

> **Example Usage**　Except for complete applications containing `main()`, all code below consists of API snippets. Place the required functions in your own application, call them from an appropriate thread, and add initialization, error handling, and exit cleanup. For applications that can be built independently, see the [examples directory](../../../examples/README.md).

This document describes measurement triggering, data subscription and waiting, measurement data reads, and read-only global arrays for expanded data. For CSV export and Touchstone file import, see [Data Files](data-files.md).

APIs are declared in `vna/vna_std.h` (standard APIs) and `vna/vna_api.h` (expanded-data global arrays); include `vna_sdk.h` to use all of them. First read [Common and Conventions](common-and-conventions.md) for common error codes, common types, and threading conventions; see [Sweep](sweep.md) for sweep configuration.

## 1. Usage Overview

First determine whether you need per-point processing or complete frames. Both subscription types can be used simultaneously, and their handles must be stored separately.

```text
Acquire each frequency point ──→ Per-point callback → Record point value or count
      ↓
Publish complete frame ────────→ Full-frame callback → Read base data and copy a small amount if needed
      └───────→ Full-frame notification → Application-thread wait succeeds → Copy latest frame snapshot (expanded data)
```

| Goal | Create Subscription | How the Application Thread Obtains Data |
|---|---|---|
| Process each frequency point as it arrives | `vna_meas_subscribe_point()` | Use the data saved by the per-point callback. A per-point handle can only be used for unsubscription; passing it to `vna_meas_wait_data()` returns `VNA_ERR_PARAM`. |
| Wait for a complete frame | `vna_meas_subscribe_data()` | Call `vna_meas_wait_data()` with the full-frame handle, then call `vna_data_copy_snapshot()` as needed after success. |
| Process per-point data and wait for complete frames at the same time | Create one subscription of each type | Wait only with the full-frame handle, and unsubscribe from each separately on exit. |

**Single-Measurement Procedure**

1. Save the original sweep state, pause continuous sweeping, [configure sweep parameters](sweep.md) as needed, and confirm application with `vna_sweep_wait_applied()`.
2. Create a full-frame subscription in the same control thread, record the current `data_seq` and `cfg_gen`, and confirm that sweeping is paused and the configuration has taken effect. Create a separate per-point subscription if per-point data is needed.
3. Call `vna_meas_trigger_single()`. Only after the request succeeds, wait for notification with the full-frame handle and a finite timeout.
4. After the wait succeeds, copy a snapshot and confirm that `data_seq` has changed and `cfg_gen` matches the expected value. Notifications are coalesced, and the snapshot contains the latest frame at the time of the call. When multiple threads control sweeping simultaneously, a notification alone cannot determine which request produced the result.
5. On success, failure, or cancellation, release all created subscriptions from the application thread and restore the original sweep settings as needed. Ensure that any executing callbacks no longer access related resources before releasing those resources.

No explicit trigger is needed during continuous sweeping. If you only need to read the most recently published snapshot, call `vna_data_copy_snapshot()` directly without subscribing.

**Two Types of Data:**

| Data | Source of Point Count | Acquisition Method | Description |
|---|---|---|---|
| Base measured data | `vna_data_info_t.points` / callback `vna_data_span_t.points` | Full-frame subscription callback `vna_data_span_t` | Frequency points actually acquired, containing the point count of the current sweep settings |
| Expanded data | `vna_data_info_t.expanded_points` | `vna_data_copy_snapshot`, `vna_data_copy_freq`, `vna_data_copy_measured`, `vna_data_get_complex` | Adds interpolated points such as markers to the base measured data; point count does not exceed `SWEEP_POINTS + MARKES_MAX` (1009) |

**Data channels:** `channel` parameter `0` indicates S11, and `1` indicates S21. A complex value is represented by two `float` values: `[0]` is the real part, and `[1]` is the imaginary part.

**Subscription Count and Lifecycle:**

- All applications share 8 subscription slots (full-frame and per-point subscriptions combined); subscription APIs return `VNA_ERR_NOMEM` when all slots are in use.
- Subscription APIs write out subscription handles. Values greater than 0 are valid; `0` indicates an invalid handle or creation failure.
- The system automatically cleans up subscriptions created by an application when it exits. Long-running applications should explicitly call `vna_meas_unsubscribe()` before exiting to release their slots.
- Per-point subscriptions significantly increase the work required for each frame; unsubscribe promptly when they are no longer needed.

**Callback Restrictions (Important):**

- Both full-frame and per-point callbacks run in the device acquisition context and must be short and fast: only count, set flags, or copy small amounts of data.
- Do not call LVGL, printing functions such as `rt_kprintf`, file operations, blocking waits, or any API that may acquire a lock from a callback.
- Calling `vna_meas_wait_data`, `vna_sweep_wait_applied`, or `vna_data_export_csv` from a full-frame callback returns `VNA_ERR_STATE`. No VNA API may be called from a per-point callback.
- To read measured data across threads, use a snapshot; do not use wait notifications as a synchronization mechanism for completion of callback work. Array pointers in callback parameters are valid only while the callback is executing; copy them immediately into your own buffers if they must be retained.
- Measurement data read APIs (`vna_data_*`) must be called from an application thread, not from an interrupt or callback.

## 2. Related Types

### `vna_data_span_t`

Read-only data view received by a full-frame subscription callback:

| Field | Type | Meaning |
|---|---|---|
| `seq` | `uint32_t` | Frame sequence number, corresponding to `vna_data_info_t.data_seq` |
| `cfg_gen` | `uint32_t` | Configuration sequence number used when this frame was acquired |
| `points` | `uint16_t` | Number of base measured data points in this frame |
| `reserved` | `uint16_t` | Reserved field; currently the expanded-data point count, which generally does not need to be read |
| `start_hz` / `stop_hz` | `uint64_t` | Start/stop frequency of this frame (Hz) |
| `freq_hz` | `const uint64_t *` | Base measured data frequency array of length `points`, in Hz |
| `s11` | `const float (*)[2]` | Base measured data S11 complex values, length `points` |
| `s21` | `const float (*)[2]` | Base measured data S21 complex values, length `points` |

### `vna_data_info_t`

Metadata for the most recent data frame, populated by `vna_data_get_info()`:

| Field | Type | Meaning |
|---|---|---|
| `data_seq` | `uint32_t` | Most recently published frame sequence number; 0 if no data has been published |
| `cfg_gen` | `uint32_t` | Configuration sequence number used for this frame |
| `points` | `uint16_t` | Number of base measured data points |
| `expanded_points` | `uint16_t` | Number of expanded data points |
| `measured_points` | `uint32_t` | Number of measured points; currently equal to `points` |
| `start_hz` / `stop_hz` | `uint64_t` | First/last frequency of the base measured data (Hz) |

### Callback and Handle Types

```c
typedef int vna_sub_t; /* Subscription handle; 0 is considered invalid */

typedef void (*vna_data_cb_t)(const vna_data_span_t *data, void *user);

typedef void (*vna_point_cb_t)(uint32_t index, uint32_t points,
                               float s11_re, float s11_im,
                               float s21_re, float s21_im, void *user);
```

`user` is the same pointer passed when subscribing. It is passed through to the callback and can be used to distinguish subscribers.

## 3. API Reference

The only complete entries for data-file-related APIs (`vna_data_export_csv`, `s1p_decoder`, `s2p_decoder`) are in [Data Files](data-files.md).

### vna_meas_trigger_single

Asynchronously requests one single measurement.

A successful trigger clears old notifications for full-frame subscriptions created by the current thread; subscriptions of other threads are unaffected. `VNA_ERR_BUSY` does not clear any notifications. A successful wait only indicates that data has been published; `single_pending` may also be cleared because acquisition failed. Use exclusive measurement control for single acquisition, and verify the new frame and configuration as shown in the example below. With multiple concurrent controllers, the API has no identifier that can prove request ownership.

**Signature**

```c
int vna_meas_trigger_single(void);
```

**Parameters**

No parameters.

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Request accepted; the device will complete one acquisition and publish data in the next frame |
| `VNA_ERR_BUSY` | A single-measurement request is already pending |
| `VNA_ERR_STATE` | The device has not finished initialization, or the API was called from interrupt context |

**Usage Restrictions and Notes**

- This API returns immediately and does not wait for measurement completion. Obtain the result through a subscription callback or `vna_meas_wait_data()`.
- A single measurement can acquire one frame while continuous sweeping is paused (`running = 0`). It also completes one frame while continuous sweeping is enabled, but processing may be coalesced with continuous frames.
- When a request succeeds, the firmware clears unconsumed notifications in **all full-frame subscriptions created by the calling thread**, without affecting subscriptions created by other threads. Old notifications are not cleared when `VNA_ERR_BUSY` is returned. Subscribe, trigger, and wait in the same thread.
- Repeated calls before the single request completes return `VNA_ERR_BUSY`. Check `single_pending` from `vna_get_state()` for its state.
- Triggering is also possible without a subscription. In that case, poll `vna_get_state()` or `data_seq` from `vna_data_get_info()` to determine whether a new frame has been produced. Subscribing to full-frame data and waiting with `vna_meas_wait_data()` is recommended.

**Example**

```c
#include "vna_sdk.h"

static void on_frame(const vna_data_span_t *data, void *user)
{
    (void)data;
    (void)user;
}

int example_vna_meas_trigger_single(void)
{
    vna_state_t before;
    vna_data_info_t frame;
    int running;
    vna_sub_t sub = 0;
    int rc = vna_sweep_get_run(&running);
    if (rc != VNA_OK)
        return rc;
    rc = vna_sweep_set_run(0);
    if (rc == VNA_OK)
        rc = vna_sweep_wait_applied(3000);
    if (rc == VNA_OK)
        rc = vna_meas_subscribe_data(on_frame, RT_NULL, 0, &sub);
    if (rc == VNA_OK)
        rc = vna_get_state(&before);
    if (rc == VNA_OK && (before.running || before.cfg_gen != before.applied_cfg_gen))
        rc = VNA_ERR_BUSY;
    if (rc == VNA_OK)
        rc = vna_meas_trigger_single();
    if (rc == VNA_OK)
        rc = vna_meas_wait_data(sub, 3000);
    if (rc == VNA_OK)
        rc = vna_data_get_info(&frame);
    if (rc == VNA_OK && (before.data_seq == frame.data_seq || frame.cfg_gen != before.cfg_gen))
        rc = VNA_ERR_STATE;
    if (sub)
        vna_meas_unsubscribe(sub);
    if (running && vna_sweep_set_run(1) != VNA_OK)
        return VNA_ERR_STATE;
    return rc;
}
```

### vna_meas_subscribe_data

Subscribes to full-frame data publication callbacks.

**Signature**

```c
int vna_meas_subscribe_data(vna_data_cb_t cb, void *user, uint32_t flags, vna_sub_t *handle);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cb` | Input | Full-frame callback function; must not be `NULL` |
| `user` | Input | User pointer passed through to the callback; may be `NULL` |
| `flags` | Input | Reserved parameter; currently must be `0` |
| `handle` | Output | Receives the new subscription handle; `0` is written on failure |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Subscription succeeded; `*handle` is a valid handle (greater than 0) |
| `VNA_ERR_PARAM` | `cb` or `handle` is `NULL` |
| `VNA_ERR_NOMEM` | Full-frame and per-point subscriptions across all applications total 8 |
| `VNA_ERR_STATE` | The device has not finished initialization, or the API was called from interrupt context |

**Usage Restrictions and Notes**

- The callback is invoked once for each valid data frame published. `data` points to a read-only view valid only during the callback.
- `data->points` in the callback is the base measured data point count. Use `vna_data_*` APIs to read expanded data.
- The accompanying firmware issues the notification for a frame only after the full-frame callback for that frame returns. Earlier firmware may issue the notification before executing the callback. Notifications are coalesced, and a notification from a previous frame may also remain unconsumed. Therefore, do not infer that a shared variable has been updated from a successful wait. `volatile` cannot guarantee that multiple fields come from the same frame.
- To unsubscribe, have the callback only set a flag and call `vna_meas_unsubscribe()` from the application thread. This API acquires a mutex and must not be called inside a callback.
- The same application can create multiple full-frame subscriptions, each occupying one global slot.

**Example**

```c
#include "vna_sdk.h"

static void on_frame_cb(const vna_data_span_t *data, void *user)
{
    (void)data;
    (void)user;
}

void example_vna_meas_subscribe_data(void)
{
    vna_sub_t sub = 0;
    int rc = vna_meas_subscribe_data(on_frame_cb, RT_NULL, 0, &sub);
    if (rc == VNA_OK) {
        rt_kprintf("subscribed, handle=%d\n", (int)sub);
        vna_data_info_t info;
        rc = vna_meas_wait_data(sub, 2000);
        if (rc == VNA_OK)
            rc = vna_data_get_info(&info);
        if (rc == VNA_OK)
            rt_kprintf("seq=%u points=%u\n", (unsigned)info.data_seq, (unsigned)info.points);
        else
            rt_kprintf("wait/read failed: %d\n", rc);
        (void)vna_meas_unsubscribe(sub);
    } else {
        rt_kprintf("subscribe failed: %d\n", rc);
    }
}
```

### vna_meas_subscribe_point

During acquisition, invokes a callback immediately after each valid frequency point arrives and is processed according to the current device settings. The processing order is the same as for a full frame.

1. When calibration is enabled, calibrate S11 and S21.
2. When electrical delay is nonzero, apply phase compensation to S11. This remains in effect when calibration is disabled.
3. When both calibration and port extension are enabled, apply port-extension compensation to S11.

When none of the above processing is enabled, the callback returns raw values. The application does not need to repeat compensation. During configuration transitions, points whose sweep parameters do not match are skipped. Per-point values do not include averaging, hold, or marker interpolation. To obtain averaged or held results, use a full-frame subscription.

**Signature**

```c
int vna_meas_subscribe_point(vna_point_cb_t cb, void *user, vna_sub_t *handle);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cb` | Input | Per-point callback function; must not be `NULL` |
| `user` | Input | User pointer passed through to the callback; may be `NULL` |
| `handle` | Output | Receives the new subscription handle; `0` is written on failure |

**Callback Parameters**

| Parameter | Meaning |
|---|---|
| `index` | Index of the current frequency point, range `0 ~ points-1` |
| `points` | Total point count of this frame |
| `s11_re` / `s11_im` | Real / imaginary part of S11 at the current frequency point |
| `s21_re` / `s21_im` | Real / imaginary part of S21 at the current frequency point |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Subscription succeeded |
| `VNA_ERR_PARAM` | `cb` or `handle` is `NULL` |
| `VNA_ERR_NOMEM` | Full-frame and per-point subscriptions across all applications total 8 |
| `VNA_ERR_STATE` | The device has not finished initialization, or the API was called from interrupt context |

**Usage Restrictions and Notes**

- Per-point callbacks execute during acquisition and have stricter restrictions than full-frame callbacks: they may only perform simple assignments, counting, or copying, and **must not** call any VNA API, LVGL, printing, file, or blocking operation.
- A per-point callback provides measured values for a single point, not a complete frame snapshot. For a complete frame, use a full-frame subscription or read with `vna_data_*` from the application thread.
- Per-point callbacks occur only while acquisition is in progress (continuous sweeping enabled or a single measurement in progress). No callbacks occur while sweeping is paused and no single measurement has been triggered.
- A per-point subscription handle cannot be used with `vna_meas_wait_data()` (which returns `VNA_ERR_PARAM`); it can only be used with `vna_meas_unsubscribe()`.
- Per-point subscriptions add overhead to every frame; unsubscribe promptly when they are no longer needed.

**Example**

```c
#include "vna_sdk.h"

static volatile uint32_t s_point_count = 0;
static volatile int s_last_point = -1;

static void on_point_cb(uint32_t index, uint32_t points,
                        float s11_re, float s11_im,
                        float s21_re, float s21_im,
                        void *user)
{
    (void)points;
    (void)s11_re; (void)s11_im; (void)s21_re; (void)s21_im;
    (void)user;
    s_point_count++;
    s_last_point = (int)index;
}

void example_vna_meas_subscribe_point(void)
{
    vna_sub_t sub = 0;
    int rc = vna_meas_subscribe_point(on_point_cb, RT_NULL, &sub);
    if (rc == VNA_OK) {
        rt_kprintf("point subscription handle=%d\n", (int)sub);
        rt_thread_mdelay(1000); /* Callbacks occur only while acquisition is in progress */
        rt_kprintf("points received=%u last=%d\n",
                   (unsigned int)s_point_count, s_last_point);
        (void)vna_meas_unsubscribe(sub);
    } else {
        rt_kprintf("subscribe point failed: %d\n", rc);
    }
}
```

### vna_meas_unsubscribe

Releases one data subscription.

**Signature**

```c
int vna_meas_unsubscribe(vna_sub_t handle);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `handle` | Input | Subscription handle returned by `subscribe_data` or `subscribe_point` |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Unsubscription succeeded, and the slot was released |
| `VNA_ERR_PARAM` | `handle <= 0` or the handle does not exist (already unsubscribed or never created) |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- Both full-frame and per-point subscriptions should be released from an application thread. Do not call this API from any measurement callback.
- Unsubscription only removes the subscription record; it does not wait for a currently executing callback to finish. If unsubscribing from another thread while a callback is running and releasing resources used by that callback, you must ensure that the resources remain valid.
- Do not unsubscribe the same handle twice; the second call returns `VNA_ERR_PARAM`.
- The system automatically cleans up all subscriptions when the application exits; explicitly unsubscribing before exit is recommended.

**Example**

```c
#include "vna_sdk.h"

static void dummy_frame_cb(const vna_data_span_t *data, void *user)
{
    (void)data;
    (void)user;
}

void example_vna_meas_unsubscribe(void)
{
    vna_sub_t sub = 0;
    if (vna_meas_subscribe_data(dummy_frame_cb, RT_NULL, 0, &sub) == VNA_OK) {
        int rc = vna_meas_unsubscribe(sub);
        rt_kprintf("unsubscribe rc=%d\n", rc);
    }
}
```

### vna_meas_wait_data

Takes a pending notification for the specified full-frame subscription from an application thread. If no notification is pending, waits for a new frame or a timeout.

**Signature**

```c
int vna_meas_wait_data(vna_sub_t handle, uint32_t timeout_ms);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `handle` | Input | Full-frame subscription handle, which must have been created by `vna_meas_subscribe_data` |
| `timeout_ms` | Input | Maximum wait time in milliseconds; `0xFFFFFFFF` means wait indefinitely |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | At least one new-frame publication notification was received |
| `VNA_ERR_TIMEOUT` | No new frame was published within `timeout_ms` |
| `VNA_ERR_PARAM` | `handle <= 0`, the handle does not exist, or the handle belongs to a per-point subscription |
| `VNA_ERR_STATE` | Called from a data callback or interrupt context, or the device has not finished initialization |

**Usage Restrictions and Notes**

- This API waits only for notification that a new frame has been published; after success, use `vna_data_get_info()` / `vna_data_copy_*` to read the data.
- If application processing is slow and multiple frames are published in the meantime, notifications are coalesced: after one successful return, another call waits for publication of the next frame. To process every frame, count frames in the subscription callback.
- Do not call this API from a data callback, per-point callback, or interrupt.
- Do not call this API while holding `mutex_lvgl`; the current thread blocks while waiting.
- `timeout_ms = 0xFFFFFFFF` blocks indefinitely while sweeping is paused and no single measurement has been triggered; use a finite timeout for applications that must be able to exit.
- When `timeout_ms = 0`, this API checks only once whether an unhandled notification is already present.

**Example**

```c
#include "vna_sdk.h"

static void frame_cb(const vna_data_span_t *data, void *user)
{
    (void)user;
    (void)data;
}

void example_vna_meas_wait_data(void)
{
    vna_sub_t sub = 0;
    if (vna_meas_subscribe_data(frame_cb, RT_NULL, 0, &sub) != VNA_OK) {
        return;
    }
    /* During continuous sweeping, waits for one frame; may time out while paused. */
    {
        int rc = vna_meas_wait_data(sub, 3000);
        if (rc == VNA_OK) {
            vna_data_info_t info;
            if (vna_data_get_info(&info) == VNA_OK) {
                rt_kprintf("new frame seq=%u points=%u\n",
                           (unsigned int)info.data_seq,
                           (unsigned int)info.points);
            }
        } else {
            rt_kprintf("wait data failed: %d\n", rc);
        }
    }
    (void)vna_meas_unsubscribe(sub);
}
```

### vna_data_copy_snapshot

```c
int vna_data_copy_snapshot(vna_data_info_t *info, uint64_t *freq,
                           float (*s11)[2], float (*s21)[2], uint32_t capacity);
```

Call from an application thread. One call populates `info` and copies the expanded data of the most recent measured frame. `capacity` is the number of points each column can hold. Frequencies are in Hz, and both complex channels are arranged as real part followed by imaginary part. Arrays may be `RT_NULL` to skip them, but at least one column must be selected. Allocating space for `SWEEP_POINTS + MARKES_MAX` points is sufficient for the maximum expanded data. The pointers provided to a full-frame callback contain only `points` base points; do not read callback arrays using `expanded_points`.

| Result | Meaning |
|---|---|
| `VNA_OK` | `info->expanded_points` items were written to each selected array |
| `VNA_ERR_PARAM` | `info` is null or no columns were selected |
| `VNA_ERR_RANGE` | Insufficient capacity; `info->expanded_points` is the required point count, and all arrays remain unchanged |
| `VNA_ERR_STATE` | Not initialized, no measured frame exists, or called from an interrupt |

This API can be used during continuous sweeping. Separate calls to `vna_data_get_info`, `vna_data_copy_freq`, and `vna_data_copy_measured` may read different frames, even when their point counts are identical.

### vna_data_get_info

Reads metadata for the most recent data frame.

**Signature**

```c
int vna_data_get_info(vna_data_info_t *info);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `info` | Output | Receives metadata for the most recent data frame; see `vna_data_info_t` for fields |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `info` is `NULL` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- `VNA_OK` is also returned when no data has been published since device startup. In that case, `data_seq = 0`, `points = 0`, and `expanded_points = 0`; use `data_seq == 0` to determine whether data is available.
- `start_hz` / `stop_hz` are the first and last frequencies of the base measured data. The first and last frequencies of expanded data may differ slightly; read them with `vna_data_copy_freq()`.
- Use only from an application thread; do not call from an interrupt or callback.

**Example**

```c
#include "vna_sdk.h"

void example_vna_data_get_info(void)
{
    vna_data_info_t info;
    if (vna_data_get_info(&info) == VNA_OK) {
        rt_kprintf("seq=%u cfg_gen=%u points=%u expanded=%u measured=%u\n",
                   (unsigned int)info.data_seq,
                   (unsigned int)info.cfg_gen,
                   (unsigned int)info.points,
                   (unsigned int)info.expanded_points,
                   (unsigned int)info.measured_points);
    }
}
```

### vna_data_copy_freq

Copies the frequency array of the most recent expanded-data frame.

**Signature**

```c
int vna_data_copy_freq(uint64_t *out, uint32_t capacity, uint32_t *count);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `out` | Output | Caller-provided frequency buffer with space for at least `capacity` `uint64_t` values |
| `capacity` | Input | Number of frequency points the buffer can hold |
| `count` | Output | Receives the required number of frequency points (that is, `expanded_points`); the required count is also written when capacity is insufficient |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Copy succeeded (also returns success with `*count = 0` when no data is available) |
| `VNA_ERR_PARAM` | `out` or `count` is `NULL` |
| `VNA_ERR_RANGE` | `capacity` is less than the required count; `*count` has already been set to the required count, which can be used to reallocate the buffer |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The copied frequencies are **expanded data** (`expanded_points` items) in Hz.
- The maximum expanded point count does not exceed `SWEEP_POINTS + MARKES_MAX` (1009). These two macros are defined in `vna/vna_api.h` (available by including `vna_sdk.h`) and can be used to size buffers. A more robust approach is to call `vna_data_get_info()` first and check whether the buffer is large enough based on `expanded_points`.
- When buffer capacity is insufficient, no out-of-bounds write occurs; only `*count` is written, and `VNA_ERR_RANGE` is returned.
- Each individual call is internally consistent. To combine multiple columns, use `vna_data_copy_snapshot()` and call it from an application thread.

**Example**

```c
#include "vna_sdk.h"

static uint64_t s_freq_buf[SWEEP_POINTS + MARKES_MAX];

void example_vna_data_copy_freq(void)
{
    uint32_t count = 0;
    int rc = vna_data_copy_freq(s_freq_buf,
                                (uint32_t)(sizeof(s_freq_buf) / sizeof(s_freq_buf[0])),
                                &count);
    if (rc == VNA_OK) {
        rt_kprintf("freq count=%u\n", (unsigned int)count);
        if (count > 0) {
            rt_kprintf("first=%u kHz\n", (unsigned int)(s_freq_buf[0] / 1000ULL));
        }
    } else if (rc == VNA_ERR_RANGE) {
        rt_kprintf("buffer too small, need %u\n", (unsigned int)count);
    }
}
```

### vna_data_copy_measured

Copies the complex measured values of the most recent expanded-data frame by channel.

**Signature**

```c
int vna_data_copy_measured(int channel, float (*out)[2], uint32_t capacity, uint32_t *count);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `channel` | Input | `0` = S11, `1` = S21 |
| `out` | Output | Caller-provided buffer; each frequency point occupies `float[2]` (real part, imaginary part) |
| `capacity` | Input | Number of frequency points the buffer can hold |
| `count` | Output | Receives the required number of frequency points; the required count is also written when capacity is insufficient |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Copy succeeded (also returns success with `*count = 0` when no data is available) |
| `VNA_ERR_PARAM` | `channel` is not 0 or 1, or `out` / `count` is `NULL` |
| `VNA_ERR_RANGE` | `capacity` is less than the required count; `*count` has been set to the required count |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The copied measured values are **expanded data** (`expanded_points` items), corresponding one-to-one by index with `vna_data_copy_freq()` for the same frame. Calling the two separately may return data from different frames; use `vna_data_copy_snapshot()` when same-frame data is required.
- Values are real/imaginary parts, not display values converted to dB, phase, or other formats. Calibration, electrical delay, and port-extension processing is the same as for full-frame subscriptions, and the results include averaging and hold.
- Each individual call is internally consistent. Call from an application thread.

**Example**

```c
#include "vna_sdk.h"

static float s_s11_buf[SWEEP_POINTS + MARKES_MAX][2];

void example_vna_data_copy_measured(void)
{
    uint32_t count = 0;
    int rc = vna_data_copy_measured(0,
                                    s_s11_buf,
                                    (uint32_t)(sizeof(s_s11_buf) / sizeof(s_s11_buf[0])),
                                    &count);
    if (rc == VNA_OK && count > 0) {
        rt_kprintf("S11 count=%u first=(%d,%d)/1000\n",
                   (unsigned int)count,
                   (int)(s_s11_buf[0][0] * 1000.0f),
                   (int)(s_s11_buf[0][1] * 1000.0f));
    } else {
        rt_kprintf("copy measured rc=%d\n", rc);
    }
}
```

### vna_data_get_complex

Reads the complex value of a single frequency point from the most recent expanded-data frame.

**Signature**

```c
int vna_data_get_complex(int channel, uint32_t index, float *re, float *im);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `channel` | Input | `0` = S11, `1` = S21 |
| `index` | Input | Expanded-data frequency-point index, starting from 0; must be less than `expanded_points` |
| `re` | Output | Receives the real part |
| `im` | Output | Receives the imaginary part |

**Return Values and Error Codes**

| Return Value | Meaning |
|---|---|
| `VNA_OK` | Read succeeded |
| `VNA_ERR_PARAM` | `channel` is not 0 or 1, or `re` / `im` is `NULL` |
| `VNA_ERR_RANGE` | `index` is greater than or equal to the current `expanded_points` |
| `VNA_ERR_STATE` | The device has not finished initialization |

**Usage Restrictions and Notes**

- The valid index range is based on `info.expanded_points` obtained after `vna_data_get_info(&info)` succeeds. When no data is available, every index returns `VNA_ERR_RANGE` (`expanded_points = 0`).
- Single-point reads are slower than bulk copies. When reading multiple points (for example, an entire curve), prefer `vna_data_copy_measured()`.
- Call this API from an application thread, not from an interrupt or callback.

**Example**

```c
#include "vna_sdk.h"

void example_vna_data_get_complex(void)
{
    vna_data_info_t info;
    float re = 0.0f;
    float im = 0.0f;
    if (vna_data_get_info(&info) != VNA_OK || info.expanded_points == 0) {
        rt_kprintf("no data yet\n");
        return;
    }
    {
        uint32_t idx = (uint32_t)info.expanded_points / 2u;
        int rc = vna_data_get_complex(0, idx, &re, &im);
        if (rc == VNA_OK) {
            rt_kprintf("S11[%u].re=%d S11[%u].im=%d\n",
                       (unsigned int)idx, (int)(re * 1000.0f),
                       (unsigned int)idx, (int)(im * 1000.0f));
        } else {
            rt_kprintf("get complex rc=%d\n", rc);
        }
    }
}
```

## 4. Read-Only Global Arrays for Expanded Data

### app_display_get_points

```c
int app_display_get_points(void);
```

Queries the valid point count of the current display data from an application thread. When the return value is from 1 to 1009, valid indices range from 0 to the return value minus 1. Skip reading when it returns 0. This function reads only the point count and does not lock the array contents.

| Read Target | Valid Length | Data Source |
|---|---|---|
| Arrays of a full-frame callback | `data->points` | Base frequency points of this measured frame, valid only during the callback |
| Output of `vna_data_copy_snapshot()` | `info.expanded_points` returned by the same call | Most recent measured frame and its interpolated points |
| `expanded_frequencies`, `expanded_measured`, and display traces | `app_display_get_points()` | Current display data, which may have changed due to markers or Touchstone import |

For example, a measured frame may contain 1001 points, followed by display of a 201-point file. The measured snapshot may still return 1001 points, while the display data contains the file frequency points and current marker interpolation points. The return value of a file import function also cannot substitute for the display data length.

The header files also provide two global arrays whose contents are updated synchronously with the expanded data currently displayed by the device (the most recent measured data frame or a loaded Touchstone file; see [Data Files](data-files.md)):

| Global Symbol | Type | Meaning |
|---|---|---|
| `expanded_frequencies` | `int64_t [SWEEP_POINTS + MARKES_MAX]` | Expanded data frequencies (Hz) |
| `expanded_measured` | `float [2][SWEEP_POINTS + MARKES_MAX][2]` | Expanded data complex values: dimension 1 is channel (0=S11, 1=S21), dimension 2 is frequency point, and dimension 3 is real/imaginary part |

**Usage Restrictions and Notes**

- These two arrays are updated by the system when a new frame is published. They are read-only data: **applications must not write to them** or call memory-freeing functions on their pointers.
- Read only the valid range of the current display data. The example assumes that sweeping has been paused and confirmed applied, and that no file is imported and no marker is modified during the read.
- After Touchstone import, these two arrays correspond to the imported file data. Use `vna_data_*` APIs when measured-frame data is required.
- The next frame may be published while directly reading the global arrays or making multiple copy-API calls. Use `vna_data_copy_snapshot()` to obtain all columns from the same frame.
- Use the base data passed to a full-frame callback. When consistent measured data is needed, copy a snapshot from the application thread.

**Example**

```c
#include "vna_sdk.h"

void example_expanded_globals(void)
{
    int points = app_display_get_points();
    if (points > 0) {
        int i = points / 2;
        rt_kprintf("freq=%u kHz s11=(%d,%d)/1000\n",
                   (unsigned int)(expanded_frequencies[i] / 1000),
                   (int)(expanded_measured[0][i][0] * 1000.0f),
                   (int)(expanded_measured[0][i][1] * 1000.0f));
    }
}
```

## 5. Comprehensive Example

Performs a single acquisition and prints the midpoint S11 value of the same frame. Check return values first, and do not use old data after a timeout or when the frame number does not meet requirements. For complete sweep configuration saving and restoration, see [vna_demo.c](../../../examples/vna_demo.c).

```c
#include "vna_sdk.h"

static float s11[SWEEP_POINTS + MARKES_MAX][2];
static uint64_t hz[SWEEP_POINTS + MARKES_MAX];

static void on_frame(const vna_data_span_t *data, void *user)
{
    (void)data;
    (void)user;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    vna_state_t before;
    vna_data_info_t frame;
    int running;
    vna_sub_t sub = 0;
    int rc = vna_sweep_get_run(&running);
    if (rc != VNA_OK)
        return rc;
    rc = vna_sweep_set_run(0);
    if (rc == VNA_OK)
        rc = vna_sweep_wait_applied(3000);
    if (rc == VNA_OK)
        rc = vna_meas_subscribe_data(on_frame, RT_NULL, 0, &sub);
    if (rc == VNA_OK)
        rc = vna_get_state(&before);
    if (rc == VNA_OK && (before.running || before.cfg_gen != before.applied_cfg_gen))
        rc = VNA_ERR_BUSY;
    if (rc == VNA_OK)
        rc = vna_meas_trigger_single();
    if (rc == VNA_OK)
        rc = vna_meas_wait_data(sub, 3000);
    if (rc == VNA_OK)
        rc = vna_data_copy_snapshot(&frame, hz, s11, RT_NULL, SWEEP_POINTS + MARKES_MAX);
    if (rc == VNA_OK && (before.data_seq == frame.data_seq || frame.cfg_gen != before.cfg_gen))
        rc = VNA_ERR_STATE;
    if (rc == VNA_OK) {
        unsigned i = frame.expanded_points / 2;
        rt_kprintf("seq=%u freq=%u kHz S11=(%d,%d)/1000\n",
                   (unsigned)frame.data_seq, (unsigned)(hz[i] / 1000),
                   (int)(s11[i][0] * 1000), (int)(s11[i][1] * 1000));
    }
    if (sub)
        vna_meas_unsubscribe(sub);
    if (running && vna_sweep_set_run(1) != VNA_OK)
        return VNA_ERR_STATE;
    return rc;
}
```
