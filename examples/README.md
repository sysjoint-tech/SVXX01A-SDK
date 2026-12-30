# Examples

> [中文版](README.zh-CN.md)

This directory provides 6 examples that can be compiled independently.

On the current firmware, `printf()` compiles but its output is not displayed in MSH. Use `rt_kprintf()` only to assist with debugging; it is not recommended for production programs. The examples retain debug prints so that results can be observed. Enter `msh` in the terminal before starting an example, and use `elf_log 40` to review the output. See the [Debugging Guide](../docs/en/debugging.md) for details.

> The examples have been verified only by compiling them on a computer. To confirm actual UI, key, and measurement behavior, place the ELF on a physical device. When using a board for the first time, start with `lvgl_demo`, which exercises only the UI.

## 1. Which Example to Read First

Read and run the examples in the following order:

| Order | Example                       | When to use it                                                                                                                                                                     |
| ----- | ----------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1     | `lvgl_demo.c`                 | For first-time board verification, confirming that the UI display, touch, panel keys, and exit all work correctly. Uses only UI and system APIs; does not modify measurement parameters or write files. |
| 2     | `usersdk_quickstart_my_app.c` | The shortest code, for quickly understanding the complete “subscribe to data → wait for a frame → read frame information” workflow.                                               |
| 3     | `os_demo.c`                   | Read this console-only self-test example first when you need threads, timers, semaphores, mutexes, message queues, event sets, or file operations.                              |
| 4     | `vna_demo.c`                  | Use this example when you need to set the frequency range, point count, or averaging count; trigger a single measurement; read measurement data; parse a calibration file; or query traces and Markers. |
| 5     | `s11_point_test.c`            | Use this example when you want to calculate and plot your own curve in real time using point-by-point callbacks.                                                                   |
| 6     | `mini_vna/`                   | A multi-file project showing how the UI, measurement thread, sweep settings, traces, markers, calibration, and file storage work together.                                        |

## 2. Compilation Preparation

Compilation requires **Python 3.7 or later** and **xPack GNU Arm Embedded GCC v10.3.1-2.3**. Usage is the same on Windows and Linux. For installation, verification, and version requirements, see the [Build and Linking Guide](../docs/en/build-and-linking.md).

If the compiler has not been added to the system `PATH`, you can first set the `ARM_GCC_DIR` environment variable to the toolchain root directory (which should contain `bin/arm-none-eabi-gcc`, or `bin\arm-none-eabi-gcc.exe` on Windows), or append `--gcc` to the build command:

```sh
# Linux
--gcc "$HOME/Tools/xpack-arm-none-eabi-gcc-10.3.1-2.3/bin/arm-none-eabi-gcc"
```

```powershell
# Windows PowerShell
--gcc "$HOME\Tools\xpack-arm-none-eabi-gcc-10.3.1-2.3\bin\arm-none-eabi-gcc.exe"
```

## 3. Build All Examples (Recommended)

Run the following command in the `UserSDK` directory:

```sh
python tools/sdk.py examples
```

Each top-level `.c` file and each first-level subdirectory containing C source code produces one ELF. The script recursively compiles all `.c` files in each subdirectory and ultimately writes 6 ELFs to `out/`.

```text
UserSDK/out/
├─ lvgl_demo.elf
├─ os_demo.elf
├─ vna_demo.elf
├─ s11_point_test.elf
├─ mini_vna.elf
└─ usersdk_quickstart_my_app.elf
```

Use `--output-root` to change the output directory and `--gcc` to specify the compiler:

```sh
python tools/sdk.py examples --output-root ./out --gcc "$HOME/Tools/xpack-arm-none-eabi-gcc-10.3.1-2.3/bin/arm-none-eabi-gcc"
```

In Windows PowerShell, the file name passed to `--gcc` must include `.exe`:

```powershell
python tools/sdk.py examples --gcc "$HOME\Tools\xpack-arm-none-eabi-gcc-10.3.1-2.3\bin\arm-none-eabi-gcc.exe"
```

## 4. Build a Single Example

Run the following command in the `UserSDK` directory. By default, output is written to `out/<source-file-name>.elf`:

```sh
python tools/sdk.py build ./examples/lvgl_demo.c
```

Specify an output location (example):

```sh
python tools/sdk.py build ./examples/mini_vna --output ./out/my_mini_vna.elf
```

For an individual build, pass the corresponding source file or project directory to `build`.

| Example                     | File or directory                          |
| --------------------------- | ------------------------------------------ |
| `lvgl_demo`                 | `./examples/lvgl_demo.c`                   |
| `os_demo`                   | `./examples/os_demo.c`                     |
| `vna_demo`                  | `./examples/vna_demo.c`                    |
| `s11_point_test`            | `./examples/s11_point_test.c`              |
| `mini_vna`                  | `./examples/mini_vna`                      |
| `usersdk_quickstart_my_app` | `./examples/usersdk_quickstart_my_app.c`   |

## 5. How to Run

Copy `out/<example>.elf` to the TF card, then start it according to the [Running and Loading Guide](../docs/en/running-and-loading.md).

## 6. Example Details

### 6.1 `lvgl_demo.c` — Comprehensive UI and Widget Demo

- **What it does:** Creates a draggable window with three tabs, `Widgets`, `Chart`, and `Table`, demonstrating basic widgets, a dual-curve chart, tables, styles, fonts, key handling, and memory allocation.
- **Best for:** First-time board verification of the UI and input; learning basic LVGL widget usage.
- **Controls:**
  - Touch buttons, switches, and tab titles; drag the title bar to move the window;
  - Short-press `LEFT` / `RIGHT` to switch tabs, and short-press `CTRL` to increment the counter by 1;
  - Long-press `CTRL` or `FN`, or click the `X` in the upper-right corner, to exit.
- **Notes:** Does not modify VNA parameters or write files; on exit, deletes the window created by this application and releases its memory.
- **Output:** `out/lvgl_demo.elf`.

### 6.2 `usersdk_quickstart_my_app.c` — Minimal Data Subscription Example

- **What it does:** Includes only `vna_sdk.h`, subscribes to full-frame data, and waits for at most 3 frames, with a maximum wait of 1 second per frame. Uses `vna_data_get_info()` to read and print the frame sequence number, point count, and expanded point count.
- **Best for:** Reading VNA data-retrieval code for the first time; understanding the “subscribe → wait → read information → unsubscribe” workflow.
- **Runtime behavior:** The MSH console prints `scan 1/2/3: seq=... points=... expanded=...`; if no new frame arrives within 1 second, it prints `wait failed: rc=-5`.
- **Notes:** Does not modify sweep parameters or create a UI. If continuous sweeping is paused, the wait times out and the example exits.
- **Source location**　`examples/usersdk_quickstart_my_app.c`.
- **Output:** `out/usersdk_quickstart_my_app.elf`.

### 6.3 `os_demo.c` — System API Self-Test

- **What it does:** Sequentially checks ticks/delays, RTC time, math functions, memory allocation and reallocation, critical sections, threads, software timers, mutexes, semaphores, event sets, message queues, file reads and writes, and directory traversal. Outputs `[PASS]` / `[FAIL]` for each item and prints a summary at the end.
- **Best for:** Confirming that system APIs work without creating a UI, or as a reference before using threads, synchronization objects, or file operations.
- **Runtime behavior:** Completes in approximately 1–2 seconds. The MSH console prints the self-test items and a `PASS=... FAIL=...` summary, then automatically returns to the application manager.
- **Notes:** Does not create LVGL objects or modify VNA parameters. The temporary file `/os_demo_tmp.bin` is deleted immediately after being written and verified; cleanup also occurs on normal exit or in response to a stop request.
- **Output:** `out/os_demo.elf`.

### 6.4 `vna_demo.c` — VNA Measurement, Data, and Queries

- **What it does:** Temporarily configures a 201-point sweep from 1 MHz to 100 MHz with 4 averages; subscribes to full-frame and point-by-point data; triggers 3 rounds of single measurements; reads frequencies, complex S11/S21 measurements, trace readings, Markers, and port extension state; and also attempts read-only parsing of a calibration file.
- **Best for:** Learning sweep parameter configuration, single measurements, data-snapshot reads, calibration-file parsing, and read-only queries.
- **Runtime behavior:** All results are printed to the MSH console. A 3-second observation period is provided at the end; press any panel key to finish early.
- **Notes:**
  - On exit, restores the point count, frequency range, averaging count, and sweep switch to their states before running;
  - Does not modify calibration coefficients, trace formats, Markers, or the port extension switch, and does not write user data files;
  - When running with `elf_run` in MSH, the first argument after the ELF path, `argv[0]`, can specify the calibration file. By default, `/user/cal.cal` is read. If the file does not exist, a parsing failure is printed without affecting the rest of the demo.
- **Output:** `out/vna_demo.elf`.

### 6.5 `s11_point_test.c` — Plotting an S11 Curve with Point-by-Point Callbacks

- **What it does:** Creates a small window containing an S11 log-magnitude chart, a “Start Acquisition” button, and a status label. After acquisition starts, calculates `10*log10(Re^2 + Im^2)` at each measurement point and maps it by index onto a 201-point chart with a Y-axis range of -100 to 0 dB.
- **Best for:** Learning how to write point-by-point callbacks and how to perform only short calculations in a callback while the application's main thread refreshes the UI.
- **Controls:**
  - Click “Start” or short-press `CTRL` to start/stop acquisition;
  - Click the `X` in the upper-right corner, or long-press `CTRL` / `FN`, to exit.
- **Notes:**
  - Do not lock, print, operate on LVGL, or call VNA APIs in a point-by-point callback;
  - Chart refresh in the original instrument UI is paused during acquisition and restored when acquisition stops or the example exits;
  - If sweeping is paused when acquisition starts, the example temporarily enables continuous sweeping and restores the paused state when acquisition stops or the example exits.
- **Output:** `out/s11_point_test.elf`.

### 6.6 `mini_vna/` — Full-Screen Mini VNA Integrated Example

- **What it does:** A multi-file project consisting of 9 `.c` files and 2 header files, displaying a grid, traces, and markers in full screen. The UI thread handles drawing and keys, while the worker thread `mvwk` handles acquisition, configuration submission, calibration, and card writes. They coordinate through a command queue and a snapshot mutex. It covers frequency range, point count, averaging, power, and IF bandwidth settings; S11 / S21 with Log Mag, Phase, VSWR, and Smith formats; marker and bandwidth measurements; SOLT calibration; port extension; CSV export; and calibration-slot storage.

- **Best for:** Seeing how a complete application organizes the UI, measurement thread, sweep settings, traces, markers, calibration, and file storage;

- **Controls:**

  - Select menus at the bottom to access Frequency, Trace, Markers, Sweep, Cal, and other functions; select the same item again or a blank area to collapse the menu;
  - Short-press `LEFT` / `RIGHT` to move a marker, long-press to move it quickly, double-click the left key to find the minimum, and double-click the right key to find the maximum;
  - Short-press `CTRL` to trigger a single measurement, and short-press `FN` to pause or resume sweeping;
  - Click the `X` in the upper-right corner or long-press `CTRL` / `FN` to exit.

- **Notes:**

  - Modifies sweep parameters, the port extension switch, and calibration state, and writes files under `/mini_vna/` and `/cal/normal/`. On exit, restores the sweep configuration, port extension switch, and host refresh state from before running; applied calibration and imported port OPEN data remain on the instrument;
  - Host chart refresh is paused by default during full-screen operation and can be re-enabled in Sweep → Host display;
  - Once the firmware accepts calibration acquisition, the firmware continues processing it. Keep the current standard connected until exiting;
  - The worker thread `mvwk` uses a 64 KiB stack. The startup log `mvwk stack=65536 bytes` can be used to confirm the example version.

- **Output:** `out/mini_vna.elf`; for an individual build, use `python tools/sdk.py build examples/mini_vna`. Run `python tests/test_mini_vna.py` to verify simulated sweep, touch layout, marker boundaries, bandwidth, calibration, and file-saving logic on a computer without accessing the instrument or TF card.

## 7. Frequently Asked Questions

- **`arm-none-eabi-gcc` not found during compilation:** Confirm that the specified toolchain version is installed, use `--gcc` to specify the full path (include `.exe` in the file name on Windows), or set `ARM_GCC_DIR`.

- **Source file not found during compilation:** First `cd` to the `UserSDK` directory before running the command, or pass a full path as the source-file argument.

- **No UI after launch:** Confirm that the ELF was started by the application manager or automatic loading, and that no other example occupying the UI is running at the same time.

- **Keys or touch input do not work:** Confirm that the currently running example has a UI (`lvgl_demo`, `s11_point_test`, or `mini_vna`), and click its window first to make it the active UI.
