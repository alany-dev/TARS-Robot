#ifndef __OBJECT_H
#define __OBJECT_H

#include <stdint.h>

typedef enum {
	OBJECT_TYPE_ID_TYPE = 0x00,
	OBJECT_TYPE_ID_KEY_EVENT = 0x01,
	/* 以下三个编号为既有协议编号，对应功能（SBUS 遥控、USB 手柄、LVGL 界面）均已从工程移除。
	   保留不动的原因：它们是下位机↔上位机的协议编号，删掉会让后面所有编号整体位移，
	   导致上位机按旧编号解析时数据错位。 */
	OBJECT_TYPE_ID_SBUS_STATUS,
	OBJECT_TYPE_ID_GAMEPAD_STATUS,
	OBJECT_TYPE_ID_BATTERY_VOLTAGE,
	OBJECT_TYPE_ID_LVGL_UPDATE,
}ObjectTypeIDEnum;


typedef union {
	uint8_t raw[32];
	struct {
		ObjectTypeIDEnum type_id;
		uint8_t data[];
	} structure;
	
} ObjectTypeDef;
#endif


