/**
 * @file pid.c
 * @author Lu Yongping (Lucas@hiwonder.com)
 * @brief PID实现
 * @version 0.1
 * @date 2023-07-12
 *
 * @copyright Copyright (c) 2023
 *
 */


#include "pid.h"

void pid_controller_update(PID_ControllerTypeDef *self, float actual, float time_delta) {
	float err = self->set_point - actual;

	/* 生产修复：微分项用二阶后向差分，正确形式为
	 *     d2 = (err[k] - 2*err[k-1] + err[k-2]) / dt
	 * 其中 err[k-1] 是 previous_0_err、err[k-2] 是 previous_1_err。
	 *
	 * 原实现写成 (err - 2*previous_1_err + previous_0_err)/dt，
	 * 把 err[k-1] 与 err[k-2] 的系数弄反了：
	 *   - 误差恒定（err[k]=err[k-1]=err[k-2]）时符号反了，本应为 0 却得到 2*err/dt；
	 *   - 目标值阶跃时输出方向相反，表现为电机先往反方向冲一下。
	 * 该缺陷由主机侧单元测试 mcu/tests/host 捕获（test_pid_derivative_uses_second_difference），
	 * 属于纯算法错误，与硬件无关，故在框架迁移阶段修正。
	 *
	 * 注意：本控制器**没有跨拍积分累加状态**（integral 只用当前拍的 err*dt），
	 * 属于"单拍积分"。这是参考实现既有的语义，改动会影响整定结果，
	 * 因此保持现状并在 pid.h 中明确注明，避免后续开发误以为是标准 PI。
	 */
	float integral = err * time_delta;
	float derivative = (err - 2.0f * self->previous_0_err + self->previous_1_err) / time_delta;

	self->output = (self->kp * err) + (self->ki * integral) + (self->kd * derivative);
	self->previous_1_err = self->previous_0_err;
	self->previous_0_err = err;

}



void pid_controller_init(PID_ControllerTypeDef *self, float kp, float ki, float kd) {
	self->set_point = 0;
	self->kp = kp;
	self->ki = ki;
	self->kd = kd;
	self->previous_0_err = 0;
	self->previous_1_err = 0;
	self->output = 0;
}

