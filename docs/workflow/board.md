# MCU v1.2 CubeMX 框架迁移任务板

| ID | 标题 | 安排（摘要） | 父任务/来源 | 写范围 | 依赖 | 主责 | 状态 | 断点 | 用时 | 证据 |
|---|---|---|---|---|---|---|---|---|---|---|
| MCU-V12-001 | 迁移 v1.2 CubeMX 生产级框架 | `S0→S6`｜审计:源码级+清单+构建短测｜验证:CubeMX 契约 + CMake 双配置构建 + 开关矩阵 + 主机侧单测 + 真机待硬件｜重排:工具链/硬件事实/两次失败 | — | `mcu/**`（排除 `_reference_v12`）+ workflow 记录 | v1.2 板卡与 ST-Link（真机段） | Lead | **构建级完成，真机待验证** | 见下方"交接断点" | 约 4 h 15 min（20:36 → 00:52） | `docs/workflow/audit/MCU-V12-001.md`、`docs/workflow/audit/evidence/`、`mcu/tests/host/` |

## 交接断点（下一轮从这里继续）

**已闭环**：
1. 白名单迁移完成，无 Keil 产物、无绝对路径。
2. 标准 CubeMX CMake 工程建成（根 + `cmake/{gcc-arm-none-eabi.cmake,stm32cubemx/,user/}` + `CMakePresets.json` + `STM32F407VETX_FLASH.ld`），结构对照本机 3 个 CubeMX 6.18 真实产物。
3. Debug / Release **双配置从零干净构建通过**（删 `build/` 重跑）：`EXIT=0`、`warnings=0`、`errors=0`。
4. **22 处真实缺陷已修**（严格别名 UB、未初始化、死代码、大小写、include 闭包、GBK 乱码、冗余时钟使能、LD 脚本、CCM 时钟、LVGL porting 漏编、SBUS 条件编译不对称、`checksum_xor` 长度下溢、PID 微分项系数错位），清单见审计 §4。
5. RTOS 可靠性加固：对象创建校验 + 栈溢出钩子 + malloc 失败钩子。
6. 运行期核查完成：向量表、堆预算 79%、22 个 IRQ 全覆盖、时钟树一致。
7. **功能开关矩阵双向验证**：`ENABLE_LVGL`、`ENABLE_IMU`、`ENABLE_SBUS`、`ENABLE_BLUETOOTH`、`ENABLE_BLUETOOTH_BATTERY_REPORT`、`ENABLE_BATTERY_LOW_ALARM` 逐个取反均 `EXIT=0 / warnings=0`，即"改开关不再有隐藏的第二步"。
8. **主机侧单元测试**（`mcu/tests/host`，`MinGW Makefiles` + 主机 gcc）：385 项断言全绿，直接编译固件真实 `sbus.c`/`pid.c`/`checksum.c`；CRC8 用独立逐位参考实现作外部判据而非自洽比对。
9. 交付文档：`mcu/README.md`、`docs/workflow/review/2026-12-05-mcu-v12-framework.md`。

**未闭环（下一轮第一件事）**：
- **真机验证**（A8）。需要 v1.2 板卡 + ST-Link。要实测的是静态分析替代不了的部分：LCD 点亮、编码器计数方向、IMU 姿态数值、SBUS 接收、USB 手柄枚举。
- 若真机实测发现问题，回到 S1（调查根因）而不是直接改数值。

**已知需在扩容前处理**：
- RAM 已用 75.09%（98416 B / 128 KiB），剩约 32 KiB。FreeRTOS 堆 20 KiB 已用约 79%。加业务前先重算，或把 `lwmem_ram`(38912 B) / 大缓冲挪进 CCMRAM（当前 0%）。
- 改 `configTOTAL_HEAP_SIZE` 必须同步改 `.ioc`，否则再生成会打回 20480。
- `ENABLE_LVGL` 改 1 后 FLASH 从 61432 B 涨到约 212 KB（text 211820 B），RAM 也会增长，上板前需重算余量。

## 进展快照

- 2026-12-04 20:53 | 确认芯片/时钟/RTOS/外设；发现参考工程含 557 个 Keil 构建产物；完成任务书 | 下一步：白名单复制 + CMake | 风险：部分源码非 UTF-8
- 2026-12-04 21:52 | 参考与目标依赖闭包清点完毕；找到 3 个 CubeMX 6.18 CMake 真实产物作权威参照 | 下一步：按原文重写生成层 | 风险：本机 CubeMX 6.8.1 无 CMake 模板
- 2026-12-04 22:30 | 定位 CMake 挂死根因（Ninja 探测器全盘 stat），改用 MinGW Makefiles 后 2.4 s 配置成功 | 下一步：真实编译链接 | 风险：需在 PATH 前置两处工具链目录
- 2026-12-04 23:20 | **Debug/Release 双配置零告警构建通过**；14 处缺陷修复；RTOS 三处加固；运行期核查完成；审计落盘 | 下一步：真机验证 | 风险：RAM 75% / RTOS 堆 79%
- 2026-12-05 00:17 | 补修 3 处缺陷（CCM 时钟未使能、LVGL porting 漏编导致 `ENABLE_LVGL=1` 必失败、SBUS 条件编译不对称）；从零干净构建双配置零告警；开关矩阵 6 个开关双向验证通过；交付 README + 复盘 | 下一步：真机验证 | 风险：开 LVGL 后 FLASH 增至约 212 KB
- 2026-12-05 00:52 | **新建主机侧单元测试 `mcu/tests/host`**（不加第三方框架、直接编译固件真实源码）；首跑 607/1 失败暴露 PID 微分项系数错位（#22），修复后全绿；顺手修 `checksum_xor` 长度下溢（#21）；CRC8 改用独立逐位参考实现作判据；双配置重建仍零告警 | 下一步：真机验证 | 风险：测试仅覆盖纯逻辑，硬件相关仍需上板
- 2026-12-05 01:31 | **删除参考目录 `_reference_v12` 并分段提交**：删除前逐文件比对 2214 个源文件（2185 逐字节相同、23 处为本轮有意修复、6 个缺失项均为非源码辅助文件且代码零引用），确认删除后从零重建 `EXIT=0` 且尺寸不变；按 6 段完成 git 提交（基础设施 → 构建体系 → 生成层 → 第三方 → 业务层 → 测试），工作区干净、0 个构建产物被跟踪 | 下一步：真机验证 | 风险：无（参考工程未纳入版本库，删除后不可 git 恢复，已在决策 13 更新）
