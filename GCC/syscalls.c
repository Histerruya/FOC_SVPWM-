/*
 * GCC/newlib 的最小系统调用适配，不加入 Keil 工程。
 * 本文件不改变外设或控制算法；串口仍使用原 usart.c 中的 fputc。
 * 不使用半主机，脱离调试器也可运行。
 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include "main.h"

extern char __HeapBase;
extern char __HeapLimit;

/* newlib 的小堆独立于 FreeRTOS heap_4；上限由链接脚本硬性限制。 */
void *_sbrk(ptrdiff_t increment)
{
    static uintptr_t heap_end;
    const uintptr_t base = (uintptr_t)&__HeapBase;
    const uintptr_t limit = (uintptr_t)&__HeapLimit;
    uintptr_t previous;

    if (heap_end == 0U) {
        heap_end = base;
    }
    previous = heap_end;
    if (increment >= 0) {
        if ((uintptr_t)increment > limit - heap_end) {
            errno = ENOMEM;
            return (void *)-1;
        }
        heap_end += (uintptr_t)increment;
    } else {
        /* 避免对 PTRDIFF_MIN 直接求负数导致有符号溢出。 */
        uintptr_t decrease = (uintptr_t)(-(increment + 1)) + 1U;
        if (decrease > heap_end - base) {
            errno = ENOMEM;
            return (void *)-1;
        }
        heap_end -= decrease;
    }
    return (void *)previous;
}

/* printf/puts 的底层接口；只能在任务中使用，不能在 PWM 中断内使用。 */
int _write(int fd, char *buffer, int length)
{
    int i;
    if ((fd != 1 && fd != 2) || length < 0) {
        errno = EBADF;
        return -1;
    }
    for (i = 0; i < length; ++i) {
        if (fputc((unsigned char)buffer[i], stdout) == EOF) {
            return i != 0 ? i : -1;
        }
    }
    return length;
}

/* 本测试程序未使用标准输入，不占用串口接收。 */
int _read(int fd, char *buffer, int length)
{
    (void)fd;
    (void)buffer;
    (void)length;
    errno = ENOSYS;
    return -1;
}

int _close(int fd)
{
    (void)fd;
    errno = EBADF;
    return -1;
}

int _fstat(int fd, struct stat *status)
{
    if (fd < 0 || fd > 2) {
        errno = EBADF;
        return -1;
    }
    status->st_mode = S_IFCHR;
    return 0;
}

int _isatty(int fd)
{
    if (fd >= 0 && fd <= 2) {
        return 1;
    }
    errno = EBADF;
    return 0;
}

int _lseek(int fd, int offset, int whence)
{
    (void)fd;
    (void)offset;
    (void)whence;
    errno = ESPIPE;
    return -1;
}

int _getpid(void) { return 1; }

int _kill(int pid, int signal)
{
    (void)pid;
    (void)signal;
    errno = EINVAL;
    return -1;
}

/* 正常应用不会退出。异常退出转入工程统一错误处理。 */
__attribute__((noreturn)) void _exit(int status)
{
    (void)status;
    Error_Handler();
    for (;;) { }
}

/* -nostartfiles 下仍允许 __libc_init_array 调用空的 C 初始化入口。 */
void _init(void) { }
void _fini(void) { }
