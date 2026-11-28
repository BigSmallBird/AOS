#ifndef DRIVERS_FBCON_H
#define DRIVERS_FBCON_H

#include "boot_info.h"

/* 初始化帧缓冲文字控制台；bi 里的 fb_addr 为 0 时直接返回 */
void fbcon_init(const struct boot_info *bi);

/* 输出一个字符（\n 换行、\r 回车、\b 退格、其余按字模绘制） */
void fbcon_putc(char c);

/* 清屏，光标回到左上角 */
void fbcon_clear(void);

/* 初始化成功返回 1，否则 0 */
int fbcon_ready(void);

#endif
