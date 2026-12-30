# Build and Linking Guide

> [中文版](../编译与链接指南.md)

This document explains how to use `tools/sdk.py` to build applications, common parameters, multi-file project organization, entry and cleanup rules, and language and standard library limitations. If this is your first time using the SDK, install Python and the toolchain by following [Section 1 of Quick Start](quick-start.md#1-install-the-compiler).

## 1. Toolchain Requirements

This SDK uses and supports only the following toolchain:

| Item | Requirement |
|---|---|
| Distribution package | xPack GNU Arm Embedded GCC `v10.3.1-2.3` (Windows x64 / Linux x64) |
| GCC version | `10.3.1 20210824 (release)` |
| newlib | `4.1.0` |
| Target | `arm-none-eabi` |

For download URLs, checksums, and installation steps, see [Section 1 of Quick Start](quick-start.md#1-install-the-compiler).

The build script automatically checks the compiler version. Do not upgrade or replace the toolchain yourself: the runtime environment and system calls on the device are tied to this version, and other compiler versions may generate programs that cannot be loaded or that behave abnormally.

If multiple ARM compilers are installed on your computer, use `--gcc` to explicitly specify the `arm-none-eabi-gcc` supplied for this SDK (`arm-none-eabi-gcc.exe` on Windows), or set the `ARM_GCC_DIR` environment variable to the toolchain root directory (for example, `$HOME/Tools/xpack-arm-none-eabi-gcc-10.3.1-2.3`, consistent with [Quick Start](quick-start.md)). The script searches for the compiler in the following order: `--gcc`, `ARM_GCC_DIR`, `PATH`.

## 2. Using the Build Script

`tools/sdk.py` uses only the Python standard library and requires Python 3.7 or later. Usage is the same on Windows and Linux (if the system provides only `python3`, replace `python` with `python3` in the commands below). Run the following in the `UserSDK` directory:

```sh
python tools/sdk.py build <source file or source directory>
```

Parameter descriptions:

| Parameter | Description |
|---|---|
| `<source file or source directory>` | Required positional argument. A single `.c` file or a source directory. For a directory, all `.c` files in it are collected recursively, and that directory and every subdirectory containing `.h` files are automatically added to the header search path. For a single `.c` file, only that file is compiled; private headers in the same directory can be included normally with `#include`, while headers in other directories require `-I` through `--extra-cflags` |
| `--output` | Output ELF path. If omitted, the file is written to `out/<name>.elf` in the SDK root directory (the directory name is used for a source directory). If specified, a relative path is resolved against the current directory, so run the command from the `UserSDK` root directory |
| `--gcc` | Full path to `arm-none-eabi-gcc` (`arm-none-eabi-gcc.exe` on Windows). If omitted, `ARM_GCC_DIR` and then `PATH` are checked |
| `--extra-cflags` | Appends one compiler argument; may be repeated. Use it for header directories outside the source directory or additional macro definitions. When an argument starts with a hyphen, it must use the equals-sign form, such as `--extra-cflags=-O0` |
| `--keep-objects` | Keeps intermediate `.o` files and prints the temporary directory path |
| `--skip-toolchain-check` | Skips the toolchain version check; use only to temporarily investigate a version mismatch, not for normal builds |

Other subcommands:

| Subcommand | Purpose |
|---|---|
| `build` | Builds a single `.c` file or source directory |
| `examples` | Builds all examples under `examples/`; `--output-root` can change the output directory |
| `debug` | Builds `app/` with `-O0 -g -DAPP_DEBUG_LOG`, enables template debug printing, generates `app_debug.elf` in the root directory, and then queries addresses; `--no-query` builds only |
| `query` | Queries an existing `app_debug.elf` only, without rebuilding |

Add `-h` to any subcommand to view its parameters, for example, `python tools/sdk.py build -h`. For address query usage, see the [Debugging Guide](debugging.md).

### 2.1 Common Examples

Build a single file:

```sh
python tools/sdk.py build ./my_first.c
```

Specify an output file name:

```sh
python tools/sdk.py build ./my_first.c --output ./out/my_app.elf
```

Default output example: if `--output` is omitted, the output is `out/my_first.elf`.

Build a multi-file project (all `.c` files in the `src` directory and its subdirectories are compiled together):

```sh
python tools/sdk.py build ./src --output ./out/my_app.elf
```

You can directly build the [miniVNA project](../../examples/README.md). When a project directory is passed, the script compiles each source file separately and then links them into `out/mini_vna.elf`.

```sh
python tools/sdk.py build examples/mini_vna
```

When header files are outside the source directory (for example, a third-party library under `vendor/include`):

```sh
python tools/sdk.py build ./src --extra-cflags=-I./vendor/include
```

Keep a set of application source files in `app/`, and use the `debug` subcommand to generate `app_debug.elf` and enter address queries. After running this debug ELF, use `query` to query the original file; see the [Debugging Guide](debugging.md) for details.

```sh
python tools/sdk.py debug
python tools/sdk.py query main+0x0
```

Build all examples under `examples` at once (output to `out/`):

```sh
python tools/sdk.py examples
```

During a batch build, each top-level `.c` file under `examples/` and each first-level subdirectory containing C source code produces one ELF. Files use their names without extensions, and directories use their directory names. If a file and directory have the same name, the script reports the conflict before building.

## 3. What Compilation and Linking Do

The build script automatically compiles and links with parameters suitable for the device, so you do not need to invoke the compiler manually:

- The target processor is ARM926EJ-S in ARM mode, with soft floating point and little-endian byte order; the C language standard is GNU99, and the optimization level is `-O2`.
- Headers under `include` are automatically included, and `-include gcc_compat.h` is added.
- Linking produces an ELF32, little-endian, ARM application file of type `DYN`, without startup files; the loader handles the entry symbol convention.

Note:

- Do not add `-fPIC` or `-fPIE` yourself.
- Do not bypass the script and write your own `arm-none-eabi-gcc` commands; the script already configures the header paths and linking method.
- The build script uses `arm-none-eabi-nm` to check global entry symbols in the object files, preferring `main` and then `module_init`. If neither exists, the build fails.

## 4. Entry and Lifecycle

Recommended application entry:

```c
int main(int argc, char **argv)
{
    /* Program logic */
    return 0;
}
```

| Entry situation | Behavior |
|---|---|
| Only `main` is provided | Recommended method; runs in a separate thread |
| Both `main` and `module_init` are provided | Only `main` is executed; `module_init` is not called additionally |
| Only `module_init` is provided | Supported only for automatic loading at startup and intended for one-time initialization; `app_exit()` is called immediately after `module_init()` returns, so this is unsuitable for long-running applications |
| Neither is provided | Loading fails |

The App Manager, the “Run ELF” menu, and `elf_run` in MSH all require `main()`.

### 4.1 Exit Cleanup Function

Providing `void app_exit(void)` is recommended for cleanup before the application ends:

```c
void app_exit(void)
{
    /* Stop worker threads, remove key handlers and callbacks, delete UI objects you created, and free memory */
}
```

When it is called:

- Once after `main()` returns normally;
- New applications should call `app_elf_stop_requested()` in the main loop and return from `main` when it returns nonzero; use bounded waits and terminate worker threads promptly. Repeated requests during cleanup do not call `app_exit()` again. An application that never checks the stop flag remains running.
- The recovery path after a program crash does not call `app_exit()`.
- For the respective responsibilities of the application and device at exit, see [Section 5 of Running and Loading](running-and-loading.md#5-exit-and-resource-ownership).

### 4.2 Where to Put Initialization Code

The device loader does not execute ELF constructor/destructor sections and does not support automatic construction of C++ global objects or `atexit`. Do not rely on `__attribute__((constructor))`, `__attribute__((destructor))`, or C++ global object constructors. Put all initialization at the beginning of `main()`, and put cleanup in `app_exit()` or before `main()` returns.

## 5. Standard Library and Language Feature Limitations

- Use the supplied headers to confirm types and declarations, and check external symbols in the [export list](../exported_symbols.txt). The domain-specific API reference describes device interfaces but does not individually document every RT-Thread, LVGL, and libc function.
- Use `rt_malloc` / `rt_calloc` / `rt_realloc` / `rt_free` for dynamic memory. The standard library `malloc/free/calloc/realloc` functions are unavailable.
- Memory allocated with `rt_malloc_align()` must be freed with `rt_free_align()` and must not be passed directly to `rt_free()`.
- Check the export list before using libc/POSIX. For example, `atoi`, `qsort`, `access`, `sleep`, and `strdup` are unavailable in this package.
- The current SDK does not support direct use of `stdin`, `stdout`, or `stderr`. On the current firmware, `printf()` compiles but its output is not displayed in MSH. Use `rt_kprintf()` only to assist debugging; it is not recommended in production programs. See the [Debugging Guide](debugging.md) for details.
- Access `errno` through `_rt_errno()`.
- C++ exceptions, RTTI, thread-local storage (`__thread`), and global objects that depend on automatic construction/destruction are not supported.
- The following limitations apply to newlib-nano formatting functions and cannot be used to infer the formats supported by `rt_kprintf()`. newlib-nano does not support the `%lld` length modifier. To format a 64-bit integer, first split it into 32-bit integers and print them separately, or convert it to a decimal string for output. Support for floating-point formats such as `%f` is limited; if the output is abnormal, converting the floating-point number to an integer before printing is recommended.
- Users cannot change the device's LVGL / RT-Thread configuration and interface conventions through a custom `lv_conf.h` or `rtconfig.h`; the supplied headers correspond to LVGL 6.0.0 and RT-Thread 5.2.2. See [Versioning and Compatibility](versioning-and-compatibility.md) for the version baseline.
- The [export list](../exported_symbols.txt) lists functions and global variables provided by both device models, such as `expanded_measured` and `mutex_lvgl`. Each line contains one symbol name, without a type or address. Headers may contain declarations not exported by the firmware, such as `rt_mb_*` and `lv_log_*`. Macros and inline functions do not necessarily have separate symbols.
- The build script links with `-shared`, allowing the ELF to retain external symbols awaiting resolution. These symbols are looked up only when the device loads the file. If the loader reports `undefined symbol: xxx`, check the export list against the complete name.

## 6. Main Thread Stack and Priority

For an application that provides only `main`, the firmware creates its main thread with a default stack size of 65536 bytes and a default priority of 29. To adjust these, define the following two global constants in a source file:

```c
#include <rtthread.h>

const rt_uint32_t dlmodule_thread_stacksize = 65536; /* 2048 ~ 1048576 bytes */
const rt_uint16_t dlmodule_thread_priority = 30;     /* 0 ~ 30; lower values mean higher priority */
```

- The default loading path accepts custom stacks of 2048 ~ 1048576 bytes. A size below 64 KiB is not recommended; leave more stack space when using FreeType fonts or deep function calls.
- `ELF Tasks → Set` in the App Manager can set the main thread stack to an integer value from 64 to 1024 KiB, affecting only applications subsequently started by the App Manager. A larger stack leaves less memory for other tasks.
- `ELF Tasks → Set` in the App Manager can also set the main thread stack for applications subsequently started by the App Manager (an integer from 64 to 1024 KiB), affecting only applications subsequently started by the App Manager; an excessively large stack consumes memory more quickly.

Declared values are used as written (for example, a declaration of 8192 bytes allocates 8 KiB). Without a declaration, the default is 64 KiB; an out-of-range declaration causes loading to fail. The manager uses the setting in `ELF Tasks → Set` to override a valid declaration, while MSH, the menu, and automatic loading use the declared or default value.

## 7. Checking the Build Output

```sh
ls -l out/my_first.elf

"$ARM_GCC_DIR/bin/arm-none-eabi-readelf" -h out/my_first.elf
```

The equivalent commands in Windows PowerShell are:

```powershell
Get-Item .\out\my_first.elf | Select-Object Name, Length

& (Join-Path $env:ARM_GCC_DIR 'bin\arm-none-eabi-readelf.exe') -h .\out\my_first.elf
```

Confirm the following information:

- `Class: ELF32`, `Data: ... little endian`, `Type: DYN`, `Machine: ARM`;
- The file size does not exceed 2 MiB.

To locate source lines, use `python tools/sdk.py debug` to generate `app_debug.elf` with line numbers; see the [Debugging Guide](debugging.md) for details.

## 8. Troubleshooting by Stage

| Stage | Symptom | Check first |
|---|---|---|
| Compilation on the computer | `undeclared` or header not found | Confirm that `vna_sdk.h` is included, and check identifiers, header paths, and the toolchain version. |
| Entry check on the computer | `Missing application entry` | Check whether the build directory contains a source file that defines a global `main`. API snippets usually need to be integrated into an application. |
| Linking on the computer | `undefined reference` or `multiple definition` | Check for omitted source files or duplicate definitions, and check whether backup files or multiple examples have been mixed into the build directory. |
| Loading on the device | `undefined symbol: xxx` | Check the ELF actually running, the firmware version, and the [export list](../exported_symbols.txt). If the symbol is implemented by the application itself, check whether its implementation file participates in the build. |
| Running on the device | The application starts but no output is visible | Enter MSH before starting, and confirm that debug printing is enabled. `printf()` output cannot be displayed in MSH; see the [Debugging Guide](debugging.md) for details. |
| Running on the device | Measurement wait times out or an old frame is read | Check the sweep state, subscription type, and trigger result, and then check `data_seq` and `cfg_gen`; see [Measurement and Data](api/measurement-and-data.md) for details. |
