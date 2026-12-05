#ifndef __GLOBAL_CONF_H
#define __GLOBAL_CONF_H

#define ENABLE_IMU  1                     /* IMU 任务是否启动 */
#define ENABLE_BATTERY_LOW_ALARM        0 /* 低电压报警是否开启 */

/* 上板标定固件开关：
 * 1 = app_task 起动后直接进入 calib 交互界面（板载 KEY1/KEY2 操作，OLED 显示，
 *     USART1 打印可直接粘回代码的标定表），此时不跑正常应用逻辑；
 * 0 = 正常功能固件。
 * 标定完成后务必改回 0 再烧录正式版本。 */
#define ENABLE_CALIB 1


//#define BATTERY_LOW_ALARM_THRESHOLD 6300  /* 低电压报警阈值, 单位毫伏 */
#define BATTERY_LOW_ALARM_THRESHOLD 9600


#define KEY1_PUSHED_LEVEL 0
#define KEY2_PUSHED_LEVEL 0
#define LED_SYS_LEVEL_ON  0

#define LED_TASK_PERIOD     30u /* LED状态刷新间隔 */
#define BUZZER_TASK_PERIOD  30u /* 蜂鸣器状态刷新间隔 */
#define BUTTON_TASK_PERIOD  30u /* 板载按键扫描间隔 */
#define BATTERY_TASK_PERIOD 50u /* 电池电量检测间隔 */

#endif

