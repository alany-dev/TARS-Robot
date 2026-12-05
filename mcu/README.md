# RosRobotControllerM4 · MCU 固件框架（v1.2 板卡）

STM32F407VET6 主控的机器人控制器基础框架。由 v1.2 官方工程迁移整理而来
（原始参考目录已在迁移验证完成后移除），构建体系为
**STM32CubeMX 标准 CMake**（ARM GCC），`.ioc` 保持可用。

本目录当前是**可构建、零告警的框架基线**，业务逻辑在此基础上补充。
真机运行验证尚未完成，见 `docs/workflow/audit/MCU-V12-001.md` §8。

## 1. 快速构建

需要三样东西在 `PATH` 中：

| 组件 | 本机位置（示例） |
|---|---|
| CMake ≥ 3.22 | `E:\Program Files\CMake\bin` |
| ARM GCC（arm-none-eabi-*） | `C:\Users\<user>\AppData\Local\stm32cube\bundles\gnu-tools-for-stm32\14.3.1+st.2\bin` |
| make | `E:\omp_tools\mingw64\bin`（提供 `mingw32-make`） |

```bash
cd mcu
cmake --preset Debug
cmake --build --preset Debug -j 2
# 产物：build/Debug/RosRobotControllerM4.{elf,hex,bin,map}
```

Release 同理，把 `Debug` 换成 `Release`。

> **本机必须用 `MinGW Makefiles` 生成器，不要用裸 `Ninja`**。CMake 4.4 对 GCC 14.3 探测
> 版本化 `gcc-ar-14.3` / `gcc-ranlib` 时会在 PATH 每个目录穷举 `stat`，实测挂死 20 分钟以上。
> `CMakePresets.json` 已固定该生成器。详见 `docs/workflow/decisions.md` 决策 7。

**构建产物当前用量**（从零干净构建，零告警）：

| 配置 | FLASH（text+data） | RAM（data+bss） | CCMRAM |
|---|---|---|---|
| Debug | 89108 B（17.00%） | 97008 B（74.01%） | 0 B |
| Release | 53996 B（10.30%） | 97000 B（74.01%） | 0 B |

> 本机并行度用 `-j 2`。`-j 8` 会因 Windows 进程/内存不足失败，症状是
> `Error -1073741523` 或 `cannot execute ...as.exe: CreateProcess: No such file or directory`。

### 主机侧单元测试（可选，不参与固件构建）

纯逻辑模块（SBUS 解包、PID、校验和）有一套跑在开发机上的测试，用来在不接板子的情况下发现问题：

```bash
cd mcu/tests/host
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build
./build/test_pure_logic.exe
```

需要主机 gcc（如 `E:\omp_tools\mingw64\bin`）。测试**直接编译固件的真实源码**（`App/Hiwonder/Misc/{sbus.c,pid.c,checksum.c}`），不是复制一份实现，所以测的就是要烧进板子的那份代码。当前 385 项断言全绿。

> 改动这三个模块后请顺手跑一次。本轮就是靠它抓出 PID 微分项系数错位（无论怎么编译都不会告警，但会让电机反向冲一下）。

## 2. 目录结构

```
mcu/
├── CMakeLists.txt              # 工程入口（CubeMX "只生成一次"，可改）
├── CMakePresets.json           # Debug / Release 预设
├── STM32F407xx_FLASH.ld        # 链接脚本（CubeMX 6.18.1 生成）
├── RosRobotControllerM4.ioc    # 硬件事实源，CubeMX 可打开
├── .mxproject                  # CubeMX 辅助元数据
├── cmake/
│   ├── gcc-arm-none-eabi.cmake # 工具链文件（CubeMX 模板原样）
│   ├── stm32cubemx/            # 生成层：Core/Drivers/FreeRTOS 源清单
│   ├── user/                   # 业务层：App/ 与第三方库源清单
│   └── include_shim/lvgl/      # 大小写兼容垫层（见 §4）
├── Core/                       # CubeMX 生成：启动、外设、中断、RTOS
├── Drivers/                    # CMSIS + STM32F4xx HAL
├── Middlewares/Third_Party/    # FreeRTOS（CubeMX 生成）
├── Third_Party/                # LVGL / Fusion / Lw / RTT / U8g2
├── tests/host/                 # 主机侧单元测试（不参与固件构建）
└── App/Hiwonder/               # 业务层（CubeMX 不触碰）
    ├── Chassis/  Misc/  Peripherals/  Portings/  System/  LVGL_UI/
```

**分层原则**：CubeMX 重新生成只覆盖 `Core`/`Drivers`/`Middlewares` 中
`USER CODE` 之外的内容，以及 `cmake/stm32cubemx/`。`App/` 与 `cmake/user/` 不受影响。
所有加固逻辑都在 `USER CODE` 段内，再生成不丢。

## 3. 为后续开发预留的入口

**加一个新外设驱动 / 业务模块**：放进 `App/Hiwonder/<分类>/`，`cmake/user/CMakeLists.txt`
用 glob 收集 `App/Hiwonder/*.c`，无需改构建脚本。新增 include 目录时补进该文件的
`target_include_directories`。

**功能开关**：`App/Hiwonder/System/global_conf.h`

| 开关 | 默认 | 说明 |
|---|---|---|
| `ENABLE_IMU` | 1 | IMU 任务 |
| `ENABLE_LVGL` | 0 | LVGL GUI 任务（开启后 Flash 增长约 150 KB，需重算 RAM） |
| `ENABLE_SBUS` | 1 | SBUS 遥控接收 |
| `ENABLE_BLUETOOTH` | 1 | 蓝牙 |
| `ENABLE_BLUETOOTH_BATTERY_REPORT` | 1 | 蓝牙电压上报 |
| `ENABLE_BATTERY_LOW_ALARM` | 0 | 低压报警 |

六个开关均已做过**双向构建验证**（取 0 / 取 1 都 `EXIT=0 / warnings=0`），
改开关不会引出隐藏的链接错误。详见 `docs/workflow/decisions.md` 决策 15。

**调试辅助**：`main.c` 里的 I2C 总线扫描用 `-DI2C_SCAN_DEBUG=1` 开启（默认不编译，零占用）。

## 4. 几个必须知道的坑

1. **LVGL 目录名是大写 `LVGL`**，但业务代码里同时有 `#include "lvgl.h"` 与
   `#include "lvgl/lvgl.h"`。后者在大小写敏感系统（Linux/CI）上会失败，
   因此 `cmake/include_shim/lvgl/lvgl.h` 提供转发垫层，且**必须排在 `Third_Party` 之前**在
   include 路径中。垫层内含 `#error` 自检，一旦转发失败会编译报错而不是静默错下去。

2. **`Third_Party/LVGL/porting/lv_port_fs.c` 与 `lv_port_indev.c` 不能编**。
   它们整体被 `#if 0` 包住，且 include 了仓库里不存在的 `lv_port_*_template.h`。
   只有 `lv_port_disp.c` 进构建清单。

3. **`App/Hiwonder/Misc/syscall.c` 是 ArmCC/Armclang 专用**（内含
   `#error Unsupported compiler`），GCC 构建必须排除——`cmake/user/CMakeLists.txt`
   已用 `list(REMOVE_ITEM ...)` 处理。printf 重定向由 `App/Hiwonder/Misc/io_retarget.c`
   提供的强定义 `__io_putchar` / `__io_getchar` 负责，走 USART1。

4. **`lwmem` 内存池首段硬编码在 CCM 地址 `0x10000000`**（`Portings/lwmem_porting.c`），
   顺序不能改（CCM 必须在普通 SRAM 之前，否则初始化失败）。`main.c` 的 `SysInit` 段
   已显式使能 CCM 数据 RAM 时钟，不依赖复位默认值。

5. **`App/Hiwonder/Misc/` 下没有 `SBus.h`**，只有全小写的 `sbus.h`。大小写混写在
   Windows 上能编过、在 Linux 上直接失败。

## 5. 已知限制

- **真机未验证**：无 v1.2 板卡与调试器。OLED 点亮、编码器方向、IMU 姿态、SBUS 接收
  都需上板实测。
- **RAM 余量紧**：74% 已用，剩约 33 KiB。FreeRTOS 堆 20 KiB 已用约 79%。
  加大业务前先重算，或把大缓冲挪进 CCMRAM（当前占用 0%）。
  改 `configTOTAL_HEAP_SIZE` 必须同步改 `.ioc`，否则再生成会打回 20480。
- **本机 CubeMX 为 6.18.1-RC2**，已用其重新生成工程（固件包 FW_F4 1.28.3）。再生成
  CMake 需 6.12+。
- `Drivers/CMSIS/DSP` 与 `CMSIS/NN`（15 MB）构建零引用，保留未删。

## 6. 相关文档

- 审计记录与证据：`docs/workflow/audit/MCU-V12-001.md`
- 决策记录：`docs/workflow/decisions.md`
- 任务板：`docs/workflow/board.md`
- 复盘：`docs/workflow/review/2026-12-05-mcu-v12-framework.md`
