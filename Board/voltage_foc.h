#ifndef VOLTAGE_FOC_H
#define VOLTAGE_FOC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 纯数学模块：不读编码器，也不直接操作定时器。电压单位均为 V。 */
typedef struct {
    uint16_t u;                 /* U 相最终 CCR */
    uint16_t v;                 /* V 相最终 CCR */
    uint16_t w;                 /* W 相最终 CCR */
    uint8_t saturated;          /* 1：电压超出可调制范围，已等比例缩小 */
} FocPwm;

/* 逆 Park：将转子坐标系的 Ud/Uq 转换到定子坐标系的 Ualpha/Ubeta。
 * theta_e 是转子电角度，单位 rad，正常输入范围为 [0, 2*pi)。 */
void FOC_InversePark(float ud, float uq, float theta_e,
                     float *u_alpha, float *u_beta);

/* SVPWM：采用最大/最小值零序注入，不需要逐扇区 switch。
 * period_counts = ARR+1；margin_counts 为两端预留的 PWM 计数。
 * 返回 1 表示计算成功，0 表示参数非法；失败时不修改 *pwm。 */
uint8_t FOC_SVPWM(float u_alpha, float u_beta, float vbus,
                  uint16_t period_counts, uint16_t margin_counts, FocPwm *pwm);

#ifdef __cplusplus
}
#endif
#endif
