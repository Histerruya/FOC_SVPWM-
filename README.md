# FOC_SVPWM-

基于 STM32F103C8T6、HAL、FreeRTOS 和 AS5600 的电压模式 FOC + SVPWM 工程，默认电机为 7 极对。

控制流程：读取 AS5600 机械角度 → 根据零位、方向和极对数计算电角度 → 将目标 Uq 缓升到设定值（Ud = 0）→ 逆 Park 变换 → SVPWM → 更新三路 PWM。

本工程没有速度 PI 或电流闭环。Uq 的单位是伏特，不是转/分钟；实际转速随负载变化。上电完成初始化后会尝试驱动电机，电压限幅不等于电流限幅。

## 工程结构

| 目录或文件 | 用途 |
| --- | --- |
| Board/motor.c、motor.h | 电机状态、零位标定、电角度计算、电压缓升、故障停机及主要参数 |
| Board/voltage_foc.c | 逆 Park 和 SVPWM 数学实现 |
| Board/as5600.c | AS5600 读取和磁场状态检测 |
| Core/Src/freertos.c | 电机控制任务和低优先级串口监视任务 |
| Core | HAL 外设初始化、启动主流程及中断处理 |
| Drivers、Middlewares | HAL、CMSIS 和 FreeRTOS 依赖及原有许可文件 |
| MDK-ARM/FOC.uvprojx | Keil 工程入口 |
| GCC | GNU Arm 构建入口和链接脚本 |
| tests | 使用模拟外设的主机测试 |
| Firmware | 本次从当前源码生成的 HEX/BIN |
| FOC.ioc | STM32CubeMX 配置 |

## 硬件连接

| 功能 | STM32 引脚 |
| --- | --- |
| 三相驱动 PWM U / V / W | PA6 / PA7 / PB0（TIM3 CH1 / CH2 / CH3） |
| 驱动使能 EN | PB5，高电平使能 |
| AS5600 SCL / SDA | PB6 / PB7（I2C1） |
| 调试串口 TX / RX | PA9 / PA10（USART1，115200，8N1） |

PWM 应连接三相驱动器的逻辑输入，电机相线连接驱动器输出。各模块共地，12 V 是驱动侧母线电压，不能接到 STM32 或 AS5600 的逻辑供电引脚。具体驱动器的输入接口、电平和使能极性需要与上述配置一致。

## 参数设置

参数集中在 Board/motor.h，当前源码值如下：

| 参数 | 当前值 | 含义 |
| --- | --- | --- |
| MOTOR_POLE_PAIRS | 7 | 实际极对数 |
| MOTOR_ENCODER_DIRECTION | +1 | 编码器与相序的方向关系 |
| MOTOR_BUS_VOLTAGE_V | 12.0 | 实际直流母线电压，用于 SVPWM 计算 |
| MOTOR_FOC_START_UQ_V | 0.80 | 启动后的目标 q 轴电压 |
| MOTOR_FOC_UQ_LIMIT_V | 1.00 | 正负 Uq 的绝对值上限 |
| MOTOR_FOC_UQ_RAMP_V_PER_S | 1.00 | 每秒允许的电压变化量 |
| MOTOR_CONTROL_PERIOD_MS | 2 | 控制任务周期，单位 ms |
| MOTOR_SENSOR_TIMEOUT_MS | 10 | 角度更新超时阈值，单位 ms |
| MOTOR_SAVED_ZERO_RAW | 896 | 原设备标定得到的机械零位原始值 |

896 是原设备的标定结果，新电机或改变编码器/磁铁/相线安装关系后不能直接照搬。需要重新标定时，将 MOTOR_SAVED_ZERO_RAW 改为 -1，重新编译。极对数和方向也必须匹配实际硬件。

若只是调整当前电压模式的驱动力，修改 MOTOR_FOC_START_UQ_V；超过限幅会被截断。12 V 额定电机并不表示 Uq 可以直接设为 12 V。要指定并维持某个 RPM，需要另行实现测速和速度闭环。

部分学习注释仍提及旧的 0.5 V，以 motor.h 中的宏定义为准。

## 编译和烧录

### Keil 5

1. 打开 MDK-ARM/FOC.uvprojx。
2. 使用 ARM Compiler 5（本次验证版本 V5.06 update 5，build 528），安装 STM32F1 对应器件支持包。
3. 选择 FOC 目标并编译，通过 ST-Link 烧录。

重新编译的 HEX 位于 MDK-ARM/FOC/。Firmware 中提供本次发布时的固件快照；之后修改源码需要重新编译。

HEX 自带地址；BIN 烧录起始地址为 0x08000000。该工程为独立固件，无 Bootloader 偏移。

### GNU Arm

安装 GNU Make 和 Arm GNU Toolchain，在支持 mkdir -p 等命令的 shell 中，从根目录运行：

~~~sh
make -C GCC
~~~

工具链不在 PATH 时可传入 PREFIX=/工具链/bin/arm-none-eabi-。输出位于 GCC/build/。GCC/验证说明.txt 是原工程的历史记录，本次发布未重新执行 GNU Arm 编译。

### 主机测试

需要 Python 3 和宿主机 GCC：

~~~sh
python tests/run_host_tests.py
~~~

默认使用 UBSan；编译器不支持时可使用 --no-sanitize。测试使用模拟外设，不驱动真实电机；本次发布未重新执行主机测试。

## 本次发布验证（2026-12-08）

- 在独立发布副本上使用 Keil ARM Compiler 5 完整编译：0 errors、0 warnings。
- Code = 24552，RO-data = 516，RW-data = 172，ZI-data = 12900 字节。
- Firmware 中的 HEX/BIN 均由本次构建生成，BIN 大小 25240 字节，目标 Uq 为 0.80 V。
- 本次发布过程没有连接硬件进行运行验证。
- 原始学习目录的源文件和注释保持不变；仓库排除了编译缓存与个人 IDE 状态。

SHA-256：

~~~text
6fd1c9766ee6b5d26cbf373ffe83717ee873b04c7cba811169bf47ac681a9fe0  FOC_Voltage_SVPWM_7PP.bin
36a5d5d0ab57120b03147a272f4946db1f25b38f8cb9d7c3e2ab0caa020e25cb  FOC_Voltage_SVPWM_7PP.hex
~~~

## 第三方组件

HAL、CMSIS 和 FreeRTOS 保留其原有版权声明与许可文件；分别位于 Drivers 和 Middlewares 下。
