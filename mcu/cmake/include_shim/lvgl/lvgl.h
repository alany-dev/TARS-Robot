/**
 * @file lvgl.h
 * @brief 大小写兼容转发入口（只做转发，不含任何实现）。
 *
 * 背景：仓库中 LVGL 目录名是 `Third_Party/LVGL`（大写），而 GUI Guider 生成的
 * 业务源码使用 `#include "lvgl/lvgl.h"`（全小写）。Windows 文件系统大小写不敏感，
 * 能直接命中；Linux/macOS 大小写敏感，会编译失败。本转发头让两种写法都能解析，
 * 从而不必修改生成的业务源码。
 *
 * 路径用「相对本文件所在目录」的形式 `../../../Third_Party/LVGL/lvgl.h`：
 *   本文件在 `mcu/cmake/include_shim/lvgl/`，向上三级即 `mcu/`，因此无论
 *   编译器按「相对包含文件目录」解析，还是回退到按 `-I mcu/cmake/include_shim`
 *   解析，两条路径都指向同一个真实文件 `mcu/Third_Party/LVGL/lvgl.h`，
 *   结果与文件系统大小写策略无关。
 *
 * 为什么不能写 `#include <LVGL/lvgl.h>` 或用引号的等价形式：
 *   在大小写不敏感的文件系统上，`LVGL/lvgl.h` 会**匹配到本文件自身**
 *   （include_shim/lvgl/lvgl.h），被 include guard 拦下后真正的 LVGL 头
 *   再也不会被包含；表现为 `LVGL_VERSION_MAJOR` 等宏全部未定义，
 *   `#if LVGL_VERSION_MAJOR == 7` 之类分支静默走错，极难排查。
 */
#ifndef LVGL_CASE_SHIM_H
#define LVGL_CASE_SHIM_H

#include "../../../Third_Party/LVGL/lvgl.h"

/* 自检：确保转发确实拿到了真实 LVGL 头，而不是被同名文件/空文件顶替。
   若 LVGL 版本宏缺失，这里会在编译期直接报错，而不是让下游分支静默走错。 */
#ifndef LVGL_VERSION_MAJOR
#error "lvgl case shim: failed to include the real Third_Party/LVGL/lvgl.h"
#endif

#endif /* LVGL_CASE_SHIM_H */
