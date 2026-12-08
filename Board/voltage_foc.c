#include "voltage_foc.h"
#include <math.h>
#include <stddef.h>

void FOC_InversePark(float ud, float uq, float theta_e,
                     float *u_alpha, float *u_beta)
{
    float sine = sinf(theta_e);//sin
    float cosine = cosf(theta_e);//cos

    /* d 轴跟随转子磁极，q 轴比 d 轴沿正方向超前 90 电角度。
     * 本工程 Ud=0，所以 Ualpha=-Uq*sin(theta)，Ubeta=Uq*cos(theta)。
     * 注意：Ud=0 只是电压指令，不能据此认为实际 Id=0。 */
    *u_alpha = ud * cosine - uq * sine;
    *u_beta  = ud * sine   + uq * cosine;
}

static uint16_t duty_to_ccr(float duty, uint16_t period, uint16_t margin)
{
    float counts = duty * (float)period;
    float upper = (float)(period - margin);

    /* 先限幅再转整数，避免舍入或浮点误差越过比较寄存器边界。 */
    if (counts < (float)margin) { counts = (float)margin; }
    if (counts > upper) { counts = upper; }
    return (uint16_t)(counts + 0.5f);
}

uint8_t FOC_SVPWM(float u_alpha, float u_beta, float vbus,
                  uint16_t period_counts, uint16_t margin_counts, FocPwm *pwm)
{
    float u, v, w, maximum, minimum, span, available, scale, common;
    FocPwm result;

    if (pwm == NULL || !isfinite(u_alpha) || !isfinite(u_beta) ||
        !isfinite(vbus) || vbus <= 0.0f || period_counts < 4U ||
        margin_counts == 0U || 2UL * margin_counts >= period_counts)
    {
        return 0U;
    }

    /* 逆 Clarke：三相轴分别定义为 U=0、V=120、W=240 电角度。
     * u/v/w 是相对于虚拟中性点的电压，不是对地端电压。 */
    u = u_alpha;
    v = -0.5f * u_alpha + 0.86602540378f * u_beta;
    w = -0.5f * u_alpha - 0.86602540378f * u_beta;
    maximum = u;
    minimum = u;
    if (v > maximum) { maximum = v; }
    if (w > maximum) { maximum = w; }
    if (v < minimum) { minimum = v; }
    if (w < minimum) { minimum = w; }
    span = maximum - minimum;
    if (!isfinite(span)) { return 0U; }

    /* 加上占空比余量后，可用的线电压范围比母线电压略小。
     * 超限时三相共同缩放，保持电压矢量方向，不分别削平三相。 */
    available = vbus * (1.0f - 2.0f * (float)margin_counts / period_counts);
    result.saturated = 0U;
    if (span > available)
    {
        scale = available / span;
        u *= scale;
        v *= scale;
        w *= scale;
        maximum *= scale;
        minimum *= scale;
        result.saturated = 1U;
    }

    /* 三相同时加同一个零序电压，线电压 u-v、v-w、w-u 不变。
     * 将最大、最小电压对称放到母线中点两侧，实现 SVPWM 占空比。
     * 这不是把普通三相正弦分别加 50%，关键就在 common 这一项。 */
    common = -0.5f * (maximum + minimum);
    result.u = duty_to_ccr(0.5f + (u + common) / vbus, period_counts, margin_counts);
    result.v = duty_to_ccr(0.5f + (v + common) / vbus, period_counts, margin_counts);
    result.w = duty_to_ccr(0.5f + (w + common) / vbus, period_counts, margin_counts);
    *pwm = result;
    return 1U;
}
