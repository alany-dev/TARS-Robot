/**
 * @file pwm_servo.c
 * @author Lu Yongping (Lucas@hiwonder.com)
 * @brief PWM舵机驱动与硬件无关的代码
 * @version 0.1
 * @date 2023-05-07
 *
 * @copyright Copyright (c) 2023
 *
 */

#include "pwm_servo.h"
#include <string.h>

/* 舵机通用脉宽极限，任何一路都不可能超出这两个值 */
#define PWM_SERVO_ABS_MIN_DUTY     500
#define PWM_SERVO_ABS_MAX_DUTY     2500

void pwm_servo_duty_compare(PWMServoObjectTypeDef *self)   //脉宽变化比较及速度控制
{
    // 根据新设置的目标重新计算舵机控制参数
    if(self->duty_changed) {
        self->duty_changed = false;
        self->inc_times = self->duration / 20; // 计算需要递增的次数
        if(self->target_duty > self->current_duty) { /* 计算总的位置变换量 */
            self->duty_inc = (float)(-(self->target_duty - self->current_duty));
        } else {
            self->duty_inc = (float)(self->current_duty - self->target_duty);
        }
        self->duty_inc /= (float)self->inc_times; /* 计算每控制周期位置增量 */
        self->is_running = true;  // 舵机开始动作
    }
		
		// 需要控制舵机转动以到达新的位置
    if(self->is_running) {
        --self->inc_times;
        if(self->inc_times == 0) {
            self->current_duty = self->target_duty;   //最后一次递增就直接将设定值赋给当前值，保证最总位置正确
            self->is_running = false; //到达设定位置，舵机停止运动
        } else {
            self->current_duty = self->target_duty + (int)(self->duty_inc * self->inc_times);
        }
    }
    self->duty_raw = self->current_duty + self->offset; // 动作要加上舵机偏差

    /* 偏差叠加后仍要夹在本路量程内：offset 是补偿安装误差用的，
     * 不能让补偿把舵机顶出机械行程（SERVO4 前轮就是贴着极限标定的）。 */
    if(self->duty_raw > self->max_duty) {
        self->duty_raw = self->max_duty;
    } else if(self->duty_raw < self->min_duty) {
        self->duty_raw = self->min_duty;
    }
}

void pwm_servo_set_range(PWMServoObjectTypeDef *self, int min_duty, int max_duty)
{
    /* 先夹到舵机通用极限，再保证 min < max 且跨度足够，
     * 否则 pwm_servo_duty_compare 的增量计算会退化成 0 或反向。 */
    min_duty = min_duty < PWM_SERVO_ABS_MIN_DUTY ? PWM_SERVO_ABS_MIN_DUTY
             : (min_duty > PWM_SERVO_ABS_MAX_DUTY ? PWM_SERVO_ABS_MAX_DUTY : min_duty);
    max_duty = max_duty < PWM_SERVO_ABS_MIN_DUTY ? PWM_SERVO_ABS_MIN_DUTY
             : (max_duty > PWM_SERVO_ABS_MAX_DUTY ? PWM_SERVO_ABS_MAX_DUTY : max_duty);

    if(min_duty >= max_duty) {
        return; /* 非法区间，保留原量程，避免把舵机锁死在一个点上 */
    }

    self->min_duty = min_duty;
    self->max_duty = max_duty;

    /* 设置量程时顺手把当前值拉回合法区间，防止新量程比旧位置还窄时 duty_raw 越界一帧 */
    if(self->current_duty < min_duty) {
        self->current_duty = min_duty;
    } else if(self->current_duty > max_duty) {
        self->current_duty = max_duty;
    }
    self->target_duty = self->current_duty;
    self->duty_raw = self->current_duty;
    self->duty_changed = false;
    self->is_running = false;
}

void pwm_servo_set_position (PWMServoObjectTypeDef *self, uint32_t duty, uint32_t duration)
{
    duration = duration < 20 ? 20 : (duration > 30000 ? 30000 : duration); /* 限制最短/最长运动时间 */
    /* 按本路标定出的可用范围夹紧，而不是按舵机通用极限 500..2500 */
    duty = duty > (uint32_t)self->max_duty ? (uint32_t)self->max_duty
         : (duty < (uint32_t)self->min_duty ? (uint32_t)self->min_duty : duty);
    self->target_duty = duty;
    self->duration = duration;
    self->duty_changed = true; /* 标记目标位置发送变换, 让 pwm_servo_duty_compare 计算新的运动参数 */
}

void pwm_servo_set_offset(PWMServoObjectTypeDef *self, int offset)
{
    offset = offset < -100 ? -100 : (offset > 100 ? 100 : offset); /* 限制最小/最大偏差, 不同舵机极限会不同， 但是100是一个不错的选择*/
    self->offset = offset;
}

void pwm_servo_object_init(PWMServoObjectTypeDef *obj)
{
    memset(obj, 0, sizeof(PWMServoObjectTypeDef));
    obj->current_duty = 1500; /* 默认位置 */
    obj->duty_raw = 1500;     /* 默认实际脉宽 */
    obj->min_duty = PWM_SERVO_ABS_MIN_DUTY; /* 通用极限，移植层会用 pwm_servo_set_range 收窄 */
    obj->max_duty = PWM_SERVO_ABS_MAX_DUTY;
}
