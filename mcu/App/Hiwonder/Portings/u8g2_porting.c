#include "u8g2_porting.h"
#include "main.h"
#include "spi.h"
#include "cmsis_os2.h"
#include "lwmem_porting.h"

/* 全局变量：u8g2 对象由 CCM 内存分配，初始化前为 NULL */
u8g2_t *u8g2;

/**
 * @brief SSD1306 四线 SPI 字节回调
 * @details SSD1306 的四线 SPI 用 DC 引脚区分数据/命令，CS 在整帧（START_TRANSFER ~ END_TRANSFER）期间保持低电平
 * @param u8x8 屏幕实例对象
 * @param msg 操作类型
 * @param arg_int 操作参数
 * @param arg_ptr 操作参数指针
 */
static uint8_t u8x8_byte_spi(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
    switch (msg) {
        case U8X8_MSG_BYTE_INIT: {
            /* SPI2 与 GPIO 已由 CubeMX 在 MX_SPI2_Init / MX_GPIO_Init 里完成初始化，
               这里只把空闲状态摆成全亮（DC 低 = 命令）并拉高 CS。 */
            HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
            break;
        }
        case U8X8_MSG_BYTE_SET_DC: {
            HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin,
                              arg_int ? GPIO_PIN_SET : GPIO_PIN_RESET);
            break;
        }
        case U8X8_MSG_BYTE_START_TRANSFER: {
            HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
            break;
        }
        case U8X8_MSG_BYTE_SEND: {
            if (HAL_SPI_Transmit(&hspi2, (uint8_t *)arg_ptr, arg_int, 0xFFFF) != HAL_OK) {
                return 0;
            }
            break;
        }
        case U8X8_MSG_BYTE_END_TRANSFER: {
            HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
            break;
        }
        default:
            return 0;
    }
    return 1;
}

/**
* @brief 为 u8g2 库提供的延时与 GPIO 操作接口
* @param u8x8 屏幕对象实例指针
* @param msg 要进行的操作
* @param arg_int 操作参数
* @param arg_ptr 操作参数指针
*/
static uint8_t u8x8_gpio_and_delay(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
    switch (msg) {
        case U8X8_MSG_DELAY_100NANO: // delay arg_int * 100 nano seconds
            __NOP();
            break;
        case U8X8_MSG_DELAY_10MICRO: {
            /* 只有软件 SPI / I2C 会走这里，本工程走硬件 SPI 不会进入。
               但一旦有人改用软件 SPI，osDelay(10) 会把单字节传输变成百微秒级，整屏刷新直接卡死，
               因此按注释的真实含义（arg_int * 10us）做忙等延时。 */
            uint32_t us = (uint32_t)arg_int * 10U;
            uint32_t cycles = (SystemCoreClock / 1000000U) * us / 4U;
            while (cycles--) {
                __NOP();
            }
            break;
        }
        case U8X8_MSG_DELAY_MILLI: // delay arg_int * 1 milli second
            osDelay((uint32_t)arg_int);
            break;
        case U8X8_MSG_DELAY_I2C: // arg_int is the I2C speed in 100KHz, e.g. 4 = 400 KHz
            __NOP();
            __NOP();
            __NOP();
            __NOP();
            __NOP();
            break;                    // arg_int=1: delay by 5us, arg_int = 4: delay by 1.25us
        case U8X8_MSG_GPIO_I2C_CLOCK: // arg_int=0: Output low at I2C clock pin
            break;                    // arg_int=1: Input dir with pullup high for I2C clock pin
        case U8X8_MSG_GPIO_I2C_DATA:  // arg_int=0: Output low at I2C data pin
            break;                    // arg_int=1: Input dir with pullup high for I2C data pin
        case U8X8_MSG_GPIO_MENU_SELECT:
            u8x8_SetGPIOResult(u8x8, /* get menu select pin state */ 0);
            break;
        case U8X8_MSG_GPIO_MENU_NEXT:
            u8x8_SetGPIOResult(u8x8, /* get menu next pin state */ 0);
            break;
        case U8X8_MSG_GPIO_MENU_PREV:
            u8x8_SetGPIOResult(u8x8, /* get menu prev pin state */ 0);
            break;
        case U8X8_MSG_GPIO_MENU_HOME:
            u8x8_SetGPIOResult(u8x8, /* get menu home pin state */ 0);
            break;
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            break;
        case U8X8_MSG_GPIO_RESET: {
            HAL_GPIO_WritePin(LCD_RES_GPIO_Port, LCD_RES_Pin,
                              arg_int ? GPIO_PIN_SET : GPIO_PIN_RESET);
            break;
        }
        case U8X8_MSG_GPIO_DC: {
            HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin,
                              arg_int ? GPIO_PIN_SET : GPIO_PIN_RESET);
            break;
        }
        case U8X8_MSG_GPIO_CS: {
            HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin,
                              arg_int ? GPIO_PIN_SET : GPIO_PIN_RESET);
            break;
        }
        case U8X8_MSG_DELAY_NANO:
            break;
        default:
            u8x8_SetGPIOResult(u8x8, 1); // default return value
            break;
    }
    return 1;
}


/**
  * @brief u8g2 初始化
  * @details 完成 u8g2 对象初始化，注册四线 SPI 驱动接口，并刷一帧
  * @retval None.
*/
void u8g2_init(void)
{
    u8g2 = LWMEM_CCM_MALLOC(sizeof(u8g2_t));
    if (u8g2 == NULL) {
        return;
    }

    /* 屏幕为 SSD1306 128x64 四线 SPI 单色屏。
       setup 自带整屏缓冲区（u8g2_m_16_8_f 提供 1024 字节 = 128*64/8），无需分页。 */
    u8g2_Setup_ssd1306_128x64_noname_f(u8g2, U8G2_R0,
                                       u8x8_byte_spi, u8x8_gpio_and_delay);
    u8g2_InitDisplay(u8g2);
    u8g2_SetPowerSave(u8g2, 0);
    u8g2_ClearBuffer(u8g2);

    /* 上电自检：画一个边框，肉眼确认四线 SPI 链路已通 */
    u8g2_DrawFrame(u8g2, 0, 0, 128, 64);
    u8g2_SendBuffer(u8g2);
}
