#include <assert.h>
#include <stdio.h>
#include "as5600.h"
#include "i2c.h"

I2C_HandleTypeDef hi2c1;
static HAL_StatusTypeDef next_result;
static uint8_t bytes[2];
static uint16_t last_reg, last_size;
static unsigned calls;

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t addr,
    uint16_t reg, uint16_t address_size, uint8_t *data, uint16_t size, uint32_t timeout)
{
    assert(h == &hi2c1 && addr == (0x36U << 1));
    assert(address_size == I2C_MEMADD_SIZE_8BIT && timeout == 20U);
    assert(size == 1U || size == 2U);
    calls++;
    last_reg=reg; last_size=size;
    /* Deliberately touch the receive buffer even when a transfer fails. */
    data[0]=bytes[0];
    if (size == 2U) data[1]=bytes[1];
    return next_result;
}

int main(void)
{
    uint16_t raw=1234U;
    uint8_t status=0x55U;
    next_result=HAL_OK; bytes[0]=0xABU; bytes[1]=0xCDU;
    assert(AS5600_ReadRawAngle(&raw)==HAL_OK && raw==0xBCDU);
    assert(last_reg==0x0CU && last_size==2U);
    next_result=HAL_TIMEOUT;
    assert(AS5600_ReadRawAngle(&raw)==HAL_TIMEOUT && raw==0xBCDU);
    next_result=HAL_BUSY;
    assert(AS5600_ReadStatus(&status)==HAL_BUSY && status==0x55U);
    next_result=HAL_OK; bytes[0]=0x20U;
    assert(AS5600_ReadStatus(&status)==HAL_OK && status==0x20U);
    assert(last_reg==0x0BU && last_size==1U);
    assert(AS5600_CheckMagnet()==HAL_OK);
    bytes[0]=0x00U; assert(AS5600_CheckMagnet()==HAL_ERROR);
    bytes[0]=0x30U; assert(AS5600_CheckMagnet()==HAL_ERROR);
    bytes[0]=0x28U; assert(AS5600_CheckMagnet()==HAL_ERROR);
    bytes[0]=0x27U; assert(AS5600_CheckMagnet()==HAL_OK);
    next_result=HAL_TIMEOUT; assert(AS5600_CheckMagnet()==HAL_TIMEOUT);
    unsigned old_calls=calls;
    assert(AS5600_ReadRawAngle(NULL)==HAL_ERROR);
    assert(AS5600_ReadStatus(NULL)==HAL_ERROR);
    assert(calls==old_calls);
    puts("PASS AS5600: raw decoding, address/registers, error preservation, magnet flags, null pointers.");
    return 0;
}
