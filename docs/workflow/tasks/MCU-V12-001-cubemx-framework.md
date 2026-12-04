# 任务：迁移 v1.2 板卡 CubeMX 生产级 MCU 框架

## 调度安排
- **速记（一行）**：`S0→S6 | 审计:源码级+清单+构建短测 | 验证:CubeMX 可重生成契约+交叉编译/配置检查+真机待硬件 | 时间盒:本轮持续至框架闭环 | 重排:验收变/工具链缺失/同点两次失败`
- 入口段：S0
- 覆盖段：S0→S6；目标是完成可继续开发的最小生产闭环，硬件真机需要用户后续提供板卡/下载环境时再执行。
- 审计深度 / 验证范围：先整体结构与 .ioc 契约，再模块接口与源文件清单，最后构建脚本/编译器/注释/边界；执行 CMake 配置、可用工具链构建或明确记录环境限制，并做 CubeMX 生成兼容性检查。
- 时间盒与节奏：分阶段小步落盘；每次复制/生成后立即检查清单，长构建后台执行；超过工具链能力的验证登记为阻塞，不用静默假设通过。
- 并行 / 组队：Lead 统一写入 `mcu/` 与工作流记录；当前无可用子 agent 路由，采用单人串行以避免共享文件覆盖。
- 记录位置：本任务书、`docs/workflow/board.md`、`docs/workflow/decisions.md`、`docs/workflow/audit/mcu-v12-framework.md`、`docs/workflow/review/2026-12-04.md`。
- 重新调度条件：发现芯片/引脚/外设事实与参考不一致、CubeMX 生成器覆盖用户文件、构建工具链不可用、同一问题连续两次修复失败、用户变更目标。
- 父任务 / 来源：—（用户直接需求）

## 目的
将 `mcu/_reference_v12/` 的 v1.2 板卡系统基础和业务支撑代码迁移到干净的 `mcu/` 目标工程，保留 STM32CubeMX `.ioc` 作为硬件事实源，使用 STM32CubeMX 标准 CMake 生成方式，清理 Keil 构建垃圾和备份文件，给后续业务开发提供稳定入口。

## 验收标准（可测）
- [ ] `mcu/` 根目录是独立、干净的 CubeMX 工程，包含 `.ioc`、`Core`、`Drivers`、必要 `Middlewares`、业务代码目录和标准 CMake 构建入口。
- [ ] `.ioc` 目标仍为 `STM32F407VETx`，CubeMX 可识别的外设、时钟、FreeRTOS、USB Host 配置保留；目标工具链调整为标准 CMake 所需的 GCC 工具链，同时不破坏 CubeMX 可重新生成。
- [ ] 生成代码和业务代码分层；业务代码不依赖 Keil 工程文件、`.o/.d/.axf/.map`、`.bak` 或用户机器绝对路径。
- [ ] 核心入口、任务、外设适配和错误处理代码补充关键中文注释，初始化顺序、RTOS 启动和失败路径清晰。
- [ ] CMake 配置能在存在 `arm-none-eabi-gcc` 时完成配置/构建；当前环境缺工具时要给出可复现的配置检查证据和阻塞记录。
- [ ] 完成源码级结构审计、构建配置审计、引用/路径审计，并记录证据与遗留风险。

## 非目标
- 本轮不改变 v1.2 板卡的引脚、电气连接、协议和业务行为；发现明显安全/稳定性问题时只做必要防御性修复并登记。
- 本轮不把 LVGL、CMSIS-DSP 全部测试套件、所有未使用 HAL 驱动或 Keil IDE 配置迁移到目标工程；仅保留实际业务依赖。
- 本轮不声称完成真机下载、USB 手柄、显示、IMU 和电机的硬件验收，除非环境中存在可用 v1.2 板卡和调试器。

## 约束与假设
- 参考事实：`mcu/_reference_v12/RosRobotControllerM4-armclang/RosRobotControllerM4.ioc` 记录 `STM32F407VET6`、HSE 16 MHz、168 MHz、FreeRTOS CMSIS-RTOS v2、USB Host HID 和多外设。
- CubeMX 生成文件必须保留 `USER CODE` 区域；业务代码放在 `App`/业务目录，避免直接改生成文件中的自动区域。
- 目标目录在本仓库工作区内；复制采用白名单，禁止复制参考工程构建产物与备份。
- 目标 CMake 采用 ARM GCC + CMake 的 CubeMX 标准结构；没有工具链时必须区分“脚本正确”与“实际构建未执行”。

## 方案要点
- 总体方案：以 `.ioc` 为硬件源，先复制 CubeMX 生成所需 `Core`/`Drivers`/FreeRTOS/USB Host 运行时和实际业务依赖，再补标准 `CMakeLists.txt`、工具链文件、链接脚本和构建说明；保留参考工程为只读基线。
- **结构设计（L1/L2）**：`Core` 只承载 CubeMX 生成代码；`App` 承载 Hiwonder 业务模块；`Middlewares` 承载 FreeRTOS/USB Host；`Drivers` 承载 CMSIS/HAL；根 CMake 只聚合依赖，禁止二套工程定义分散。
- 模块与接口：硬件初始化由 `Core/Src` 提供；业务通过头文件调用 HAL/CMSIS-RTOS；`.ioc` 和 `CMakeLists.txt` 的源文件清单保持一致，新增业务模块必须同时更新 CMake。
- **扩展与维护成本**：CubeMX 重新生成只覆盖 `Core` 自动区域；业务代码不放在生成目录的自动区域，后续新增模块主要修改 `App` 和根 CMake，硬件修改回到 `.ioc`。
- 实现步骤：1) 建立任务板和决策记录；2) 白名单复制参考运行时和业务源；3) 规范目标目录名与路径；4) 写 CMake/链接脚本/工具链/README；5) 运行路径/引用/配置审计；6) 构建和复盘。

## 影响面与风险
- 触及文件/模块（= 写范围）：`mcu/**`（目标工程，排除 `_reference_v12`）、`docs/workflow/board.md`、`docs/workflow/decisions.md`、`docs/workflow/audit/mcu-v12-framework.md`、`docs/workflow/review/2026-12-04.md`。
- 风险与缓解：参考代码有旧版 FreeRTOS/CubeMX 生成差异 → 以 `.ioc` 和实际引用审计；业务存在非 UTF-8 文件 → 复制原字节并只对新/可读核心文件加中文注释；编译器缺失 → 先做 CMake 静态配置检查并记录阻塞；CubeMX 重新生成覆盖风险 → 业务代码隔离到 `App`。

## 验证方式
- 审计要点：芯片/时钟/引脚/外设一致性、源文件闭包、重复符号、绝对路径、Keil 产物残留、FreeRTOS 中断优先级、链接内存布局。
- 短测/回归用例：脚本检查目标文件白名单、`.ioc` 关键项、CMake 源文件存在性、业务 include 路径和构建产物忽略规则。
- **CI/CD 门禁**：优先 `cmake -S mcu -B mcu/build -DCMAKE_TOOLCHAIN_FILE=mcu/cmake/arm-none-eabi-gcc.cmake` 与 `cmake --build mcu/build --parallel`；工具缺失时执行 `cmake -P mcu/cmake/validate.cmake` 或等价静态检查。
- 真机路径：待具备 v1.2 板卡和调试器后，用同一构建号验证上电、RTOS 启动、串口、IMU、编码器、电机、显示、USB Host 和故障处理。

## 回退方案
- 参考工程保留不动；目标工程变更均在 Git 工作区，可按文件级 diff 回退。若 CMake 迁移失败，保留 `.ioc`、Core/业务白名单和审计记录，修复 CMake 不回退硬件事实。
