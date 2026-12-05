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
| Debug | 89028 B（16.98%） | 97000 B（74.01%） | 0 B |
| Release | 53948 B（10.29%） | 96992 B（74.00%） | 0 B |

> 本机并行度用 `-j 2`。`-j 8` 会因 Windows 进程/内存不足失败，症状是
> `Error -1073741523` 或 `cannot execute ...as.exe: CreateProcess: No such file or directory`。

### 主机侧单元测试（可选，不参与固件构建）

纯逻辑模块（PID、校验和）有一套跑在开发机上的测试，用来在不接板子的情况下发现问题：

```bash
cd mcu/tests/host
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build
./build/test_pure_logic.exe
```

需要主机 gcc（如 `E:\omp_tools\mingw64\bin`）。测试**直接编译固件的真实源码**（`App/Hiwonder/Misc/{pid.c,checksum.c}`），不是复制一份实现，所以测的就是要烧进板子的那份代码。当前 314 项断言全绿。

> 改动这两个模块后请顺手跑一次。当初就是靠它抓出 PID 微分项系数错位（无论怎么编译都不会告警，但会让电机反向冲一下）。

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
│   └── user/                   # 业务层：App/ 与第三方库源清单
├── Core/                       # CubeMX 生成：启动、外设、中断、RTOS
├── Drivers/                    # CMSIS + STM32F4xx HAL
├── Middlewares/Third_Party/    # FreeRTOS（CubeMX 生成）
├── Third_Party/                # Fusion / Lw / RTT / U8g2
├── tests/host/                 # 主机侧单元测试（不参与固件构建）
└── App/Hiwonder/               # 业务层（CubeMX 不触碰）
    ├── Chassis/  Misc/  Peripherals/  Portings/  System/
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
| `ENABLE_BATTERY_LOW_ALARM` | 0 | 低压报警 |
| `ENABLE_CALIB` | 1 | **上板标定固件**（见 3.1 节）。做完标定务必改回 0 |

`ENABLE_IMU` / `ENABLE_BATTERY_LOW_ALARM` 两个开关均已做过**双向构建验证**（取 0 / 取 1
都 `EXIT=0 / warnings=0`），改开关不会引出隐藏的链接错误。详见
`docs/workflow/decisions.md` 决策 15。
原有 `ENABLE_SBUS` / `ENABLE_BLUETOOTH` / `ENABLE_BLUETOOTH_BATTERY_REPORT`
三个开关连同功能一起移除，见第 5 节。

### 3.1 上板标定固件（`ENABLE_CALIB=1`）

舵机脉宽、电机转向、`MOTOR_ENABLE` 极性这些只能上板实测的量，靠一份内嵌在固件里的
交互界面完成标定，不依赖上位机。代码在 `App/Hiwonder/System/calib.c` / `calib.h`，
`app_task_entry()` 里 `motors_init(); pwm_servos_init(); u8g2_init();` 之后按开关
进入 `calib_init() / calib_task()`（`calib_task()` 不返回，正常应用链路被跳过）。

**按键**：KEY1、KEY2 两块板载按键，按下为低电平（`button_porting.c` 里 `^ 1` 归一化）。
标定直接读 GPIO，不走 `button_porting` 的按键对象，因此不会向上位机上报 `PACKET_FUNC_KEY`。

| 手势 | 作用 |
|---|---|
| KEY1 短按 | 未选路时进入**舵机**模式；已选路时切到下一路（1→2→3→4→1） |
| KEY2 短按 | 未选路时进入**电机**模式；已选路时当前路 +细调量 |
| KEY1 / KEY2 长按 | 连续负向 / 正向步进（前 5 次用细调量，之后自动切粗调量加速） |
| KEY1 + KEY2 同时按住 0.9 s | 打印整表 + 复位（舵机：回 1500 并清空 min/max；电机：PWM 归 0、编码器计数清零） |

**舵机模式**（`CALIB_MODE_SERVO`）：细调 ±10 µs、粗调 ±50 µs，范围钳在 500–2500 µs。
屏幕显示 `SERVO n/4`、当前脉宽 `P`、已探到的上下限 `LO/HI` 与行程 `SPAN`。
探到卡死位置就往回退 100–200 µs 留机械余量，再按双键打印整张表。

**电机模式**（`CALIB_MODE_MOTOR`）：细调 ±100、粗调 ±200，旁路 PID 直接写 PWM
（`motors[i]->set_pulse()`），范围 ±1000。屏幕显示 `PWM`、`RPS`、编码器累计 `CNT`、
`MOTOR_ENABLE` 读到的电平 `EN`。进电机模式时置 `calib_motor_control_bypass = 1`，
`TIM7_IRQHandler` 据此跳过 `encoder_motor_control()`，否则闭环每 10 ms 会把手动
给定的 PWM 覆盖成 PID 输出。测速（`encoder_update()`）始终运行。

**串口输出**：`printf` 走 `__io_putchar` → USART1（115200 8N1），每动作一行即时打印，
双键按住时打印可直接粘回代码的表。newlib-nano 不带 `%f`，`rps` 按千分之一整数输出。

**标定结果落点**：舵机上下限写进 `Portings/servo_param.h` 的 `SERVOn_PULSE_MIN/MAX`
（不要改 `pwm_servo.c` 本身，那是通用驱动）；电机编码器方向写进
`Portings/motor_param.h` 的 `MOTORn_ENCODER_DIR`，`ticks_per_circle` 写进
`Portings/motors_param.h` 的对应电机型号。

**已完成的实测结论**（2026-12，`servo_param.h` / `motor_param.h` 里有完整记录）：

| 物理口 | 功能 | 实测脉宽 |
|---|---|---|
| SERVO1 (PA11) | 未接线 | 保留 500–2500 |
| SERVO2 (PA12) | 云台俯仰 | 940–1970（**软件预留幅度**，非机械极限） |
| SERVO3 (PC8) | 云台水平 | 700–2100（**软件预留幅度**，非机械极限） |
| SERVO4 (PC9) | 前轮转向 | 660–2210（机械极限，不可越界） |

电机：MOTOR1 右后轮 / MOTOR2 左后轮，后退时两轮计数均正 → 两路 `encoder_dir` 都取 -1，
使「计数增大 = 车体前进」。`pwm_servo_set_position()` 现在按**本路量程**钳位，
不是全局 500–2500，所以上位机发超范围脉宽只会被夹到该路端点，不会顶坏机构。
标定固件调用 `pwm_servo_set_range()` 时会临时放开到 500–2500，否则第二次标定只能探到旧表的端点。

**里程计/轮径标定（后置）**：轮径、轴距、转换半径等几何参数不在本阶段标定。
等整车机械装好，由上位机切换标定模式自动完成并写入数据。

**显示**：SSD1306 128×64 单色 OLED，四线 SPI（SCK=PB13、MOSI=PC3、CS=PD12、
DC=PD13、RES=PD14），驱动为 U8g2，唯一入口是 `Portings/u8g2_porting.c` 的
`u8g2_init()`（由 `System/app.c` 的 `app_task_entry()` 调用）。旧 ST7735 彩色屏与
LVGL 7.11 GUI 已整体移除，工程里不再有第二套显示后端。
U8g2 的源文件清单在 `cmake/user/CMakeLists.txt` 的 `U8G2_SOURCES`，是**手写最小闭包**
而非 glob：用到 `u8g2_DrawStr` 就必须包含 `u8x8_8x8.c`（`u8x8_utf8_init` /
`u8x8_ascii_next` 在里面），漏了会在链接期报 undefined reference。只画线框/矩形时
不会暴露，所以这个坑要等到第一次画字符串才踩到。

**调试辅助**：`main.c` 里的 I2C 总线扫描用 `-DI2C_SCAN_DEBUG=1` 开启（默认不编译，零占用）。

## 4. 几个必须知道的坑

1. **`App/Hiwonder/Misc/syscall.c` 是 ArmCC/Armclang 专用**（内含
   `#error Unsupported compiler`），GCC 构建必须排除——`cmake/user/CMakeLists.txt`
   已用 `list(REMOVE_ITEM ...)` 处理。printf 重定向由 `App/Hiwonder/Misc/io_retarget.c`
   提供的强定义 `__io_putchar` / `__io_getchar` 负责，走 USART1。

2. **`lwmem` 内存池首段硬编码在 CCM 地址 `0x10000000`**（`Portings/lwmem_porting.c`），
   顺序不能改（CCM 必须在普通 SRAM 之前，否则初始化失败）。`main.c` 的 `SysInit` 段
   已显式使能 CCM 数据 RAM 时钟，不依赖复位默认值。

3. **协议枚举与结构不能随手删。** `Misc/object.h` 的 `OBJECT_TYPE_ID_SBUS_STATUS` /
   `OBJECT_TYPE_ID_GAMEPAD_STATUS` / `OBJECT_TYPE_ID_LVGL_UPDATE`、`Misc/packet.h` 的
   `PACKET_FUNC_GAMEPAD` / `PACKET_FUNC_SBUS`、`Portings/packet_reports.h` 的两个同名
   结构，对应功能都已移除，但**编号与结构体保留不删**——删掉会让后续枚举值整体位移，
   上位机按旧协议解析就会错位。要复用时按注释接回去即可。

4. **直接修改 `freertos.c` 而不改 `.ioc` 会被下次生成打回。** `freertos.c` 是 CubeMX
   生成层，任务/队列/定时器的定义全部由 `.ioc` 的 `FREERTOS.Tasks01` / `Queues01` /
   `Timers01` 三行驱动。当前工程已按此原则把 LVGL 遗留的 `gui_task` /
   `lvgl_event_queue` / `lvgl_timer` 从 `.ioc` 与 `freertos.c` 中同步移除（等价于在 GUI
   里删掉这三项）。要再增删 RTOS 对象，请走 CubeMX GUI——若手改 `.ioc` 后不重新生成，
   `.ioc` 与生成代码就会失同步。

## 5. 已知限制

- **真机验证进度**：v1.2 板卡已可烧录。
  - 已验：**SSD1306 128×64 四线 SPI 点亮**（`u8g2_init()` 的 `DrawFrame(0,0,128,64)`
    自检矩形完整显示，2026-12-05）。这一条同时证明了 SPI2 时钟/引脚、CS/DC/RES
    时序、U8g2 setup 与缓冲尺寸、`u8g2_m_16_8_f` 的 1024 B 全链路正确。
  - 已验：**舵机四路实测量程**与**电机编码器方向**（2026-12，见第 3.1 节表格）。
  - 已验：**M3/M4 之外的 M1/M2 编码器计数与 RPS**（标定固件电机模式读出）。
  - 待验：IMU 姿态、`MOTOR_ENABLE`(PD3) 极性、`MOTOR1/MOTOR2` 的 PWM 正负与
    车体前后是否同向（标定时只测了编码器侧）。
- **RAM 余量紧**：73% 已用，剩约 34 KiB。FreeRTOS 20 KiB 堆当前约用 40%
  （估算：5 个线程栈合计 5120 B，加队列、信号量、TCB 与控制块；移除 `gui_task`
  的 6000 B 栈、`lvgl_event_queue`、`sbus_rx_task` 与 `bluetooth_task` 之前约 79%）。
  加大业务前先重算，或把大缓冲挪进 CCMRAM（当前占用 0%）。改
  `configTOTAL_HEAP_SIZE` 必须同步改 `.ioc`，否则再生成会打回 20480。
- **本机 CubeMX 为 6.18.1-RC2**，已用其重新生成工程（固件包 FW_F4 1.28.3）。再生成
  CMake 需 6.12+。
- `Drivers/CMSIS/DSP` 与 `CMSIS/NN`（15 MB）构建零引用，保留未删。

## 6. 相关文档

- 审计记录与证据：`docs/workflow/audit/MCU-V12-001.md`
- 决策记录：`docs/workflow/decisions.md`
- 任务板：`docs/workflow/board.md`
- 复盘：`docs/workflow/review/2026-12-05-mcu-v12-framework.md`
