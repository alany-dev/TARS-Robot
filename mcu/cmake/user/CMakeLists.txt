#
# 业务层（user-owned，手工维护）
#
# 与 cmake/stm32cubemx/CMakeLists.txt 的分工：
#   * stm32cubemx：CubeMX 生成、可被覆盖的内容（外设初始化、HAL、FreeRTOS 内核）
#   * user       ：第三方库 + App/Hiwonder 业务代码，不会被 CubeMX 覆盖
#
# 因此新增业务功能时只改本文件（或在本目录下新增子目录），不要动生成层。
#

# ---------------------------------------------------------------------------
# 第三方库
# ---------------------------------------------------------------------------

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

# U8g2 最小闭包：仅 SSD1306 128x64 四线 SPI 单色屏所需。
# 完整库中 mui/u8log/stdio/capture/其它型号驱动本工程未使用，编入只会浪费编译时间。
# 链接已开 -Wl,--gc-sections（见 cmake/gcc-arm-none-eabi.cmake），未被引用的函数/字体会被丢弃。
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
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_8x8.c
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2/u8x8_d_ssd1306_128x64_noname.c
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

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
  ${FUSION_SOURCES}
  ${LW_SOURCES}
  ${RTT_SOURCES}
  ${U8G2_SOURCES}
  ${APP_SOURCES}
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
  ${CMAKE_SOURCE_DIR}/Third_Party
  ${CMAKE_SOURCE_DIR}/Third_Party/Fusion/Fusion
  ${CMAKE_SOURCE_DIR}/Third_Party/Lw
  ${CMAKE_SOURCE_DIR}/Third_Party/RTT
  ${CMAKE_SOURCE_DIR}/Third_Party/U8g2
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Chassis
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Misc
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Peripherals
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/Portings
  ${CMAKE_SOURCE_DIR}/App/Hiwonder/System
)
