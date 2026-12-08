#include "motor.h"
#include "voltage_foc.h"
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"
#include "tim.h"
#include "as5600.h"
#include <math.h>
#include <stddef.h>

/* TIM3：72 MHz / 3600 = 20 kHz，沿用原来的边沿对齐 PWM。
 * SVPWM 负责计算占空比；载波对齐方式和电压调制算法是不同概念。
 * 这里没有把定时器改成中心对齐，原来的 ARR=3599 仍然有效。 */
#define MOTOR_PWM_COUNTS  3600U
#define MOTOR_PWM_CENTER  1800U
#define MOTOR_PWM_MARGIN  100U

volatile uint16_t motor_zero_raw = 0U;
volatile uint8_t motor_zero_valid = 0U;
volatile MotorTelemetry motor_telemetry;

/* 仅更新时间戳，不依靠程序累加 phase 来制造旋转角度。 */
static volatile uint32_t last_valid_sample_ms;
static uint32_t last_control_ms;
static MotorAlignStatus motor_read_checked(uint16_t *raw);

void motor_GetTelemetry(MotorTelemetry *out)
{
    if (out != NULL)
    {
        taskENTER_CRITICAL();//freertos
        *out = motor_telemetry;//把内容结构体存入out地址
        taskEXIT_CRITICAL();
    }
}

/* 先关闭驱动 EN，即使随后停止定时器，也不会继续给电机通电。 */
void motor_Stop(void)
{
    taskENTER_CRITICAL();
    motor_telemetry.running = 0U;//停止
    motor_telemetry.uq_applied_v = 0.0f;
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_RESET);//关闭EN
    taskEXIT_CRITICAL();
    (void)HAL_TIM_Base_Stop_IT(&htim2);
    __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);
    HAL_NVIC_ClearPendingIRQ(TIM2_IRQn);
    (void)HAL_TIM_PWM_Stop(&htim3, TIM_CHANNEL_1);
    (void)HAL_TIM_PWM_Stop(&htim3, TIM_CHANNEL_2);
    (void)HAL_TIM_PWM_Stop(&htim3, TIM_CHANNEL_3);
}

static MotorFocStatus motor_fail(MotorFocStatus reason)//保留第一个出现的故障
{
    /* 保留最先发生的故障，例如 I2C 阻塞期间监视器已经报了超时。 */
    taskENTER_CRITICAL();
    if (motor_telemetry.fault == MOTOR_FOC_OK)
    {
        motor_telemetry.fault = reason;
    }
    taskEXIT_CRITICAL();
    motor_Stop();
    return motor_telemetry.fault;
}

void motor_Init(void)
{
    MotorTelemetry empty = {0};//
    motor_Stop();
    taskENTER_CRITICAL();
    motor_telemetry = empty;
    motor_zero_valid = 0U;//电角度0位无效
    last_valid_sample_ms = HAL_GetTick();//判断距离上次有效角度采样过去多久，超时就停机
    last_control_ms = last_valid_sample_ms;//	计算两次控制更新之间的时间，用于限制 Uq 的变化速度
    taskEXIT_CRITICAL();
}

/* TIM2 现在是 1 kHz 角度更新监视器，不在这里读 I2C 或计算 sin/cos。
 * 即使控制任务卡在 HAL_I2C_Mem_Read，TIM2 也能独立拉低 EN。
 * 这里只关 EN 并锁存故障，任务返回后再通过 motor_Stop 清理 PWM。 */
void motor_update(void)
{
    if (motor_telemetry.running != 0U &&
        (uint32_t)(HAL_GetTick() - last_valid_sample_ms) > MOTOR_SENSOR_TIMEOUT_MS)
    {
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_RESET);
        motor_telemetry.running = 0U;
        motor_telemetry.uq_applied_v = 0.0f;
        motor_telemetry.fault = MOTOR_FOC_SENSOR_TIMEOUT;
    }
}

static HAL_StatusTypeDef motor_prepare_pwm(void)
{
    motor_Stop();
    if (__HAL_TIM_GET_AUTORELOAD(&htim3) != MOTOR_PWM_COUNTS - 1U)//arr=3600-1
    {
        return HAL_ERROR;
    }

    /* CCR 预装载：三路新数值在同一个 PWM 更新边界生效。 */
    __HAL_TIM_ENABLE_OCxPRELOAD(&htim3, TIM_CHANNEL_1);//开启 TIM3 三个通道的 CCR 预装载功能
    __HAL_TIM_ENABLE_OCxPRELOAD(&htim3, TIM_CHANNEL_2);
    __HAL_TIM_ENABLE_OCxPRELOAD(&htim3, TIM_CHANNEL_3);
    CLEAR_BIT(htim3.Instance->CR1, TIM_CR1_UDIS);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, MOTOR_PWM_CENTER);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, MOTOR_PWM_CENTER);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, MOTOR_PWM_CENTER);
    __HAL_TIM_SET_COUNTER(&htim3, 0U);//计数器清零
    if (HAL_TIM_GenerateEvent(&htim3, TIM_EVENTSOURCE_UPDATE) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2) != HAL_OK ||
        HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK)
    {
        motor_Stop();
        return HAL_ERROR;
    }
    return HAL_OK;
}

MotorFocStatus motor_SetUq(float uq_target_v)//目标uq//#define MOTOR_FOC_UQ_LIMIT_V 1.00f
{
    if (!isfinite(uq_target_v))
    {
        return motor_fail(MOTOR_FOC_PARAMETER_ERROR);
    }
    if (uq_target_v > MOTOR_FOC_UQ_LIMIT_V) { uq_target_v = MOTOR_FOC_UQ_LIMIT_V; }
    if (uq_target_v < -MOTOR_FOC_UQ_LIMIT_V) { uq_target_v = -MOTOR_FOC_UQ_LIMIT_V; }
    taskENTER_CRITICAL();
    motor_telemetry.uq_target_v = uq_target_v;//把uq保存在结构体中
    taskEXIT_CRITICAL();
    return MOTOR_FOC_OK;
}

static MotorFocStatus align_to_foc_error(MotorAlignStatus status)
{
    if (status == MOTOR_ALIGN_I2C_ERROR) { return MOTOR_FOC_I2C_ERROR; }
    if (status == MOTOR_ALIGN_MAGNET_ERROR) { return MOTOR_FOC_MAGNET_ERROR; }
    if (status == MOTOR_ALIGN_PWM_ERROR) { return MOTOR_FOC_PWM_ERROR; }
    return MOTOR_FOC_ZERO_ERROR;
}

MotorFocStatus motor_StartVoltageFOC(float uq_target_v)//0.5
{
    MotorAlignStatus align_status;//故障返回值
    uint16_t raw;//机械角度
    float theta;//电角度
    uint32_t now; //当前系统时间
    HAL_StatusTypeDef timer_status;//HAL库的枚举

    motor_Stop();
    motor_telemetry.fault = MOTOR_FOC_OK;//初始故障代码为ok后续出现真正故障覆盖ok
    if (!isfinite(uq_target_v) || !isfinite(MOTOR_BUS_VOLTAGE_V) ||
        MOTOR_BUS_VOLTAGE_V <= 0.0f || !isfinite(MOTOR_FOC_UQ_LIMIT_V) ||
        MOTOR_FOC_UQ_LIMIT_V <= 0.0f || !isfinite(MOTOR_FOC_UQ_RAMP_V_PER_S) ||
        MOTOR_FOC_UQ_RAMP_V_PER_S <= 0.0f)
    {
        return motor_fail(MOTOR_FOC_PARAMETER_ERROR);
    }

    /* 默认检查传感器后复用 896，不重复通电标定。
     * 只有 MOTOR_SAVED_ZERO_RAW=-1 时，才执行已有的固定磁场标定。 */
    align_status = motor_AlignAS5600Once();
    if (align_status != MOTOR_ALIGN_OK)
    {
        return motor_fail(align_to_foc_error(align_status));
    }
    align_status = motor_read_checked(&raw);//电角度存入raw地址
    if (align_status != MOTOR_ALIGN_OK)
    {
        return motor_fail(align_to_foc_error(align_status));
    }
    if (!motor_ElectricalAngleRad(raw, MOTOR_POLE_PAIRS,
                                 MOTOR_ENCODER_DIRECTION, &theta))//计算电角度存入theta
    {
        return motor_fail(MOTOR_FOC_ZERO_ERROR);
    }
    if (motor_prepare_pwm() != HAL_OK)//准备pwm驱动
    {
        return motor_fail(MOTOR_FOC_PWM_ERROR);
    }
    (void)motor_SetUq(uq_target_v);//设置uq
    now = HAL_GetTick();
    __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);
    __HAL_TIM_SET_COUNTER(&htim2, 0U);//把 TIM2 当前的计数值设置为 0
    taskENTER_CRITICAL();
    last_valid_sample_ms = now;
    last_control_ms = now;
    motor_telemetry.raw = raw;
    motor_telemetry.electrical_angle_rad = theta;
    motor_telemetry.uq_applied_v = 0.0f;
    motor_telemetry.ccr_u = MOTOR_PWM_CENTER;
    motor_telemetry.ccr_v = MOTOR_PWM_CENTER;
    motor_telemetry.ccr_w = MOTOR_PWM_CENTER;
    motor_telemetry.saturated = 0U;
    motor_telemetry.running = 1U;
    timer_status = HAL_TIM_Base_Start_IT(&htim2);
    if (timer_status == HAL_OK)
    {
        /* 三路 PWM 都成功启动并且传感器有效后，最后才打开 EN。 */
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_SET);
    }
    taskEXIT_CRITICAL();
    if (timer_status != HAL_OK)
    {
        return motor_fail(MOTOR_FOC_PWM_ERROR);
    }
    return MOTOR_FOC_OK;
}

/* 每 2 ms 在 FreeRTOS 控制任务中调用一次。
 * raw -> theta_e -> Ud/Uq -> 逆 Park -> SVPWM -> TIM3 CCR。 */
MotorFocStatus motor_VoltageFOCUpdate(void)
{
    MotorAlignStatus sensor_status;
    uint16_t raw;//机械角度
    uint32_t sample_start, now;//现在时间
    float theta, uq, target, step, alpha, beta;
	FocPwm pwm;

    if (motor_telemetry.fault != MOTOR_FOC_OK)
    {
        return motor_fail(motor_telemetry.fault);
    }
    if (motor_telemetry.running == 0U) { return MOTOR_FOC_NOT_RUNNING; }
    sample_start = HAL_GetTick();//获取现在时间
    if ((uint32_t)(sample_start - last_valid_sample_ms) > MOTOR_SENSOR_TIMEOUT_MS)
    {
        return motor_fail(MOTOR_FOC_SENSOR_TIMEOUT);
    }

    /* 100 kHz I2C，保留现有的状态/原始角度分开读取方式。
     * 总线或磁场异常时不沿用旧角度继续驱动。 */
    sensor_status = motor_read_checked(&raw);
    if (sensor_status != MOTOR_ALIGN_OK)
    {
        return motor_fail(align_to_foc_error(sensor_status));
    }
    if (!motor_ElectricalAngleRad(raw, MOTOR_POLE_PAIRS,
                                 MOTOR_ENCODER_DIRECTION, &theta))//电角度
    {
        return motor_fail(MOTOR_FOC_ZERO_ERROR);
    }
    now = HAL_GetTick();
    uq = motor_telemetry.uq_applied_v;//实际电压
    target = motor_telemetry.uq_target_v;//目标电压
    step = MOTOR_FOC_UQ_RAMP_V_PER_S * (float)(uint32_t)(now - last_control_ms) * 0.001f;//变化的电压
    if (target > uq + step) { uq += step; }
    else if (target < uq - step) { uq -= step; }
    else { uq = target; }

    /* 电压模式：直接给 Uq，Ud 固定为 0，没有 Id/Iq 反馈和电流 PI。 */
    FOC_InversePark(0.0f, uq, theta, &alpha, &beta);//uq固定等于0帕克逆变换得到alpha, beta
    if (!FOC_SVPWM(alpha, beta, MOTOR_BUS_VOLTAGE_V,
                   MOTOR_PWM_COUNTS, MOTOR_PWM_MARGIN, &pwm))//计算电角度
    {
        return motor_fail(MOTOR_FOC_PARAMETER_ERROR);
    }

    /* I2C 等待/数学计算期间监视中断可能已关闭 EN，必须再次确认。
     * 临界区只保护状态和三路 CCR 提交，不包围 I2C 或 sin/cos。 */
    taskENTER_CRITICAL();
    now = HAL_GetTick();
    if (motor_telemetry.running == 0U || motor_telemetry.fault != MOTOR_FOC_OK ||
        (uint32_t)(now - sample_start) > MOTOR_SENSOR_TIMEOUT_MS)
    {
        taskEXIT_CRITICAL();
        return motor_fail(MOTOR_FOC_SENSOR_TIMEOUT);
    }
    SET_BIT(htim3.Instance->CR1, TIM_CR1_UDIS);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, pwm.u);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, pwm.v);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, pwm.w);
    CLEAR_BIT(htim3.Instance->CR1, TIM_CR1_UDIS);
    last_valid_sample_ms = sample_start;
    last_control_ms = now;
    motor_telemetry.raw = raw;
    motor_telemetry.electrical_angle_rad = theta;
    motor_telemetry.uq_applied_v = uq;
    motor_telemetry.ccr_u = pwm.u;
    motor_telemetry.ccr_v = pwm.v;
    motor_telemetry.ccr_w = pwm.w;
    motor_telemetry.saturated = pwm.saturated;
    taskEXIT_CRITICAL();
    return MOTOR_FOC_OK;
}

/* U正、V/W各负一半，固定正alpha轴，即本程序的电角度0。
 * 旧 SPWM 的 phase=0 在 beta 方向，不能直接拿来当 alpha 零位。
 * 暂停更新事件，使三路CCR预装载值在同一PWM边界生效。 */
#if MOTOR_SAVED_ZERO_RAW < 0 /* 仅在参数为 -1、需要重新标定时编译。 */
static void motor_set_align_pwm(uint16_t amplitude)
{
    /* UDIS=1 不阻止写 CCR，只暂缓预装载值转入实际比较寄存器。 */
    SET_BIT(htim3.Instance->CR1, TIM_CR1_UDIS);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, MOTOR_PWM_CENTER + amplitude);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, MOTOR_PWM_CENTER - amplitude / 2U);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, MOTOR_PWM_CENTER - amplitude / 2U);
    CLEAR_BIT(htim3.Instance->CR1, TIM_CR1_UDIS);
}
#endif

static MotorAlignStatus motor_read_checked(uint16_t *raw)
{
    uint8_t status;
    if (AS5600_ReadStatus(&status) != HAL_OK)
    {
        return MOTOR_ALIGN_I2C_ERROR;
    }
    if ((status & 0x38U) != 0x20U) /* MD=1，ML=0，MH=0 */
    {
        return MOTOR_ALIGN_MAGNET_ERROR;
    }
    if (AS5600_ReadRawAngle(raw) != HAL_OK) /* raw 已经是指针，不再写 &raw。 */
    {
        return MOTOR_ALIGN_I2C_ERROR;
    }
    return MOTOR_ALIGN_OK;
}

MotorAlignStatus motor_AlignAS5600Once(void)
{
    MotorAlignStatus result;
    uint16_t raw;
#if MOTOR_SAVED_ZERO_RAW < 0
    uint16_t anchor;
    uint32_t i;
    int32_t delta;
    int32_t sum = 0;
    int32_t min_delta = 4096;
    int32_t max_delta = -4096;
    int32_t mean;
#endif

    motor_Stop(); /* 标定/复用零位前先断开驱动。 */
    motor_zero_valid = 0U;
    result = motor_read_checked(&raw); /* 同时检查磁场与 I2C 通信。 */
	if (result != MOTOR_ALIGN_OK)
    {
        return result; /* 传感器异常时不使能电机。 */
    }
#if MOTOR_SAVED_ZERO_RAW >= 0
    motor_zero_raw = (uint16_t)MOTOR_SAVED_ZERO_RAW; /* 零电角度对应的机械计数。 */
    motor_zero_valid = 1U;
    return MOTOR_ALIGN_OK;
#else
    if (motor_prepare_pwm() != HAL_OK)
    {
        return MOTOR_ALIGN_PWM_ERROR;
    }
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_SET);

    /* 约200ms缓升幅值；TIM2不启动，磁场方向固定。 */
    for (i = 1U; i <= 20U; ++i)
    {
        motor_set_align_pwm((uint16_t)(MOTOR_ALIGN_PWM_AMPLITUDE * i / 20U));
        osDelay(10U);
        result = motor_read_checked(&raw);
        if (result != MOTOR_ALIGN_OK) { goto finish; }
    }
    /* 等待约600ms，并持续检查通信及磁场。 */
    for (i = 0U; i < 30U; ++i)
    {
        osDelay(20U);
        result = motor_read_checked(&raw);
        if (result != MOTOR_ALIGN_OK) { goto finish; }
    }
    anchor = raw;
    /* 围绕anchor展开后平均，避免4095和0附近的平均值错误。 */
    for (i = 0U; i < 32U; ++i)
    {
        osDelay(5U);
        result = motor_read_checked(&raw);
        if (result != MOTOR_ALIGN_OK) { goto finish; }
        delta = (int32_t)raw - (int32_t)anchor;
        if (delta > 2047) { delta -= 4096; }
        if (delta < -2048) { delta += 4096; }
        sum += delta;
        if (delta < min_delta) { min_delta = delta; } /* 保留采样窗口最小偏移。 */
        if (delta > max_delta) { max_delta = delta; } /* 保留采样窗口最大偏移。 */
    }
    /* 8计数约0.70机械度。稳定不能单独证明轴没有卡死。 */
    if ((max_delta - min_delta) > 8)
    {
        result = MOTOR_ALIGN_NOT_STILL;
        goto finish;
    }
    mean = (int32_t)anchor + sum / 32;
    mean %= 4096;
    if (mean < 0) { mean += 4096; }
    motor_zero_raw = (uint16_t)mean;
    motor_zero_valid = 1U;
    result = MOTOR_ALIGN_OK;
finish:
    motor_Stop(); /* 所有通电后的成功/失败出口均关闭EN和PWM。 */
    return result;
#endif
}

uint8_t motor_ElectricalAngleRad(uint16_t raw, uint8_t pole_pairs,
                               int8_t direction, float *angle_rad)
{
    int32_t counts;
    if (motor_zero_valid == 0U || raw > 4095U || pole_pairs == 0U ||
        (direction != 1 && direction != -1) || angle_rad == NULL)
    {
        return 0U;
    }
    /* 先减机械零位，再乘极对数和方向。原始机械数值每 4096 回绕。
     * 乘 7 后对 4096 取余，等价于电角度在一机械圈内回绕 7 次。 */
    counts = ((int32_t)raw - (int32_t)motor_zero_raw) *
             (int32_t)pole_pairs * (int32_t)direction;
    counts %= 4096;
    if (counts < 0) { counts += 4096; }
    *angle_rad = (float)counts * (6.28318530718f / 4096.0f);
    return 1U;
}

#if MOTOR_ALIGN_PWM_AMPLITUDE == 0 || MOTOR_ALIGN_PWM_AMPLITUDE > 350
#error "MOTOR_ALIGN_PWM_AMPLITUDE must be 1..350 CCR counts"
#endif
#if MOTOR_SAVED_ZERO_RAW < -1 || MOTOR_SAVED_ZERO_RAW > 4095
#error "MOTOR_SAVED_ZERO_RAW must be -1 or 0..4095"
#endif

#if MOTOR_POLE_PAIRS < 1 || MOTOR_POLE_PAIRS > 255
#error "MOTOR_POLE_PAIRS must be 1..255"
#endif
#if MOTOR_ENCODER_DIRECTION != 1 && MOTOR_ENCODER_DIRECTION != -1
#error "MOTOR_ENCODER_DIRECTION must be +1 or -1"
#endif
#if MOTOR_CONTROL_PERIOD_MS < 1 || MOTOR_CONTROL_PERIOD_MS >= MOTOR_SENSOR_TIMEOUT_MS
#error "Control period must be shorter than sensor timeout"
#endif
