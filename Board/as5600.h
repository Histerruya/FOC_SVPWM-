#ifndef AS5600_H
#define AS5600_H

#include "stm32f1xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

HAL_StatusTypeDef AS5600_ReadRawAngle(uint16_t *raw);
HAL_StatusTypeDef AS5600_ReadStatus(uint8_t *status);

HAL_StatusTypeDef AS5600_CheckMagnet(void);

#ifdef __cplusplus
}
#endif

#endif /* AS5600_H */
