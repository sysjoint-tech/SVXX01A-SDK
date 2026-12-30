# Debugging User Programs with sdk.py

> [中文版](../调试指南.md)

On your computer, use `python tools/sdk.py debug` to generate an ELF with line numbers, and place **this exact file** on the device to run. If an exception occurs, preserve the ELF and source code on the computer and query addresses directly in the same terminal. The tool performs offline location only; it cannot single-step or set breakpoints.

## 1. Build and Verify Line Numbers

First install Python 3.7 or later and the specified xPack GCC 10.3.1 by following [Quick Start](quick-start.md), and set `ARM_GCC_DIR` or add the toolchain's `bin` directory to PATH. Run all the following computer commands in a terminal at the `UserSDK` root directory, using PowerShell on Windows and any shell on Linux.

1. For your first attempt, you can directly use `app/main.c`. To debug your own program, place its source code and private headers in `app/`, replacing the template. The script recursively compiles all `.c` files; keep only one `main`.
2. Run the following command in the `UserSDK` root directory.

```sh
python tools/sdk.py debug
```

3. After `Build succeeded` appears, confirm that the output is `app_debug.elf` in the root directory. The tool displays the address of `main` and an `addr>` prompt. Enter `main+0x0` and press Enter; the expected output shows the function name and source file line number. You can leave the terminal open, or enter `q`, `exit`, or a blank line to exit.

| Computer command | When to use | Overwrites the debug ELF |
|---|---|---|
| `python tools/sdk.py debug` | Build and enter interactive queries | Yes |
| `python tools/sdk.py debug main+0x0` | Build, self-check the entry, and exit | Yes |
| `python tools/sdk.py debug --no-query` | Build only, without entering queries | Yes |
| `python tools/sdk.py query` | Reopen interactive queries for an existing ELF | No |
| `python tools/sdk.py query main+0x0 on_key+0x0` | Query multiple locations at once and exit; the example uses the default template | No |
| `python tools/sdk.py query -h` | View parameters | No |

**Use `query` after obtaining a fault report.** Debug builds use `-O0 -g`, while the `app.elf` output by the normal build command `python tools/sdk.py build app --output app.elf` uses `-O2`. Offsets can be completely different between builds. If the normal build encounters an error at runtime, first reproduce the problem on the device with a debug build, and preserve the corresponding version of the code and debug ELF. After a build failure, do not treat the previous file as the output of the current build.

The query tool recognizes only `app_debug.elf` in the SDK root directory. To query another source file, first compile it into an ELF with that name using the same debug parameters, and then use `query`:

```sh
python tools/sdk.py build ./my_app.c --output app_debug.elf --extra-cflags=-O0 --extra-cflags=-g --extra-cflags=-DAPP_DEBUG_LOG
python tools/sdk.py query main+0x0
```

## 2. Run the Same File on the Device

Copy `app_debug.elf` from the SDK root directory to `/user/app_debug.elf` on the TF card, keeping this file name to avoid triggering automatic loading at startup. Using MSH directly is recommended for debugging. When updating, exit the old task, replace this file, and then run it again.

Enter `msh` at the device's `ch>` prompt. **Enter MSH before running the application** so that normal output at startup is recorded. If you need to preserve old logs, save them in the terminal first, and then run the clear command below.

```text
elf_log clear
elf_run /user/app_debug.elf
elf_ps
elf_log 40
```

The default template displays `My First App`; you can click the window's close button or press and hold a panel key to exit. You can also find the ID in `elf_ps` and run `elf_stop 0` (replace 0 with the actual ID). This is a stop request; wait for the row to disappear before running again. `exit` is rejected while a managed session still exists.

- `elf_ps` displays state, base address, stack size, threads, and path. `run` includes the exit cleanup phase, `idle` means stopped, and `crash` means an exception has been marked.
- Absolute paths are recommended for `elf_run`, but paths relative to the current directory are also supported. Up to 8 arguments may follow the path. For example, `elf_run /user/app_debug.elf one two` passes `argc=2`, `argv[0]="one"`, and `argv[1]="two"`. With no arguments, `argc=0`; traverse arguments only according to `argc`.
- To start from the App Manager, place the debug file and `app_icon.bmp` in a separate folder, and use `+ Add ELF` to select that folder. Replacing the source file on the TF card does not update the installed copy. See [Section 5 of Quick Start](quick-start.md).

### 2.1 Viewing Debug Output in MSH

On the current firmware, `printf()` compiles but its output is not displayed in MSH. Use `rt_kprintf()` only to assist debugging; it is not recommended in production programs. Production programs should notify users through the UI or communicate errors through return values. Do not rely on debug output to save measurement results.

Print a small amount of information from the application thread, for example:

```c
rt_kprintf("points=%u\n", (unsigned)points);
```

- Enter MSH before starting. If you miss live output, run `elf_log 40` to review the buffer. Replay cannot recover `printf()` output.
- Printing is prohibited in whole-frame, point-by-point, and key callbacks. Callbacks should only record necessary data or set flags, leaving processing to the application thread.
- `APP_LOG(...)` in `app/main.c` is controlled by `APP_DEBUG_LOG`. `python tools/sdk.py debug` defines this macro, while a normal `build` does not define it by default. When disabled, log arguments are not evaluated, so put operations such as measurements and assignments outside print statements.
- Direct calls to `rt_kprintf()` are not controlled by the template switch. Examples retain printing to demonstrate result checks; remove it or disable it through a debug switch when porting to a production program.

### 2.2 Replaying and Clearing Logs

| MSH command | Purpose |
|---|---|
| `elf_log` | Replays the most recent 40 lines; if the buffer is empty, returns directly to the prompt |
| `elf_log 1` | Shows only the last line; a trailing newline is not required for content to count as one line |
| `elf_log 200` | Replays at most 200 lines. Integers below 1 are treated as 1, and integers above 200 are treated as 200 |
| `elf_log clear` | Clears the log buffer shared on the local device and displays `ELF log cleared`. `/elf_crash.txt` on the TF card is unaffected |

The log buffer resides in RAM and has a capacity of **16 KiB (16,384 bytes)**. When full, it overwrites data starting with the oldest bytes, so fewer lines than requested may be available for replay, and only the latter part of the first line may remain. Restarting loses the buffer. A copy of the log is made when replay starts; other threads can continue writing during replay, and new content can be viewed in the next replay.

The buffer records application and background thread output passing through the console in MSH mode and may also contain fault reports. Multiple applications share this buffer. The prompt, command echo, command output from `help`, `list_symbols`, and `elf_ps`, and replay itself are not written to the buffer. For startup-phase and interrupt logs, see UART0; save output in the terminal during long debugging sessions.

If you see `elf_log: not enough memory for replay`, free some device memory and try again. Replay temporarily allocates 16 KiB plus 1 byte; if allocation fails, the original log is preserved.

## 3. Mapping Exception Addresses to Source Code

Save the terminal output or `/elf_crash.txt` in the TF card root directory. First examine the exception type, thread, module path, and `base`, and then examine `pc` (faulting instruction) and `lr` (return address). The following example demonstrates only the conversion; use the actual values from your current report.

```text
pc=0x80a10730 (main+0x4)  lr=0x80a10740 (main+0x10)
thread=app_debug ... module=app_debug base=0x80a10000 vstart=0x00000000 ...
```

If the interactive query is still open, enter `main+0x4` and `main+0x10` on separate lines at `addr>`. If you have exited, use the following command to query the original file.

```sh
python tools/sdk.py query main+0x4 main+0x10
```

| Information provided by the report | How to enter it |
|---|---|
| `pc` or `lr` has a symbol in parentheses | Directly enter the `function+offset` inside the parentheses. Offset `0x10` is equivalent to decimal `16`. The firmware has already subtracted 4 from the LR symbol offset |
| `module+0x730` | This SDK defaults to `vstart=0`, so you can directly enter `module+0x730` |
| Only a PC value | The ELF address is `pc - base + vstart`; in the example above, enter `0x730` |
| Only a raw LR value | Likewise, first convert it to an ELF address, which is `0x740` in the example above, and enter `lr:0x740`. The tool subtracts 4 from the raw value to obtain call site `0x73c` |
| `(firmware)` | The address is outside the application. Preserve the register snapshot, firmware version, and complete log, and prioritize another address located within the application |

The device collects only some global symbols, so a static function may be displayed as the preceding global symbol plus an offset. Rely on the file and line number resolved by `sdk.py query`. If `??` is displayed or the address is out of range, first check the ELF version, base address, and file path. Debug files are still subject to the 2 MiB limit.

## 4. Recovery After an Exception

Fault handling attempts to print and save a report, but successful writing to the card is not guaranteed. `app_exit` is skipped when an application faults. Separate reclamation is attempted only when conditions such as the main thread holding no locks, no residual kernel objects, and no LVGL references can be confirmed. Other situations may trigger a full device reset, including faults in worker threads, callbacks, or interrupts.

When an automatically loaded program faults, the firmware attempts to create `/elf_autoload.hold`. If the marker is read at the next startup, automatic loading is skipped once and deletion of the marker is attempted. First move or replace the faulty program to prevent it from running again on the following startup. For more limitations, see [Running and Loading](running-and-loading.md) and [Usage Limitations](limitations-and-known-issues.md).
