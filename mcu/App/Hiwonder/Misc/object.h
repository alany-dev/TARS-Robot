#ifndef __OBJECT_H
#define __OBJECT_H

#include <stdint.h>

typedef enum {
	OBJECT_TYPE_ID_TYPE = 0x00,
	OBJECT_TYPE_ID_KEY_EVENT = 0x01,
	OBJECT_TYPE_ID_SBUS_STATUS,
	/* USB 手柄已移除（板上的 USB_OTG_HS 被禁用，输入只走 SBUS）。
	   此枚举值保留不动：它是下位机↔上位机的协议编号，删掉会让后面所有编号位移。 */
	OBJECT_TYPE_ID_GAMEPAD_STATUS,
	OBJECT_TYPE_ID_BATTERY_VOLTAGE,
	OBJECT_TYPE_ID_LVGL_UPDATE,
	/* LVGL 已从工程移除（旧 ST7735 屏与 LVGL_UI 一并清理）。
	   该枚举值同样保留不删：见上条，删掉会让后续编号整体位移。 */
}ObjectTypeIDEnum;


typedef union {
	uint8_t raw[32];
	struct {
		ObjectTypeIDEnum type_id;
		uint8_t data[];
	} structure;
	
} ObjectTypeDef;
#endif


