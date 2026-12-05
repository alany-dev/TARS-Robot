/**
 * @file calib.c
 * @author TARS-Robot
 * @brief 舵机 / 电机上板标定固件（仅 ENABLE_CALIB 时由 app_task_entry 调用）
 *
 * 设计要点
 *  1. 只用板载 KEY1 / KEY2 两个按键，不依赖上位机；实时数值显示在 SSD1306 上。
 *  2. 按键不走 button_porting 的通用状态机（那套是给上层协议上报用的），
 *     这里就地做消抖 + 短按 / 长按连发 / 双键同时长按 三档手势，
 *     所以 hold 阈值、连发周期、加速度都由本文件自己控制，行为可预期。
 *  3. 电机模式必须旁路 10ms 闭环：TIM7 中断里 encoder_motor_control() 每拍都会
 *     用 PID 输出覆盖 PWM，不旁路就没法手动给恒定占空比。旁路由
 *     calib_motor_control_bypass 控制，测速 encoder_update() 仍然照常运行。
 *  4. printf 走 USART1(115200) 的阻塞实现，只在按键动作后输出，频率很低，安全。
 *     注意：链接用的是 newlib-nano，默认不支持 %f / %lld，
 *     所以浮点一律换算成整数（rps 乘 1000）再打印。
 */

#include "cmsis_os2.h"
#include "global.h"
#include "u8g2_porting.h"
#include "calib.h"

#include <stdio.h>
#include <string.h>

/* -------------------------------------------------------------------------- */
/* 可调参数                                                                    */
/* -------------------------------------------------------------------------- */

#define CALIB_KEY_SCAN_MS        30u      /* 按键扫描周期 */
#define CALIB_KEY_HOLD_MS        700u     /* 超过此值算长按，开始连发 */
#define CALIB_KEY_REPEAT_MS      120u     /* 长按连发周期 */
#define CALIB_BOTH_HOLD_MS       900u     /* 双键同时按住多久触发"复位本路" */

#define CALIB_SERVO_COUNT        4u
#define CALIB_SERVO_PULSE_MIN    500
#define CALIB_SERVO_PULSE_MAX    2500
#define CALIB_SERVO_PULSE_INIT   1500
#define CALIB_SERVO_ACTION_MS    20u      /* 20ms => 立即到位，不做缓动 */
#define CALIB_SERVO_STEP_FINE    10
#define CALIB_SERVO_STEP_COARSE  50

#define CALIB_MOTOR_COUNT        4u
#define CALIB_MOTOR_PWM_LIMIT    1000
#define CALIB_MOTOR_STEP_FINE    100
#define CALIB_MOTOR_STEP_COARSE  200

#define CALIB_STEP_ACCEL_AFTER   5u       /* 连发多少次之后从细调切到粗调 */
#define CALIB_OLED_REFRESH_MS    150u

/* -------------------------------------------------------------------------- */
/* 全局标志（中断服务程序要引用，必须无条件定义）                                */
/* -------------------------------------------------------------------------- */

/** @copydoc calib_motor_control_bypass */
volatile uint8_t calib_motor_control_bypass = 0;

/* -------------------------------------------------------------------------- */
/* 内部状态                                                                    */
/* -------------------------------------------------------------------------- */

typedef enum {
    CALIB_MODE_NONE = 0,   /* 等待用户选择：KEY1=舵机, KEY2=电机 */
    CALIB_MODE_SERVO,
    CALIB_MODE_MOTOR,
} CalibModeEnum;

typedef struct {
    uint8_t  stable;       /* 消抖后的稳定电平，1 = 按下 */
    uint8_t  pressed;      /* 当前是否处于"按住已判定"状态 */
    uint32_t hold_ms;      /* 本次按住已持续时长 */
    uint32_t repeat_ms;    /* 距上一次连发触发的时长 */
    uint8_t  repeat_cnt;   /* 本次按住已连发次数（用于加速） */
} CalibKeyTypeDef;

static CalibModeEnum calib_mode = CALIB_MODE_NONE;
static uint8_t       calib_sel  = 0;                       /* 当前通道，0 基 */
static CalibKeyTypeDef calib_keys[2];
static uint32_t      calib_both_ms;
static uint8_t       calib_both_latched;
static uint8_t       calib_screen_dirty = 1;
static uint32_t      calib_last_report_ms;

/* 舵机：当前脉宽 + 本次标定中观察到的最小 / 最大值 */
static int calib_servo_pulse[CALIB_SERVO_COUNT] = { CALIB_SERVO_PULSE_INIT, CALIB_SERVO_PULSE_INIT,
                                                     CALIB_SERVO_PULSE_INIT, CALIB_SERVO_PULSE_INIT };
static int calib_servo_min[CALIB_SERVO_COUNT]   = { CALIB_SERVO_PULSE_INIT, CALIB_SERVO_PULSE_INIT,
                                                     CALIB_SERVO_PULSE_INIT, CALIB_SERVO_PULSE_INIT };
static int calib_servo_max[CALIB_SERVO_COUNT]   = { CALIB_SERVO_PULSE_INIT, CALIB_SERVO_PULSE_INIT,
                                                     CALIB_SERVO_PULSE_INIT, CALIB_SERVO_PULSE_INIT };

/* 电机：当前直接给定的 PWM（-1000..1000） */
static int calib_motor_pwm[CALIB_MOTOR_COUNT] = { 0, 0, 0, 0 };

/* 编码器定时器映射：与 motor_porting.c / stm32f4xx_it.c 的 TIM7 保持一致 */
static TIM_HandleTypeDef *const calib_enc_tim[CALIB_MOTOR_COUNT] = { &htim5, &htim2, &htim4, &htim3 };

/* -------------------------------------------------------------------------- */
/* 底层动作                                                                    */
/* -------------------------------------------------------------------------- */

static uint8_t calib_key_read(uint8_t index)
{
    /* 按键低电平有效：button_porting.c 里也是 (pin ^ 1) */
    if(index == 0) {
        return (uint8_t)(HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin) ^ 1);
    }
    return (uint8_t)(HAL_GPIO_ReadPin(KEY2_GPIO_Port, KEY2_Pin) ^ 1);
}

static int calib_clamp_int(int value, int low, int high)
{
    if(value < low)  return low;
    if(value > high) return high;
    return value;
}

static void calib_servo_apply(uint8_t idx)
{
    if(idx >= CALIB_SERVO_COUNT || pwm_servos[idx] == NULL) {
        return;
    }
    calib_servo_pulse[idx] = calib_clamp_int(calib_servo_pulse[idx],
                                             CALIB_SERVO_PULSE_MIN, CALIB_SERVO_PULSE_MAX);

    /* 标定时必须放开这一路的量程到舵机通用极限 500..2500。
     * 否则移植层已经按 servo_param.h 把量程收窄过，重新标定永远只能探到
     * 旧表里的端点——第一次装错、或者换了舵机以后就再也找不回真实极限了。 */
    pwm_servo_set_range(pwm_servos[idx], CALIB_SERVO_PULSE_MIN, CALIB_SERVO_PULSE_MAX);
    pwm_servo_set_position(pwm_servos[idx], (uint32_t)calib_servo_pulse[idx], CALIB_SERVO_ACTION_MS);

    if(calib_servo_pulse[idx] < calib_servo_min[idx]) calib_servo_min[idx] = calib_servo_pulse[idx];
    if(calib_servo_pulse[idx] > calib_servo_max[idx]) calib_servo_max[idx] = calib_servo_pulse[idx];
    calib_screen_dirty = 1;
}

static void calib_motor_apply(uint8_t idx)
{
    if(idx >= CALIB_MOTOR_COUNT || motors[idx] == NULL || motors[idx]->set_pulse == NULL) {
        return;
    }
    calib_motor_pwm[idx] = calib_clamp_int(calib_motor_pwm[idx],
                                           -CALIB_MOTOR_PWM_LIMIT, CALIB_MOTOR_PWM_LIMIT);
    motors[idx]->set_pulse(motors[idx], calib_motor_pwm[idx]);
    calib_screen_dirty = 1;
}

static void calib_motor_zero_all(void)
{
    uint8_t i;
    for(i = 0; i < CALIB_MOTOR_COUNT; ++i) {
        calib_motor_pwm[i] = 0;
        calib_motor_apply(i);
    }
}

static void calib_motor_reset_counter(uint8_t idx)
{
    if(idx >= CALIB_MOTOR_COUNT || motors[idx] == NULL) {
        return;
    }
    __HAL_TIM_SET_COUNTER(calib_enc_tim[idx], 0);
    motors[idx]->counter       = 0;
    motors[idx]->overflow_num  = 0;
}

/* -------------------------------------------------------------------------- */
/* 串口输出                                                                    */
/* -------------------------------------------------------------------------- */

static void calib_report_servo(void)
{
    uint8_t idx = calib_sel;
    printf("SERVO%d pulse=%d min=%d max=%d span=%d\r\n",
           (int)(idx + 1), calib_servo_pulse[idx], calib_servo_min[idx],
           calib_servo_max[idx], calib_servo_max[idx] - calib_servo_min[idx]);
}

static void calib_report_motor(void)
{
    uint8_t idx = calib_sel;
    int32_t rps_milli = 0;
    int32_t tps       = 0;

    if(motors[idx] != NULL) {
        rps_milli = (int32_t)(motors[idx]->rps * 1000.0f);
        tps       = (int32_t)motors[idx]->tps;
    }
    printf("MOTOR%d pwm=%d counter=%ld tps=%ld rps_milli=%ld en=%d\r\n",
           (int)(idx + 1), calib_motor_pwm[idx],
           (long)(motors[idx] != NULL ? (int32_t)motors[idx]->counter : 0),
           (long)tps, (long)rps_milli,
           (int)(HAL_GPIO_ReadPin(MOTOR_ENABLE_GPIO_Port, MOTOR_ENABLE_Pin) ? 1 : 0));
}

static void calib_dump_servo_table(void)
{
    uint8_t i;

    printf("\r\n===== servo calibration table =====\r\n");
    printf("index  min   max   mid   span\r\n");
    for(i = 0; i < CALIB_SERVO_COUNT; ++i) {
        printf("  %d   %4d  %4d  %4d  %4d\r\n", (int)(i + 1),
               calib_servo_min[i], calib_servo_max[i],
               (calib_servo_min[i] + calib_servo_max[i]) / 2,
               calib_servo_max[i] - calib_servo_min[i]);
    }
    printf("-- suggested (100us mechanical margin) --\r\n");
    for(i = 0; i < CALIB_SERVO_COUNT; ++i) {
        int lo = calib_servo_min[i] + 100;
        int hi = calib_servo_max[i] - 100;
        if(lo > hi) { lo = calib_servo_min[i]; hi = calib_servo_max[i]; }
        printf("  #define SERVO%d_PULSE_MIN %d\r\n", (int)(i + 1), lo);
        printf("  #define SERVO%d_PULSE_MAX %d\r\n", (int)(i + 1), hi);
    }
    printf("===================================\r\n");
}

static void calib_dump_motor_table(void)
{
    uint8_t i;

    printf("\r\n===== motor calibration =====\r\n");
    printf("index pwm counter tps rps_milli ticks_per_circle\r\n");
    for(i = 0; i < CALIB_MOTOR_COUNT; ++i) {
        int32_t tps       = motors[i] != NULL ? (int32_t)motors[i]->tps : 0;
        int32_t rps_milli = motors[i] != NULL ? (int32_t)(motors[i]->rps * 1000.0f) : 0;
        printf("  %d   %4d  %ld  %ld  %ld  %ld\r\n", (int)(i + 1),
               calib_motor_pwm[i],
               (long)(motors[i] != NULL ? (int32_t)motors[i]->counter : 0),
               (long)tps, (long)rps_milli,
               (long)(motors[i] != NULL ? motors[i]->ticks_per_circle : 0));
    }
    printf("-- 手动转车轮 N 圈后读 counter，ticks_per_circle = counter / N --\r\n");
    printf("================================\r\n");
}

/* -------------------------------------------------------------------------- */
/* 手势处理                                                                    */
/* -------------------------------------------------------------------------- */

static int calib_step(uint8_t repeat_cnt, int fine, int coarse)
{
    return (repeat_cnt < CALIB_STEP_ACCEL_AFTER) ? fine : coarse;
}

/** 短按：KEY1 = 切换通道 / KEY2 = 正向细调 */
static void calib_on_short(uint8_t key)
{
    if(calib_mode == CALIB_MODE_NONE) {
        calib_mode = (key == 0) ? CALIB_MODE_SERVO : CALIB_MODE_MOTOR;
        calib_sel  = 0;
        calib_screen_dirty = 1;
        if(calib_mode == CALIB_MODE_MOTOR) {
            calib_motor_control_bypass = 1;   /* 先旁路闭环，再给 PWM */
            calib_motor_zero_all();
            printf("\r\n>>> MOTOR calibration mode\r\n");
            printf(">>> KEY1 tap=next motor  KEY2 tap=+%d  hold KEY1=-  hold KEY2=+ (fast)\r\n",
                   CALIB_MOTOR_STEP_FINE);
            printf(">>> hold KEY1+KEY2 = pwm 0 + encoder counter reset\r\n");
            calib_report_motor();
        } else {
            calib_motor_control_bypass = 0;
            printf("\r\n>>> SERVO calibration mode\r\n");
            printf(">>> KEY1 tap=next servo  KEY2 tap=+%d  hold KEY1=-  hold KEY2=+ (fast)\r\n",
                   CALIB_SERVO_STEP_FINE);
            printf(">>> hold KEY1+KEY2 = back to %d and clear this channel range\r\n",
                   CALIB_SERVO_PULSE_INIT);
            calib_report_servo();
        }
        calib_last_report_ms = osKernelGetTickCount();
        return;
    }

    if(key == 0) {
        /* 切换通道：电机模式必须先把当前路停掉，避免切走后电机还在转 */
        if(calib_mode == CALIB_MODE_MOTOR) {
            calib_motor_pwm[calib_sel] = 0;
            calib_motor_apply(calib_sel);
            calib_sel = (uint8_t)((calib_sel + 1) % CALIB_MOTOR_COUNT);
            calib_report_motor();
        } else {
            calib_sel = (uint8_t)((calib_sel + 1) % CALIB_SERVO_COUNT);
            calib_report_servo();
        }
        calib_screen_dirty = 1;
        calib_last_report_ms = osKernelGetTickCount();
    } else {
        if(calib_mode == CALIB_MODE_MOTOR) {
            calib_motor_pwm[calib_sel] += CALIB_MOTOR_STEP_FINE;
            calib_motor_apply(calib_sel);
            calib_report_motor();
        } else {
            calib_servo_pulse[calib_sel] += CALIB_SERVO_STEP_FINE;
            calib_servo_apply(calib_sel);
            calib_report_servo();
        }
        calib_last_report_ms = osKernelGetTickCount();
    }
}

/** 长按连发：KEY1 = 负向，KEY2 = 正向；前若干次细调，之后粗调 */
static void calib_on_repeat(uint8_t key, uint8_t repeat_cnt)
{
    if(calib_mode == CALIB_MODE_NONE) {
        return;
    }
    if(calib_mode == CALIB_MODE_MOTOR) {
        int step = calib_step(repeat_cnt, CALIB_MOTOR_STEP_FINE, CALIB_MOTOR_STEP_COARSE);
        calib_motor_pwm[calib_sel] += (key == 0) ? -step : step;
        calib_motor_apply(calib_sel);
        calib_report_motor();
    } else {
        int step = calib_step(repeat_cnt, CALIB_SERVO_STEP_FINE, CALIB_SERVO_STEP_COARSE);
        calib_servo_pulse[calib_sel] += (key == 0) ? -step : step;
        calib_servo_apply(calib_sel);
        calib_report_servo();
    }
    calib_last_report_ms = osKernelGetTickCount();
}

/** 双键同时长按：本路复位 + 打印整表 */
static void calib_on_both(void)
{
    if(calib_mode == CALIB_MODE_MOTOR) {
        calib_motor_pwm[calib_sel] = 0;
        calib_motor_apply(calib_sel);
        calib_motor_reset_counter(calib_sel);
        calib_report_motor();
        calib_dump_motor_table();
    } else if(calib_mode == CALIB_MODE_SERVO) {
        calib_servo_pulse[calib_sel] = CALIB_SERVO_PULSE_INIT;
        calib_servo_min[calib_sel]   = CALIB_SERVO_PULSE_INIT;
        calib_servo_max[calib_sel]   = CALIB_SERVO_PULSE_INIT;
        calib_servo_apply(calib_sel);
        calib_report_servo();
        calib_dump_servo_table();
    }
    calib_screen_dirty = 1;
    calib_last_report_ms = osKernelGetTickCount();
}

/* -------------------------------------------------------------------------- */
/* 按键扫描状态机                                                              */
/* -------------------------------------------------------------------------- */

static void calib_keys_scan(uint32_t elapsed)
{
    uint8_t i;

    /* 第一遍：消抖 + 判定按下 / 松开，松开时补发短按事件 */
    for(i = 0; i < 2; ++i) {
        uint8_t level = calib_key_read(i);

        if(level != calib_keys[i].stable) {
            calib_keys[i].stable = level;
            if(level == 0 && calib_keys[i].pressed) {
                calib_keys[i].pressed = 0;
                if(calib_keys[i].hold_ms < CALIB_KEY_HOLD_MS) {
                    calib_on_short(i);
                }
            }
            calib_keys[i].hold_ms    = 0;
            calib_keys[i].repeat_ms  = 0;
            calib_keys[i].repeat_cnt = 0;
            continue;
        }

        if(level) {
            if(!calib_keys[i].pressed) {
                calib_keys[i].pressed    = 1;
                calib_keys[i].hold_ms    = 0;
                calib_keys[i].repeat_ms  = 0;
                calib_keys[i].repeat_cnt = 0;
            } else if(calib_keys[i].hold_ms < 0xFFFFu) {
                calib_keys[i].hold_ms += elapsed;
            }
        } else {
            calib_keys[i].hold_ms    = 0;
            calib_keys[i].repeat_ms  = 0;
            calib_keys[i].repeat_cnt = 0;
        }
    }

    /* 第二遍：双键同时长按判定（互斥于单键连发） */
    if(calib_keys[0].pressed && calib_keys[1].pressed) {
        calib_both_ms += elapsed;
        if(!calib_both_latched && calib_both_ms >= CALIB_BOTH_HOLD_MS) {
            calib_both_latched = 1;
            calib_on_both();
        }
    } else {
        calib_both_ms      = 0;
        calib_both_latched = 0;
    }

    /* 第三遍：单键连发（双键同时按住时不触发，避免与复位冲突） */
    if(!calib_both_latched && !(calib_keys[0].pressed && calib_keys[1].pressed)) {
        for(i = 0; i < 2; ++i) {
            if(!calib_keys[i].pressed) {
                continue;
            }
            if(calib_keys[i].hold_ms < CALIB_KEY_HOLD_MS) {
                continue;
            }
            calib_keys[i].repeat_ms += elapsed;
            if(calib_keys[i].repeat_ms >= CALIB_KEY_REPEAT_MS) {
                calib_keys[i].repeat_ms = 0;
                calib_on_repeat(i, calib_keys[i].repeat_cnt);
                if(calib_keys[i].repeat_cnt < 0xFFu) {
                    calib_keys[i].repeat_cnt++;
                }
            }
        }
    }
}

/* -------------------------------------------------------------------------- */
/* 屏幕刷新                                                                    */
/* -------------------------------------------------------------------------- */

static void calib_screen_draw(void)
{
    char line[24];

    if(u8g2 == NULL) {
        return;
    }

    u8g2_ClearBuffer(u8g2);
    u8g2_SetFont(u8g2, u8g2_font_6x10_tf);

    if(calib_mode == CALIB_MODE_NONE) {
        u8g2_DrawStr(u8g2, 0, 12, "CALIBRATION");
        u8g2_DrawStr(u8g2, 0, 26, "KEY1 -> SERVO");
        u8g2_DrawStr(u8g2, 0, 38, "KEY2 -> MOTOR");
        u8g2_DrawStr(u8g2, 0, 56, "press to select");
    } else if(calib_mode == CALIB_MODE_SERVO) {
        int idx = calib_sel;

        snprintf(line, sizeof(line), "SERVO %d/%d", idx + 1, (int)CALIB_SERVO_COUNT);
        u8g2_DrawStr(u8g2, 0, 12, line);

        snprintf(line, sizeof(line), "P = %d us", calib_servo_pulse[idx]);
        u8g2_DrawStr(u8g2, 0, 24, line);

        snprintf(line, sizeof(line), "LO%d HI%d", calib_servo_min[idx], calib_servo_max[idx]);
        u8g2_DrawStr(u8g2, 0, 36, line);

        snprintf(line, sizeof(line), "SPAN %d us",
                 calib_servo_max[idx] - calib_servo_min[idx]);
        u8g2_DrawStr(u8g2, 0, 48, line);

        u8g2_DrawStr(u8g2, 0, 60, "K1:ch K2:+ hold");
    } else {
        int idx  = calib_sel;
        int32_t rps_milli = (motors[idx] != NULL) ? (int32_t)(motors[idx]->rps * 1000.0f) : 0;
        int32_t counter   = (motors[idx] != NULL) ? (int32_t)motors[idx]->counter : 0;

        snprintf(line, sizeof(line), "MOTOR %d/%d", idx + 1, (int)CALIB_MOTOR_COUNT);
        u8g2_DrawStr(u8g2, 0, 12, line);

        snprintf(line, sizeof(line), "PWM %+d", calib_motor_pwm[idx]);
        u8g2_DrawStr(u8g2, 0, 24, line);

        snprintf(line, sizeof(line), "RPS %ld.%03ld", (long)(rps_milli / 1000), (long)(rps_milli % 1000));
        u8g2_DrawStr(u8g2, 0, 36, line);

        snprintf(line, sizeof(line), "CNT %ld", (long)counter);
        u8g2_DrawStr(u8g2, 0, 48, line);

        snprintf(line, sizeof(line), "EN%d K2:+ K1:-",
                 (int)(HAL_GPIO_ReadPin(MOTOR_ENABLE_GPIO_Port, MOTOR_ENABLE_Pin) ? 1 : 0));
        u8g2_DrawStr(u8g2, 0, 60, line);
    }

    u8g2_SendBuffer(u8g2);
}

/* -------------------------------------------------------------------------- */
/* 对外接口                                                                    */
/* -------------------------------------------------------------------------- */

void calib_init(void)
{
    uint8_t i;

    calib_mode  = CALIB_MODE_NONE;
    calib_sel   = 0;
    calib_both_ms       = 0;
    calib_both_latched  = 0;
    calib_screen_dirty  = 1;
    calib_last_report_ms = osKernelGetTickCount();

    for(i = 0; i < 2; ++i) {
        memset(&calib_keys[i], 0, sizeof(calib_keys[i]));
    }

    /* 这里不走 button_porting 的按键对象，而是直接读 KEY1/KEY2 的 GPIO：
     * 标定固件在 buttons_init() 之前就进入，此时 buttons[] 还是空指针，
     * 也就不存在"按键事件继续上报 PACKET_FUNC_KEY"的问题。 */

    /* 标定期间电机一律先停住；关掉闭环旁路，回到正式固件的安全默认 */
    calib_motor_control_bypass = 0;
    calib_motor_zero_all();

    printf("\r\n");
    printf("=====================================================\r\n");
    printf(" TARS-Robot calibration build (ENABLE_CALIB = 1)\r\n");
    printf(" KEY1 tap = next channel      KEY2 tap = +step\r\n");
    printf(" hold KEY1 = -step (fast after %d)  hold KEY2 = +step\r\n",
           (int)CALIB_STEP_ACCEL_AFTER);
    printf(" hold BOTH = reset current channel / print table\r\n");
    printf("=====================================================\r\n");

    calib_screen_draw();
}

void calib_task(void)
{
    uint32_t last_tick  = osKernelGetTickCount();
    uint32_t last_draw  = 0;

    for(;;) {
        uint32_t now     = osKernelGetTickCount();
        uint32_t elapsed = now - last_tick;
        last_tick = now;
        if(elapsed == 0 || elapsed > 1000u) {
            elapsed = CALIB_KEY_SCAN_MS;   /* 兜底：调度抖动过大时按标称周期算 */
        }

        calib_keys_scan(elapsed);

        if(calib_screen_dirty || (now - last_draw) >= CALIB_OLED_REFRESH_MS) {
            calib_screen_dirty = 0;
            last_draw = now;
            calib_screen_draw();
        }

        osDelay(CALIB_KEY_SCAN_MS);
    }
}
