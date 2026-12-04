# 决策记录

## 2026-12-04 · MCU-V12-001

1. **以参考 `.ioc` 为硬件事实源**：参考工程 `mcu/_reference_v12/RosRobotControllerM4-armclang/RosRobotControllerM4.ioc` 明确目标为 `STM32F407VET6`，HSE 16 MHz、168 MHz 主频，启用 FreeRTOS CMSIS-RTOS v2、USB Host HID、多路串口、ADC/DMA、I2C2、SPI2、编码器/PWM 定时器。理由：`.ioc` 是 CubeMX 可重新生成的唯一配置入口，Keil 工程文件不能替代它。
2. **目标使用标准 ARM GCC CMake 结构，保留 `.ioc` 可用**：原 `.ioc` 的 `ProjectManager.TargetToolchain=MDK-ARM V5.32`，但用户要求标准 CubeMX CMake 构建；目标工程保留 `.ioc`、将工程构建入口改为根 `CMakeLists.txt` + `cmake/arm-none-eabi-gcc.cmake`，不把 Keil 工程迁移为第二套事实源。理由：同时满足 CubeMX 维护和命令行生产构建。
3. **采用白名单迁移，不复制旧工程产物**：参考目录统计为 Core 100、Hiwonder 98、Middlewares 54、Third_Party 302、USB_HOST 4、Drivers 1674、MDK-ARM 571；其中 MDK-ARM 等含 `.o/.d/.axf/.map` 等 557 个构建/依赖产物。目标不复制 `.o/.d/.axf/.map/.dep/.iex/.bak`、Keil 用户配置和无关 CMSIS 测试套件。理由：这些文件不可复现、携带机器路径或会污染构建闭包。
4. **业务代码隔离到 `App/`**：参考业务在 `Hiwonder/`，目标将其作为 `App/Hiwonder/`，Core 保持 CubeMX 生成层。理由：CubeMX 重新生成时只允许覆盖生成代码和 USER CODE 区域，业务目录独立能降低覆盖风险并让后续修改有单一入口。
5. **关于第三方 UI/算法**：只迁移当前业务闭包需要的 LVGL/Fusion/USB Host/FreeRTOS 源文件；CMSIS-DSP 全测试套件和未引用 HAL 不进入目标构建。若 CMake 闭包审计发现业务实际引用缺失，再按证据补入并更新本记录。
6. **真机验证暂缓但不虚报**：本轮能完成静态结构、CMake 配置/构建（取决于本机工具链）和 CubeMX 契约审计；没有板卡/调试器时，真机验证记为待办，不把源码检查当作硬件通过。

### 补充决策（本轮实现阶段新增，均有实测证据支撑）

7. **CMake 生成器固定为 `MinGW Makefiles`，不用裸 `Ninja`**。实测：本机 `cmake --preset Debug`（Ninja）**无限挂死**（20+ 分钟无输出），`CMakeConfigureLog.yaml` 显示卡在 CMake 4.4 对 GCC 14.3 探测版本化 `arm-none-eabi-gcc-ar-14.3`/`gcc-ranlib` 的 `find_program` 上——它在 PATH 每个目录穷举 stat。改 `MinGW Makefiles` 后配置 2.4 s。参照工程 `ROS_car_V1` 同样用 `MinGW Makefiles`。**代价**：牺牲 Ninja 的并行效率；**收益**：构建可复现、不挂死。若日后 PATH 精简或换 CMake 版本使 Ninja 可用，可改回并在本记录更新。
8. **`.ioc` 的 `TargetToolchain` 定为 `CMake`**（原 `MDK-ARM V5.32`）。依据不是猜测：本机 3 个 CubeMX 6.18 真实产物的 `.ioc` 字面值均为 `TargetToolchain=CMake`，且同步 `CompilerLinker=GCC`、`PreviousToolchain` 置空。理由：让 CubeMX 6.12+ 打开时认作原生 CMake 工程，再生成仍产出 CMake 而非 MDK。
9. **链接脚本按 CubeMX 6.18 权威脚本重写**，不手写精简版。理由：手写版缺 `.tdata/.tbss` TLS 段（一旦引入 TLS 变量即静默丢数据）、`_sccmram` 系列符号（`__RAM_FUNC` 依赖 `.RamFunc` 段）、`/DISCARD/` 规则（防止 libc/libm/libgcc 被误链入）。重写后实测段布局与符号齐全。
10. **启动文件 `.fpu` 从 `softvfp` 改为 `fpv4-sp-d16`**。这与 ST 官方模板相反（TinyRTOS 参照工程仍是 `softvfp`），但编译标志是 `-mfloat-abi=hard -mfpu=fpv4-sp-d16`，汇编级 FPU 声明必须与之一致，否则 `.fpu` 只影响汇编器对浮点指令的合法性检查，两者矛盾时行为依赖实现。属**刻意偏离官方模板**，理由记录在此。
11. **RTOS 可靠性加固放在 `USER CODE` 段内**：`freertos_objects_validate()`（25 个句柄判空）、`vApplicationStackOverflowHook`、`vApplicationMallocFailedHook`，以及 `FreeRTOSConfig.h` 的 `configCHECK_FOR_STACK_OVERFLOW 2` / `configUSE_MALLOC_FAILED_HOOK 1`。理由：FreeRTOS 堆 20 KiB 已用约 79%，堆不足时 `osXxxNew` 静默返 NULL，随后 `osXxxAcquire(NULL)` 踩空指针 HardFault，故障点远离根因。放 `USER CODE` 内保证 CubeMX 再生成不丢。
12. **`QMI8658.c` 的 Mahony 滤波"无跨调用状态"缺陷不在本轮修**。该函数的四元数与积分项均为每次调用重置的局部变量，严格实现需提升为静态/全局。**不修的理由**：修它会改变姿态数值输出，必须真机标定才能确认是否正确；框架迁移轮次擅改算法会让"框架可用"与"算法变更"两个变量混在一起，出问题无法归因。已在代码注释与审计 §8（遗留风险第 4 条）显式标注，留给后续业务任务。
13. **删除参考目录 `_reference_v12`（原为"不删除"，2026-12-05 按用户指示变更）**：用户要求删除并据其结论执行。**删除前做的验证**：逐文件比对参考工程 2214 个源文件（排除 MDK-ARM、Backup、构建产物），结果 **2185 个逐字节相同**、**23 个存在差异且全部为本轮有意修改**（文件均变大，因新增中文注释与缺陷修复：`FreeRTOSConfig.h` 7603→9221、`freertos.c` 18796→24285、`main.c` 10847→13168、`pid.c` 923→1892、`QMI8658.c` 13861→16671 等）、**6 个仅存在于参考**（`armclang.bat`、`clean_keil.bat`、`Doxyfile`、`hiwonder_logo_160_80.jpg`、`ros_robot_controller_m4.jflash`、`定时器框图.png`），经全仓代码扫描确认**零引用**，均为 Keil 脚本/文档/图片等非源码辅助文件。删除后从零重建 `EXIT=0`，尺寸与删除前逐字节一致（Release FLASH 61432 B / RAM 98416 B）。**风险已确认**：该目录**从未纳入版本库**（`git ls-files` 计数 0），删除后**不可通过 git 恢复**；若日后需要回溯原始参考实现，只能从 ST/上游重新获取。**副作用**：`mcu/App/Hiwonder/System/gampad_handle.c:16` 的注释仍指向该路径（说明死代码可从何处取回），该指引现已失效，但注释记录了 `A_T_C()` 的原始语义与 `ATC_THRESHOLD 60` 的用途，仍有参考价值。
14. **删除 `docs/workflow/tools/fix-mojibake.ps1`**：该脚本用于批量"修复"所谓乱码，实为 PowerShell 控制台按 GBK 代码页渲染 UTF-8 的显示假象（字节级往返验证已证伪：`mcu/App/Hiwonder/Misc/sbus.h:4` 本就是合法 UTF-8）。保留它会误伤正常文件。教训已记入审计 §10（审计方法说明）。

### 补充决策（第二轮新增）

15. **功能开关必须"改一处即生效"，不许有隐藏的第二步**。起因是发现 `ENABLE_LVGL` 是 0 时一切正常，改成 1 却会因 `lv_port_disp.c` 未进编译清单而链接失败——缺陷被开关值掩盖。处理：把 `Third_Party/LVGL/porting/lv_port_disp.c` 显式登记进 `cmake/user/CMakeLists.txt`（`lv_port_fs.c`/`lv_port_indev.c` 整体被 `#if 0` 包住且 include 不存在的模板头，不登记），并把 `sbus_porting.c` 的回调声明/定义也包进 `#if ENABLE_SBUS`。**验证方式**：对 `ENABLE_LVGL`、`ENABLE_IMU`、`ENABLE_SBUS`、`ENABLE_BLUETOOTH`、`ENABLE_BLUETOOTH_BATTERY_REPORT`、`ENABLE_BATTERY_LOW_ALARM` 六个开关各取反一次重新构建，全部 `EXIT=0 / warnings=0`。理由：框架的价值在于"后续开发只改业务"，如果开关本身就埋着链接错误，第一个用它的人就会先撞墙。
16. **CCM 数据 RAM 时钟改为显式使能**。原工程完全依赖复位默认值（`RCC->AHB1ENR` bit20 复位为 1），但 `lwmem` 内存池首段硬编码在 `0x10000000`，LVGL 全部显示缓冲都从这里分配。一旦前级 bootloader 改过该位或有人调 `HAL_RCC_DeInit()`，访问 CCM 即 BusFault。在 `main.c` 的 `USER CODE BEGIN SysInit` 内加 `__HAL_RCC_CCMDATARAMEN_CLK_ENABLE();`，把隐式依赖变成显式契约。**验证**：反汇编 `main` 确认 `orr.w r2,r2,#0x100000` + `str r2,[r3,#0x30]` 真执行。
17. **构建证据只留可判读摘要，不提交完整 `.map`**。`.map` 单文件 4.6 MB，进仓库会让 clone 与 diff 变得不可用。`docs/workflow/audit/evidence/map-summary-Debug.txt` 只保留 Memory Configuration 段与 `.ccmram` 符号行，其余证据用 `size`/`nm`/`objdump -h` 的输出。理由：证据要能被复核，也要能被保存。
18. **为纯逻辑模块建立主机侧单元测试（`mcu/tests/host`），不引入第三方测试框架**。三条取舍：
    - **为什么做**：本轮 22 个缺陷里，`checksum_xor` 的长度下溢和 PID 微分项系数错位这两条是纯算法错误，编译器零告警、人工审阅读不出来、参考工程也一字不差地这么写——只做构建验证会把它原样交付，且上板后表现为"电机莫名反向冲一下"，排查成本极高。测试一跑就暴露（`expected -100 ± 0.001, got 200`）。
    - **为什么不加 gtest/Unity**：为一个 3 文件、16 用例的测试引入外部依赖，会给"框架能否干净构建"这件事新增一个变量；自建 `CHECK`/`CHECK_EQ_INT`/`CHECK_NEAR` 三个宏约 40 行就够。测试工程独立用主机 gcc + `MinGW Makefiles`，不进固件构建图（不污染 `cmake/stm32cubemx` 与 `cmake/user`）。
    - **为什么不复制被测逻辑**：`CMakeLists.txt` 直接引用 `App/Hiwonder/Misc/{sbus.c,pid.c,checksum.c}`，测的就是要烧进板子的那份代码。复制一份"测试专用实现"会造出"两边各自演进、对得上但都错"的盲区。
    - **判据必须与被测实现走不同路径**：SBUS 用独立的正向位流打包器造帧，CRC8 用独立逐位实现作对照——绝不用查表法验证查表法本身（第一版就是这么写的，属自我印证，查表整体写错也照样通过，已重写）。

