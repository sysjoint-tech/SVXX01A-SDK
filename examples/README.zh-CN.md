# 示例说明

> [English](README.md)

本目录提供 6 个可独立编译的示例。

当前固件上，`printf()` 能编译，但不会在 MSH 中显示。仅在辅助调试时使用 `rt_kprintf()`，不建议在正式程序中使用。示例保留调试打印以便观察结果。请先在终端输入 `msh`，再启动示例，可用 `elf_log 40` 回看输出。详见[调试指南](../docs/调试指南.md)。

> 示例只在电脑上完成编译验证；实际界面、按键和测量效果需要把 ELF 放到实际设备上确认。首次上板建议先运行只做界面的 `lvgl_demo`。

## 1. 先看哪个

建议按下面的顺序阅读和运行：

| 顺序  | 示例                            | 适合什么时候看                                                  |
| --- | ----------------------------- | -------------------------------------------------------- |
| 1   | `lvgl_demo.c`                 | 第一次上板验证，确认界面显示、触摸、面板按键和退出都正常。只使用界面和系统接口，不修改测量参数，也不写文件。   |
| 2   | `usersdk_quickstart_my_app.c` | 代码最短，用来快速看懂“订阅数据 → 等一帧 → 读帧信息”的完整流程。                     |
| 3   | `os_demo.c`                   | 需要用线程、定时器、信号量、互斥量、消息队列、事件集或文件操作时，先看这个纯控制台自检示例。           |
| 4   | `vna_demo.c`                  | 需要设置频段/点数/平均次数、触发单次测量、读取测量数据、解析校准文件或查询迹线和 Marker 时看这个示例。 |
| 5   | `s11_point_test.c`            | 想用逐点回调自己计算曲线并实时绘图时看这个示例。                                 |
| 6   | `mini_vna/`                   | 多文件综合工程，展示界面、测量线程、扫描设置、迹线、标记、校准和文件存取如何协作。                |

## 2. 编译准备

编译需要 **Python 3.7 或更高版本**和 **xPack GNU Arm Embedded GCC v10.3.1-2.3**，Windows 与 Linux 用法相同。安装、校验和版本要求见 [编译与链接指南](../docs/编译与链接指南.md)。

如果编译器没有加入系统 `PATH`，可以先设置环境变量 `ARM_GCC_DIR` 指向工具链根目录（该目录下应有 `bin/arm-none-eabi-gcc`，Windows 下为 `bin\arm-none-eabi-gcc.exe`），或者在编译命令中追加 `--gcc`：

```sh
# Linux
--gcc "$HOME/Tools/xpack-arm-none-eabi-gcc-10.3.1-2.3/bin/arm-none-eabi-gcc"
```

```powershell
# Windows PowerShell
--gcc "$HOME\Tools\xpack-arm-none-eabi-gcc-10.3.1-2.3\bin\arm-none-eabi-gcc.exe"
```

## 3. 编译全部示例（推荐）

在 `UserSDK` 目录执行：

```sh
python tools/sdk.py examples
```

每个顶层 `.c` 文件和每个含 C 源码的一级子目录各生成一个 ELF。脚本会递归编译子目录内的全部 `.c`，最终将 6 个 ELF 写到 `out/`。

```text
UserSDK/out/
├─ lvgl_demo.elf
├─ os_demo.elf
├─ vna_demo.elf
├─ s11_point_test.elf
├─ mini_vna.elf
└─ usersdk_quickstart_my_app.elf
```

改输出目录用 `--output-root`，指定编译器用 `--gcc`：

```sh
python tools/sdk.py examples --output-root ./out --gcc "$HOME/Tools/xpack-arm-none-eabi-gcc-10.3.1-2.3/bin/arm-none-eabi-gcc"
```

Windows PowerShell 下 `--gcc` 的文件名要带 `.exe`：

```powershell
python tools/sdk.py examples --gcc "$HOME\Tools\xpack-arm-none-eabi-gcc-10.3.1-2.3\bin\arm-none-eabi-gcc.exe"
```

## 4. 编译单个示例

在 `UserSDK` 目录执行，默认输出到 `out/<源文件名>.elf`：

```sh
python tools/sdk.py build ./examples/lvgl_demo.c
```

指定输出位置（示例）：

```sh
python tools/sdk.py build ./examples/mini_vna --output ./out/my_mini_vna.elf
```

单独构建时，给 `build` 传入对应的源文件或项目目录。

| 示例                          | 文件或目录                                    |
| --------------------------- | ---------------------------------------- |
| `lvgl_demo`                 | `./examples/lvgl_demo.c`                 |
| `os_demo`                   | `./examples/os_demo.c`                   |
| `vna_demo`                  | `./examples/vna_demo.c`                  |
| `s11_point_test`            | `./examples/s11_point_test.c`            |
| `mini_vna`                  | `./examples/mini_vna`                    |
| `usersdk_quickstart_my_app` | `./examples/usersdk_quickstart_my_app.c` |

## 5. 怎么运行

把 `out/<示例>.elf` 复制到 TF 卡后，按[运行与加载说明](../docs/运行与加载说明.md)启动。

## 6. 各示例说明

### 6.1 `lvgl_demo.c` —— 界面与控件综合演示

- **做什么：** 创建一个可拖动窗口和 `Widgets`、`Chart`、`Table` 三个标签页，演示基础控件、双曲线图表、表格、样式、字体、按键处理和内存分配。
- **适合：** 首次上板验证界面与输入；学习 LVGL 控件的基本用法。
- **操作：**
  - 触摸按钮、开关和标签页标题；拖动标题栏可移动窗口；
  - `LEFT` / `RIGHT` 短按切换标签页，`CTRL` 短按让计数加 1；
  - 长按 `CTRL` 或 `FN`，或点击右上角 `X` 退出。
- **注意：** 不修改 VNA 参数，不写文件；退出时删除本应用创建的窗口并释放内存。
- **产物：** `out/lvgl_demo.elf`。

### 6.2 `usersdk_quickstart_my_app.c` —— 最小数据订阅示例

- **做什么：** 只包含 `vna_sdk.h`，订阅整帧数据并最多等待 3 帧，每帧最多等 1 秒；用 `vna_data_get_info()` 读取帧序号、点数和扩展点数并打印。
- **适合：** 第一次看 VNA 数据读取代码；确认“订阅 → 等待 → 读信息 → 取消订阅”的流程。
- **运行现象：** MSH 控制台打印 `scan 1/2/3: seq=... points=... expanded=...`；超过 1 秒没有新帧会打印 `wait failed: rc=-5`。
- **注意：** 不修改扫描参数，也不创建界面；如果连续扫描已暂停，等待会超时并结束。
- **源码位置**　`examples/usersdk_quickstart_my_app.c`。
- **产物：** `out/usersdk_quickstart_my_app.elf`。

### 6.3 `os_demo.c` —— 系统接口自检

- **做什么：** 依次检查 tick/延时、RTC 时间、数学函数、内存申请与扩容、临界区、线程、软件定时器、互斥量、信号量、事件集、消息队列、文件读写和目录遍历；逐项输出 `[PASS]` / `[FAIL]`，最后给出汇总。
- **适合：** 不想创建界面，只想确认系统接口是否可用；或者准备使用线程、同步对象、文件操作前参考写法。
- **运行现象：** 约 1~2 秒完成，MSH 控制台打印自检项和 `PASS=... FAIL=...` 汇总，然后自动返回应用管理器。
- **注意：** 不创建 LVGL 对象，也不修改 VNA 参数；临时文件 `/os_demo_tmp.bin` 写入并校验后立即删除，正常退出或响应停止请求时也会清理。
- **产物：** `out/os_demo.elf`。

### 6.4 `vna_demo.c` —— VNA 测量、数据与查询

- **做什么：** 临时把扫描设置为 201 点、1 MHz ~ 100 MHz、平均 4 次；订阅整帧数据和逐点数据，触发 3 轮单次测量，读取频率、S11/S21 复数测量值、迹线读数、Marker 和端口延伸状态；同时尝试只读解析校准文件。
- **适合：** 学习扫描参数设置、单次测量、数据快照读取、校准文件解析和只读查询。
- **运行现象：** 所有结果打印在MSH 控制台；末尾留出 3 秒观察阶段，按任意面板键可提前结束。
- **注意：**
  - 退出时恢复运行前的点数、频段、平均次数和扫描开关；
  - 不修改校准系数、迹线格式、Marker 或端口延伸开关，也不写用户数据文件；
  - 在 MSH 中运行 `elf_run` 时，可用 ELF 路径后的第一个参数 `argv[0]` 指定校准文件。默认读取 `/user/cal.cal`，文件不存在时会打印解析失败，不影响其余演示。
- **产物：** `out/vna_demo.elf`。

### 6.5 `s11_point_test.c` —— 逐点回调绘制 S11 曲线

- **做什么：** 创建一个小窗口，包含 S11 对数幅度图表、“开始获取数据”按钮和状态标签。开始采集后，在每个测量点计算 `10*log10(Re^2 + Im^2)`，按索引映射到 201 点图表上，Y 轴范围为 -100 ~ 0 dB。
- **适合：** 学习逐点回调的写法，以及在回调里只做短计算、由应用主线程刷新界面的方法。
- **操作：**
  - 点击“Start”或短按 `CTRL`：开始/停止采集；
  - 点击右上角 `X`，或长按 `CTRL` / `FN`：退出。
- **注意：**
  - 逐点回调中不要加锁、打印、操作 LVGL 或调用 VNA 接口；
  - 采集期间会暂停原仪器界面的图表刷新，停止采集或退出时恢复；
  - 开始获取时若扫描处于暂停状态，示例会临时开启连续扫描，停止获取或退出时恢复暂停。
- **产物：** `out/s11_point_test.elf`。

### 6.6 `mini_vna/` —— 全屏小型 VNA 综合例程

- **做什么：** 多文件工程，由 9 个 `.c` 文件和 2 个头文件组成，全屏显示网格、迹线和标记。界面线程负责绘图与按键，工作线程 `mvwk` 负责采集、提交配置、校准和写卡，两者通过命令队列和快照互斥量协作。覆盖频段、点数、平均、功率和 IF 带宽设置，S11 / S21 与 Log Mag、Phase、VSWR、Smith 格式，标记与带宽测量，SOLT 校准，端口延伸，CSV 导出和校准槽位存取。

- **适合：** 想看一个完整应用如何把界面、测量线程、扫描设置、迹线、标记、校准和文件存取组织在一起；

- **操作：**
  
  - 底部点选菜单进入 Frequency、Trace、Markers、Sweep、Cal 等功能，再点同一项或空白区域收起；
  - 短按 `LEFT` / `RIGHT` 移动标记，长按快移，双击左键找最小值、双击右键找最大值；
  - 短按 `CTRL` 触发单次测量，短按 `FN` 暂停或继续扫描；
  - 点右上角 `X` 或长按 `CTRL` / `FN` 退出。

- **注意：**
  
  - 会修改扫描参数、端口延伸开关和校准状态，并写 `/mini_vna/` 与 `/cal/normal/` 下的文件；退出时恢复运行前的扫描配置、端口延伸开关和宿主刷新状态，已应用的校准和已导入的端口 OPEN 数据留在仪器上；
  - 全屏运行期间默认暂停宿主图表刷新，可在 Sweep → Host display 中重新启用；
  - 校准采集一旦被固件受理就由固件继续处理，退出前请保持当前标准件连接；
  - 工作线程 `mvwk` 使用 64 KiB 栈，启动日志 `mvwk stack=65536 bytes` 可用于确认例程版本。

- **产物：** `out/mini_vna.elf`；单独构建用 `python tools/sdk.py build examples/mini_vna`，`python tests/test_mini_vna.py` 可在电脑上验证模拟扫频、触摸布局、标记边界、带宽、校准和文件保存逻辑，不访问仪器和 TF 卡。
  
  ## 7. 常见问题

- **编译时提示找不到 `arm-none-eabi-gcc`：** 确认已安装指定版本工具链，使用 `--gcc` 指定完整路径（Windows 下文件名带 `.exe`），或设置 `ARM_GCC_DIR`。

- **编译时提示找不到源文件：** 先 `cd` 到 `UserSDK` 目录再执行命令，或给源文件参数传完整路径。

- **运行后没有界面：** 确认 ELF 由应用管理器或自动加载启动，并且没有同时运行另一个占用界面的示例。

- **按键或触摸操作无效：** 确认当前运行的是带界面的示例（`lvgl_demo`、`s11_point_test`、`mini_vna`），并先点击窗口使其处于当前界面。
