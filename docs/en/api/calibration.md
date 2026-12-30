# Calibration

> [中文版](../../api/校准.md)

> **Example Usage**　Except for complete applications containing `main()`, all code below consists of API fragments. Place the required functions in your own application, call them from an appropriate thread, and add initialization, error handling, and exit cleanup. For independently buildable applications, see the [examples directory](../../../examples/README.md).

This document describes the VNA calibration APIs: saving and loading calibration files, reading calibration file information, performing individual calibration acquisitions and completing calibration, setting electrical delay compensation, and importing/saving calibration kit models. The APIs are declared in `vna/vna_api.h` and are available by including `vna_sdk.h`.

For general conventions (paths, threads, error codes, etc.), see [Common APIs and Conventions](common-and-conventions.md). For frequency and point-count settings, see [Sweep](sweep.md). For port open compensation (port extension), see [Traces, Markers, and Ports](traces-markers-and-ports.md).

## 1. Usage Overview

A complete calibration workflow:

1. Configure the frequency range, sweep point count, IF bandwidth, and averaging count as described in [Sweep](sweep.md), and keep the device properly connected.
2. After the operator changes the calibration standard and confirms the connection, submit the corresponding individual action with `app_cal_start()`. Do not change the connection until each acquisition has finished. Perform `CALSTAT_OPEN` (open), `CALSTAT_SHORT` (short), `CALSTAT_LOAD` (load), and `CALSTAT_THRU` (through) in sequence.
3. After all four acquisitions are complete, pass `CAL_FUN_DONE` to calculate the error terms and apply them to the sweep. To clear the current calibration, pass `CAL_FUN_RESET`.
4. After confirming that `cal_busy == 0` and that `VNA_CAL_STATUS_APPLIED` is set in `cal_status`, use `cal_save()` to save the calibration as a `.cal` file and `cal_recall()` to reload it. If you only need to inspect the frequency range and point count stored in a file, use `cal_file_parse()`; it does not change the instrument's current state.
5. To use a custom calibration kit model (Open/Short/Load parameters), load it from an XML file with `RecallCalkit()` and save it as an XML file with `calkitSavePath()`.

**API Summary**

| API | Purpose |
|---|---|
| `cal_save` | Save the current calibration and configuration to a `.cal` file |
| `cal_recall` | Load calibration and configuration from a `.cal` file |
| `cal_file_parse` | Parse a `.cal` file read-only and retrieve its start/stop frequencies and point count |
| `app_cal_start` | Submit a calibration action and check whether it was accepted, without displaying a system tooltip |
| `cal_fun_with_tooltip` | Trigger a calibration action (acquisition/completion/reset), displaying a wait tooltip during acquisition |
| `cal_fun` | Trigger a calibration action (acquisition/completion/reset) without displaying a visible tooltip |
| `set_electrical_delay` | Set electrical delay compensation (the value is actually used in nanoseconds) |
| `RecallCalkit` | Load a calibration kit model from an XML file |
| `calkitSavePath` | Save the current calibration kit model as an XML file |

## 2. Constants and Global State

### Calibration Action and Status Macros

| Macro | Value | Meaning |
|---|---:|---|
| `CALSTAT_LOAD` | `1<<0` | Load calibration acquisition action (can also be read as a calibration status bit) |
| `CALSTAT_OPEN` | `1<<1` | Open calibration acquisition action (can also be read as a calibration status bit) |
| `CALSTAT_SHORT` | `1<<2` | Short calibration acquisition action (can also be read as a calibration status bit) |
| `CALSTAT_THRU` | `1<<3` | Through calibration acquisition action (can also be read as a calibration status bit) |
| `CAL_FUN_DONE` | `0x20` | Complete calibration: calculate and apply the error terms |
| `CAL_FUN_RESET` | `0x40` | Reset calibration: clear the current calibration state |

These macros are used for the `calstate` parameter of `app_cal_start()` / `cal_fun()` / `cal_fun_with_tooltip()`. Pass only one action at a time; do not combine them bitwise. `CALSTAT_*` values are also calibration status bits. The low 4 bits of the device's current calibration state can be tested using `VNA_CAL_ACTION_LOAD/OPEN/SHORT/THRU` (see [Common APIs and Conventions](common-and-conventions.md)) or the `CALSTAT_*` values here.

### Global Acquisition Progress: `user_cal_stata`

`extern uint16_t user_cal_stata;` is a bitmap of calibration acquisition progress, automatically set and cleared by the system during acquisition: it is nonzero while acquisition is in progress and 0 when acquisition has finished or is not in progress. Observe this variable as read-only; **do not write to it directly**. The header does not expose numeric macros for its internal bits, so do not hard-code bit values in your code. Note that this variable is cleared immediately when `CAL_FUN_DONE` is triggered, so it cannot be used to determine whether completion calculations have finished. `VNA_EVT_CAL_STATE`, `VNA_EVT_CAL_DONE`, and `VNA_EVT_CAL_FAILED` in `vna/vna_std.h` are currently not returned through the public API and cannot be used to wait for calibration completion.

### `.cal` File Notes

- A `.cal` file stores the complete current calibration data together with display configuration such as traces and the Marker table. It is approximately 127 KiB and is not an ordinary text file.
- The file path is passed directly to the device file system (TF card) for opening. An absolute path in the form `"0:/..."` is recommended, for example `"0:/cal/user.cal"`; the containing directory must already exist. The `0:/cal/` directory used in the examples is not created automatically. Create it on the TF card in advance, or use an existing directory instead.
- Files generated by `cal_save()` contain both calibration error terms and sweep configuration; loading them with `cal_recall()` replaces the current calibration, frequency, point count, and other settings.
- Compatible formats generated by older firmware versions can also be loaded.

## 3. API Reference

### cal_save

Save the current calibration data and configuration to a `.cal` file.

**Signature**

```c
uint8_t cal_save(char *cal_path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cal_path` | Input | Destination file path (NUL-terminated), for example `"0:/cal/user.cal"`; must not be `NULL`, and the containing directory must already exist |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Saved successfully |
| `1` | Save failed. Possible causes include an invalid path, busy calibration, insufficient temporary memory, or a file open, write, or close failure |

**Usage Restrictions and Notes**

- For a full path that includes a volume prefix, the prefix also counts toward the length. Do not pass a null pointer, an empty string, or a path longer than 254 bytes (excluding the terminator). Overlong paths are rejected and are not truncated before writing.
- The saved content comes from the current instrument state, including calibration data, frequency and point-count settings, and display settings such as traces and the Marker table.
- An existing destination file is overwritten. A missing directory is not created automatically, and the call fails.
- Saving also requires approximately 127 KiB of temporary heap memory for a configuration snapshot. Do not modify the calibration configuration concurrently while the file is being written. File reading and writing are time-consuming; call this function from an application thread, not from a data callback or interrupt, or while holding the LVGL mutex.
- Ensure that the TF card is mounted and has sufficient free space.
- Do not save while calibration acquisition or `CAL_FUN_DONE` calculations are in progress, to avoid saving incomplete calibration data.

**Example**

```c
#include "vna_sdk.h"

void example_cal_save(void)
{
    uint8_t rc = cal_save("0:/cal/user.cal");
    if (rc == 0) {
        rt_kprintf("cal saved\n");
    } else {
        rt_kprintf("cal save failed: %u\n", (unsigned)rc);
    }
}
```

### cal_recall

Load calibration and configuration from a `.cal` file.

**Signature**

```c
uint8_t cal_recall(char *cal_path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cal_path` | Input | `.cal` file path (NUL-terminated), for example `"0:/cal/user.cal"` |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Loaded successfully |
| `1` | Incompatible file version or format identifier |
| `2` | Incomplete data: file length/layout mismatch, read failure, or insufficient temporary memory |
| `3` | File open failed (the file does not exist, permission was denied, etc.) |

**Usage Restrictions and Notes**

- On failure, a nonzero value is returned and the instrument's current calibration and configuration remain unchanged.
- On success, the file contents replace the current calibration data, sweep frequency and point count, traces, and display configuration, and the trace and frequency data are reinitialized. Any previously unsaved measurement settings are overwritten.
- It is recommended to pause continuous sweeping first (`vna_sweep_set_run(0)` and confirm the pause with `vna_sweep_wait_applied()`), then load the file and restore sweeping according to the run state before the call.
- Approximately 127 KiB of temporary heap memory is required, and reading the file is time-consuming. Call this function from an application thread, not from a data callback or interrupt, or while holding the LVGL mutex.
- Do not call this function while calibration acquisition or `CAL_FUN_DONE` calculations are in progress.

**Example**

```c
#include "vna_sdk.h"

void example_cal_recall(void)
{
    int was_running;
    if (vna_sweep_get_run(&was_running) != VNA_OK ||
        vna_sweep_set_run(0) != VNA_OK)
        return;
    if (vna_sweep_wait_applied(3000) == VNA_OK) {
        uint8_t rc = cal_recall("0:/cal/user.cal");
        rt_kprintf("cal recall rc=%u\n", (unsigned)rc);
    } else {
        rt_kprintf("pause failed, recall skipped\n");
    }
    if (was_running && (vna_sweep_set_run(1) != VNA_OK ||
                        vna_sweep_wait_applied(3000) != VNA_OK))
        rt_kprintf("could not confirm sweep restart\n");
}
```

### cal_file_parse

Parse a `.cal` file read-only and retrieve the start frequency, stop frequency, and sweep point count stored in the file.

**Signature**

```c
uint8_t cal_file_parse(char *cal_path, uint64_t *start, uint64_t *stop, uint16_t *points);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `cal_path` | Input | `.cal` file path (NUL-terminated) |
| `start` | Output | Receives the start frequency in Hz |
| `stop` | Output | Receives the stop frequency in Hz |
| `points` | Output | Receives the sweep point count |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Parsed successfully; `start`, `stop`, and `points` have been written |
| `1` | Incompatible file version or format identifier |
| `2` | A supplied pointer is null, temporary memory is insufficient, the file length/layout does not match, or reading failed |
| `3` | File open failed |

**Usage Restrictions and Notes**

- When a nonzero value is returned, the output parameters retain the values they had before the call.
- This API only reads the file. It does not change the current calibration, sweep settings, or UI state, and can be called while sweeping is running.
- Approximately 127 KiB of temporary heap memory is required, and reading the file is time-consuming. Call this function from an application thread and do not place it in a high-frequency loop.
- Start and stop frequencies are in Hz, and the point count is the sweep point count used when the file was saved.

**Example**

```c
#include "vna_sdk.h"

void example_cal_file_parse(void)
{
    uint64_t start = 0;
    uint64_t stop = 0;
    uint16_t points = 0;
    uint8_t rc = cal_file_parse("0:/cal/user.cal", &start, &stop, &points);
    if (rc == 0) {
        rt_kprintf("cal file: %u kHz .. %u kHz, points=%u\n",
                   (unsigned int)(start / 1000ULL), (unsigned int)(stop / 1000ULL),
                   (unsigned)points);
    } else {
        rt_kprintf("cal file parse failed: %u\n", (unsigned)rc);
    }
}
```

### app_cal_start

```c
int app_cal_start(uint8_t calstate);
```

Submit a single calibration action from an application thread. `calstate` is one acquisition action from the table above, `CAL_FUN_DONE`, or `CAL_FUN_RESET`. Do not call this function from a callback or interrupt, or while holding `mutex_lvgl`. Use one control thread to manage the complete workflow, and do not operate calibration simultaneously through the device menu or another application during that workflow.

| Return value | Meaning |
|---|---|
| `VNA_OK` | The individual acquisition or calculation has been accepted, or the reset action has been performed. Completion status must still be checked for asynchronous operations. |
| `VNA_ERR_BUSY` | Acquisition or calculation is in progress; the new action was not accepted |
| `VNA_ERR_PARAM` | Invalid action value |
| `VNA_ERR_NOMEM` | A tooltip object could not be created, or a calculation thread could not be created or started |
| `VNA_ERR_STATE` | The request to start sweeping could not be submitted |

Acquisition may enable continuous sweeping and restore the run state from before calibration as needed after it finishes. After `vna_get_state(&state)` succeeds, `state.cal_busy` equal to 1 indicates that work is still in progress. Once idle, check the corresponding acquisition bit or `VNA_CAL_STATUS_APPLIED`. The operator must still confirm that the calibration standard is connected correctly. A timeout or exit request does not cancel an accepted action; stop subsequent steps, confirm that the device is idle, and then handle the situation.

### cal_fun_with_tooltip

Trigger one calibration action (acquire one item, complete calibration, or reset calibration). A wait tooltip is displayed on the UI during acquisition and closes automatically when the action finishes.

**Signature**

```c
void cal_fun_with_tooltip(uint8_t calstate);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `calstate` | Input | A single calibration action: `CALSTAT_LOAD`, `CALSTAT_OPEN`, `CALSTAT_SHORT`, `CALSTAT_THRU`, `CAL_FUN_DONE`, or `CAL_FUN_RESET`; other values are ignored |

**Return Values and Error Codes**

No return value; an unsupported `calstate` causes no operation.

**Usage Restrictions and Notes**

- **Acquisition actions** (`CALSTAT_*`): the function returns immediately, and the actual acquisition completes in the background, typically requiring one complete frame (depending on the current averaging count). If sweeping is paused, the system starts it automatically. After acquisition finishes, the system automatically updates the calibration state and closes the tooltip.
- **Complete calibration** (`CAL_FUN_DONE`): clears acquisition progress, calculates the error terms in the background and applies them to the sweep, refreshes the UI, then sounds a beep and closes the tooltip when finished. Any calibration action triggered again while calculation is in progress is ignored. With the companion firmware, progress and application status can be determined from `cal_busy` and `cal_status` returned by `vna_get_state()`.
- **Reset calibration** (`CAL_FUN_RESET`): clears the current calibration state without displaying a tooltip. The tooltip and non-tooltip versions behave identically.
- While calibration acquisition is in progress or completion calculations have not finished, subsequent acquisition/completion calls are ignored. Wait for the current action to finish before triggering the next item.
- You can poll `user_cal_stata` for 0 to determine whether one **acquisition** has finished; do not use it to determine whether `CAL_FUN_DONE` calculations have finished.
- Call only from an application thread, not from a data callback or interrupt, or while holding the LVGL mutex. Before calling, ensure that the RF port is connected as required for the calibration standard.
- Acquisition requires an actual measured sweep. Calculations use the calibration data already acquired; confirm that the previous item succeeded before starting the next one.

**Example**

```c
#include "vna_sdk.h"

void example_cal_fun_with_tooltip(void)
{
    /* Call only after the operator connects the OPEN standard. */
    cal_fun_with_tooltip(CALSTAT_OPEN);
}
```

### cal_fun

Trigger one calibration action (acquire one item, complete calibration, or reset calibration). This provides the same functionality as `cal_fun_with_tooltip()`, but does not display a visible wait tooltip.

**Signature**

```c
void cal_fun(uint8_t calstate);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `calstate` | Input | A single calibration action: `CALSTAT_LOAD`, `CALSTAT_OPEN`, `CALSTAT_SHORT`, `CALSTAT_THRU`, `CAL_FUN_DONE`, or `CAL_FUN_RESET`; other values are ignored |

**Return Values and Error Codes**

No return value; an unsupported `calstate` causes no operation.

**Usage Restrictions and Notes**

- Behavior, parameter values, and restrictions are identical to `cal_fun_with_tooltip()`, except that no visible wait tooltip is displayed.
- `CAL_FUN_RESET` behaves identically in both functions, and neither displays a tooltip.
- If the application creates its own UI, use this function to prevent a system tooltip from appearing over the application UI. Use `cal_fun_with_tooltip()` if a system tooltip is desired.
- All other notes (asynchronous completion, ignoring repeated triggers, and not calling while holding a lock or from a callback) are the same as for `cal_fun_with_tooltip()`.
- This function provides no visible completion indication; check the state as shown in the comprehensive example below. Use `app_cal_start()` when you need to confirm whether a command was accepted.

**Example**

```c
#include "vna_sdk.h"

void example_cal_fun(void)
{
    cal_fun(CAL_FUN_RESET);
    rt_kprintf("cal reset requested\n");
}
```

### set_electrical_delay

Set the electrical delay compensation value (used to correct phase delay introduced by test cables and similar items).

**Signature**

```c
void set_electrical_delay(float picoseconds);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `picoseconds` | Input | Electrical delay compensation value. **Although the parameter is named picoseconds, pass the value in nanoseconds (ns)**: for example, pass `1.0f` to compensate for 1 ns |

**Return Values and Error Codes**

No return value, and no range checking is performed.

**Usage Restrictions and Notes**

- Pass values in nanoseconds. Do not pass picoseconds based on the parameter name, or the compensation will be 1000 times too large.
- The setting is stored in the current configuration, saved by `cal_save()`, and restored by `cal_recall()`; it is cleared by a system preset reset.
- This function only changes the value. It does not immediately recalculate the current frame's traces or refresh the UI. It takes effect starting with the next sweep frame (when the value is nonzero, phase compensation is applied to S11; S21 is unaffected).
- This API only assigns the value and can be called directly from an application thread. Set it to 0 to disable electrical delay compensation.

**Example**

```c
#include "vna_sdk.h"

void example_set_electrical_delay(void)
{
    /* The parameter is named picoseconds, but the value is used in ns: compensate 1.5 ns here. */
    set_electrical_delay(1.5f);
    rt_kprintf("electrical delay set to 1.5 ns\n");
}
```

### RecallCalkit

Load a custom calibration kit model (OPEN/SHORT/LOAD parameters) from an XML file and update the model used for calibration calculations.

**Signature**

```c
uint8_t RecallCalkit(char *path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `path` | Input | Calibration kit XML file path (NUL-terminated), for example `"0:/cal/calkit.xml"`, in the same format as files saved by `calkitSavePath()` |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Loaded successfully |
| `1` | File open failed or XML parsing failed (empty root node) |
| `2` | The file is missing the `OPEN` node |
| `3` | The file is missing the `SHORT` node |
| `4` | The file is missing the `LOAD` node |

**Usage Restrictions and Notes**

- Nodes are checked in the order `OPEN` → `SHORT` → `LOAD`, and the return value is the last error detected. For example, if both `OPEN` and `LOAD` are missing, `4` is returned.
- If a node is missing from the file, its corresponding parameters are treated as 0; other nodes that exist are still read and immediately update the calibration kit model (even when `2`, `3`, or `4` is returned). If the original model must remain unchanged, check the return value or ensure that the file is complete.
- Parameter values are not validated for reasonableness. Confirm that the file contents are correct before loading.
- File reading and writing are time-consuming. Call this function from an application thread, not from a data callback or interrupt, or while holding the LVGL mutex; the directory must exist.

**Example**

```c
#include "vna_sdk.h"

void example_RecallCalkit(void)
{
    uint8_t rc = RecallCalkit("0:/cal/calkit.xml");
    if (rc == 0) {
        rt_kprintf("calkit loaded\n");
    } else {
        rt_kprintf("calkit load failed: %u\n", (unsigned)rc);
    }
}
```

### calkitSavePath

Save the current calibration kit model as an XML file.

**Signature**

```c
uint8_t calkitSavePath(char *path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `path` | Input | Destination XML file path (NUL-terminated), for example `"0:/cal/calkit.xml"`; the containing directory must already exist |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Saved successfully |
| `1` | The destination file could not be opened or created |

**Usage Restrictions and Notes**

- The file content is XML. The root node `CALKIT` contains the `NAME`, `OPEN`, `SHORT`, and `LOAD` nodes. The child tags of `OPEN` are `C0`, `C1`, `C2`, `C3`, `offset_Z0`, `offset_delay`, and `offset_loss`; the child tags of `SHORT` are `L0`, `L1`, `L2`, `L3`, `offset_Z0`, `offset_delay`, and `offset_loss`; and the child tags of `LOAD` are `PARLLEL_C`, `Seriers_L`, `Resistance`, `offset_Z0`, `offset_delay`, and `offset_loss`. Preserve the tag spellings when manually editing the file. It is recommended to first save the current model with `calkitSavePath()` as a template and then modify that file.
- An existing destination file is overwritten. If the directory does not exist, the call fails and the directory is not created automatically.
- The current calibration kit model is saved; calibration does not need to have been completed. File writing is time-consuming. Call this function from an application thread, not from a data callback or interrupt, or while holding the LVGL mutex.

**Example**

```c
#include "vna_sdk.h"

void example_calkitSavePath(void)
{
    uint8_t rc = calkitSavePath("0:/cal/calkit.xml");
    if (rc == 0) {
        rt_kprintf("calkit saved\n");
    } else {
        rt_kprintf("calkit save failed: %u\n", (unsigned)rc);
    }
}
```

## 4. Comprehensive Example

The following example binds each manual confirmation to one action. The UI passes confirmation events to the application thread, which calls `example_cal_step()` once for each confirmation received. It does not wait inside an LVGL callback. Before starting, back up any calibration files that must be retained, confirm that the sweep settings have taken effect, and prepare the `0:/cal/` directory. The reset in this example clears the existing calibration, and saving overwrites a file with the same name.

| Step | Operator confirmation | Action |
|---|---|---|
| 0 | The old calibration may be cleared | RESET |
| 1 | An open calibration standard is connected to port 1 | OPEN |
| 2 | The open standard on port 1 has been replaced with a short calibration standard | SHORT |
| 3 | The standard on port 1 has been replaced with a matched load | LOAD |
| 4 | The two ports have been connected through as required by the calibration scheme | THRU |
| 5 | All four items have been acquired; start calculation | DONE |
| 6 | Confirm saving this calibration | Save file |

```c
#include "vna_sdk.h"

static unsigned next_step;

int example_cal_step(unsigned confirmed_step)
{
    static const uint8_t action[] = {
        CAL_FUN_RESET, CALSTAT_OPEN, CALSTAT_SHORT, CALSTAT_LOAD,
        CALSTAT_THRU, CAL_FUN_DONE
    };
    vna_state_t state;
    if (confirmed_step != next_step || next_step > 6)
        return VNA_ERR_PARAM;
    if (app_elf_stop_requested() || vna_get_state(&state) != VNA_OK)
        return VNA_ERR_STATE;
    if (state.cal_busy)
        return VNA_ERR_BUSY;
    if (next_step == 6) {
        if (!(state.cal_status & VNA_CAL_STATUS_APPLIED))
            return VNA_ERR_STATE;
        if (cal_save("0:/cal/user.cal") != 0)
            return VNA_ERR_IO;
        next_step = 0;
        return VNA_OK;
    }

    uint8_t cmd = action[next_step];
    int rc = app_cal_start(cmd);
    if (rc != VNA_OK)
        return rc;
    for (unsigned elapsed = 0; ; elapsed += 20) {
        if (app_elf_stop_requested() || vna_get_state(&state) != VNA_OK)
            return VNA_ERR_STATE;
        if (!state.cal_busy)
            break;
        if (elapsed >= 30000)
            return VNA_ERR_TIMEOUT;
        rt_thread_mdelay(20);
    }
    if (cmd != CAL_FUN_RESET) {
        uint32_t mask = cmd == CAL_FUN_DONE ? VNA_CAL_STATUS_APPLIED : cmd;
        if (!(state.cal_status & mask))
            return VNA_ERR_STATE;
    }
    ++next_step;
    return VNA_OK;
}
```

Proceed to the next step only when `VNA_OK` is returned. Do not automatically retry or save after a timeout, configuration change, or connection error. After confirming that the device is idle, the operator may confirm again to restart from step 0, with the application resetting `next_step` to 0. The 30 seconds in the example is a wait limit and can be adjusted according to the point count, bandwidth, and averaging count.
