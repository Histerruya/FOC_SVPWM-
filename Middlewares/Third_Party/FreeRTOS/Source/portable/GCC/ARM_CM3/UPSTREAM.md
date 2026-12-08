# FreeRTOS GCC Cortex-M3 移植层来源

本工程原有内核 `include/task.h` 声明版本为 **V10.3.1**。
此目录新增与该版本匹配的官方 GCC ARM_CM3 移植层，不改变原有 RVDS 移植层。
Keil ARMCC5 仍使用 `portable/RVDS/ARM_CM3`，GCC 使用本目录。

上游仓库：https://github.com/FreeRTOS/FreeRTOS-Kernel

固定标签：`V10.3.1-kernel-only`。
以下文件按下载内容原样保留，包括源文件中的版权与 MIT 许可声明；
`LICENSE.upstream` 是该标签下 `LICENSE` 的副本。

| 文件 | SHA-256 | 原始下载地址 |
| --- | --- | --- |
| `port.c` | `fbdc8ab0f82793fc6743b8039b15dbb4ce8c7f697a15177b32a79b8b2250f390` | https://raw.githubusercontent.com/FreeRTOS/FreeRTOS-Kernel/V10.3.1-kernel-only/portable/GCC/ARM_CM3/port.c |
| `portmacro.h` | `20067b41ce99477f37cd9354db0387daae1520f00d59029875ad751c8807d6d5` | https://raw.githubusercontent.com/FreeRTOS/FreeRTOS-Kernel/V10.3.1-kernel-only/portable/GCC/ARM_CM3/portmacro.h |
| `LICENSE.upstream` | `a74efb143c66527cdb7a96461fc4e9652cbd33700bd2a129a0407e31ae03084a` | https://raw.githubusercontent.com/FreeRTOS/FreeRTOS-Kernel/V10.3.1-kernel-only/LICENSE |
