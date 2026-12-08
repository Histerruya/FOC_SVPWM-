/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include "tim.h"
#include "motor.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
/* 控制任务优先级高于打印任务，避免阻塞串口发送拖慢角度更新。 */
static osThreadId_t monitorTaskHandle;
static const osThreadAttr_t monitorTask_attributes = {
  .name = "motorMonitor",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityLow,
};

/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 384 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
static void StartMonitorTask(void *argument);

/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  monitorTaskHandle = osThreadNew(StartMonitorTask, NULL, &monitorTask_attributes);
  if (defaultTaskHandle == NULL || monitorTaskHandle == NULL)
  {
    Error_Handler();
  }
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  MotorFocStatus result;
  TickType_t last_wake;
  (void)argument;

  motor_Init(); /* 这里只初始化，EN 仍然关闭。 */
  printf("Voltage FOC + SVPWM start: pp=%u, zero=%ld, target_mV=%ld\r\n",
         (unsigned int)MOTOR_POLE_PAIRS, (long)MOTOR_SAVED_ZERO_RAW,
         (long)(MOTOR_FOC_START_UQ_V * 1000.0f));

  /* 默认复用 896 零位，传感器有效后启动 PWM，并从 0 V 缓升到 0.5 V。
   * 此版本上电会尝试转动，目标是电压 Uq，不是目标转速。 */
  result = motor_StartVoltageFOC(MOTOR_FOC_START_UQ_V);//0.5
  last_wake = xTaskGetTickCount();
  for (;;)
  {
    if (result == MOTOR_FOC_OK)
    {
      result = motor_VoltageFOCUpdate();
    }
    /* 故障后 result 不再为 OK，保持停机；排除原因后复位再启动。
     * 固定周期调度，避免把“执行耗时 + osDelay”误当成控制周期。 */
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(MOTOR_CONTROL_PERIOD_MS));
  }
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
static void StartMonitorTask(void *argument)
{
  MotorTelemetry data;
  uint32_t angle_mdeg;
  int32_t uq_mv;
  (void)argument;

  for (;;)
  {
    /* 独立低优先级任务每 500 ms 打印，控制任务中没有 printf。 */
    osDelay(500U);
    motor_GetTelemetry(&data);
    angle_mdeg = (uint32_t)(data.electrical_angle_rad * (360000.0f / 6.28318530718f));
    uq_mv = (int32_t)(data.uq_applied_v * 1000.0f);
    printf("run=%u fault=%u raw=%u elec_mdeg=%lu uq_mV=%ld ccr=%u,%u,%u sat=%u\r\n",
           (unsigned int)data.running, (unsigned int)data.fault,
           (unsigned int)data.raw, (unsigned long)angle_mdeg, (long)uq_mv,
           (unsigned int)data.ccr_u, (unsigned int)data.ccr_v,
           (unsigned int)data.ccr_w, (unsigned int)data.saturated);
  }
}


/* USER CODE END Application */

