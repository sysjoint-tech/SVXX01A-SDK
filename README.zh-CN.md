# SV4401A/SV6301A SDK

> [English](README.md)

本 SDK 支持使用 C 语言为 SV4401A 和 SV6301A 开发应用。

将 C 源码编译成 ELF 文件并复制到 TF 卡，即可在设备上运行。SDK 提供操作系统、LVGL 界面、扫描设置和测量数据获取四类公开接口，随包附带头文件、构建脚本和 6 个可运行示例。

- **原生速度**：C 编译成 ELF 在设备上直接运行，没有解释器开销。
- **四类开放接口**：操作系统、LVGL、扫描设置、数据获取。
- **一条命令构建**：`tools/sdk.py` 封装好工具链参数与链接方式，Windows 与 Linux 通用。
- **离线定位崩溃**：`query` 子命令把异常地址换算回源文件行号。

随包的 [app/main.c](app/main.c) 已包含窗口、关闭按钮、按键处理和退出清理，可以直接作为起点改写。

## 官方 Group 论坛

- [SV4401A 官方 Group 论坛](https://sysjoint.groups.io/g/sv4401a/topics)
- [SV6301A 官方 Group 论坛](https://sysjoint.groups.io/g/sv6301a/topics)

## 适用范围

| 项目    | 说明                                                                             |
| ----- | ------------------------------------------------------------------------------ |
| 设备    | SV4401A、SV6301A                                                                |
| 固件    | V0.8.0 本包配套构建                                                                  |
| SDK   | `0.8.0-sdk-0.1.0`，`VNA_SDK_ABI_VERSION` 为 1                                    |
| 主机    | Windows 10/11 64 位或 Linux x64，需要 Python 3.7 或更高版本                              |
| 工具链   | xPack GNU Arm Embedded GCC `v10.3.1-2.3`（GCC 10.3.1、newlib 4.1.0），本 SDK 只支持这一版 |
| 头文件基线 | LVGL 6.0.0、RT-Thread 5.2.2                                                     |

电脑端可以验证编译、链接和行号查询；实际显示、测量、写卡和长期运行稳定性需要在对应设备上确认。跨版本兼容性请以对应固件的发布说明为准。升级固件后，请使用配套 SDK 重新编译并验证应用。

详细参考：[版本与兼容性](docs/版本与兼容性.md)

## 主要目录

| 路径          | 内容                                                             |
| ----------- | -------------------------------------------------------------- |
| `app/`      | 你的应用工程，`main.c` 是可直接修改的模板                                      |
| `examples/` | 6 个独立应用，含 5 个单文件示例和 1 个多文件工程 [miniVNA](examples/README.zh-CN.md) |
| `include/`  | 公开头文件；源文件只需 `#include "vna_sdk.h"`                             |
| `tools/`    | 构建与查询脚本 `sdk.py`（子命令 `build` / `examples` / `debug` / `query`） |
| `docs/`     | 说明文档与 API 参考                                                   |
| `out/`      | `tools/sdk.py` 的默认输出目录                                         |

## 运行

1. 按[快速入门](docs/快速入门.md)第 1 节安装 Python 3.7 或更高版本和工具链并设置 `ARM_GCC_DIR`，用终端打开本目录。
2. 执行 `python tools/sdk.py debug main+0x0`，确认输出 `Build succeeded` 和 `app/main.c` 的行号。
3. 在 TF 卡上新建 `user/MyFirstApp/`，把 `app_debug.elf` 复制进去并改名为 `app.elf`，同目录放一张 64×64 像素的 `app_icon.bmp`。
4. 设备上打开“脚本功能 → 应用管理器 → + Add ELF”，进入 `MyFirstApp` 文件夹并确认，点击新卡片运行。看到 `My First App` 窗口即成功，点关闭按钮或长按任意面板键退出。

应用管理器运行的是导入时复制到 `0:/python/apps/<应用名>/` 的副本，只替换卡上的原文件不会更新卡片；频繁迭代时用 MSH 中的 `elf_run` 直接运行更方便。

详细参考：[快速入门](docs/快速入门.md) · [运行与加载说明](docs/运行与加载说明.md)

## 编译

```sh
# 单个源文件，输出到 out/<源文件名>.elf
python tools/sdk.py build ./my_first.c

# 源目录：递归编译其中全部 .c，并自动把 .h 所在目录加入头文件搜索路径
python tools/sdk.py build ./src --output ./out/my_app.elf

# 一次编译 examples/ 下全部示例
python tools/sdk.py examples
```

构建产物为小端 ARM ELF32 文件，类型为 `DYN`，单个文件不超过 2 MiB（2,097,152 字节）。电脑端链接成功后，设备仍需解析外部符号。若设备加载时报 `undefined symbol`，请核对[固件导出清单](docs/exported_symbols.txt)和固件版本。

详细参考：[编译与链接指南](docs/编译与链接指南.md) · [可用外部符号](docs/exported_symbols.txt)

## 调试

当前固件上，`printf()` 能编译，但不会在 MSH 中显示。仅在辅助调试时使用 `rt_kprintf()`，不建议在正式程序中使用。先输入 `msh` 再启动应用，执行 `elf_log 40` 可回看最近的输出。模板的 `debug` 构建开启打印，普通 `build` 默认关闭。

`python tools/sdk.py debug` 用 `-O0 -g` 编译 `app/` 并生成根目录的 `app_debug.elf`，随后进入交互查询。**把这份文件放到设备上运行**；发生异常时保留电脑上的 ELF 和源码，用 `python tools/sdk.py query 函数名+偏移` 把崩溃报告里的地址离线定位到源文件行号（`query` 只读已有 ELF，不会重新编译）。工具只能离线定位，不能单步或设置断点。

详细参考：[调试指南](docs/调试指南.md)

## 接口参考

源文件包含 `#include "vna_sdk.h"`。用 [include/](include/) 查声明和类型，用下表查参数、返回值与使用条件。

| 开发任务                 | 接口参考                             | 可运行源码                                                   |
| -------------------- | -------------------------------- | ------------------------------------------------------- |
| 判断版本、设备能力、错误码        | [公共与约定](docs/api/公共与约定.md)       | [只读订阅](examples/usersdk_quickstart_my_app.c)            |
| 配置频段、点数、带宽、平均和衰减     | [扫描](docs/api/扫描.md)             | [单次测量](examples/vna_demo.c)                             |
| 订阅、读取同一帧的频率和 S 参数    | [测量与数据](docs/api/测量与数据.md)       | [逐点绘制 S11](examples/s11_point_test.c)                   |
| 查询校准、保存或恢复设置         | [校准](docs/api/校准.md)             | [读取校准文件信息](examples/vna_demo.c)                         |
| 读取迹线、Marker 和端口延伸    | [迹线与标记与端口](docs/api/迹线与标记与端口.md) | [查询示例](examples/vna_demo.c)                             |
| 导入 Touchstone、导出 CSV | [数据文件](docs/api/数据文件.md)         | [数据采集](examples/mini_vna/acquisition.c) · [CSV 保存](examples/mini_vna/storage.c) |
| 创建界面、响应按键、使用线程与文件    | [系统与界面](docs/api/系统与界面.md)       | [控件](examples/lvgl_demo.c) · [系统自检](examples/os_demo.c) |

详细参考：各接口文档见上表；通用约定、错误码与常量表见 [公共与约定](docs/api/公共与约定.md)

## 示例

`examples/` 下 6 个示例各自独立编译。首次上板建议先运行只做界面、不改测量参数的 `lvgl_demo`，再按示例说明给出的顺序逐步验证。

详细参考：[示例说明](examples/README.zh-CN.md)

## 使用限制

最容易踩的几条：

- 标准库的 `malloc` / `free` / `calloc` / `realloc` 不可用，改用 `rt_malloc` / `rt_calloc` / `rt_realloc` / `rt_free`。
- LVGL 不是线程安全的，操作任何 LVGL 接口前必须持有全局互斥锁 `mutex_lvgl`；持锁期间不要等待扫描或读写文件。
- 应用必须自行回收自己创建的线程、定时器、回调、按键处理器、LVGL 对象和内存；设备只负责切回宿主屏幕。
- 主循环应调用 `app_elf_stop_requested()`，返回非零就从 `main` 返回，否则任务会一直运行。

详细参考：[限制与已知问题](docs/限制与已知问题.md)

## 变更日志

当前版本 `0.8.0-sdk-0.1.0` 为初次发布，没有历史版本。后续每次发布会在[变更日志](docs/变更日志.md)中追加对应版本号的小节。

详细参考：[变更日志](docs/变更日志.md) · [版本与兼容性](docs/版本与兼容性.md)
