# 纯逻辑模块主机侧单元测试
#
# 用途：在 PC 上编译并运行固件中的纯逻辑源码（不依赖 HAL / RTOS / 寄存器），
#       用可执行断言替代"看代码觉得对"。
#
# 用法（Windows，示例路径按本机实际安装调整）：
#   cmake -S mcu/tests/host -B mcu/tests/host/build -G "MinGW Makefiles"
#   cmake --build mcu/tests/host/build
#   ./mcu/tests/host/build/test_pure_logic
#
# 注意：这里直接用系统默认的宿主编译器（gcc/clang/msvc 均可），
#       不带 ARM 的 -mcpu/-mfpu 等参数——测试跑在 PC 上，不是交叉编译。

cmake_minimum_required(VERSION 3.22)

project(mcu_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# 固件源码根目录：从本文件所在目录向上两级（mcu/tests/host -> mcu）
get_filename_component(MCU_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# 只收纳不依赖硬件的模块。新增纯逻辑模块时在这里登记，
# 并在 test_pure_logic.c 里补对应用例。
set(HOST_TEST_SOURCES
    ${MCU_ROOT}/App/Hiwonder/Misc/sbus.c
    ${MCU_ROOT}/App/Hiwonder/Misc/pid.c
    ${MCU_ROOT}/App/Hiwonder/Misc/checksum.c
)

add_executable(test_pure_logic
    test_pure_logic.c
    ${HOST_TEST_SOURCES}
)

target_include_directories(test_pure_logic PRIVATE
    ${MCU_ROOT}/App/Hiwonder/Misc
)

# 打开足够严格的告警：这些源码在目标端是 -Wall -Wextra 编译的，
# 主机侧不应比目标侧更宽松，否则测试通过但目标端有告警就没有意义。
if(MSVC)
    target_compile_options(test_pure_logic PRIVATE /W4)
else()
    target_compile_options(test_pure_logic PRIVATE
        -Wall -Wextra -Wno-unused-parameter -Wshadow -Wconversion
    )
endif()

# 测试用到了 math.h 的 fabs
if(NOT MSVC)
    target_link_libraries(test_pure_logic PRIVATE m)
endif()

enable_testing()
add_test(NAME pure_logic COMMAND test_pure_logic)
