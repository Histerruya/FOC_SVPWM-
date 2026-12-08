#ifndef __MOTOR_H
#define __MOTOR_H

#include <stdint.h>

/* ======================= 常用参数：优先看这里 ======================= */
#define MOTOR_POLE_PAIRS              7U       /* 电机极对数，不是磁极总数 */
#define MOTOR_ENCODER_DIRECTION       (+1)     /* 沿用此前编码器/相序方向关系 */
#define MOTOR_BUS_VOLTAGE_V           12.0f    /* 驱动板实际直流母线电压 */
#define MOTOR_FOC_START_UQ_V          0.80f    /* 上电后的目标 q 轴电压 */
#define MOTOR_FOC_UQ_LIMIT_V          1.00f    /* 正负 Uq 均限制在此范围 */
#define MOTOR_FOC_UQ_RAMP_V_PER_S     1.00f    /* 每秒最多改变多少 V，软启动 */
#define MOTOR_CONTROL_PERIOD_MS      2U       /* 500 Hz：读角度并更新电压 */
#define MOTOR_SENSOR_TIMEOUT_MS      10U      /* 角度更新停滞时关闭 EN */

/* 896 是你已经采集的电角度零位对应的机械原始读数。
 * 编码器、磁铁、电机相线位置不变时可复用；断电转动转子不需重标。
 * 需要重新标定时改成 -1；标定完成后程序会继续启动电压 FOC。 */
#ifndef MOTOR_SAVED_ZERO_RAW
#define MOTOR_SAVED_ZERO_RAW          896
#endif
#define MOTOR_ALIGN_PWM_AMPLITUDE     60U

typedef enum {
    MOTOR_ALIGN_OK = 0,
    MOTOR_ALIGN_I2C_ERROR,
    MOTOR_ALIGN_MAGNET_ERROR,
    MOTOR_ALIGN_NOT_STILL,
    MOTOR_ALIGN_PWM_ERROR
} MotorAlignStatus;

/* 串口 fault 数字与下列枚举一致。故障后不会自动重启。 */
typedef enum {
    MOTOR_FOC_OK = 0,
    MOTOR_FOC_I2C_ERROR = 1,
    MOTOR_FOC_MAGNET_ERROR = 2,
    MOTOR_FOC_PWM_ERROR = 3,
    MOTOR_FOC_ZERO_ERROR = 4,
    MOTOR_FOC_PARAMETER_ERROR = 5,
    MOTOR_FOC_SENSOR_TIMEOUT = 6,
    MOTOR_FOC_NOT_RUNNING = 7
} MotorFocStatus;

/* 调试快照：这里记录的是角度、电压指令和 CCR，没有实测电流。 */
typedef struct {
    uint16_t raw;//机械角度原始计数
    uint16_t ccr_u;//IM3 通道1的 U 相 PWM 比较值
    uint16_t ccr_v;//v
    uint16_t ccr_w;//w
    float electrical_angle_rad;//转子电角度
    float uq_target_v;//目标 q 电压
    float uq_applied_v;//当前q电压
    MotorFocStatus fault;//故障代码
    uint8_t running;//运行或停止
    uint8_t saturated;//是否发生调制限幅
} MotorTelemetry;

extern volatile uint16_t motor_zero_raw;
extern volatile uint8_t motor_zero_valid;
extern volatile MotorTelemetry motor_telemetry;

void motor_Init(void);                /* 初始化软件状态，保持 EN=0 */
void motor_Stop(void);                /* 先关闭 EN，再停 PWM 和监视定时器 */
void motor_update(void);              /* TIM2 每 1 ms 调用，只做超时监视 */
MotorAlignStatus motor_AlignAS5600Once(void);

/* 以下接口只能在任务中调用，不能在中断中进行阻塞式 I2C 读取。 */
MotorFocStatus motor_StartVoltageFOC(float uq_target_v);
MotorFocStatus motor_VoltageFOCUpdate(void);
MotorFocStatus motor_SetUq(float uq_target_v);
void motor_GetTelemetry(MotorTelemetry *out);

/* 机械原始计数 -> 去零位、乘方向和极对数 -> [0, 2*pi) 电角度。 */
uint8_t motor_ElectricalAngleRad(uint16_t raw, uint8_t pole_pairs,
                               int8_t direction, float *angle_rad);

#endif
