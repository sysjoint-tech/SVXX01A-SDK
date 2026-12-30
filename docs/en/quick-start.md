# Quick Start

> [中文版](../快速入门.md)

After completing this tutorial, you will be able to build and run a windowed application, modify the window to display the frame number and point count in real time, and then use the same ELF to query source line numbers. The entire tutorial only reads measurement state and does not change sweep settings.

Prepare a Windows 10/11 64-bit or Linux x64 computer, Python 3.7 or later, the complete `UserSDK` directory, a FAT32-formatted TF card, a card reader, and a [supported device](versioning-and-compatibility.md). A USB or serial terminal can be used to view logs, but is not required for your first look at the window.

## 1. Install the Compiler

The build script `tools/sdk.py` uses only the Python standard library and requires **Python 3.7 or later**. Usage is the same on Windows and Linux; first confirm that `python --version` works. Some Linux distributions provide only `python3`; in that case, replace `python` with `python3` in the commands below.

Use xPack GNU Arm Embedded GCC `v10.3.1-2.3`. If you already have this version, you can directly set `ARM_GCC_DIR` as described below. Download the package for your platform from the [release page](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/tag/v10.3.1-2.3), keeping the original file name:

| Platform | Download file |
|---|---|
| Windows x64 | [xpack-arm-none-eabi-gcc-10.3.1-2.3-win32-x64.zip](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/v10.3.1-2.3/xpack-arm-none-eabi-gcc-10.3.1-2.3-win32-x64.zip) |
| Linux x64 | [xpack-arm-none-eabi-gcc-10.3.1-2.3-linux-x64.tar.gz](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/v10.3.1-2.3/xpack-arm-none-eabi-gcc-10.3.1-2.3-linux-x64.tar.gz) |

### Windows

Open **Windows PowerShell**. The following example assumes that the file is in the current user's Downloads directory and extracts it to `Tools` under the user directory. If your download location differs, modify `$zip` first. Do not extract the archive if verification fails.

```powershell
$zip = Join-Path $HOME 'Downloads\xpack-arm-none-eabi-gcc-10.3.1-2.3-win32-x64.zip'
$dest = Join-Path $HOME 'Tools'
$expected = '169744f784fb04ae10c60bc6a2cd69cff93cff0bf5657e9333776036f347f9c4'
if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256 -ErrorAction Stop).Hash -eq $expected) {
    Expand-Archive -LiteralPath $zip -DestinationPath $dest -ErrorAction Stop
} else {
    throw 'SHA-256 mismatch'
}
```

After successful extraction, run the following commands in the same window. If the toolchain is already installed, change the first line to its actual root directory, without `bin` at the end.

```powershell
$env:ARM_GCC_DIR = Join-Path $HOME 'Tools\xpack-arm-none-eabi-gcc-10.3.1-2.3'
$gcc = Join-Path $env:ARM_GCC_DIR 'bin\arm-none-eabi-gcc.exe'
Test-Path -LiteralPath $gcc
& $gcc --version
& $gcc -dumpmachine
```

You should see, in order, `True`, a version line containing `xPack GNU Arm Embedded GCC` and `10.3.1 20210824 (release)`, and `arm-none-eabi`. If you see `False`, first check whether extraction created an extra directory level.

Running `sdk.py` in the current window inherits this setting. To make the compiler available in new terminals as well, run the following command once to save the user environment variable, and then reopen the terminal.

```powershell
[Environment]::SetEnvironmentVariable('ARM_GCC_DIR', $env:ARM_GCC_DIR, 'User')
```

### Linux

Open a terminal. The following example assumes that the file is in the current user's Downloads directory and extracts it to `Tools` under the user directory. If your download location differs, modify `tarball` first. Do not extract the archive if verification fails.

```sh
tarball="$HOME/Downloads/xpack-arm-none-eabi-gcc-10.3.1-2.3-linux-x64.tar.gz"
dest="$HOME/Tools"
expected='559dcf1c2dfddac513110fe23da0ef254032c09967eaa901f075515d51818719'
mkdir -p "$dest"
if [ "$(sha256sum "$tarball" | cut -d' ' -f1)" = "$expected" ]; then
    tar -xzf "$tarball" -C "$dest"
else
    echo 'SHA-256 mismatch' >&2
fi
```

After successful extraction, run the following commands in the same terminal. If the toolchain is already installed, change the first line to its actual root directory, without `bin` at the end.

```sh
export ARM_GCC_DIR="$HOME/Tools/xpack-arm-none-eabi-gcc-10.3.1-2.3"
gcc="$ARM_GCC_DIR/bin/arm-none-eabi-gcc"
test -f "$gcc" && echo True
"$gcc" --version
"$gcc" -dumpmachine
```

You should see, in order, `True`, a version line containing `xPack GNU Arm Embedded GCC` and `10.3.1 20210824 (release)`, and `arm-none-eabi`. If you see `False`, first check whether extraction created an extra directory level.

Running `sdk.py` in the current terminal inherits this setting. To make the compiler available in new terminals as well, append the `export` line above to `~/.bashrc`, and then reopen the terminal.

## 2. Build the Original Template

Change the path to your own SDK location. Run all subsequent computer commands from this directory.

```powershell
Set-Location -LiteralPath 'D:\work\UserSDK'
Get-Item .\app\main.c, .\tools\sdk.py
python tools/sdk.py debug main+0x0
```

On Linux, replace the first line with `cd ~/work/UserSDK`; the remaining commands are the same.

Check these three results.

- `Toolchain contract OK` indicates that the toolchain version matches.
- The path after `Build succeeded` should point to `app_debug.elf` in the root directory.
- The query result should show nonzero line numbers for `main` and `app/main.c`. Line numbers change as the code changes.

If the build fails, do not copy an ELF that was already in the directory. First resolve the [build errors](build-and-linking.md), and then rebuild. The ELF runs on the device; the computer is used to build it and query line numbers.

## 3. Confirm on the Device That the Window Opens and Exits

1. Confirm that the device is not reading or writing the TF card, power it off, and remove the card. Use a card reader to create `user/MyFirstApp/` on the card.
2. Copy the `app_debug.elf` from the previous step to `/user/MyFirstApp/app.elf`. Place a 64×64-pixel BMP icon in the same folder and name it `app_icon.bmp`. If no icon is provided, a default icon is displayed. Note that `/user/app.elf` triggers automatic loading at startup.
3. Safely eject the TF card, reinsert it into the device, and power on the device. Under “Script Features → App Manager”, click `+ Add ELF`, enter the `user/MyFirstApp` folder, and confirm. Close the progress window after copying is complete.
4. If a terminal is connected, enter `msh` before clicking the application card. To clear old logs for all applications, run `elf_log clear`. Remain in MSH.
5. Click the new card and confirm that the window title is `My First App` and the body text is `Hello, VNA SDK!`. Click the close button to exit. After reopening it, press and hold any panel key, and then check whether the window closes.
6. The debug template outputs diagnostic information through `rt_kprintf()`. If you are using a terminal, run `elf_log 40` and check for `Hello VNA SDK!` printed at startup and `Bye.` printed at exit. Template printing is disabled by default in normal builds, and debug printing is not recommended in production programs. For more usage information, see the [Debugging Guide](debugging.md).

## 4. Turn the Template into Your Own Program

Edit [app/main.c](../../app/main.c) in UTF-8. First back up the source file outside the `app` directory so that the backup `.c` file is not also compiled. Preserve the existing key registration, window creation, and `app_exit`.

**First change:** in `lv_win_set_title(s_win, "My First App");`, change the title to `"Frame Monitor v1"`. You can increment the version number with each modification to make it easy to confirm which version the device has started.

**Second change:** at the end of `main`, find the two lines from `while (!s_exit_requested && !app_elf_stop_requested())` through `rt_thread_mdelay(50);`, and replace them with the entire block below. Keep the existing `return 0;` below it. This uses the `label` and exit flag already created by the template, so no additional file is needed.

```c
    while (!s_exit_requested && !app_elf_stop_requested())
    {
        vna_data_info_t info = {0};
        char text[80];
        int rc = vna_data_get_info(&info);
        if (rc == VNA_OK && info.data_seq != 0) {
            snprintf(text, sizeof(text), "Frame %u   Points %u",
                     (unsigned)info.data_seq, (unsigned)info.points);
        } else if (rc == VNA_OK || rc == VNA_ERR_STATE) {
            snprintf(text, sizeof(text), "Waiting for data (%d)", rc);
        } else {
            snprintf(text, sizeof(text), "Read error %d", rc);
        }

        if (rt_mutex_take(mutex_lvgl, RT_WAITING_FOREVER) == RT_EOK) {
            lv_label_set_text(label, text);
            lv_obj_align(label, RT_NULL, LV_ALIGN_CENTER, 0, 0);
            rt_mutex_release(mutex_lvgl);
        }
        rt_thread_mdelay(200);
    }
```

Read the data and prepare the text first, and then acquire the lock to update the UI. Delay only after releasing the lock. Keys and the close button only request exit; after the main loop returns, `app_exit` unregisters the keys and deletes the window.

## 5. Build, Update, and Check

```powershell
python tools/sdk.py debug main+0x0 on_key+0x0
Get-Item .\app_debug.elf | Select-Object Name, Length, LastWriteTime
```

On Linux, use `ls -l app_debug.elf` to view the size and modification time.

After the old task exits, replace `0:/python/apps/MyFirstApp/app.elf` with the newly built `app_debug.elf`, and then click the original card. The manager runs the copy imported into the application library; replacing only the original file in `user/MyFirstApp/` on the card does not update the card. To keep the old version, import the new version using a new folder name as described in Section 3. For details, see [Running and Loading](running-and-loading.md).

| Symptom | How to check |
|---|---|
| The title is still `My First App` | Check that you edited `app/main.c`, that this build succeeded, and that you replaced the ELF in the directory that is actually running |
| The frame number changes during continuous sweeping | The read succeeded. The latest frame is checked every 200 ms, so frame numbers may be skipped or the same frame may be displayed repeatedly |
| The frame number does not change, or the display keeps waiting | Check whether the device is paused and whether a sweep has completed. The last frame can be read while paused. Resume continuous sweeping and wait for one frame before checking again |
| An error code is displayed | See [Common APIs and Conventions](api/common-and-conventions.md), and record the function name and return value |
| The window cannot be reopened after closing | Check in `ELF Tasks` whether the old task has exited, and then see the [Debugging Guide](debugging.md) |

Exit normally and restart once. When you are ready to use a normal build, run `python tools/sdk.py build app --output app.elf` to produce `app.elf` in the root directory. For manual testing, place it in a non-autoload location on the card, such as `/test/app.elf`, creating the directory first. Repeat verification of the window, data, and exit behavior with the normal build as well.

## 6. Choose Code for Your Next Requirements

- To process data after each publication, first run the [whole-frame subscription example](../../examples/usersdk_quickstart_my_app.c). When you need frequency, S11, and S21 from the same frame, use the [snapshot API](api/measurement-and-data.md).
- To change the frequency or point count, first read [Sweep Configuration](api/sweep.md), and then refer to [vna_demo.c](../../examples/vna_demo.c) for saving and restoring the configuration.
- To split the logic across multiple files, see [Multi-file Builds](build-and-linking.md). If an exception occurs, first preserve the current ELF and source code, and then use the [Debugging Guide](debugging.md) to locate line numbers.
