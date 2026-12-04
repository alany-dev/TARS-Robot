#
# 业务层（user-owned，手工维护）
#
# 与 cmake/stm32cubemx/CMakeLists.txt 的分工：
#   * stm32cubemx：CubeMX 生成、可被覆盖的内容（外设初始化、HAL、FreeRTOS 内核、USB 库）
#   * user       ：第三方库 + App/Hiwonder 业务代码 + USB_HOST 应用层，不会被 CubeMX 覆盖
#
# 因此新增业务功能时只改本文件（或在本目录下新增子目录），不要动生成层。
#

# ---------------------------------------------------------------------------
# 第三方库
# ---------------------------------------------------------------------------

# LVGL 7.11：整目录编译。LVGL 的模块裁剪由 lv_conf.h 的 LV_USE_* 控制，
# 未启用的模块即使被编译也只会留下空翻译单元，代价可忽略，胜在不会漏文件。
file(GLOB_RECURSE LVGL_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/Third_Party/LVGL/src/*.c
)

# LVGL 显示移植层。单独列出而不是并入上面的 glob，原因：
#   1) porting 目录不在 src/ 下，glob 覆盖不到；
#   2) 该目录里的 lv_port_fs.c 与 lv_port_indev.c 整体被 `#if 0` 包住，且
#      include 了并不存在的 "lv_port_fs_template.h" / "lv_port_indev_template.h"，
#      一旦被编译必然报错——它们是 LVGL 官方的"按需启用模板"。
#   3) lv_port_disp.c 是全工程唯一提供 lv_port_disp_init() 的翻译单元，而
#      App/Hiwonder/System/gui_handle.c 的 gui_task_entry() 直接调用它。
#      当前 System/global_conf.h 里 ENABLE_LVGL == 0，gui_task_entry 被
#      `#if ENABLE_LVGL` 排除，所以缺了它也能链接成功——缺陷被开关掩盖。
#      把 ENABLE_LVGL 改成 1 却不同时补上这一行，就会报
#      `undefined reference to lv_port_disp_init`。故此处显式登记，
#      让"打开 LVGL 开关"只改一个宏即可，不再有隐藏的第二步。
set(LVGL_PORTING_SOURCES
  ${CMAKE_SOURCE_DIR}/Third_Party/LVGL/porting/lv_port_disp.c
)
list(APPEND LVGL_SOURCES ${LVGL_PORTING_SOURCES})

set(FUSION_SOURCES
  ${CMAKE_SOURCE_DIR}/Third_Party/Fusion/Fusion/FusionAhrs.c
  ${CMAKE_SOURCE_DIR}/Third_Party/Fusion/Fusion/FusionCompass.c
  ${CMAKE_SOURCE_DIR}/Third_Party/Fusion/Fusion/FusionOffset.c
)

# 只需 lwmem（堆）与 lwrb（环形缓冲）；lwshell/lwpkt 当前业务未引用，不编入。
set(LW_SOURCES
  ${CMAKE_SOURCE_DIR}/Third_Party/Lw/lwmem.c
  ${CMAKE_SOURCE_DIR}/Third_Party/Lw/lwmem_sys_cmsis_os.c
  ${CMAKE_SOURCE_DIR}/Third_Party/Lw/lwrb.c
)

set(RTT_SOURCES
  ${CMAKE_SOURCE_DIR}/Third_Party/RTT/SEGGER_RTT.c
  ${CMAKE_SOURCE_DIR}/Third_Party/RTT/SEGGER_RTT_printf.c
)

# U8g2 最小闭包：仅 SSD1306 128x32 硬件 I2C 单色屏所需。
# 完整库中 mui/u8log/stdio/capture/128x64 等驱动本工程未使用，编入只会浪费 Flash。
set(U8G2_SOURCES
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_setup.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_d_setup.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_d_memory.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_buffer.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_box.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_circle.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_cleardisplay.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_font.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_fonts.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_hvline.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_intersection.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_line.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_ll_hvline.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8g2_polygon.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_setup.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_display.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_byte.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_cad.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_gpio.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_d_ssd1306_128x32.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_fonts.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_string.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_u8toa.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_u16toa.c
)

# ---------------------------------------------------------------------------
# 业务代码
# ---------------------------------------------------------------------------

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/*.c
)

# Misc/syscall.c 是 ArmCC/Armclang 专用（__use_no_semihosting + stdout_putchar），
# 在 GCC 下必须排除；GCC 的 printf 重定向由 Misc/io_retarget.c 提供。
list(REMOVE_ITEM APP_SOURCES ${CMAKE_SOURCE_DIR}/App/Hiwonder/Misc/syscall.c)

set(USB_HOST_SOURCES
  ${CMAKE_SOURCE_DIR}/USB_HOST/App/usb_host.c
  ${CMAKE_SOURCE_DIR}/USB_HOST/Target/usbh_conf.c
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
  ${LVGL_SOURCES}
  ${FUSION_SOURCES}
  ${LW_SOURCES}
  ${RTT_SOURCES}
  ${U8G2_SOURCES}
  ${APP_SOURCES}
  ${USB_HOST_SOURCES}
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
  # include_shim 必须在 Third_Party 之前：为 `#include "lvgl/lvgl.h"` 提供
  # 大小写无关的入口（仓库目录名是 LVGL，Linux 上大小写敏感会直接找不到）。
  ${CMAKE_SOURCE_DIR}/cmake/include_shim
  ${CMAKE_SOURCE_DIR}/Third_Party
  ${CMAKE_SOURCE_DIR}/Third_Party/LVGL
  # LVGL 7 的内部头文件以 "lv_misc/xxx.h"、"lv_font/lv_font.h" 这种相对 src 的
  # 形式互相引用（例如 LVGL_UI/guider_fonts/guider_fonts.h 里直接 include
  # "lv_font/lv_font.h"），因此 src 目录本身也必须在搜索路径中。
  ${CMAKE_SOURCE_DIR}/Third_Party/LVGL/src
  ${CMAKE_SOURCE_DIR}/Third_Party/LVGL/porting
  ${CMAKE_SOURCE_DIR}/Third_Party/Fusion/Fusion
  ${CMAKE_SOURCE_DIR}/Third_Party/Lw
  ${CMAKE_SOURCE_DIR}/Third_Party/RTT
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Chassis
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/LVGL_UI
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/LVGL_UI/guider_customer_fonts
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/LVGL_UI/guider_fonts
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/LVGL_UI/images
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Misc
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Peripherals
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Portings
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/System
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/USB_HOST
  ${CMAKE_SOURCE_DIR}/USB_HOST/App
  ${CMAKE_SOURCE_DIR}/USB_HOST/Target
)
