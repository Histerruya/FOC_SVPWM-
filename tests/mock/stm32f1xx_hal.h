#ifndef MOCK_HAL_H
#define MOCK_HAL_H
#include <stdint.h>
#include <stddef.h>
typedef enum { HAL_OK=0, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET=0, GPIO_PIN_SET=1 } GPIO_PinState;
typedef struct { uint32_t CR1; uint32_t CCR[3]; uint32_t CNT; uint32_t ARR; uint32_t CCMR1; uint32_t CCMR2; } TIM_TypeDef;
typedef struct { TIM_TypeDef *Instance; } TIM_HandleTypeDef;
typedef struct { unsigned unused; } I2C_HandleTypeDef;
#define I2C_MEMADD_SIZE_8BIT 1U
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *, uint16_t, uint16_t, uint16_t, uint8_t *, uint16_t, uint32_t);
#define GPIOB ((void *)0xB)
#define GPIO_PIN_5 0x20U
#define TIM_CHANNEL_1 0U
#define TIM_CHANNEL_2 1U
#define TIM_CHANNEL_3 2U
#define TIM_FLAG_UPDATE 1U
#define TIM_EVENTSOURCE_UPDATE 1U
#define TIM_CR1_UDIS 2U
#define TIM2_IRQn 28
#define SET_BIT(REG, BIT) ((REG)|=(BIT))
#define CLEAR_BIT(REG, BIT) ((REG)&=~(BIT))
#define __HAL_TIM_SET_COMPARE(H,C,V) mock_set_compare((H),(C),(V))
#define __HAL_TIM_CLEAR_FLAG(H,F) mock_clear_flag((H),(F))
#define __HAL_TIM_SET_COUNTER(H,V) ((H)->Instance->CNT=(V))
#define __HAL_TIM_GET_AUTORELOAD(H) ((H)->Instance->ARR)
#define __HAL_TIM_ENABLE_OCxPRELOAD(H,C) ((H)->Instance->CCMR1 |= (1UL << (C)))
uint32_t HAL_GetTick(void);
void mock_set_compare(TIM_HandleTypeDef *, uint32_t, uint32_t);
void mock_clear_flag(TIM_HandleTypeDef *, uint32_t);
void HAL_GPIO_WritePin(void *, uint16_t, GPIO_PinState);
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *);
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_TIM_GenerateEvent(TIM_HandleTypeDef *, uint32_t);
void HAL_NVIC_ClearPendingIRQ(int);
#endif
