#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "motor.h"
#include "tim.h"
#include "as5600.h"

static TIM_TypeDef tim2_regs, tim3_regs;
TIM_HandleTypeDef htim2 = { &tim2_regs };
TIM_HandleTypeDef htim3 = { &tim3_regs };
static int en, en_rises, pwm_started[3], pwm_start_calls, base_running;
static int raw_calls, status_calls, fail_raw_at, fail_status_at, bad_magnet_at;
static int fail_pwm_at, fail_base, fail_event, critical_depth, slow_read, waveform;
static uint16_t sensor_raw;
static uint32_t ticks, ccr_writes;

uint32_t HAL_GetTick(void) { return ticks; }
void mock_enter_critical(void) { critical_depth++; }
void mock_exit_critical(void) { assert(critical_depth > 0); critical_depth--; }
void mock_set_compare(TIM_HandleTypeDef *h, uint32_t channel, uint32_t value)
{
    assert(h == &htim3 && channel < 3U && value <= 3599U);
    if (en) assert((h->Instance->CR1 & TIM_CR1_UDIS) != 0U);
    h->Instance->CCR[channel] = value;
    ccr_writes++;
}
void mock_clear_flag(TIM_HandleTypeDef *h, uint32_t flag)
{
    assert(h == &htim2 && flag == TIM_FLAG_UPDATE);
}
void HAL_GPIO_WritePin(void *port, uint16_t pin, GPIO_PinState state)
{
    assert(port == GPIOB && pin == GPIO_PIN_5);
    en = state == GPIO_PIN_SET;
    if (en) {
        en_rises++;
        assert(pwm_started[0] && pwm_started[1] && pwm_started[2]);
        assert(tim3_regs.CCR[0] == 1800 && tim3_regs.CCR[1] == 1800 && tim3_regs.CCR[2] == 1800);
    }
}
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *h)
{
    assert(h == &htim2 && !en); base_running = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h)
{
    assert(h == &htim2 && !en);
    if (fail_base) return HAL_ERROR;
    base_running = 1; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *h, uint32_t channel)
{
    assert(h == &htim3 && channel < 3U && !en);
    pwm_started[channel] = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t channel)
{
    assert(h == &htim3 && channel < 3U && !en);
    pwm_start_calls++;
    if (pwm_start_calls == fail_pwm_at) return HAL_ERROR;
    pwm_started[channel] = 1; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_GenerateEvent(TIM_HandleTypeDef *h, uint32_t event)
{
    assert(h == &htim3 && event == TIM_EVENTSOURCE_UPDATE && !en);
    return fail_event ? HAL_ERROR : HAL_OK;
}
void HAL_NVIC_ClearPendingIRQ(int irq) { assert(irq == TIM2_IRQn); }
void Error_Handler(void) { assert(!"Unexpected Error_Handler"); }

int32_t osDelay(uint32_t delay)
{
    assert(en && !base_running); /* 只有重新标定会调用此延时。 */
    assert(tim3_regs.CCR[0] >= 1800U && tim3_regs.CCR[1] <= 1800U);
    assert(tim3_regs.CCR[1] == tim3_regs.CCR[2]);
    assert(tim3_regs.CCR[0] - 1800U <= MOTOR_ALIGN_PWM_AMPLITUDE);
    uint32_t before[3];
    memcpy(before, tim3_regs.CCR, sizeof before);
    ticks += delay;
    motor_update();
    assert(memcmp(before, tim3_regs.CCR, sizeof before) == 0);
    return 0;
}
HAL_StatusTypeDef AS5600_ReadStatus(uint8_t *status)
{
    assert(critical_depth == 0);
    status_calls++;
    if (status_calls == fail_status_at) return HAL_TIMEOUT;
    *status = status_calls == bad_magnet_at ? 0x33U : 0x20U;
    return HAL_OK;
}
HAL_StatusTypeDef AS5600_ReadRawAngle(uint16_t *raw)
{
    assert(critical_depth == 0);
    raw_calls++;
    if (raw_calls == fail_raw_at) return HAL_ERROR;
    if (slow_read && base_running) {
        ticks += MOTOR_SENSOR_TIMEOUT_MS + 1;
        motor_update(); /* 模拟 I2C 尚未返回时 TIM2 已经发现角度超时。 */
        assert(!en);
    }
    *raw = sensor_raw;
    if (raw_calls > 51 && waveform == 1) *raw = raw_calls % 2 ? 4095U : 0U;
    if (raw_calls > 51 && waveform == 2) *raw = raw_calls % 2 ? 1000U : 1020U;
    return HAL_OK;
}
HAL_StatusTypeDef AS5600_CheckMagnet(void) { assert(!"unused"); return HAL_ERROR; }

static void reset_case(void)
{
    motor_Stop();
    memset(&tim2_regs, 0, sizeof tim2_regs);
    memset(&tim3_regs, 0, sizeof tim3_regs);
    memset(pwm_started, 0, sizeof pwm_started);
    tim3_regs.ARR = 3599;
    en = en_rises = pwm_start_calls = base_running = 0;
    raw_calls = status_calls = fail_raw_at = fail_status_at = bad_magnet_at = 0;
    fail_pwm_at = fail_base = fail_event = critical_depth = slow_read = waveform = 0;
    sensor_raw = 1000;
    ticks = ccr_writes = 0;
    motor_Init();
}
static void assert_off(void)
{
    assert(!en && !base_running);
    assert(!pwm_started[0] && !pwm_started[1] && !pwm_started[2]);
    assert(critical_depth == 0);
}
static void advance_control(unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        ticks += MOTOR_CONTROL_PERIOD_MS;
        motor_update();
        assert(motor_VoltageFOCUpdate() == MOTOR_FOC_OK);
    }
}
static void test_angles(void)
{
    const float pi=3.14159265358979323846f;
    float a=91.0f;
    motor_zero_raw=500U; motor_zero_valid=1U;
    assert(motor_ElectricalAngleRad(500U,7U,1,&a) && fabsf(a)<1e-6f);
    assert(motor_ElectricalAngleRad(1524U,1U,1,&a) && fabsf(a-pi/2)<1e-6f);
    assert(motor_ElectricalAngleRad(1524U,1U,-1,&a) && fabsf(a-3*pi/2)<1e-6f);
    assert(motor_ElectricalAngleRad(1524U,7U,1,&a) && fabsf(a-3*pi/2)<1e-6f);
    motor_zero_raw=4090U;
    assert(motor_ElectricalAngleRad(10U,4U,1,&a) && fabsf(a-pi/32)<1e-6f);
    assert(motor_ElectricalAngleRad(10U,4U,-1,&a) && fabsf(a-(2*pi-pi/32))<1e-6f);
    a=91.0f;
    assert(!motor_ElectricalAngleRad(4096U,1U,1,&a) && a==91.0f);
    assert(!motor_ElectricalAngleRad(10U,0U,1,&a) && a==91.0f);
    assert(!motor_ElectricalAngleRad(10U,1U,0,&a) && a==91.0f);
    assert(!motor_ElectricalAngleRad(10U,1U,2,&a) && a==91.0f);
    assert(!motor_ElectricalAngleRad(10U,1U,1,NULL));
    motor_zero_valid=0U;
    assert(!motor_ElectricalAngleRad(10U,1U,1,&a) && a==91.0f);
}
int main(void)
{
    reset_case();
    assert(motor_AlignAS5600Once() == MOTOR_ALIGN_OK);
#if MOTOR_SAVED_ZERO_RAW >= 0
    assert(motor_zero_valid && motor_zero_raw == MOTOR_SAVED_ZERO_RAW);
    assert(en_rises == 0 && pwm_start_calls == 0);
#else
    assert(motor_zero_valid && motor_zero_raw == 1000 && en_rises == 1);
    assert(ticks == 960);
    reset_case(); waveform = 1; sensor_raw = 4095;
    assert(motor_AlignAS5600Once() == MOTOR_ALIGN_OK && motor_zero_raw == 4095);
    reset_case(); waveform = 2;
    assert(motor_AlignAS5600Once() == MOTOR_ALIGN_NOT_STILL && !motor_zero_valid);
    assert_off();
    reset_case(); fail_raw_at = 60;
    assert(motor_AlignAS5600Once() == MOTOR_ALIGN_I2C_ERROR && !motor_zero_valid);
#endif
    assert_off();
    test_angles();

    reset_case();
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_OK);
    assert(en && base_running && motor_telemetry.running);
    assert(motor_telemetry.uq_applied_v == 0.0f);
    sensor_raw = motor_zero_raw;
    advance_control(300); /* 缓升结束，零电角度应产生正 beta 电压。 */
    assert(fabsf(motor_telemetry.uq_applied_v - 0.5f) < 1e-5f);
    assert(tim3_regs.CCR[0] == 1800);
    assert(tim3_regs.CCR[1] > 1800 && tim3_regs.CCR[2] < 1800);
    assert(motor_telemetry.electrical_angle_rad == 0.0f);
    sensor_raw = (uint16_t)((motor_zero_raw + 1024U) % 4096U);
    advance_control(1);
    assert(fabsf(motor_telemetry.electrical_angle_rad - 4.71238898038f) < 1e-5f);
    assert(tim3_regs.CCR[0] > tim3_regs.CCR[1] && tim3_regs.CCR[1] == tim3_regs.CCR[2]);
    assert(motor_SetUq(-0.5f) == MOTOR_FOC_OK);
    advance_control(600);
    assert(fabsf(motor_telemetry.uq_applied_v + 0.5f) < 1e-5f);
    assert(motor_SetUq(99.0f) == MOTOR_FOC_OK && motor_telemetry.uq_target_v == MOTOR_FOC_UQ_LIMIT_V);
    MotorTelemetry copy;
    motor_GetTelemetry(&copy);
    assert(copy.raw == sensor_raw && copy.ccr_u == tim3_regs.CCR[0]);
    motor_Stop(); assert_off();
    assert(motor_VoltageFOCUpdate() == MOTOR_FOC_NOT_RUNNING);

    reset_case(); fail_status_at = 1;
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_I2C_ERROR); assert_off();
    reset_case(); bad_magnet_at = 1;
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_MAGNET_ERROR); assert_off();
    reset_case(); fail_raw_at = 1;
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_I2C_ERROR); assert_off();
    for (int fail = 1; fail <= 3; ++fail) {
        reset_case(); fail_pwm_at = fail;
        assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_PWM_ERROR); assert_off();
    }
    reset_case(); fail_event = 1;
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_PWM_ERROR); assert_off();
    reset_case(); fail_base = 1;
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_PWM_ERROR); assert_off();
    reset_case(); tim3_regs.ARR = 1000;
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_PWM_ERROR); assert_off();
    reset_case();
    assert(motor_StartVoltageFOC(NAN) == MOTOR_FOC_PARAMETER_ERROR); assert_off();

    reset_case(); assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_OK);
    bad_magnet_at = status_calls + 1;
    assert(motor_VoltageFOCUpdate() == MOTOR_FOC_MAGNET_ERROR); assert_off();
    bad_magnet_at = 0;
    assert(motor_VoltageFOCUpdate() == MOTOR_FOC_MAGNET_ERROR); assert_off(); /* 不自动重启 */
    reset_case(); assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_OK);
    fail_raw_at = raw_calls + 1;
    assert(motor_VoltageFOCUpdate() == MOTOR_FOC_I2C_ERROR); assert_off();
    reset_case(); assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_OK);
    slow_read = 1;
    uint32_t before = ccr_writes;
    assert(motor_VoltageFOCUpdate() == MOTOR_FOC_SENSOR_TIMEOUT);
    assert(ccr_writes == before); assert_off(); /* 迟到的成功读取不能重新通电 */
    reset_case(); assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_OK);
    ticks += MOTOR_SENSOR_TIMEOUT_MS + 1U;
    motor_update(); assert(!en && motor_telemetry.fault == MOTOR_FOC_SENSOR_TIMEOUT);
    assert(motor_VoltageFOCUpdate() == MOTOR_FOC_SENSOR_TIMEOUT); assert_off();
    reset_case(); assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_OK);
    assert(motor_SetUq(INFINITY) == MOTOR_FOC_PARAMETER_ERROR); assert_off();
    reset_case(); ticks = 0xFFFFFFFEUL;
    assert(motor_StartVoltageFOC(0.5f) == MOTOR_FOC_OK);
    advance_control(10); assert(en); /* HAL 毫秒计数溢出仍正常 */
    motor_Stop(); assert_off();
    puts("PASS motor: zero calibration/reuse, 7 pole pairs, voltage ramp/reversal, synchronized CCR, startup failures, magnet/I2C faults, stale-angle latch, tick rollover.");
    return 0;
}
