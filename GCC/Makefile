# STM32F103C8T6 / Arm GNU Toolchain 构建入口。
# 从工程根目录执行：make -C GCC
# 工具链不在 PATH 时：make -C GCC PREFIX=/你的工具链/bin/arm-none-eabi-
# 应用、HAL、CMSIS-RTOS2 与内核源清单和 Keil 工程一致；
# 仅启动汇编、FreeRTOS 移植层和 C 库系统调用采用 GCC 版本。

PREFIX ?= arm-none-eabi-
CC := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE := $(PREFIX)size

TARGET := FOC_Voltage_SVPWM_7PP
BUILD_DIR ?= build
CPU := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft

C_SOURCES := \
 Core/Src/main.c \
 Core/Src/gpio.c \
 Core/Src/i2c.c \
 Core/Src/freertos.c \
 Core/Src/tim.c \
 Core/Src/usart.c \
 Core/Src/stm32f1xx_it.c \
 Core/Src/stm32f1xx_hal_msp.c \
 Core/Src/stm32f1xx_hal_timebase_tim.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio_ex.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_tim.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_tim_ex.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_rcc_ex.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_gpio.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_dma.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_cortex.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_pwr.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_flash_ex.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_exti.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_uart.c \
 Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal_i2c.c \
 Core/Src/system_stm32f1xx.c \
 Middlewares/Third_Party/FreeRTOS/Source/croutine.c \
 Middlewares/Third_Party/FreeRTOS/Source/event_groups.c \
 Middlewares/Third_Party/FreeRTOS/Source/list.c \
 Middlewares/Third_Party/FreeRTOS/Source/queue.c \
 Middlewares/Third_Party/FreeRTOS/Source/stream_buffer.c \
 Middlewares/Third_Party/FreeRTOS/Source/tasks.c \
 Middlewares/Third_Party/FreeRTOS/Source/timers.c \
 Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2/cmsis_os2.c \
 Middlewares/Third_Party/FreeRTOS/Source/portable/MemMang/heap_4.c \
 Middlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM3/port.c \
 Board/motor.c \
 Board/voltage_foc.c \
 Board/as5600.c \
 GCC/syscalls.c

ASM_SOURCES := GCC/startup_stm32f103xb.S
INCLUDE_DIRS := \
 Core/Inc \
 Board \
 Drivers/STM32F1xx_HAL_Driver/Inc \
 Drivers/STM32F1xx_HAL_Driver/Inc/Legacy \
 Drivers/CMSIS/Device/ST/STM32F1xx/Include \
 Drivers/CMSIS/Include \
 Middlewares/Third_Party/FreeRTOS/Source/include \
 Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2 \
 Middlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM3

CPPFLAGS := -DUSE_HAL_DRIVER -DSTM32F103xB $(addprefix -I../,$(INCLUDE_DIRS))
CFLAGS := $(CPU) -std=gnu99 -Os -g3 -Wall -Wextra -Wno-unused-parameter \
 -ffunction-sections -fdata-sections -fno-common -fstack-usage -MMD -MP
ASFLAGS := $(CPU) -g3 -x assembler-with-cpp -MMD -MP
# Cortex-M3 无硬件 FPU；newlib-nano 提供最小 C 库，不使用半主机。
# 当前程序不需要 printf 浮点支持，因此不链接 _printf_float。
LDFLAGS := $(CPU) -nostartfiles --specs=nano.specs \
 -Tstm32f103c8.ld -Wl,--gc-sections \
 -Wl,-z,noexecstack \
 -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref \
 -Wl,--print-memory-usage
LDLIBS := -Wl,--start-group -lc -lm -lgcc -Wl,--end-group
OBJECTS := $(addprefix $(BUILD_DIR)/,$(C_SOURCES:.c=.o)) \
 $(addprefix $(BUILD_DIR)/,$(ASM_SOURCES:.S=.o))

.PHONY: all clean size
all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin size

$(BUILD_DIR)/%.o: ../%.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: ../%.S Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) stm32f103c8.ld Makefile
	$(CC) $(OBJECTS) $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf
	$(OBJCOPY) -O binary $< $@

size: $(BUILD_DIR)/$(TARGET).elf
	$(SIZE) $<

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJECTS:.o=.d)
