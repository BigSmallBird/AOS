#ifndef MM_VMM_H
#define MM_VMM_H

#include "boot_info.h"

/*
 * 建立内核自己的页表并切换 CR3。
 * 恒等映射 0..4GiB（2MB 大页），帧缓冲区间标记为 UC。
 */
void vmm_init(const struct boot_info *bi);

#endif
