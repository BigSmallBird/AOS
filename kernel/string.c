/*
 * kernel/string.c — 内核自己的一小份内存/字符串函数
 *
 * 为什么需要：
 *   编译参数是 -ffreestanding -fno-builtin，但 GCC / Clang 在 -O2 下
 *   仍可能把清零或复制循环识别成对 memset / memcpy / memmove 的调用。
 *   内核不链接 libc，如果目标文件里出现这些未定义符号，GNU ld 会直接
 *   报 "undefined reference to memset"。这里提供最小实现作为兜底。
 *
 * 只在编译器确实生成调用时才会被执行；行为按 SysV AMD64 ABI：
 *   RDI = dst, RSI = src/c, RDX = n，返回值放 RAX。
 */
#include <stdint.h>

void *memset(void *dst, int c, unsigned long n)
{
    uint8_t *d = (uint8_t *)dst;
    uint8_t v = (uint8_t)c;

    while (n--) {
        *d++ = v;
    }
    return dst;
}

void *memcpy(void *dst, const void *src, unsigned long n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

void *memmove(void *dst, const void *src, unsigned long n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if (d == s || n == 0) {
        return dst;
    }
    if (d < s) {
        while (n--) {
            *d++ = *s++;
        }
    } else {
        d += n;
        s += n;
        while (n--) {
            *--d = *--s;
        }
    }
    return dst;
}

int memcmp(const void *a, const void *b, unsigned long n)
{
    const uint8_t *p = (const uint8_t *)a;
    const uint8_t *q = (const uint8_t *)b;

    while (n--) {
        if (*p != *q) {
            return (int)*p - (int)*q;
        }
        p++;
        q++;
    }
    return 0;
}
