/**
 * @file    io_retarget.c
 * @brief   newlib 标准 I/O 重定向（GCC 工具链专用实现）。
 *
 * 背景：
 *   CubeMX 生成的 `Core/Src/syscalls.c` 里，`_write()` / `_read()` 会调用
 *   `__io_putchar()` / `__io_getchar()`，但这两个函数只以 __attribute__((weak))
 *   声明，没有任何强定义。链接器不会报错，运行时 `printf()` 会跳到空实现，
 *   表现为"串口一条日志都打不出来"——这是最难排查的一类静默故障。
 *
 * 本文件提供强定义，把 stdout/stderr 接到调试串口 USART1（DBG_TX=PA9 /
 * DBG_RX=PA10，115200 8N1），使 LOG_xxx / printf 真正可见。
 *
 * 与参考工程的区别：
 *   参考工程的 `App/Hiwonder/Misc/syscall.c` 是 ArmCC/Armclang 专用实现
 *   （`__use_no_semihosting` + `stdout_putchar`），GCC 下无法编译也不会被调用。
 *   该文件在 CMake 中已排除，GCC 侧统一由本文件承担重定向职责。
 *
 * 注意：
 *   1. `HAL_UART_Transmit()` 是阻塞调用，只适合调试输出；不要在中断上下文里
 *      用它打日志（会长时间占用中断），也不要放进高频控制环。
 *   2. 上电早期（HAL_Init 之前）调用 printf 时 huart1 尚未初始化，输出会被丢弃，
 *      这属于预期行为，不影响功能。
 */

#include "main.h"
#include "usart.h"

#include <stdint.h>

/**
 * @brief  单字符输出钩子，由 newlib 的 _write() 调用。
 * @param  ch 待输出字符
 * @retval 原样返回 ch（POSIX _write 语义要求返回写入长度，此处按字符计）
 */
int __io_putchar(int ch)
{
    uint8_t byte = (uint8_t)ch;

    /* 使用调试串口 USART1；超时给足（量程约 115200 波特下 1 字节 ≈ 87us），
       避免偶发阻塞导致日志丢失。 */
    HAL_UART_Transmit(&huart1, &byte, 1U, 0xFFFFU);

    return ch;
}

/**
 * @brief  单字符输入钩子，由 newlib 的 _read() 调用。
 * @retval 读到的字符；无数据时返回 0。
 *
 * 当前固件没有交互式输入需求（协议走独立串口 + DMA），这里保持非阻塞语义，
 * 未收到字符时返回 0，防止 `scanf`/`getchar` 卡死调用线程。
 */
int __io_getchar(void)
{
    uint8_t byte = 0U;

    if (HAL_UART_Receive(&huart1, &byte, 1U, 0U) == HAL_OK) {
        return (int)byte;
    }

    return 0;
}
