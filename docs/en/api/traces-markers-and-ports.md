# Traces, Markers, and Ports

> [中文版](../../api/迹线与标记与端口.md)

> **Example Usage**　Except for complete applications containing `main()`, all code below consists of API fragments. Place the required functions in your own application, call them from an appropriate thread, and add initialization, error handling, and cleanup on exit. For applications that can be built independently, see the [examples directory](../../../examples/README.md).

This document describes the VNA UI APIs for trace configuration and value retrieval, Markers and the Marker table, and port extension (port OPEN compensation). The APIs are declared in `vna/vna_api.h`; include `vna_sdk.h` to use them.

For general conventions, see [Common APIs and Conventions](common-and-conventions.md). For sweep settings, see [Sweep](sweep.md); for direct measurement-frame reads, see [Measurement and Data](measurement-and-data.md); and for Touchstone file rules, see [Data Files](data-files.md).

## 1. Usage Overview

### Traces

The device supports up to 4 simultaneously defined traces, numbered `0` through `3` (`TRACES_MAX` is 4). Each trace has a measurement type, measurement channel, vertical scale, and reference position, and can store a reference memory for comparison or mathematical operations.

- Select a measurement type with `set_trace_type(t, type)`, where `type` is a trace-type enumeration value (see the table below). Pass `TRC_COUNT` to disable the trace.
- Select a measurement channel with `set_trace_channel(t, channel)`, where `0` selects S11 and `1` selects S21.
- Set the scale and reference position with `set_trace_scale(t, scale)` and `set_trace_refpos(t, refpos)`.
- Get the display name with `trace_get_name(t, buf, len)`.
- Use `app_trace_get_value()` for a scalar or `app_trace_get_value_string()` for formatted text. Admittance supports both magnitude and complex readouts. Use the string API for impedance Smith charts and polar traces.
- Reference memory: first save a data set with `app_trace_save_to_mem()`, then select the display and math modes with `app_trace_set_display_mode()` / `app_trace_set_display_math()`. Use `TraceMemClear()` to clear it.
- This API group provides setters only: there are no APIs for reading the current trace type, scale, reference position, display mode, or math mode (`trace_get_name()` reads only the type name, and `app_trace_is_enabled()` reads only the enabled state). Record these values in your application if you need them.
- After a trace is modified, the main UI chart is updated only when refresh is enabled and the main UI is visible (see `app_chart_set_refresh_enable()`). An application's own UI must read the data and redraw itself.

**Trace-type enumeration** (anonymous enumeration in `vna/vna_api.h`)

| Enumeration       | Value | Meaning                                  |
| ----------------- | ----: | ---------------------------------------- |
| `TRC_LOGMAG`      | 0     | Log magnitude                            |
| `TRC_PHASE`       | 1     | Phase                                    |
| `TRC_DELAY`       | 2     | Group delay                              |
| `TRC_SMITH_JX`    | 3     | Smith chart (resistance/reactance)       |
| `TRC_SMITH_LC`    | 4     | Smith chart (equivalent inductance/capacitance) |
| `TRC_POLAR`       | 5     | Polar                                    |
| `TRC_LINEAR`      | 6     | Linear magnitude                         |
| `TRC_SWR`         | 7     | Standing wave ratio                      |
| `TRC_REAL`        | 8     | Real part                                |
| `TRC_IMAG`        | 9     | Imaginary part                           |
| `TRC_RES`         | 10    | Resistance                               |
| `TRC_REAC`        | 11    | Reactance                                |
| `TRC_Q`           | 12    | Quality factor Q                         |
| `TRC_EXP_PHASE`   | 13    | Expanded phase                           |
| `TRC_MOD_Z`       | 14    | Impedance magnitude                      |
| `TRC_CONDUCTANCE` | 15    | Conductance                              |
| `TRC_SUSCEPTANCE` | 16    | Susceptance                              |
| `TRC_PR`          | 17    | Parallel resistance                      |
| `TRC_PX`          | 18    | Parallel reactance                       |
| `TRC_SC`          | 19    | Series capacitance                       |
| `TRC_SL`          | 20    | Series inductance                        |
| `TRC_PC`          | 21    | Parallel capacitance                     |
| `TRC_PL`          | 22    | Parallel inductance                      |
| `TRC_LEGACY_OFF`  | 23    | Legacy command to disable the trace      |
| `TRC_ADMIT`       | 24    | Admittance chart G+jB                    |
| `TRC_COUNT`       | 25    | Command to disable the trace             |

Selectable formats are 0–22 and 24. Skip 23 when iterating over formats. Older ELF modules can still pass 23 to disable a trace. Values 24 and 25 require firmware with admittance support.

For `TRC_ADMIT`, the instrument converts S11 to admittance using a 50 Ω reference impedance. Conductance G uses the absolute value convention of the conductance trace. Susceptance B retains its sign. The chart center corresponds to 20 mS. S21 uses the same complex mapping but does not represent port input admittance. Enabling both impedance and admittance traces overlays their grids.

**Data-source modes** (the `mode` parameter of APIs such as `app_trace_get_value`)

| Enumeration              | Value | Meaning                                                                                 |
| ------------------------ | ----: | --------------------------------------------------------------------------------------- |
| `TRACE_GET_DATA_NOMAL`   | 0     | Current measured data (`NOMAL` in the enumeration name is the original spelling in the header) |
| `TRACE_GET_DATA_MATH`    | 1     | Data after mathematical operations (equal to the current measured data if no reference memory has been saved) |
| `TRACE_GET_DATA_MEM`     | 2     | Data in reference memory (must first be saved with `app_trace_save_to_mem`)             |

**Reference display modes: `REF_DISPLAY_MODE`**

| Enumeration               | Value | Meaning                                             |
| ------------------------- | ----: | --------------------------------------------------- |
| `DISPLAY_MODE_DATA`       | 0     | Display current data only                           |
| `DISPLAY_MODE_MEM`        | 1     | Display the reference-memory trace only             |
| `DISPLAY_MODE_DATA_MEM`   | 2     | Display both current data and the reference-memory trace |
| `DISPLAY_MODE_CNT`        | 3     | Enumeration count; not a mode that can be set       |

**Reference math modes: `REF_DISPLAY_MATH`**

| Enumeration                    | Value | Meaning                                            |
| ------------------------------ | ----: | -------------------------------------------------- |
| `DISPLAY_MATH_NOMAL`           | 0     | No operation; use current data directly            |
| `DISPLAY_MATH_ADD`             | 1     | Data + memory                                      |
| `DISPLAY_MATH_DATA_SUB_MEM`    | 2     | Data - memory                                      |
| `DISPLAY_MATH_MEM_SUB_DATA`    | 3     | Memory - data                                      |
| `DISPLAY_MATH_MULT`            | 4     | Data × memory (complex multiplication)             |
| `DISPLAY_MATH_DATA_DIVI_MEM`   | 5     | Data ÷ memory (complex division)                   |
| `DISPLAY_MATH_MEM_DIVI_DATA`   | 6     | Memory ÷ data (complex division)                   |
| `DISPLAY_MATH_CNT`             | 7     | Enumeration count; not an operation that can be set |

### Markers

The device supports up to 8 Markers, numbered `0` through `7` (`MARKES_MAX` is 8).

- `enable_marker(m)` / `disable_marker(m)` enable or disable a Marker. `select_last_marker()` / `select_next_marker()` switch the active Marker among enabled Markers.
- `set_marker_frequency(m, freq)` sets the Marker frequency. If the frequency falls between sweep points, the system interpolates an expanded frequency point (up to 8 expanded points can be added). If it falls outside the sweep range, it is automatically clamped to the first or last frequency point.
- `app_marker_get_frequency()` and `app_marker_get_index()` read the Marker frequency and corresponding expanded-data index. `app_marker_get_trace_value()` and `app_marker_get_value_string()` read the Marker value on a specified trace.
- Delta mode: `app_marker_set_delta()` toggles Delta mode, and `app_marker_set_ref()` / `app_marker_get_ref()` set or read the reference Marker.
- AUX lines: `app_marker_set_aux()` toggles the auxiliary line for one Marker, and `app_marker_set_aux_all()` toggles auxiliary lines for all Markers at once.
- Marker table: `app_marker_table_show()` shows or hides it, `app_marker_table_bind_trace()` binds trace slots, `app_marker_table_set_info_type()` selects the information-column type, and `app_marker_table_set_font()` sets the font size.

**Marker table information types**

| Enumeration                      | Value | Meaning                                                  |
| -------------------------------- | ----: | -------------------------------------------------------- |
| `MARKER_INFO_DATA`               | 0     | Display the current measured data value                  |
| `MARKER_INFO_DATA_MEM`           | 1     | Display current data and reference-memory data           |
| `MARKER_INFO_DATA_TRACE_DELTA`   | 2     | Display the difference (Delta) between the data and memory traces |

**`enum marker_smithvalue`**: `MS_LIN`(0), `MS_LOG`(1), `MS_REIM`(2), `MS_RX`(3), and `MS_RLC`(4) are Smith chart value-format enumeration values. In the current public APIs, `app_trace_get_value_string()` / `app_marker_get_value_string()` automatically select the format according to the trace type (`TRC_SMITH_JX` uses resistance/reactance format, and `TRC_SMITH_LC` uses equivalent-component format), so the application does not need to pass this enumeration.

### Port Extension

Port extension uses a one-port Touchstone file (`.s1p`) to provide port OPEN compensation data, correcting reflection errors introduced by an additional extension cable or similar hardware ahead of the test port.

1. Import the `.s1p` file with `port_open_import_s1p()` or `app_port_extension_import_s1p()`. The data is aligned to the current sweep frequency points and saved. Both functions import the same data through the same parsing path; the latter is equivalent to the former with `result` set to `NULL`.
2. Enable port extension with `app_port_extension_set_enable(1)`. When enabled, the system resamples and aligns the data again according to the current sweep data.
3. Port extension takes effect in sweep data only when calibration error terms have been applied by the device. If calibration has not been applied, the switch can still be enabled, but the compensation will not be applied to sweeps.
4. `app_port_extension_get_enable()` reads the switch state, and `app_port_extension_get_points()` reads the number of saved data points.

## 2. Constants and Common Types

| Constant/type       | Value/definition | Meaning                                                                                                                                                                         |
| ------------------- | ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `TRACES_MAX`        | 4                | Maximum number of traces, numbered `0` through `3`                                                                                                                              |
| `MARKES_MAX`        | 8                | Maximum number of Markers, numbered `0` through `7`                                                                                                                             |
| `SWEEP_POINTS`      | 1001             | Sweep-point array capacity and maximum sweep-point count (the actual sweep-point count can be 101 to 1001; read it with `vna_sweep_get_points()`). The maximum expanded-data point count is `SWEEP_POINTS + MARKES_MAX` (1009) |
| `touchstone_result_t` | struct         | Touchstone parsing-result summary; see [Data Files](data-files.md) for details. `port_open_import_s1p()` can populate this structure                                            |

## 3. Trace APIs

The APIs in this group can be called only from an application thread (task context). Do not call them from interrupts, data callbacks, or point-by-point callbacks.

### trace_get_name

Reads the display name of the trace's current measurement type (localized according to the current UI language).

**Signature**

```c
void trace_get_name(int t, char *buf, int len);
```

**Parameters**

| Parameter | Direction | Meaning                                                                  |
| --------- | --------- | ------------------------------------------------------------------------ |
| `t`       | Input     | Trace number; must be `0` through `3`                                    |
| `buf`     | Output    | Buffer for the name string; the name written to it is terminated by `\0` |
| `len`     | Input     | Total buffer size in bytes; 32 or more is recommended                    |

**Return Value and Error Codes**

No return value. A disabled trace retains the name of its last valid format. An unrecognized type yields `"NULL"`.

**Usage Restrictions and Notes**

- This API does not check whether `t` is out of range, whether `buf` is `NULL`, or whether `len` is greater than 0. Before calling, ensure that `0 <= t < TRACES_MAX` and that the buffer is valid.
- The name text comes from the current UI language. Call the API again after switching languages to obtain the name in the new language.

**Example**

```c
#include "vna_sdk.h"

void example_trace_get_name(void)
{
    char name[32];
    trace_get_name(0, name, (int)sizeof(name));
    rt_kprintf("trace 0 type: %s\n", name);
}
```

### set_trace_channel

Sets the measurement channel (S11 or S21) used by the specified trace.

**Signature**

```c
void set_trace_channel(int t, int channel);
```

**Parameters**

| Parameter | Direction | Meaning                                         |
| --------- | --------- | ----------------------------------------------- |
| `t`       | Input     | Trace number; must be `0` through `3`           |
| `channel` | Input     | Measurement channel: `0` = S11, `1` = S21       |

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- This API does not check whether `t` or `channel` is out of range. Ensure that `0 <= t < TRACES_MAX` and that `channel` is `0` or `1`.
- It changes only the channel used by the trace; it does not automatically change the measurement type, scale, or reference position. Data from the new channel appears in subsequent sweep frames and UI refreshes.

**Example**

```c
#include "vna_sdk.h"

void example_set_trace_channel(void)
{
    set_trace_channel(0, 0); /* Trace 0 uses S11 */
    set_trace_channel(1, 1); /* Trace 1 uses S21 */
    rt_kprintf("trace channels set\n");
}
```

### set_trace_scale

Sets the vertical scale of the specified trace (the value represented by each division).

**Signature**

```c
void set_trace_scale(int t, float scale);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                                                                                                                            |
| --------- | --------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `t`       | Input     | Trace number; must be `0` through `3`                                                                                                                                                              |
| `scale`   | Input     | Scale value per division, passed directly in the display units of the current trace type (for example, dB/division for `TRC_LOGMAG`, degrees/division for `TRC_PHASE`, and s/division for `TRC_DELAY`). Do not pass 0 or a negative value |

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- This API does not check the ranges of `t` and `scale`. Ensure that `0 <= t < TRACES_MAX` and pass a positive scale value appropriate for the current trace type.
- It changes only the scale, not the trace type or reference position. Calling `set_trace_type()` again to change the type automatically restores the scale and reference position to the defaults for that type, overwriting the previously configured `scale`.
- The change appears after a new data frame or UI refresh.

**Example**

```c
#include "vna_sdk.h"

void example_set_trace_scale(void)
{
    set_trace_type(0, TRC_LOGMAG);
    set_trace_scale(0, 10.0f); /* 10 dB/division */
    rt_kprintf("trace scale set\n");
}
```

### set_trace_type

Sets the measurement type of the specified trace, or disables the trace.

**Signature**

```c
void set_trace_type(int t, int type);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                                                        |
| --------- | --------- | ------------------------------------------------------------------------------------------------------------------------------ |
| `t`       | Input     | Trace number; must be `0` through `3`                                                                                          |
| `type`    | Input     | Trace format (0–22 or `TRC_ADMIT`) or a disable command (`TRC_COUNT` or `TRC_LEGACY_OFF`) |

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- The API ignores requests with an out-of-range trace number or invalid `type`.
- When the type changes, the system automatically resets the trace's scale and reference position to the defaults for that type. If the type is unchanged, the current scale and reference position are retained.
- Both `TRC_COUNT` (25) and `TRC_LEGACY_OFF` (23) disable the trace and preserve its last valid format. Avoid reading measurements while the trace is disabled.
- A disabled trace can be re-enabled by calling this API with a valid type. The change appears after a new data frame or UI refresh.

**Example**

```c
#include "vna_sdk.h"

void example_set_trace_type(void)
{
    set_trace_type(0, TRC_LOGMAG); /* Trace 0: log magnitude */
    set_trace_type(1, TRC_SMITH_JX); /* Trace 1: Smith chart R+jX */
    set_trace_type(2, TRC_ADMIT); /* Overlay the admittance grid on the impedance grid. */
    set_trace_type(3, TRC_COUNT); /* Disable trace 3 */
    rt_kprintf("trace types set\n");
}
```

### set_trace_refpos

Sets the reference position of the specified trace (the reference-line position in the vertical grid, in divisions).

**Signature**

```c
void set_trace_refpos(int t, float refpos);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                                     |
| --------- | --------- | ----------------------------------------------------------------------------------------------------------- |
| `t`       | Input     | Trace number; must be `0` through `3`                                                                       |
| `refpos`  | Input     | Reference position in divisions, normally `0.0f` through `8.0f` (corresponding to the screen's 8-division vertical grid) |

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- This API does not check the ranges of `t` and `refpos`. Ensure that `0 <= t < TRACES_MAX`.
- It changes only the reference position, not the type or scale. Calling `set_trace_type()` again to change the type restores the default reference position for that type.
- The change appears after a new data frame or UI refresh.

**Example**

```c
#include "vna_sdk.h"

void example_set_trace_refpos(void)
{
    set_trace_refpos(0, 7.0f);
    rt_kprintf("trace refpos set\n");
}
```

### app_trace_get_value

Reads the scalar value of a trace at a specified data point (the displayed value converted according to the current trace type, such as dB or degrees).

**Signature**

```c
float app_trace_get_value(int t, int index, uint8_t mode);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                                                                                                        |
| --------- | --------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `t`       | Input     | Trace number `0` through `3`                                                                                                                                                   |
| `index`   | Input     | Expanded-data index, starting from `0` (equal to the sweep-point index when there is no Marker interpolation; maximum `SWEEP_POINTS + MARKES_MAX - 1`, or 1008)             |
| `mode`    | Input     | Data source: `TRACE_GET_DATA_NOMAL`, `TRACE_GET_DATA_MATH`, or `TRACE_GET_DATA_MEM`                                                                                            |

**Return Value and Error Codes**

Returns the value at the point; returns `0.0f` if `t` or `index` is out of range. This API has no error code.

**Usage Restrictions and Notes**

- `index` must satisfy `0 <= index < app_display_get_points()`. An out-of-range index returns 0.0, but a normal measurement can also be zero. Do not infer the current displayed-data size from the most recent measured-frame length; see [Displayed Point Count](measurement-and-data.md#app_display_get_points).
- Values are valid only when the trace is enabled and the UI has completed at least one data refresh. Reading a disabled trace or immediately after switching its type or channel may return 0 or a stale value.
- `TRC_ADMIT` returns the admittance magnitude `|Y|` in siemens (S). An ideal short yields positive infinity. Invalid samples and requests for unsaved reference data yield `NaN`.
- Smith chart (`TRC_SMITH_JX`, `TRC_SMITH_LC`) and polar (`TRC_POLAR`) types have no scalar value; this API always returns `0.0f` for them. To read Marker values for these types, use `app_trace_get_value_string()` or `app_marker_get_value_string()` instead.
- `TRACE_GET_DATA_MEM` requires reference memory to have been saved first with `app_trace_save_to_mem()`; reads in this mode are invalid if no memory has been saved.
- `mode` accepts only the three enumeration values in the table above. Behavior is undefined for other values.
- Reading does not change any state and can be performed from an application thread. Do not repeatedly read large ranges of points in a high-frequency loop, as this may affect UI refresh.

**Example**

```c
#include "vna_sdk.h"

void example_app_trace_get_value(void)
{
    if (app_trace_is_enabled(0)) {
        float v = app_trace_get_value(0, 0, TRACE_GET_DATA_NOMAL);
        rt_kprintf("trace0[0] = %d (x1000)\n", (int)(v * 1000.0f));
    }
}
```

### app_trace_get_value_string

Reads the formatted string for a trace at a specified data point (with units or complex-number/equivalent-component formatting).

**Signature**

```c
void app_trace_get_value_string(int t, char *buf, int len, int index, uint8_t mode);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                            |
| --------- | --------- | -------------------------------------------------------------------------------------------------- |
| `t`       | Input     | Trace number `0` through `3`                                                                       |
| `buf`     | Output    | Buffer for the formatted string; 48 bytes or more is recommended                                   |
| `len`     | Input     | Total buffer size in bytes; must be greater than 0                                                 |
| `index`   | Input     | Expanded-data index, starting from `0`; the range is the same as for `app_trace_get_value()`       |
| `mode`    | Input     | Data source: `TRACE_GET_DATA_NOMAL`, `TRACE_GET_DATA_MATH`, or `TRACE_GET_DATA_MEM`                |

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- If `t` is out of range or `index` is not in the current displayed data, an empty string is output. Nothing is done if `buf` is `NULL` or `len <= 0`.
- `TRC_ADMIT` formats G and B with a shared SI prefix, for example `(12-j16) mS`. An ideal short displays `∞ S`. Invalid samples and unsaved reference data display `--`.
- `TRC_SMITH_JX` shows resistance and reactance, `TRC_SMITH_LC` shows equivalent component values, and `TRC_POLAR` shows the real and imaginary parts. Other types show values with units.
- `TRACE_GET_DATA_NOMAL` uses measurement data from the current trace channel. `TRACE_GET_DATA_MATH` uses data processed according to `app_trace_set_display_math()` (equal to current data if no reference memory has been saved or the math mode is `DISPLAY_MATH_NOMAL`). `TRACE_GET_DATA_MEM` uses reference-memory data (Smith/Polar and similar types are likewise formatted from memory data), which must have been saved first.
- `mode` accepts only the three enumeration values in the table above. Behavior is undefined for other values.
- Output length varies; output is truncated if the buffer is too small, so provide sufficient space.
- As with the scalar-value API, read only after the trace is enabled and one data refresh has completed.

**Example**

```c
#include "vna_sdk.h"

void example_app_trace_get_value_string(void)
{
    char text[48];
    app_trace_get_value_string(0, text, (int)sizeof(text), 0, TRACE_GET_DATA_NOMAL);
    rt_kprintf("trace0[0]: %s\n", text);
}
```

### app_trace_is_enabled

Queries whether the specified trace is currently enabled.

**Signature**

```c
int app_trace_is_enabled(int t);
```

**Parameters**

| Parameter | Direction | Meaning                      |
| --------- | --------- | ---------------------------- |
| `t`       | Input     | Trace number `0` through `3` |

**Return Value and Error Codes**

| Return value | Meaning                                        |
| ------------ | ---------------------------------------------- |
| `1`          | Trace is enabled                               |
| `0`          | Trace is disabled, or `t` is out of range      |

**Usage Restrictions and Notes**

- Calling `set_trace_type()` with a valid format enables the trace. Passing `TRC_COUNT` or `TRC_LEGACY_OFF` disables it.
- Checking the enabled state before reading avoids retrieving invalid values from a disabled trace.

**Example**

```c
#include "vna_sdk.h"

void example_app_trace_is_enabled(void)
{
    rt_kprintf("trace0 enabled=%d\n", app_trace_is_enabled(0));
}
```

### app_trace_save_to_mem

Saves complex measurement data from the base sweep data as the reference memory for the specified trace.

**Signature**

```c
void app_trace_save_to_mem(int t, float data[][2]);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                                                                                                                                                     |
| --------- | --------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `t`       | Input     | Trace number `0` through `3`                                                                                                                                                                                                |
| `data`    | Input     | Complex-data array with at least `SWEEP_POINTS` (1001) rows, each containing two `float` values: `[0]` real part and `[1]` imaginary part. Only the first “current base sweep-point count” rows are used; the rest are ignored |

**Return Value and Error Codes**

No return value; nothing is done if `t` is out of range or `data` is `NULL`.

**Usage Restrictions and Notes**

- `data` must contain complex data from the **base sweep data**: only the first “current base sweep-point count” rows are valid (read this count with `vna_sweep_get_points()`; range 101 to 1001), their order matches the base sweep frequency points, and they correspond to the trace's current channel (`0` = S11, `1` = S21). **Do not include Marker interpolation points.** The `vna_data_span_t` supplied to a full-frame subscription callback contains base data (`points` points). `expanded_measured` includes interpolation points when Marker interpolation is present and cannot be used directly in its entirety as base data.
- The buffer is large (approximately 8 KiB). Do not place it on a small task stack; use a static array or heap allocation instead.
- After saving, the trace has reference memory. This API does not automatically switch the display mode; call `app_trace_set_display_mode()` / `app_trace_set_display_math()` when display or math operations are needed.
- This API returns no error. Confirm that `t` and the buffer are valid before calling. Calling from an application thread after pausing the sweep is recommended.

**Example**

```c
#include "vna_sdk.h"

static float s_mem_data[SWEEP_POINTS][2];

void example_app_trace_save_to_mem(void)
{
    vna_data_info_t info;
    /* Paused live measurement, no imported file or concurrent changes. */
    vna_state_t state;
    if (vna_get_state(&state) != VNA_OK || state.running || state.single_pending ||
        state.cfg_gen != state.applied_cfg_gen ||
        vna_data_copy_snapshot(&info, RT_NULL, s_mem_data, RT_NULL, SWEEP_POINTS) != VNA_OK ||
        info.cfg_gen != state.cfg_gen || info.points != state.points ||
        info.expanded_points != info.points) {
        rt_kprintf("need a matching base grid without marker interpolation\n");
        return;
    }
    app_trace_save_to_mem(0, s_mem_data);
    app_trace_set_display_mode(0, DISPLAY_MODE_DATA_MEM);
    rt_kprintf("trace0 memory saved\n");
}
```

### app_trace_set_display_mode

Sets the trace's reference display mode (data only, memory only, or both).

**Signature**

```c
void app_trace_set_display_mode(int t, REF_DISPLAY_MODE mode);
```

**Parameters**

| Parameter | Direction | Meaning                                                                  |
| --------- | --------- | ------------------------------------------------------------------------ |
| `t`       | Input     | Trace number `0` through `3`                                             |
| `mode`    | Input     | `DISPLAY_MODE_DATA`, `DISPLAY_MODE_MEM`, or `DISPLAY_MODE_DATA_MEM`      |

**Return Value and Error Codes**

No return value; nothing is done if `t` is out of range.

**Usage Restrictions and Notes**

- Reference memory must first have been saved with `app_trace_save_to_mem()`. If no memory has been saved, the mode is forced to `DISPLAY_MODE_DATA` regardless of the mode passed.
- Do not pass `DISPLAY_MODE_CNT`; it is not a valid mode.
- This affects only the trace's UI display; the new display mode appears after a subsequent refresh.

**Example**

```c
#include "vna_sdk.h"

void example_app_trace_set_display_mode(void)
{
    app_trace_set_display_mode(0, DISPLAY_MODE_DATA_MEM);
    rt_kprintf("display mode set\n");
}
```

### app_trace_set_display_math

Sets the trace's reference math mode (addition, subtraction, multiplication, or division between data and memory).

**Signature**

```c
void app_trace_set_display_math(int t, REF_DISPLAY_MATH mode);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                                                                                                                        |
| --------- | --------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `t`       | Input     | Trace number `0` through `3`                                                                                                                                                                   |
| `mode`    | Input     | `DISPLAY_MATH_NOMAL`, `DISPLAY_MATH_ADD`, `DISPLAY_MATH_DATA_SUB_MEM`, `DISPLAY_MATH_MEM_SUB_DATA`, `DISPLAY_MATH_MULT`, `DISPLAY_MATH_DATA_DIVI_MEM`, or `DISPLAY_MATH_MEM_DIVI_DATA` |

**Return Value and Error Codes**

No return value; nothing is done if `t` is out of range.

**Usage Restrictions and Notes**

- Reference memory must first have been saved with `app_trace_save_to_mem()`. If no memory has been saved, the math mode is forced to `DISPLAY_MATH_NOMAL` regardless of the mode passed.
- Do not pass `DISPLAY_MATH_CNT`; if an unknown value is passed, the math mode may remain unchanged.
- Division and multiplication are complex operations. Memory data comes from the reference memory saved for this trace (not another trace).
- Results appear in subsequent sweep frames and UI refreshes. The math mode is saved with the calibration/configuration.
- Display mode affects only the UI display. Math mode determines both the result read with `TRACE_GET_DATA_MATH` and the math display in the UI. To display reference memory at the same time, also set the display mode.

**Example**

```c
#include "vna_sdk.h"

void example_app_trace_set_display_math(void)
{
    app_trace_set_display_math(0, DISPLAY_MATH_DATA_SUB_MEM);
    rt_kprintf("math mode set\n");
}
```

### TraceMemClear

Clears the reference memory of the specified trace.

**Signature**

```c
void TraceMemClear(int t);
```

**Parameters**

| Parameter | Direction | Meaning                      |
| --------- | --------- | ---------------------------- |
| `t`       | Input     | Trace number `0` through `3` |

**Return Value and Error Codes**

No return value; nothing is done if `t` is out of range.

**Usage Restrictions and Notes**

- After clearing, the trace no longer has reference memory: display mode returns to `DISPLAY_MODE_DATA`, and math mode returns to `DISPLAY_MATH_NOMAL`.
- The old memory values no longer participate in display or math operations after clearing, and reads with `TRACE_GET_DATA_MEM` are invalid.
- Existing Math results also stop updating after clearing, and the UI returns to displaying current data only.

**Example**

```c
#include "vna_sdk.h"

void example_TraceMemClear(void)
{
    TraceMemClear(0);
    rt_kprintf("trace0 memory cleared\n");
}
```

## 4. Marker APIs

After a Marker setting API succeeds, the UI automatically refreshes the Marker display; the application does not need to refresh it manually. There is no API for reading the active Marker: `enable_marker(m)` makes `m` the active Marker, and `select_last_marker()` / `select_next_marker()` switch among enabled Markers. The application must track the active Marker number itself.

### set_marker_frequency

Sets the frequency position of the specified Marker.

**Signature**

```c
int set_marker_frequency(int m, uint64_t freq);
```

**Parameters**

| Parameter | Direction | Meaning                                          |
| --------- | --------- | ------------------------------------------------ |
| `m`       | Input     | Marker number; must be `0` through `7`           |
| `freq`    | Input     | Target frequency in Hz                           |

**Return Value and Error Codes**

| Return value | Meaning                                                                                                      |
| ------------ | ------------------------------------------------------------------------------------------------------------ |
| `0`          | Setting succeeded                                                                                            |
| `-1`         | Setting failed and the Marker position remains unchanged; read it back with `app_marker_get_frequency()` to confirm |

**Usage Restrictions and Notes**

- `m` is not range-checked. Ensure that `0 <= m < MARKES_MAX`; otherwise, incorrect memory will be accessed.
- A frequency outside the sweep range does not return `-1`: a frequency below the sweep start selects the first sweep frequency point, and one above the sweep stop selects the last sweep frequency point. The return value is still `0`. Use `app_marker_get_frequency()` to read back the actual Marker frequency.
- If the frequency exactly equals a sweep point, the Marker is placed directly on that point. If it falls between two sweep points, the system interpolates an expanded frequency point, and `app_marker_get_index()` returns its index. Expanded data can gain at most `MARKES_MAX` (8) points.
- This API does not automatically enable the Marker or change the active Marker. Call `enable_marker()` before displaying the Marker in the UI.
- Changing the frequency requires rebuilding the expanded data. Call this API from an application thread and avoid setting it repeatedly in a high-frequency loop.

**Example**

```c
#include "vna_sdk.h"

void example_set_marker_frequency(void)
{
    enable_marker(0);
    int rc = set_marker_frequency(0, 100000000ULL); /* 100 MHz */
    uint64_t actual = 0;
    if (rc == 0 && app_marker_get_frequency(0, &actual) == 1) {
        rt_kprintf("marker0 at %u kHz\n", (unsigned int)(actual / 1000u));
    }
}
```

### enable_marker

Enables the specified Marker and makes it the active Marker.

**Signature**

```c
void enable_marker(int m);
```

**Parameters**

| Parameter | Direction | Meaning                                                               |
| --------- | --------- | --------------------------------------------------------------------- |
| `m`       | Input     | Marker number `0` through `7`; nothing is done if it is out of range |

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- Once enabled, this Marker becomes the active Marker. Its frequency position depends on whether it was previously set (it may be an old value or `0`). Call `set_marker_frequency()` immediately afterward to set the frequency, and confirm it by reading it back with `app_marker_get_frequency()`.
- Display elements such as the Marker table are updated after the UI refreshes.
- Use together with `disable_marker()`.

**Example**

```c
#include "vna_sdk.h"

void example_enable_marker(void)
{
    enable_marker(0);
    rt_kprintf("marker0 enabled\n");
}
```

### disable_marker

Disables the specified Marker.

**Signature**

```c
void disable_marker(int m);
```

**Parameters**

| Parameter | Direction | Meaning                                                               |
| --------- | --------- | --------------------------------------------------------------------- |
| `m`       | Input     | Marker number `0` through `7`; nothing is done if it is out of range |

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- Once disabled, the Marker is no longer displayed. `app_marker_get_frequency()`, `app_marker_get_index()`, `app_marker_get_trace_value()`, and `app_marker_get_value_string()` return `0` for it. `app_marker_get_ref()` and `app_marker_set_*()` are unaffected.
- If the disabled Marker was active, the system automatically selects another enabled Marker as active. If no other Marker is enabled, the original number is retained, but that Marker remains disabled.

**Example**

```c
#include "vna_sdk.h"

void example_disable_marker(void)
{
    disable_marker(0);
    rt_kprintf("marker0 disabled\n");
}
```

### select_last_marker

Switches the active Marker to the previous enabled Marker (with a lower number).

**Signature**

```c
void select_last_marker(void);
```

**Parameters**

None.

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- Switches only among enabled Markers and does not wrap around. If there is no enabled Marker before the current one, the active Marker remains unchanged.

**Example**

```c
#include "vna_sdk.h"

void example_select_last_marker(void)
{
    select_last_marker();
    rt_kprintf("active marker moved to previous enabled marker\n");
}
```

### select_next_marker

Switches the active Marker to the next enabled Marker (with a higher number).

**Signature**

```c
void select_next_marker(void);
```

**Parameters**

None.

**Return Value and Error Codes**

No return value.

**Usage Restrictions and Notes**

- Switches only among enabled Markers and does not wrap around. If there is no enabled Marker after the current one, the active Marker remains unchanged.

**Example**

```c
#include "vna_sdk.h"

void example_select_next_marker(void)
{
    select_next_marker();
    rt_kprintf("active marker moved to next enabled marker\n");
}
```

### app_marker_get_frequency

Reads the current frequency of the specified Marker.

**Signature**

```c
int app_marker_get_frequency(int m, uint64_t *freq);
```

**Parameters**

| Parameter | Direction | Meaning                              |
| --------- | --------- | ------------------------------------ |
| `m`       | Input     | Marker number `0` through `7`        |
| `freq`    | Output    | Marker frequency in Hz is written here |

**Return Value and Error Codes**

| Return value | Meaning                                                                                                              |
| ------------ | -------------------------------------------------------------------------------------------------------------------- |
| `1`          | Read succeeded                                                                                                       |
| `0`          | Failed: `m` is out of range, `freq` is `NULL`, or the Marker is not enabled (the output parameter is unchanged)     |

**Usage Restrictions and Notes**

- Valid only for enabled Markers. Call `enable_marker()` to enable the corresponding Marker before reading it.
- The returned frequency is the actual position: if the configured frequency was outside the sweep range, it is the clamped first or last sweep-point frequency; if the Marker is at an interpolated point, it is the interpolated frequency.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_get_frequency(void)
{
    uint64_t freq = 0;
    enable_marker(0); /* Enable the Marker before reading */
    if (app_marker_get_frequency(0, &freq) == 1) {
        rt_kprintf("marker0 freq = %u kHz\n", (unsigned int)(freq / 1000ULL));
    }
}
```

### app_marker_get_index

Reads the expanded-data index corresponding to the specified Marker.

**Signature**

```c
int app_marker_get_index(int m, int *index);
```

**Parameters**

| Parameter | Direction | Meaning                                                                |
| --------- | --------- | ---------------------------------------------------------------------- |
| `m`       | Input     | Marker number `0` through `7`                                          |
| `index`   | Output    | Expanded-data index is written here (starting from `0`, maximum 1008)  |

**Return Value and Error Codes**

| Return value | Meaning                                                                                                               |
| ------------ | --------------------------------------------------------------------------------------------------------------------- |
| `1`          | Read succeeded                                                                                                        |
| `0`          | Failed: `m` is out of range, `index` is `NULL`, or the Marker is not enabled (the output parameter is unchanged)     |

**Usage Restrictions and Notes**

- The returned index can be passed directly as the `index` parameter of `app_trace_get_value()` or `app_trace_get_value_string()` to read the trace value at the Marker position.
- If the Marker is at an interpolated frequency point, the returned index is that interpolation point's index in the expanded data. Expanded data consists of sweep points and Marker interpolation points merged and sorted by frequency.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_get_index(void)
{
    int idx = -1;
    enable_marker(0); /* Enable the Marker before reading */
    if (app_marker_get_index(0, &idx) == 1) {
        rt_kprintf("marker0 expanded index = %d\n", idx);
    }
}
```

### app_marker_get_trace_value

Reads the value of the specified Marker on the specified trace.

**Signature**

```c
int app_marker_get_trace_value(int m, int t, uint8_t mode, float *out);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                            |
| --------- | --------- | -------------------------------------------------------------------------------------------------- |
| `m`       | Input     | Marker number `0` through `7`                                                                      |
| `t`       | Input     | Trace number `0` through `3`                                                                       |
| `mode`    | Input     | Data source: `TRACE_GET_DATA_NOMAL`, `TRACE_GET_DATA_MATH`, or `TRACE_GET_DATA_MEM`                |
| `out`     | Output    | The scalar value read is written here                                                              |

**Return Value and Error Codes**

| Return value | Meaning                                                                                                                                               |
| ------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| `1`          | Read succeeded                                                                                                                                        |
| `0`          | Failed: `m` or `t` is out of range, `out` is `NULL`, the Marker is not enabled, or the Marker index is invalid (the output parameter is unchanged) |

**Usage Restrictions and Notes**

- Equivalent to calling `app_marker_get_index(m, &idx)` and then `app_trace_get_value(t, idx, mode)`. The trace must be enabled and have completed a data refresh. The function may still return `1` if the trace is not enabled or refresh has not completed, but `*out` will be `0.0f` or a stale value. Confirm that a new data frame has been received before reading.
- For `TRC_ADMIT`, `*out` receives the admittance magnitude `|Y|` at the marker in siemens. Check whether the value is finite even when the API returns `1`.
- Smith chart (`TRC_SMITH_JX`, `TRC_SMITH_LC`) and polar (`TRC_POLAR`) traces have no scalar value. This API returns `1` for them, but `*out` is `0.0f`; use `app_marker_get_value_string()` instead.
- `TRACE_GET_DATA_MEM` requires reference memory to have been saved for the trace.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_get_trace_value(void)
{
    float value = 0.0f;
    enable_marker(0); /* Enable the Marker before reading */
    if (app_marker_get_trace_value(0, 0, TRACE_GET_DATA_NOMAL, &value) == 1) {
        rt_kprintf("marker0 trace0 = %d (x1000)\n", (int)(value * 1000.0f));
    }
}
```

### app_marker_get_value_string

Reads the formatted string for the specified Marker on the specified trace (with units or complex-number/equivalent-component formatting).

**Signature**

```c
int app_marker_get_value_string(int m, int t, char *buf, int len, uint8_t mode);
```

**Parameters**

| Parameter | Direction | Meaning                                                                                            |
| --------- | --------- | -------------------------------------------------------------------------------------------------- |
| `m`       | Input     | Marker number `0` through `7`                                                                      |
| `t`       | Input     | Trace number `0` through `3`                                                                       |
| `buf`     | Output    | Buffer for the formatted string; 48 bytes or more is recommended                                   |
| `len`     | Input     | Total buffer size in bytes; must be greater than 0                                                 |
| `mode`    | Input     | Data source: `TRACE_GET_DATA_NOMAL`, `TRACE_GET_DATA_MATH`, or `TRACE_GET_DATA_MEM`                |

**Return Value and Error Codes**

| Return value | Meaning                                                                                                                                                                     |
| ------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `1`          | Read succeeded; the string has been written                                                                                                                                 |
| `0`          | Failed: `m` or `t` is out of range, `buf` is `NULL`, `len <= 0`, the Marker is not enabled, or the Marker index is invalid (`buf` is not written in this case)         |

**Usage Restrictions and Notes**

- Output matches `app_trace_get_value_string()`. `TRC_ADMIT` returns G+jB with units, for example `(12-j16) mS`.
- Before reading, ensure that the Marker is enabled and the trace is enabled and has completed a data refresh (before refresh, a string corresponding to `0` or a stale value may be written). `TRACE_GET_DATA_MEM` requires reference memory to have been saved.
- The buffer is not written on failure. Check the return value before printing.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_get_value_string(void)
{
    char text[48];
    enable_marker(0); /* Enable the Marker before reading */
    if (app_marker_get_value_string(0, 0, text, (int)sizeof(text), TRACE_GET_DATA_NOMAL) == 1) {
        rt_kprintf("marker0 value: %s\n", text);
    }
}
```

### app_marker_set_delta

Enables or disables Marker Delta mode.

**Signature**

```c
int app_marker_set_delta(int enable);
```

**Parameters**

| Parameter | Direction | Meaning                                                   |
| --------- | --------- | --------------------------------------------------------- |
| `enable`  | Input     | Nonzero enables Delta mode; `0` disables it               |

**Return Value and Error Codes**

Returns the Delta mode state after setting: `0` disabled, `1` enabled.

**Usage Restrictions and Notes**

- Delta mode displays differences relative to the reference Marker in the UI. It does not change Marker frequency positions or enabled states.
- Set the reference Marker with `app_marker_set_ref()` and read it with `app_marker_get_ref()`. Ensure that the reference Marker is enabled and has a valid frequency.
- This API returns only `0` or `1`; it never returns a negative value.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_set_delta(void)
{
    int state = app_marker_set_delta(1);
    rt_kprintf("delta mode = %d\n", state);
}
```

### app_marker_set_ref

Sets the reference Marker used by Delta mode.

**Signature**

```c
int app_marker_set_ref(int m);
```

**Parameters**

| Parameter | Direction | Meaning                                        |
| --------- | --------- | ---------------------------------------------- |
| `m`       | Input     | Reference Marker number `0` through `7`        |

**Return Value and Error Codes**

| Return value | Meaning                 |
| ------------ | ----------------------- |
| `0`          | Setting succeeded       |
| `-1`         | `m` is out of range     |

**Usage Restrictions and Notes**

- Changes only the Delta reference Marker number. It does not check whether that Marker is enabled and does not automatically enable Delta mode (use together with `app_marker_set_delta(1)`).

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_set_ref(void)
{
    if (app_marker_set_ref(0) == 0) {
        rt_kprintf("delta ref = %d\n", app_marker_get_ref());
    }
}
```

### app_marker_get_ref

Reads the reference Marker number currently used by Delta mode.

**Signature**

```c
int app_marker_get_ref(void);
```

**Parameters**

None.

**Return Value and Error Codes**

Returns the reference Marker number (`0` through `7`).

**Usage Restrictions and Notes**

- The return value indicates only the currently configured reference number. It does not indicate that the Marker is enabled or that Delta mode is active. To determine whether Delta mode is active, check the return value when calling `app_marker_set_delta()`.
- The default reference number is 0.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_get_ref(void)
{
    rt_kprintf("delta ref marker = %d\n", app_marker_get_ref());
}
```

### app_marker_set_aux

Enables or disables the AUX auxiliary line for the specified Marker.

**Signature**

```c
int app_marker_set_aux(int m, int enable);
```

**Parameters**

| Parameter | Direction | Meaning                                                |
| --------- | --------- | ------------------------------------------------------ |
| `m`       | Input     | Marker number `0` through `7`                          |
| `enable`  | Input     | Nonzero enables the auxiliary line; `0` disables it    |

**Return Value and Error Codes**

| Return value | Meaning                 |
| ------------ | ----------------------- |
| `0`          | Setting succeeded       |
| `-1`         | `m` is out of range     |

**Usage Restrictions and Notes**

- The auxiliary-line master switch controls the overall display of all auxiliary lines. Calling `app_marker_set_aux(m, 1)` also enables the master switch. Calling `app_marker_set_aux(m, 0)` disables only that Marker's auxiliary line and does not disable the master switch. There is no separate API for reading the master switch; the application must track its state. To disable the master switch, call `app_marker_set_aux_all(0)`.
- This API does not check whether the Marker is enabled. Generally, enable the Marker before enabling its auxiliary line.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_set_aux(void)
{
    if (app_marker_set_aux(0, 1) == 0) {
        rt_kprintf("marker0 aux enabled\n");
    }
}
```

### app_marker_set_aux_all

Enables or disables AUX auxiliary lines for all Markers at once (including the auxiliary-line master switch).

**Signature**

```c
int app_marker_set_aux_all(int enable);
```

**Parameters**

| Parameter | Direction | Meaning                                                                  |
| --------- | --------- | ------------------------------------------------------------------------ |
| `enable`  | Input     | Nonzero enables all auxiliary lines; `0` disables all auxiliary lines    |

**Return Value and Error Codes**

Always returns `0`.

**Usage Restrictions and Notes**

- Sets the auxiliary-line master switch and all 8 Markers' auxiliary-line switches to the same state.
- The corresponding Markers must still be enabled for their auxiliary lines to be displayed.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_set_aux_all(void)
{
    (void)app_marker_set_aux_all(1);
    rt_kprintf("all aux lines enabled\n");
}
```

### app_marker_table_show

Shows or hides the Marker information table (Marker Table) on the main UI.

**Signature**

```c
int app_marker_table_show(int enable);
```

**Parameters**

| Parameter | Direction | Meaning                                                       |
| --------- | --------- | ------------------------------------------------------------- |
| `enable`  | Input     | Nonzero shows the Marker table; `0` hides the Marker table    |

**Return Value and Error Codes**

| Return value | Meaning                                                                          |
| ------------ | -------------------------------------------------------------------------------- |
| `0`          | Setting succeeded                                                                |
| `-1`         | Marker table object does not exist (the system main UI has not been initialized) |

**Usage Restrictions and Notes**

- Controls only whether the Marker information table on the main UI is shown or hidden. Do not call from an interrupt, data callback, or while holding `mutex_lvgl`.
- You can call this API to show the table before changing column contents and fonts. See the configuration APIs below.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_table_show(void)
{
    int rc = app_marker_table_show(1);
    rt_kprintf("marker table show rc=%d\n", rc);
}
```

### app_marker_table_bind_trace

Sets the binding between a Marker table entry and a trace.

**Signature**

```c
int app_marker_table_bind_trace(int slot, int trace_id, int enable);
```

**Parameters**

| Parameter  | Direction | Meaning                                                                  |
| ---------- | --------- | ------------------------------------------------------------------------ |
| `slot`     | Input     | Marker table slot `0` through `3`                                        |
| `trace_id` | Input     | Trace number to bind; should be `0` through `3`                          |
| `enable`   | Input     | Nonzero binds (enables the slot); `0` unbinds                            |

**Return Value and Error Codes**

| Return value | Meaning                                                                             |
| ------------ | ----------------------------------------------------------------------------------- |
| `0`          | Setting succeeded                                                                   |
| `-1`         | `slot` is out of range, or `trace_id` is out of range when `enable` is nonzero      |

**Usage Restrictions and Notes**

- Even when unbinding, pass a valid `trace_id` (`0` through `3`); do not pass a negative or out-of-range number.
- Slots `0` through `3` correspond only to trace numbers and are unrelated to Marker numbers (`0` through `7`). Set each slot's displayed information type with `app_marker_table_set_info_type()`.
- This setting is stored in the system configuration and saved by `cal_save()`.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_table_bind_trace(void)
{
    int rc = app_marker_table_bind_trace(0, 1, 1);
    rt_kprintf("bind trace rc=%d\n", rc);
}
```

### app_marker_table_set_info_type

Sets the information type displayed in the specified Marker table slot.

**Signature**

```c
int app_marker_table_set_info_type(int slot, int info_type);
```

**Parameters**

| Parameter   | Direction | Meaning                                                                                       |
| ----------- | --------- | --------------------------------------------------------------------------------------------- |
| `slot`      | Input     | Marker table slot `0` through `3`                                                             |
| `info_type` | Input     | `MARKER_INFO_DATA`(0), `MARKER_INFO_DATA_MEM`(1), or `MARKER_INFO_DATA_TRACE_DELTA`(2)      |

**Return Value and Error Codes**

| Return value | Meaning                                                |
| ------------ | ------------------------------------------------------ |
| `0`          | Setting succeeded                                      |
| `-1`         | `slot` or `info_type` is out of range                  |

**Usage Restrictions and Notes**

- `MARKER_INFO_DATA` displays the current data value; `MARKER_INFO_DATA_MEM` displays current data and reference-memory data; and `MARKER_INFO_DATA_TRACE_DELTA` displays the difference between the data and memory traces.
- Information types involving reference memory require reference memory to have been saved on the corresponding trace before valid values can be displayed.
- This setting is stored in the system configuration and saved by `cal_save()`.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_table_set_info_type(void)
{
    int rc = app_marker_table_set_info_type(0, MARKER_INFO_DATA_MEM);
    rt_kprintf("set info type rc=%d\n", rc);
}
```

### app_marker_table_set_font

Sets the font-size level for the Marker table.

**Signature**

```c
int app_marker_table_set_font(int font_index);
```

**Parameters**

| Parameter    | Direction | Meaning                                                                                  |
| ------------ | --------- | ---------------------------------------------------------------------------------------- |
| `font_index` | Input     | Font level `0` through `3`, corresponding to 16-, 18-, 20-, and 24-pixel fonts, respectively |

**Return Value and Error Codes**

| Return value | Meaning                         |
| ------------ | ------------------------------- |
| `0`          | Setting succeeded               |
| `-1`         | `font_index` is out of range    |

**Usage Restrictions and Notes**

- Do not call from an interrupt, data callback, or while holding `mutex_lvgl`.
- The table uses built-in system fonts; the application does not need to initialize fonts.
- This setting is stored in the system configuration and saved by `cal_save()`.

**Example**

```c
#include "vna_sdk.h"

void example_app_marker_table_set_font(void)
{
    int rc = app_marker_table_set_font(1);
    rt_kprintf("set table font rc=%d\n", rc);
}
```

## 5. Port Extension APIs

### port_open_import_s1p

Imports a one-port Touchstone file (`.s1p`), aligns it to the current sweep frequency points, and saves it as port OPEN compensation data (for port extension).

**Signature**

```c
int port_open_import_s1p(const char *file_path, touchstone_result_t *result);
```

**Parameters**

| Parameter   | Direction | Meaning                                                                                                                                                                                                                                                                  |
| ----------- | --------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `file_path` | Input     | `.s1p` file path, for example `"0:/user/open.s1p"`                                                                                                                                                                                                                       |
| `result`    | Output    | Optional; may be `NULL`. If non-`NULL`, a parsing-result summary is written (`ports`, `output_points`, `valid_records`, `skipped_records`, `first_frequency`, `last_frequency`, `source_reference`). See [Data Files](data-files.md) for field descriptions        |

**Return Value and Error Codes**

| Return value  | Meaning                                                                                                                                                                                                                       |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Greater than 0 | Import succeeded; returns the number of points aligned to the current sweep data (equal to the sweep-point count at import time)                                                                                             |
| `0`           | Failed: `file_path` is `NULL`; the file could not be opened or parsed; the file is not one-port; fewer than 3 valid records exist; or the sweep data (point count or frequencies) changed during parsing                  |

**Usage Restrictions and Notes**

- The single-API example below assumes that continuous sweeping has been paused, the pause has taken effect, and no single-shot request is pending. For the complete procedure, see the [Comprehensive Example](#6-comprehensive-example).
- This API shares a workspace with `s1p_decoder()` and `s2p_decoder()`. Call them serially; this API returns 0 when the workspace is occupied.
- `result` may be `NULL`, and import still works normally. If import fails (returns `0`), the contents of `result` are undefined; read it only when the return value is greater than 0.
- The file must be in one-port Touchstone format. `#` option lines (frequency units HZ/KHZ/MHZ/GHZ, data formats RI/MA/DB, reference impedance R) and `!` comments are supported. See [Data Files](data-files.md) for detailed rules.
- During import, the file's S11 data is aligned to the current sweep frequency points. Sweep points outside the file's frequency range use the values of the file's first or last point.
- On success, the currently saved port OPEN compensation data is overwritten (frequency points come from the current sweep data, and values come from file S11), but **the port extension switch is not enabled automatically**. Call `app_port_extension_set_enable(1)` afterward.
- On failure, the existing compensation data remains unchanged. If the sweep-point count or frequencies change during parsing, the operation aborts and returns `0`. Pausing the sweep with `vna_sweep_set_run(0)` before importing is recommended.
- File I/O and parsing take time. Call from an application thread, not from a data callback or interrupt or while holding the LVGL mutex.

**Example**

```c
#include "vna_sdk.h"

void example_port_open_import_s1p(void)
{
    touchstone_result_t res;
    int points = port_open_import_s1p("0:/user/open.s1p", &res);
    if (points > 0) {
        rt_kprintf("OPEN imported: %d points, valid=%u skipped=%u\n",
                   points, (unsigned)res.valid_records, (unsigned)res.skipped_records);
    } else {
        rt_kprintf("OPEN import failed\n");
    }
    /* result can also be NULL when only success or failure matters */
    points = port_open_import_s1p("0:/user/open.s1p", RT_NULL);
    rt_kprintf("import without result: %d\n", points);
}
```

### app_port_extension_import_s1p

Imports an `.s1p` file for port extension, aligns it to the current sweep frequency points, and saves the port OPEN compensation data.

**Signature**

```c
int app_port_extension_import_s1p(const char *path);
```

**Parameters**

| Parameter | Direction | Meaning                                                                               |
| --------- | --------- | ------------------------------------------------------------------------------------- |
| `path`    | Input     | `.s1p` file path, for example `"0:/user/open.s1p"`; must not be `NULL`                |

**Return Value and Error Codes**

| Return value  | Meaning                                                                                                                                                                          |
| ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Greater than 0 | Import succeeded; returns the aligned point count (equal to the sweep-point count at import time)                                                                                |
| `0`           | Failed: `path` is `NULL`, or parsing, port, point-count, sweep-data-change, or similar failure occurred (same as `port_open_import_s1p()`)                                      |

**Usage Restrictions and Notes**

- This API is equivalent to `port_open_import_s1p(path, NULL)`: it imports the same port OPEN compensation data through the same parsing and alignment path, **not a different kind of data from `port_open_import_s1p()`**.
- Use this API when the parsing-result summary is not needed. If information such as `valid_records` and `skipped_records` is required, use `port_open_import_s1p()` and pass `result`.
- It does not automatically enable port extension; call `app_port_extension_set_enable(1)` after a successful import.
- Other restrictions (file format, pausing the sweep, calling from an application thread, not holding the LVGL lock, and so on) are the same as for `port_open_import_s1p()`.

**Example**

```c
#include "vna_sdk.h"

void example_app_port_extension_import_s1p(void)
{
    int points = app_port_extension_import_s1p("0:/user/open.s1p");
    if (points > 0) {
        rt_kprintf("port extension data imported: %d points\n", points);
    } else {
        rt_kprintf("port extension import failed\n");
    }
}
```

### app_port_extension_set_enable

Enables or disables port extension.

**Signature**

```c
int app_port_extension_set_enable(int enable);
```

**Parameters**

| Parameter | Direction | Meaning                                                  |
| --------- | --------- | -------------------------------------------------------- |
| `enable`  | Input     | Nonzero enables port extension; `0` disables it          |

**Return Value and Error Codes**

| Return value | Meaning                                                                                          |
| ------------ | ------------------------------------------------------------------------------------------------ |
| `0`          | Setting succeeded; port extension is now disabled                                                |
| `1`          | Setting succeeded; port extension is now enabled                                                 |
| `-1`         | `enable` is nonzero, but port extension data has not been imported/saved, so it cannot be enabled |

**Usage Restrictions and Notes**

- When enabled, the saved S1P data is realigned to the current sweep data. If the sweep frequencies or point count are changed later, first call `app_port_extension_set_enable(0)` and then `app_port_extension_set_enable(1)`, or reimport the file, to refresh the alignment.
- A return value of `1` indicates only that the switch is enabled. For port extension to take effect in sweep data, calibration error terms must have been applied by the device (for example, by loading a valid calibration or completing calibration). If calibration has not been applied, port extension compensation is not applied to sweeps. Use `vna_get_state()` to read `cal_status` and check the `VNA_CAL_STATUS_APPLIED` bit. The lower 4 bits indicate acquisition state only; see [Calibration](calibration.md) for details.
- This API changes only the switch and resampled data. It does not immediately recalculate the current frame or request a UI redraw. It takes effect starting with the next sweep frame.
- Call from an application thread. Before file-related import, pause the sweep as described for `port_open_import_s1p()`.

**Example**

```c
#include "vna_sdk.h"

void example_app_port_extension_set_enable(void)
{
    /* Import port extension data first: port_open_import_s1p("0:/user/open.s1p", RT_NULL) */
    int state = app_port_extension_set_enable(1);
    if (state == 1) {
        rt_kprintf("port extension enabled, points=%d\n", app_port_extension_get_points());
    } else {
        rt_kprintf("port extension not enabled: %d\n", state);
    }
}
```

### app_port_extension_get_enable

Reads whether port extension is currently enabled.

**Signature**

```c
int app_port_extension_get_enable(void);
```

**Parameters**

None.

**Return Value and Error Codes**

| Return value | Meaning                    |
| ------------ | -------------------------- |
| `1`          | Port extension is enabled  |
| `0`          | Port extension is disabled |

**Usage Restrictions and Notes**

- Reflects only the switch state; it does not indicate that data has been saved or that calibration is currently applied. Whether port extension actually participates in sweeping also requires calibration to be applied (after successfully calling `vna_get_state(&state)`, check `state.cal_status & VNA_CAL_STATUS_APPLIED`).

**Example**

```c
#include "vna_sdk.h"

void example_app_port_extension_get_enable(void)
{
    rt_kprintf("port extension enabled=%d\n", app_port_extension_get_enable());
}
```

### app_port_extension_get_points

Reads the number of points in the saved port extension data.

**Signature**

```c
int app_port_extension_get_points(void);
```

**Parameters**

None.

**Return Value and Error Codes**

| Return value  | Meaning                                                                                                                               |
| ------------- | ------------------------------------------------------------------------------------------------------------------------------------- |
| Greater than 0 | Number of points in the saved port extension data (the aligned point count at import time, equal to the sweep-point count at import time) |
| `0`           | No port extension data has been saved                                                                                                  |

**Usage Restrictions and Notes**

- Returns the aligned point count saved at import time. Changing the sweep-point count later does not change this return value (enabling port extension resamples according to the new sweep data, but the saved source point count remains the value from import time).
- Use the return value to determine whether data must be imported before enabling port extension.

**Example**

```c
#include "vna_sdk.h"

void example_app_port_extension_get_points(void)
{
    rt_kprintf("port extension points=%d\n", app_port_extension_get_points());
}
```

## 6. Comprehensive Example

In live measurement mode, this example configures a trace and Marker, pauses continuous sweeping and waits for the pause to take effect, then triggers one measurement. It reads the Marker and imports and enables port extension only after confirming that the frame is new and the configuration matches. The example retains the modified trace, Marker, and port extension settings, and restores continuous sweeping to its original state on exit. The Marker value read is the value before compensation is imported.

```c
#include "vna_sdk.h"

static void frame_ready(const vna_data_span_t *frame, void *user)
{
    (void)frame;
    (void)user;
}

int example_trace_marker_port_workflow(void)
{
    int running;
    vna_state_t before;
    vna_data_info_t frame;
    vna_sub_t sub = 0;
    char value[48];
    if (vna_sweep_get_run(&running) != VNA_OK || vna_sweep_set_run(0) != VNA_OK)
        return -1;
    int rc = -1;
    if (vna_sweep_wait_applied(3000) != VNA_OK)
        goto cleanup;
    set_trace_type(0, TRC_LOGMAG);
    set_trace_channel(0, 0);
    enable_marker(0);
    if (set_marker_frequency(0, 100000000ULL) != 0 ||
        vna_meas_subscribe_data(frame_ready, RT_NULL, 0, &sub) != VNA_OK ||
        vna_get_state(&before) != VNA_OK || before.running || before.single_pending ||
        before.cfg_gen != before.applied_cfg_gen ||
        vna_meas_trigger_single() != VNA_OK ||
        vna_meas_wait_data(sub, 3000) != VNA_OK ||
        vna_data_get_info(&frame) != VNA_OK ||
        frame.data_seq == before.data_seq || frame.cfg_gen != before.cfg_gen)
        goto cleanup;
    if (!app_trace_is_enabled(0) ||
        !app_marker_get_value_string(0, 0, value, sizeof(value), TRACE_GET_DATA_NOMAL))
        goto cleanup;
    rt_kprintf("marker value: %s\n", value);
    if (!app_elf_stop_requested() &&
        port_open_import_s1p("0:/user/open.s1p", RT_NULL) > 0 &&
        app_port_extension_set_enable(1) == 1)
        rc = 0;
cleanup:
    if (sub && vna_meas_unsubscribe(sub) != VNA_OK)
        rc = -1;
    if (running && (vna_sweep_set_run(1) != VNA_OK ||
                    vna_sweep_wait_applied(3000) != VNA_OK))
        rc = -1;
    return rc;
}
```
