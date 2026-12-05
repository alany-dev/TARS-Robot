/**
 * @file calib.h
 * @brief 舵机 / 电机上板标定接口（仅标定固件阶段启用，见 global_conf.h 的 ENABLE_CALIB）
 */
#ifndef __CALIB_H
#define __CALIB_H

#include <stdint.h>

/**
 * @brief 电机闭环控制旁路标志
 *
 * 置 1 时，TIM7 的 10ms 控制环只更新编码器测速、跳过 encoder_motor_control()，
 * 标定代码因此可以直接给电机写 PWM 而不被闭环输出覆盖；
 * 置 0 时行为与正式固件完全一致。
 *
 * 该标志无条件定义（不受 ENABLE_CALIB 影响），因为生成层的中断服务程序总会引用它。
 */
extern volatile uint8_t calib_motor_control_bypass;

/**
 * @brief 初始化标定界面：停机、接管两个板载按键、打印使用说明。
 */
void calib_init(void);

/**
 * @brief 标定交互主循环。
 * @attention 内部不返回；退出标定需要按板载复位键或关闭 ENABLE_CALIB 后重新烧录。
 */
void calib_task(void);

#endif /* __CALIB_H */
