#include "usb_host.h"
#include "usbh_core.h"
#include "usbh_hid.h"
#include "usbh_hid_gamepad.h"
#include "cmsis_os2.h"
#include "packet.h"
#include "global.h"
#include "packet_reports.h"

#define ATC_THRESHOLD 60

/* 原文件中还有一个 static char A_T_C(int8_t analog_x, int8_t analog_y)：
   它把摇杆模拟量映射为 'A'..'I' 九个方向字符，但全工程无任何调用点，
   属于重构后遗留的死代码（保留会产生 -Wunused-function 警告）。
   为保持框架整洁已删除；若后续需要"摇杆方向→字符"的映射，
   可从 mcu/_reference_v12/RosRobotControllerM4-armclang/Hiwonder/System/gampad_handle.c 取回。
   ATC_THRESHOLD 宏暂时保留，供上述映射恢复时使用。 */


void USBH_HID_EventCallback(USBH_HandleTypeDef *phost)
{
    /* 原代码在此声明了 moving_ctrl_queueHandle 以及 last_info / last_direction_msg /
       last_button 三个 static 变量，但函数体从未使用它们（早期版本用于"仅在变化时
       上报"，后来改为每次直接上报）。未使用的 static 会单独占用 RAM 并触发警告，故移除。 */

    switch(USBH_HID_GetDeviceType(phost)) {
        case 0xFF: {/* 手柄数据 */
                HID_GAMEPAD_Info_TypeDef *info = USBH_HID_GetGamepadInfo(phost);
                if(info == NULL) {
                    break;
                }
                PacketReportGamepadTypeDef report;
                report.buttons = info->buttons;
                report.hat = info->hat;
                report.lx = info->lx;
                report.ly = info->ly;
                report.rx = info->rx;
                report.ry = info->ry;
                packet_transmit(&packet_controller, PACKET_FUNC_GAMEPAD, &report, sizeof(PacketReportGamepadTypeDef));
                break;
            }
        default:
            break;
    }
}
