# Data Files

> [中文版](../../api/数据文件.md)

> **Example Usage**　Except for complete applications containing `main()`, all code below consists of API fragments. Place the required functions in your own application, call them from an appropriate thread, and add initialization, error handling, and exit cleanup. For independently buildable applications, see the [examples directory](../../../examples/README.md).

**Confirm the data source first.** Loading a Touchstone file for display through the device browser or `s1p_decoder()` / `s2p_decoder()` updates the host display and Marker data, but does not publish a measured frame: `vna_data_*`, data subscriptions, and CSV use only data published by measurements. If no data has been acquired yet, CSV returns `VNA_ERR_STATE`. To export the contents of an imported file, read the original file directly. `port_open_import_s1p()` only imports port open compensation data and does not affect the display.

This document describes file-related data APIs: loading Touchstone files (`.s1p` / `.s2p`), exporting CSV, capturing screenshots, and Touchstone-related types and file-format rules. The APIs are declared in `vna/vna_api.h`, `vna/vna_std.h`, and `vna/touchstone_parser.h`, and are available by including `vna_sdk.h`.

For general conventions, see [Common APIs and Conventions](common-and-conventions.md). For the extended-data global arrays, see [Measurement and Data](measurement-and-data.md). For importing port open compensation, see [Traces, Markers, and Ports](traces-markers-and-ports.md).

## 1. Usage Overview

**API Summary**

| API | Declared in | Purpose |
|---|---|---|
| `s1p_decoder` | `vna/vna_api.h` | Read a `.s1p` file and load it into the current display data |
| `s2p_decoder` | `vna/vna_api.h` | Read a `.s2p` file and load it into the current display data (S11 and S21) |
| `vna_data_export_csv` | `vna/vna_std.h` | Export the extended data from the most recent measured frame to a CSV file |
| `capture` | `vna/vna_api.h` | Save the image already prepared by the device screenshot process as a BMP bitmap file |

**Path Conventions**

- The device accesses files through the TF card. Paths generally have the form `"0:/user/demo.s1p"` or `"0:/trace.csv"` and are NUL-terminated.
- When a path beginning with `/` is passed to `vna_data_export_csv()`, the `0:` prefix is added automatically. `s1p_decoder()`, `s2p_decoder()`, and `capture()` pass the path directly to the file system for opening, so use a complete `"0:/..."` path.
- Directories must already exist; the system does not create subdirectories automatically. The `"0:/image"` directory is created at device startup for screenshots.
- `s1p_decoder()`, `s2p_decoder()`, `port_open_import_s1p()`, and `app_port_extension_import_s1p()` share a parsing buffer. Call them serially even when the files differ. With the companion firmware, a concurrent import returns 0 immediately; it is not queued, and busy status is not distinguished from a parsing failure.
- File operations are time-consuming. Call these APIs only from an application thread, not from a data callback, point-by-point callback, or interrupt, or while holding the LVGL mutex. Avoid concurrent reads and writes to the same file.

## 2. Related Types

### `touchstone_status_t`

Enumeration of Touchstone parsing status codes. The public import APIs do not return these negative values directly; instead, they convert them to a returned point count (success) or `0` (failure). This enumeration is defined in `vna/touchstone_parser.h` to help explain parsing status.

| Enumeration | Value | Meaning |
|---|---:|---|
| `TOUCHSTONE_OK` | 0 | Parsing succeeded |
| `TOUCHSTONE_ERR_ARGUMENT` | -1 | Invalid argument |
| `TOUCHSTONE_ERR_OPEN` | -2 | File open failed |
| `TOUCHSTONE_ERR_READ` | -3 | File read failed |
| `TOUCHSTONE_ERR_REWIND` | -4 | File rewind (rereading from the beginning) failed |
| `TOUCHSTONE_ERR_PORTS` | -5 | Port count does not meet the requirement |
| `TOUCHSTONE_ERR_PARAMETER` | -6 | The `#` option line contains an unsupported parameter or a syntax error |
| `TOUCHSTONE_ERR_REFERENCE` | -7 | Invalid reference impedance (not numeric or not greater than 0) |
| `TOUCHSTONE_ERR_POINTS` | -8 | Fewer than 3 valid frequency records, or invalid target frequency ordering |
| `TOUCHSTONE_ERR_CAPACITY` | -9 | Insufficient output capacity or a point count outside the processable range |

### `touchstone_result_t`

Summary of Touchstone file parsing results. `port_open_import_s1p()` fills this structure when a non-`NULL` `result` is supplied:

| Field | Type | Meaning |
|---|---|---|
| `ports` | `uint8_t` | Expected/parsed port count; `port_open_import_s1p()` accepts only single-port files, and this is `1` after a successful import |
| `output_points` | `uint16_t` | Output point count (the number of points written to the output array) |
| `valid_records` | `uint32_t` | Number of valid records in the file |
| `skipped_records` | `uint32_t` | Number of skipped records (format errors, non-increasing frequencies, etc.) |
| `first_frequency` | `int64_t` | Frequency of the first valid record in the file (Hz) |
| `last_frequency` | `int64_t` | Frequency of the last valid record in the file (Hz) |
| `source_reference` | `double` | Reference impedance specified by the file's `#` option line (default 50.0 Ω) |

### Other Types

The header also defines `touchstone_reader_t`, `touchstone_request_t`, and the callback types `touchstone_read_fn` and `touchstone_rewind_fn`. No public API currently accepts or returns these types, and applications do not need to use them.

## 3. Touchstone File Format Rules

`s1p_decoder()`, `s2p_decoder()`, and `port_open_import_s1p()` use the same parsing rules:

- **Option line**: a line beginning with `#` specifies parsing options, in any order. If there is no option line, the defaults are GHZ for frequency units, MA for data format, and 50 Ω for reference impedance.
  - Frequency units: `HZ`, `KHZ`, `MHZ`, `GHZ` (default `GHZ`).
  - Data formats: `RI` (real/imaginary), `MA` (magnitude/angle, with angle in degrees), `DB` (dB/angle; default `MA`).
  - Reference impedance: `R <value>`, for example `R 75`; the value must be greater than 0.
  - Parameter type: `S` (S-parameters) is supported; `Y`, `Z`, `H`, and `G` are unsupported and cause parsing to fail.
- **Comments**: lines beginning with `!` and inline comments are ignored.
- **Data lines**: numeric values separated by whitespace. Each `.s1p` line contains 3 values: frequency and two S11 values. Each `.s2p` line contains 9 values: frequency and two values each for S11, S21, S12, and S22 (the order on each line is `frequency S11(2) S21(2) S12(2) S22(2)`).
- **Reference impedance normalization**: when the reference impedance is not 50 Ω, the parser converts `.s1p` S11 and `.s2p` data to a 50 Ω system; applications always receive data referenced to 50 Ω.
- **Frequency**: converted to integer Hz according to the option-line units (rounded). Valid record frequencies must be strictly increasing; records with duplicate or decreasing frequencies are skipped.
- **Valid record count**: at least 3 valid records are required for success. Records with format errors or abnormal ordering count as skipped but do not cause the entire file to fail.
- **Point-count handling**:
  - `s1p_decoder()` / `s2p_decoder()`: if the file contains no more than `SWEEP_POINTS` (1001) valid points, they are loaded as-is; files with more than 1001 points are resampled at equal intervals between the first and last frequencies to 1001 points.
  - `port_open_import_s1p()`: aligned to the current sweep frequencies at the time of the call. Target frequencies outside the file's frequency range use the values from the file's first/last points.

## 4. API Reference

### s1p_decoder

Read a single-port Touchstone file (`.s1p`) from the TF card and load it into the current display data.

**Signature**

```c
int s1p_decoder(char *file_path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `file_path` | Input | `.s1p` file path (NUL-terminated), for example `"0:/user/demo.s1p"` |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| Greater than 0 | Loaded successfully; returns the actual number of frequency points loaded (no more than 1001) |
| `0` | Failure: `file_path` is `NULL`, the file does not exist or cannot be read, the format is invalid, the file is not single-port, there are fewer than 3 valid records, or output capacity is insufficient |

**Usage Restrictions and Notes**

- This API does not use the `vna_*` error-code system. It returns the point count on success and `0` on failure; detailed parsing reasons can be inspected in the debug log.
- The file must use single-port format (3 values per line). See Section 3 for parsing rules. The default units/format are GHZ/MA, so be sure to specify the actual units and format on the file's `#` line.
- After a successful load, the current frequency and measurement data are replaced: the sweep point count and start/stop frequencies change to the file's data range, and frequency mode switches to start/stop frequency mode. S11 is written to the S11 data, and S21 is cleared.
- Markers are then rebound to the new data. The global arrays `expanded_measured` and `expanded_frequencies` are rebuilt from the imported file, and previous measurement data is overwritten. The `vna_data_*` APIs and `info.expanded_points` returned by `vna_data_get_info(&info)` still correspond to the most recent measured frame and do not change with the import.
- After a successful load, the device enters S1P file display mode (the UI status bar displays the file name, and some measurement/calibration/port-extension operations are restricted). The current SDK has no function to exit this mode. Exit file display mode through the device UI before resuming normal measurements (restore sweeping according to the UI workflow after exiting).
- File reading and writing are time-consuming. Call this API only from an application thread, do not run it concurrently with measurement operations, and do not call it from a data callback or interrupt, or while holding the LVGL mutex. It is recommended to pause continuous sweeping before loading (`vna_sweep_set_run(0)`).

**Example**

```c
#include "vna_sdk.h"

void example_s1p_decoder(void)
{
    int running;
    if (vna_sweep_get_run(&running) != VNA_OK ||
        vna_sweep_set_run(0) != VNA_OK)
        return;
    int rc = vna_sweep_wait_applied(3000);
    if (rc == VNA_OK) {
        int points = s1p_decoder("0:/user/demo.s1p");
        if (points > 0) {
            rt_kprintf("displaying %d points\n", points);
            return; /* Leave file mode through the device UI. */
        }
        rt_kprintf("s1p import failed\n");
    } else {
        rt_kprintf("import skipped, rc=%d\n", rc);
    }
    if (running && (vna_sweep_set_run(1) != VNA_OK ||
                    vna_sweep_wait_applied(3000) != VNA_OK))
        rt_kprintf("could not confirm sweep restart\n");
}
```

### s2p_decoder

Read a two-port Touchstone file (`.s2p`) from the TF card and load it into the current display data.

**Signature**

```c
int s2p_decoder(char *file_path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `file_path` | Input | `.s2p` file path (NUL-terminated), for example `"0:/user/demo.s2p"` |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| Greater than 0 | Loaded successfully; returns the actual number of frequency points loaded (no more than 1001) |
| `0` | Failure: `file_path` is `NULL`, the file does not exist or cannot be read, the format is invalid, the file is not two-port, there are fewer than 3 valid records, or output capacity is insufficient |

**Usage Restrictions and Notes**

- The file must use two-port format (9 values per line). See Section 3 for parsing rules. S11 and S21 are extracted from the file as the two measurement data sets (S12/S22 are used only for reference impedance conversion).
- As with `s1p_decoder()`: pause sweeping before loading, do not run concurrently with measurement operations, and do not perform file reading or writing in callbacks or interrupts.
- On success, this likewise replaces the current frequency data, measurement data, and sweep configuration (point count and start/stop frequencies change to the file range), and Markers are rebound. The global arrays `expanded_measured` and `expanded_frequencies` are rebuilt from the imported file, while `vna_data_*` and `info.expanded_points` returned by `vna_data_get_info(&info)` still correspond to the most recent measured frame.
- After a successful load, the device enters S2P file display mode. The SDK has no exit API; exit file mode through the device UI before resuming normal measurements.

**Example**

```c
#include "vna_sdk.h"

void example_s2p_decoder(void)
{
    int running;
    if (vna_sweep_get_run(&running) != VNA_OK ||
        vna_sweep_set_run(0) != VNA_OK)
        return;
    int rc = vna_sweep_wait_applied(3000);
    if (rc == VNA_OK) {
        int points = s2p_decoder("0:/user/demo.s2p");
        if (points > 0) {
            rt_kprintf("displaying %d points\n", points);
            return; /* Leave file mode through the device UI. */
        }
        rt_kprintf("s2p import failed\n");
    } else {
        rt_kprintf("import skipped, rc=%d\n", rc);
    }
    if (running && (vna_sweep_set_run(1) != VNA_OK ||
                    vna_sweep_wait_applied(3000) != VNA_OK))
        rt_kprintf("could not confirm sweep restart\n");
}
```

### vna_data_export_csv

Export the extended data from the most recent measured frame to a CSV text file on the TF card.

**Signature**

```c
int vna_data_export_csv(const char *path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `path` | Input | Destination file path (NUL-terminated). A path beginning with `/` automatically receives the `0:` volume prefix; for example, `"/trace.csv"` means `0:/trace.csv`. A path beginning with `0:/` is used as-is. In this companion firmware, a relative path is first resolved against the DFS current directory and then passed to FatFs with the volume prefix added. The working directory is shared system-wide; older firmware may treat it directly as relative to the volume root. Always using a `0:/...` absolute path is recommended |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `VNA_OK` (0) | Exported successfully |
| `VNA_ERR_PARAM` (-1) | `path` is `NULL`/an empty string, the volume prefix is invalid, path resolution failed, or the path exceeds the buffer length |
| `VNA_ERR_STATE` (-3) | No data has been published (`data_seq == 0`); the device has not finished initializing; or the function was called in a data callback or interrupt context |
| `VNA_ERR_IO` (-7) | File open, write, or close failed (TF card not mounted, directory missing, insufficient space, etc.) |

**Usage Restrictions and Notes**

- This performs synchronous blocking file I/O. Do not call it from a data callback, point-by-point callback, or interrupt, or while holding the LVGL mutex. Do not perform other operations on the same file during export.
- The internal path buffer is 300 bytes. A path beginning with `/` may be at most 297 bytes, and a path beginning with `0:/` at most 299 bytes. The absolute path obtained by resolving a relative path (including `0:`) may be at most 299 bytes. These limits exclude the terminator, and the file system may also limit individual file-name lengths.
- An existing destination file is overwritten. The directory must already exist and is not created automatically. Keep the file name short.
- The export is a consistent snapshot of the extended data from the most recent measured frame at the time of the call (the point count equals that frame's `expanded_points`, up to 1009). Sweeping may continue during export; rows before and after will not come from different frames. When stable data is required, pause first and wait for the configuration to take effect, confirm that there are no other trigger sources, and verify the frame number in the file header after export.
- The file is UTF-8/ASCII text with `\r\n` line endings, in the following format:

```text
#VNA CSV export;seq=<frame sequence number>;cfg_gen=<configuration sequence number>;points=<extended point count>;
#start_hz=<start frequency>;stop_hz=<stop frequency>;cal_status=0x<4 hexadecimal digits>;
freq_hz,s11_re,s11_im,s21_re,s21_im
<freq_hz>,<s11_re>,<s11_im>,<s21_re>,<s21_im>
```

  - Each data row corresponds to one extended-data frequency point. `freq_hz` is in Hz. Each numeric column is formatted with `%.9g` (9 significant digits), and `s11/s21` are the real and imaginary parts of complex values.

**Example**

```c
#include "vna_sdk.h"

void example_vna_data_export_csv(void)
{
    vna_data_info_t info;
    if (vna_data_get_info(&info) != VNA_OK || info.data_seq == 0) {
        rt_kprintf("no data to export\n");
        return;
    }
    int rc = vna_data_export_csv("/trace.csv");
    if (rc == VNA_OK) {
        /* If sweeping continues, new frames may be published during export; see points= in the file header for the exact row count. */
        rt_kprintf("exported about %u points to 0:/trace.csv\n",
                   (unsigned int)info.expanded_points);
    } else {
        rt_kprintf("export failed: %d\n", rc);
    }
}
```

### capture

Write the image already prepared by the device screenshot process as a 16-bit high-color BMP bitmap file.

**Signature**

```c
int8_t capture(char *path);
```

**Parameters**

| Parameter | Direction | Meaning |
|---|---|---|
| `path` | Input | Destination BMP file path (NUL-terminated), for example `"0:/image/shot.bmp"`; the directory must already exist |

**Return Values and Error Codes**

| Return value | Meaning |
|---|---|
| `0` | Saved successfully |
| `1` | No image data is available to write (no image was prepared with the panel screenshot key) |
| Other positive values | If file opening fails, returns a file-system (FatFs) error code, such as for a missing directory or disk error; the return type is `int8_t`, and the value may be a positive enumeration value |

**Usage Restrictions and Notes**

- This function **does not capture the screen itself**; it only writes an image already prepared by the device screenshot process. The image is prepared after the user presses the panel screenshot key (FN/SCREENSHOT) and becomes invalid after the device writes the file.
- The current SDK has no screen-capture API. Calling `capture()` independently from an application usually returns `1`; do not treat it as a general-purpose in-application screenshot API. To save the screen, ask the user to press the panel FN key so that the device either saves directly according to the system settings or displays a save dialog (the save directory is `0:/image`).
- Intermediate write failures are not checked while image data is being written; ensure that the TF card has sufficient space.
- The image is a 16-bit RGB565 BMP (2 bytes per pixel, plus the file header and palette masks), and the file is large: pixel data is 750 KiB for an 800×480 screen and 1200 KiB for a 1024×600 screen. The actual resolution depends on the device screen configuration.
- `path` must not be `NULL`; do not use this function at the same time as panel-key screenshot capture.

**Example**

```c
#include "vna_sdk.h"

void example_capture(void)
{
    int8_t rc = capture("0:/image/shot.bmp");
    if (rc == 0) {
        rt_kprintf("screenshot saved\n");
    } else if (rc == 1) {
        rt_kprintf("no screenshot image available\n");
    } else {
        rt_kprintf("capture failed: %d\n", (int)rc);
    }
}
```

## 5. Comprehensive Example

Pause sweeping and wait for it to take effect, export CSV, and then load an S1P file (place a valid file in `0:/user/` first):

```c
#include "vna_sdk.h"

void example_data_file_workflow(void)
{
    int running;
    if (vna_sweep_get_run(&running) != VNA_OK ||
        vna_sweep_set_run(0) != VNA_OK)
        return;
    int rc = vna_sweep_wait_applied(3000);
    if (rc == VNA_OK)
        rc = vna_data_export_csv("0:/measure.csv");
    if (rc == VNA_OK) {
        int points = s1p_decoder("0:/user/demo.s1p");
        if (points > 0) {
            rt_kprintf("displaying %d points\n", points);
            return; /* Leave file mode through the device UI. */
        }
        rt_kprintf("s1p import failed\n");
    } else {
        rt_kprintf("import skipped, rc=%d\n", rc);
    }
    if (running && (vna_sweep_set_run(1) != VNA_OK ||
                    vna_sweep_wait_applied(3000) != VNA_OK))
        rt_kprintf("could not confirm sweep restart\n");
}
```
