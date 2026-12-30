# SV4401A/SV6301A SDK

> [中文版](README.zh-CN.md)

This SDK supports developing applications in C for the SV4401A and SV6301A.

Compile C source code into an ELF file and copy it to a TF card to run it on the device. The SDK provides four categories of public interfaces: operating system, LVGL UI, sweep configuration, and measurement data acquisition. The package includes headers, build scripts, and 6 runnable examples.

- **Native speed**: C code is compiled into an ELF file and runs directly on the device without interpreter overhead.
- **Four categories of open interfaces**: operating system, LVGL, sweep configuration, and data acquisition.
- **One-command builds**: `tools/sdk.py` wraps the toolchain parameters and linking method, with the same workflow on Windows and Linux.
- **Offline crash location**: the `query` subcommand converts exception addresses back to source file line numbers.

The included [app/main.c](app/main.c) already implements a window, close button, key handling, and cleanup on exit, so you can use it directly as a starting point for your own application.

## Official Group Forums

- [SV4401A Official Group Forum](https://sysjoint.groups.io/g/sv4401a/topics)
- [SV6301A Official Group Forum](https://sysjoint.groups.io/g/sv6301a/topics)

## Scope

| Item | Description |
| --- | --- |
| Devices | SV4401A, SV6301A |
| Firmware | Built for the V0.8.0 firmware accompanying this package |
| SDK | `0.8.0-sdk-0.1.0`, with `VNA_SDK_ABI_VERSION` set to 1 |
| Host | 64-bit Windows 10/11 or Linux x64; Python 3.7 or later required |
| Toolchain | xPack GNU Arm Embedded GCC `v10.3.1-2.3` (GCC 10.3.1, newlib 4.1.0); this SDK supports only this version |
| Header baseline | LVGL 6.0.0, RT-Thread 5.2.2 |

Compilation, linking, and line-number lookup can be verified on a PC. Actual display, measurement, card writing, and long-term stability must be confirmed on the corresponding device. For cross-version compatibility, refer to the release notes for the relevant firmware. After upgrading the firmware, rebuild and verify your application with the accompanying SDK.

For details, see [Versioning and Compatibility](docs/en/versioning-and-compatibility.md).

## Main Directories

| Path | Contents |
| --- | --- |
| `app/` | Your application project; `main.c` is a template ready for modification |
| `examples/` | 6 standalone applications: 5 single-file examples and 1 multi-file project, [miniVNA](examples/README.md) |
| `include/` | Public headers; source files only need `#include "vna_sdk.h"` |
| `tools/` | Build and query script `sdk.py` (subcommands `build` / `examples` / `debug` / `query`) |
| `docs/` | Guides and API reference |
| `out/` | Default output directory for `tools/sdk.py` |

## Running

1. Follow Section 1 of [Quick Start](docs/en/quick-start.md) to install Python 3.7 or later and the toolchain, set `ARM_GCC_DIR`, and open this directory in a terminal.
2. Run `python tools/sdk.py debug main+0x0` and confirm that the output contains `Build succeeded` and a line number in `app/main.c`.
3. Create `user/MyFirstApp/` on the TF card, copy `app_debug.elf` into it and rename the file to `app.elf`, then place a 64×64-pixel `app_icon.bmp` in the same directory.
4. On the device, open “Script Feature → App Manager → + Add ELF”, enter the `MyFirstApp` folder and confirm, then click the new card to run it. Success is indicated by the `My First App` window. Click the close button or press and hold any panel key to exit.

The App Manager runs the copy imported into `0:/python/apps/<application name>/`; replacing only the original file on the card does not update the card. For frequent iterations, it is more convenient to run the application directly with `elf_run` in MSH.

For details, see [Quick Start](docs/en/quick-start.md) · [Running and Loading](docs/en/running-and-loading.md).

## Building

```sh
# Single source file; outputs to out/<source filename>.elf
python tools/sdk.py build ./my_first.c

# Source directory: recursively compiles all .c files and automatically
# adds directories containing .h files to the header search path
python tools/sdk.py build ./src --output ./out/my_app.elf

# Build all examples under examples/ in one command
python tools/sdk.py examples
```

The build output is a little-endian ARM ELF32 file of type `DYN`, and each file must not exceed 2 MiB (2,097,152 bytes). After linking succeeds on the PC, the device must still resolve external symbols. If the device reports `undefined symbol` while loading, check the [firmware export list](docs/exported_symbols.txt) and firmware version.

For details, see [Building and Linking Guide](docs/en/build-and-linking.md) · [Available External Symbols](docs/exported_symbols.txt).

## Debugging

With the current firmware, `printf()` compiles but its output is not displayed in MSH. Use `rt_kprintf()` only for auxiliary debugging; it is not recommended for production programs. Enter `msh` before starting the application, then run `elf_log 40` to review recent output. The template's `debug` build enables printing, while a regular `build` disables it by default.

`python tools/sdk.py debug` builds `app/` with `-O0 -g`, generates `app_debug.elf` in the root directory, and then enters interactive query mode. **Copy this file to the device and run it.** If an exception occurs, keep the ELF and source code on the PC, and use `python tools/sdk.py query function_name+offset` to locate the source line corresponding to the address in the crash report offline (`query` only reads an existing ELF and does not rebuild it). The tool can only perform offline address lookup; it cannot single-step or set breakpoints.

For details, see [Debugging Guide](docs/en/debugging.md).

## API Reference

Include `#include "vna_sdk.h"` in your source files. Use [include/](include/) to check declarations and types, and the table below to check parameters, return values, and usage conditions.

| Development Task | API Reference | Runnable Source |
| --- | --- | --- |
| Check versions, device capabilities, and error codes | [Common Definitions and Conventions](docs/en/api/common-and-conventions.md) | [Read-only subscription](examples/usersdk_quickstart_my_app.c) |
| Configure frequency range, point count, bandwidth, averaging, and attenuation | [Sweep](docs/en/api/sweep.md) | [Single measurement](examples/vna_demo.c) |
| Subscribe to and read frequencies and S-parameters from the same frame | [Measurement and Data](docs/en/api/measurement-and-data.md) | [Plot S11 point by point](examples/s11_point_test.c) |
| Query calibration, save settings, or restore settings | [Calibration](docs/en/api/calibration.md) | [Read calibration file information](examples/vna_demo.c) |
| Read traces, markers, and port extensions | [Traces, Markers, and Ports](docs/en/api/traces-markers-and-ports.md) | [Query examples](examples/vna_demo.c) |
| Import Touchstone files and export CSV | [Data Files](docs/en/api/data-files.md) | [Data acquisition](examples/mini_vna/acquisition.c) · [CSV saving](examples/mini_vna/storage.c) |
| Create UIs, handle keys, and use threads and files | [System and UI](docs/en/api/system-and-ui.md) | [Widgets](examples/lvgl_demo.c) · [System self-test](examples/os_demo.c) |

For details, see the interface documents in the table above. For general conventions, error codes, and constant tables, see [Common Definitions and Conventions](docs/en/api/common-and-conventions.md).

## Examples

The 6 examples under `examples/` can each be built independently. For the first run on a device, we recommend starting with `lvgl_demo`, which only creates a UI and does not change measurement parameters. Then follow the sequence in the example guide to verify each example step by step.

For details, see [Example Guide](examples/README.md).

## Usage Limitations

The most common pitfalls are:

- The standard library functions `malloc` / `free` / `calloc` / `realloc` are unavailable. Use `rt_malloc` / `rt_calloc` / `rt_realloc` / `rt_free` instead.
- LVGL is not thread-safe. You must hold the global mutex `mutex_lvgl` before calling any LVGL interface. Do not wait for sweeps or read or write files while holding the mutex.
- Applications must clean up all threads, timers, callbacks, key handlers, LVGL objects, and memory they create. The device only switches back to the host screen.
- The main loop should call `app_elf_stop_requested()` and return from `main` when it returns a nonzero value; otherwise, the task will continue running.

For details, see [Limitations and Known Issues](docs/en/limitations-and-known-issues.md).

## Changelog

The current version, `0.8.0-sdk-0.1.0`, is the initial release and has no previous versions. Each subsequent release will add a section with its version number to the [Changelog](docs/en/changelog.md).

For details, see [Changelog](docs/en/changelog.md) · [Versioning and Compatibility](docs/en/versioning-and-compatibility.md).
