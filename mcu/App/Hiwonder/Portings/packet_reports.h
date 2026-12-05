/**
 * @file packet_reports.h
 * @author Lu Yongping (Lucas@hiwonder.com)
 * @brief 所有串口通信数据回报
 * @version 0.1
 * @date 2023-05-31
 *
 * @copyright Copyright (c) 2023
 *
 */
#include <stdint.h>

#pragma pack(1)
typedef union  {
    float array[4];
    struct {
        float w;
        float x;
        float y;
        float z;
    } element;
} PacketReportIMU_Quat_TypeDef;

typedef struct {
	uint8_t sub_cmd;
	uint16_t voltage;
}PacketReportBatteryVoltageTypeDef;

typedef union  {
    struct {
		float accel_array[3];
		float gyro_array[3];
	}array;
    struct {
        struct {
            float x;
            float y;
            float z;
        } accel;
        struct {
            float x;
            float y;
            float z;
        } gyro;
    } element;
} PacketReportIMU_Raw_TypeDef;

typedef struct  {
    uint8_t key_id;
    uint8_t event;
} PacketReportKeyEventTypeDef;

typedef struct {
	uint8_t servo_id;
	uint8_t sub_command;
	uint8_t success;
	uint8_t args[8];
}PacketReportSerialServoTypeDef;

/* USB 手柄与 SBUS 遥控均已从工程移除，以下两个结构仅为协议对齐保留
   （上位机仍可能按此布局解析历史帧，删掉会让报文长度约定变化）。 */
typedef struct {
    uint16_t buttons;
	uint8_t hat;
    int8_t lx;
    int8_t ly;
    int8_t rx;
    int8_t ry;
} PacketReportGamepadTypeDef;

typedef struct {
    int16_t channels[16];
	uint8_t ch17;
	uint8_t ch18;
    uint8_t signal_loss;
    uint8_t fail_safe;
}PacketReportSBusTypeDef;

typedef struct {
	uint8_t servo_id;
	uint8_t sub_command;
	uint8_t args[8];
}PacketReportPWMServoTypeDef;
#pragma pack()
