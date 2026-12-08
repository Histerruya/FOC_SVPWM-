#include "as5600.h"
#include "i2c.h"

#define AS5600_ADDRESS       (0x36U << 1)
#define AS5600_REG_STATUS    0x0BU
#define AS5600_REG_RAW_ANGLE 0x0CU
#define AS5600_TIMEOUT_MS    20U

HAL_StatusTypeDef AS5600_ReadRawAngle(uint16_t *raw)//读取原始角度，标定程序使用读取机械角度把读取到的机械角度复制给*raw
{
    uint8_t data[2];
    HAL_StatusTypeDef result;//枚举

    if (raw == NULL)
    {
        return HAL_ERROR;
    }

    /* 连续读取原始角度的高、低字节，不修改芯片的零点寄存器。 */
    result = HAL_I2C_Mem_Read(&hi2c1, AS5600_ADDRESS,
                              AS5600_REG_RAW_ANGLE, I2C_MEMADD_SIZE_8BIT,
                              data, 2U, AS5600_TIMEOUT_MS);//返回值HAL_StatusTypeDef类型
    if (result == HAL_OK)
    {
        *raw = (uint16_t)((((uint16_t)data[0] << 8) | data[1]) & 0x0FFFU);//原始角度是12位数据
    }
    return result;
}

HAL_StatusTypeDef AS5600_ReadStatus(uint8_t *status)//磁场是否正常将读取到的存如*status
{
    uint8_t data;
    HAL_StatusTypeDef result;

    if (status == NULL)
    {
        return HAL_ERROR;
    }

    result = HAL_I2C_Mem_Read(&hi2c1, AS5600_ADDRESS,
                              AS5600_REG_STATUS, I2C_MEMADD_SIZE_8BIT,
                              &data, 1U, AS5600_TIMEOUT_MS);
    if (result == HAL_OK)
    {
        *status = data;
    }
    return result;
}

HAL_StatusTypeDef AS5600_CheckMagnet(void)//判断磁场是否正确
{
    uint8_t status;
    HAL_StatusTypeDef result = AS5600_ReadStatus(&status);

    if (result != HAL_OK)
    {
        return result;
    }

    /* MD(bit5)=1：有磁铁；ML(bit4)、MH(bit3)=0：磁场不过弱、不过强。 */
    return ((status & 0x38U) == 0x20U) ? HAL_OK : HAL_ERROR;//三目运算符
}
