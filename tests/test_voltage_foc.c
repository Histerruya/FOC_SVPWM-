#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "voltage_foc.h"

static const double pi = 3.14159265358979323846;

int main(void)
{
    float a, b;
    FocPwm pwm, unchanged = {123, 456, 789, 0};
    FOC_InversePark(0.0f, 1.0f, 0.0f, &a, &b);
    assert(fabsf(a) < 1e-6f && fabsf(b - 1.0f) < 1e-6f);
    FOC_InversePark(0.0f, 1.0f, (float)(pi / 2), &a, &b);
    assert(fabsf(a + 1.0f) < 1e-6f && fabsf(b) < 1e-6f);
    assert(FOC_SVPWM(0, 0, 12, 3600, 100, &pwm));
    assert(pwm.u == 1800 && pwm.v == 1800 && pwm.w == 1800 && !pwm.saturated);

    /* 电角度绕三圈，包含扇区边界、正负电压和超过线性范围的输入。
     * 用 double 精度独立计算线电压，要求误差不超过一计数对应电压。 */
    for (int step = -720; step <= 1440; ++step)
    {
        double theta = step * pi / 360;
        for (int test = 0; test < 6; ++test)
        {
            double ud = test == 5 ? 0.37 : 0;
            double uq[] = {0.5, -0.5, 6.0, 7.0, 30.0, 0.82};
            double alpha = ud * cos(theta) - uq[test] * sin(theta);
            double beta = ud * sin(theta) + uq[test] * cos(theta);
            double u = alpha, v = -0.5 * alpha + sqrt(3) / 2 * beta;
            double w = -0.5 * alpha - sqrt(3) / 2 * beta;
            double span = fmax(u, fmax(v, w)) - fmin(u, fmin(v, w));
            double available = 12 * (1.0 - 200.0 / 3600);
            double scale = span > available ? available / span : 1;
            FOC_InversePark((float)ud, (float)uq[test], (float)theta, &a, &b);
            assert(FOC_SVPWM(a, b, 12, 3600, 100, &pwm));
            assert(pwm.u >= 100 && pwm.u <= 3500);
            assert(pwm.v >= 100 && pwm.v <= 3500);
            assert(pwm.w >= 100 && pwm.w <= 3500);
            assert(fabs(((int)pwm.u - pwm.v) * 12.0 / 3600 - (u - v) * scale) < 0.00336);
            assert(fabs(((int)pwm.v - pwm.w) * 12.0 / 3600 - (v - w) * scale) < 0.00336);
            assert(fabs(((int)pwm.w - pwm.u) * 12.0 / 3600 - (w - u) * scale) < 0.00336);
            assert(pwm.saturated == (span > available));
        }
    }
    pwm = unchanged;
    assert(!FOC_SVPWM(NAN, 0, 12, 3600, 100, &pwm));
    assert(!FOC_SVPWM(0, INFINITY, 12, 3600, 100, &pwm));
    assert(!FOC_SVPWM(0, 0, 0, 3600, 100, &pwm));
    assert(!FOC_SVPWM(0, 0, 12, 3600, 1800, &pwm));
    assert(!FOC_SVPWM(0, 0, 12, 3600, 0, &pwm));
    assert(!FOC_SVPWM(0, 0, 12, 3600, 100, NULL));
    assert(pwm.u == unchanged.u && pwm.v == unchanged.v && pwm.w == unchanged.w);
    puts("PASS inverse Park/SVPWM: 12966 vectors, line-voltage accuracy, all sectors, saturation, invalid parameters.");
    return 0;
}
