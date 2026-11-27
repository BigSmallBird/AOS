# 微型操作系统 — 设计文档 v0.1

> 状态：待评审。评审通过后进入 Phase 0 编码。
> 本文档只描述约定，不包含实现细节。

---

## 1. 目标与边界

### 1.1 课程要求

- 进程调度
- 系统调用
- 磁盘文件系统
- shell 命令
- 虚拟测试
- 打包为可启动 ISO，在 VMware 中运行

### 1.2 运行环境

| 项 | 约定 |
|---|---|
| 目标机器 | Windows 11 宿主机上的 VMware Workstation |
| 架构 | x86_64，长模式 |
| 固件 | UEFI（**Secure Boot 关闭**） |
| CPU | 1 个 vCPU（**不做 SMP**） |
| 内存 | 512 MB 起 |
| 磁盘 | SATA / AHCI |
| 显示 | GOP 帧缓冲（文本模式控制台） |
| 串口 | COM1（调试与自动化测试） |
| 产物 | El Torito UEFI 启动 ISO（platform ID 0xEF） |

### 1.3 明确不做

SMP、USB、网络、UEFI 运行时服务、32 位保护模式阶段、图形界面、完整 POSIX。

### 1.4 开发工作流

- **代码在 macOS 上编写**，不在 macOS 上编译或运行
- 编译、QEMU 测试、ISO 生成全部在 WSL2 (Ubuntu) 中进行
- 同步方式：git 仓库（本地提交后推送到可访问的远端，或直接拷贝目录）

---

## 2. 总体架构

采用**方案 A：PE/COFF 引导程序 + ELF64 内核**。

```
┌─────────────────────────────────────────────┐
│ VMware UEFI 固件                             │
│   加载 \EFI\BOOT\BOOTX64.EFI（PE/COFF）      │
└──────────────────┬──────────────────────────┘
                   ▼
┌─────────────────────────────────────────────┐
│ 引导程序 BOOTX64.EFI                         │
│   - 打开启动卷，读取 \kernel.elf             │
│   - 解析 ELF，加载到内存（支持 ET_EXEC/ET_DYN）│
│   - 构造 boot_info                           │
│   - GetMemoryMap → ExitBootServices          │
│   - cli，RDI = boot_info，跳转               │
└──────────────────┬──────────────────────────┘
                   ▼
┌─────────────────────────────────────────────┐
│ 内核 kernel.elf（ELF64，ET_DYN）              │
│   - 自己的栈 / GDT / TSS / IDT / 页表         │
│   - 物理内存、调度、驱动、文件系统、syscall     │
└─────────────────────────────────────────────┘
```

选择理由：

- 内核是 ELF/SysV ABI，与主流教程和调试工具一致
- 引导程序独立，边界清晰，报告可独立成章
- 引导程序只依赖 UEFI 协议，QEMU(OVMF) 与 VMware 走同一条路径

---

## 3. 启动时序

```
1. 固件初始化，扫描启动卷，加载 BOOTX64.EFI
   （固件按 .reloc 自动重定位该 PE 镜像）

2. 引导程序
   2.1 初始化串口 COM1
   2.2 HandleProtocol(LoadedImage) → DeviceHandle
   2.3 HandleProtocol(DeviceHandle, SimpleFileSystem) → OpenVolume
   2.4 打开 \kernel.elf，GetInfo 取大小，读入内存池
   2.5 解析 ELF
         ET_EXEC → AllocateAddress(p_paddr)
         ET_DYN  → AllocateAnyPages，得到 base，应用重定位
   2.6 查询 GOP，填写帧缓冲参数
   2.7 构造 boot_info（放在内核不会覆盖的内存池中）
   2.8 GetMemoryMap → ExitBootServices（带重试）
   2.9 cli；RDI = boot_info；跳转 e_entry / base+e_entry

3. 内核
   3.1 _start：cli，设置自己的栈，调用 kmain(boot_info)
   3.2 保存 boot_info 副本（内存映射、帧缓冲）
   3.3 建 GDT/TSS、IDT、APIC
   3.4 建立自己的页表（恒等映射内核，用户区另划）
   3.5 初始化物理内存分配器 → 堆 → 调度器 → 驱动 → VFS
   3.6 创建第一个用户进程，进入用户态
```

---

## 4. 引导/内核契约

### 4.1 boot_info

```c
#define BOOT_INFO_MAGIC 0x4D53524F5441554CULL  /* "MSROTAUL" 占位，编码时再定 */

struct boot_info {
    u64 magic;

    /* 固件内存映射（ExitBootServices 前复制，物理地址） */
    u64 mmap_addr;
    u64 mmap_size;          /* 字节数 */
    u64 mmap_desc_size;     /* 每个描述符大小 */
    u32 mmap_desc_ver;
    u32 _pad0;

    /* 帧缓冲 */
    u64 fb_addr;            /* 物理地址 */
    u32 fb_width;
    u32 fb_height;
    u32 fb_pitch;           /* 每行字节数 */
    u32 fb_bpp;             /* 每像素位数 */
    u32 fb_format;          /* 0 = BGRX, 1 = RGBX */
    u32 _pad1;

    /* ACPI */
    u64 rsdp;               /* 物理地址，可能为 0 */

    /* 内核自身 */
    u64 image_base;         /* 内核实际物理加载地址 */
    u64 image_size;

    /* 预留：initrd / 启动卷句柄，Phase 5 再填 */
    u64 initrd_addr;
    u64 initrd_size;
};
```

### 4.2 入口状态

| 项 | 约定 |
|---|---|
| CPU 模式 | 64 位长模式 |
| 分页 | 开启（固件留下的页表） |
| 中断 | **关闭**（引导程序负责 `cli`） |
| 栈 | **不可依赖**，内核第一条指令设置自己的栈 |
| 调用约定 | SysV：`RDI = boot_info *` |
| 返回值 | **不得返回**；返回等于把控制权交还固件 |

### 4.3 责任划分

| 事项 | 引导程序 | 内核 |
|---|---|---|
| 读文件 | ✅ | ❌ |
| 内存分配（固件） | ✅ | ❌ |
| 退出 BootServices | ✅ | ❌ |
| 建页表 | ❌ | ✅ |
| 建 GDT/IDT | ❌ | ✅ |
| 处理中断 | ❌ | ✅ |

### 4.4 硬约束

1. 引导程序的所有 UEFI 调用集中在 `efi/` 目录，内核代码不包含任何 UEFI 头文件
2. 退出 BootServices 后，引导程序不得再触碰任何固件指针
3. 内核入口不得返回
4. `boot_info` 必须位于内核不会覆盖的物理内存中

---

## 5. 引导程序设计

### 5.1 文件

```
efi/
├── efi.h        # 最小 UEFI 定义（结构体偏移必须与规范一致）
├── boot.c       # efi_main：加载、重定位、退出、跳转
└── elf.h        # ELF64 结构与常量
```

### 5.2 ELF 加载算法

```
输入：kernel.elf 内容（内存缓冲）

校验 e_ident / e_machine == 62 / e_type ∈ {ET_EXEC, ET_DYN}

if ET_EXEC:
    for each PT_LOAD:
        AllocateAddress(p_paddr 向下对齐, 页数)
        清零整段
        拷贝 p_filesz 字节
    entry = e_entry

if ET_DYN:
    base = AllocateAnyPages(总大小)，4KB 对齐
    for each PT_LOAD:
        目标 = base + p_vaddr
        清零 p_memsz
        拷贝 p_filesz
    for each R_X86_64_RELATIVE in DT_RELA:
        *(base + r_offset) = base + r_addend
    entry = base + e_entry
```

### 5.3 错误处理

每一步向 COM1 打印一行，失败时打印具体错误并停机：

```
[boot] start
[boot] kernel.elf size=0x...
[boot] ET_DYN base=0x...
[boot] relocations=NN
[boot] fb=0x... 1024x768
[boot] exiting boot services
[boot] jump entry=0x...
```

### 5.4 构建期验证清单

| 检查 | 命令 | 期望 |
|---|---|---|
| PE 子系统 | `llvm-readobj --file-headers BOOTX64.EFI` | `Subsystem: EFI Application (0xA)` |
| 有重定位表 | `llvm-readobj --coff-basereloc BOOTX64.EFI` | 非空 |
| 内核 ELF 类型 | `llvm-readelf -h kernel.elf` | `Type: DYN` |
| 重定位类型 | `llvm-readelf -r kernel.elf` | 只出现 `R_X86_64_RELATIVE` |

---

## 6. 内核设计

### 6.1 地址空间

- 内核**恒等映射**（虚拟地址 = 物理地址），加载地址由引导程序决定
- 用户进程地址空间从 `0x40000000` 起
- 每个进程独立 PML4；内核页表项在所有进程间共享
- 内核页只置 supervisor，用户页置 user

### 6.2 模块划分

```
arch/x86_64/   启动汇编、GDT/TSS、IDT、ISR、上下文切换、APIC、MSR
mm/            物理页分配器、页表、kmalloc
sched/         任务结构、就绪/睡眠队列、调度器
drivers/       串口、GOP 控制台、PS/2 键盘、PIT/APIC 定时器、PCI、AHCI
fs/            块层、FAT16、文件描述符表
syscall/       系统调用入口与实现
user/          crt0、mini-libc、shell、测试程序
lib/           字符串、printf、链表、位图
```

### 6.3 关键机制

| 机制 | 方案 |
|---|---|
| 中断/异常 | IDT + 异常处理；Local APIC 定时器；8259 全屏蔽 |
| 上下文切换 | 保存 callee-saved + rsp + rip；每任务独立内核栈 |
| 调度 | RR → 优先级 → MLFQ（递进） |
| 系统调用 | `int 0x80`，IDT 门，TSS.RSP0 切内核栈 |
| 用户态 | `iretq` 进入 ring 3；ELF64 加载器 |
| fork | 复制页表 + 复制内存（简化版） |
| 文件系统 | 块层 → FAT16 读写 → fd 表 |
| shell | 用户态进程，内置命令 + fork/exec |

---

## 7. 构建

### 7.1 工具链（WSL2 / Ubuntu）

```bash
sudo apt update
sudo apt install -y clang lld llvm qemu-system-x86 ovmf \
                    xorriso mtools make git
```

- 交叉编译：`clang --target=x86_64-elf` + `ld.lld`
- UEFI 应用：`clang --target=x86_64-unknown-windows` + `lld-link`
- 固件：`/usr/share/OVMF/OVMF_CODE.fd`

### 7.2 产物结构

```
build/
├── BOOTX64.EFI
├── kernel.elf
├── esp.img          # FAT16 EFI 分区镜像
│     ├── /EFI/BOOT/BOOTX64.EFI
│     └── /kernel.elf
└── os.iso           # El Torito UEFI ISO
```

### 7.3 核心命令

```bash
make            # 构建 ISO
make run        # QEMU + OVMF，串口输出到终端
make test       # 无头启动，抓串口日志并断言
make clean
```

---

## 8. 里程碑

| 阶段 | 内容 | 验收标准 |
|---|---|---|
| P0 | 引导程序 + 内核 hello world | QEMU 串口出现内核输出；ISO 在 VMware 启动 |
| P1 | GDT/TSS/IDT/异常/定时器/帧缓冲控制台 | 除零异常可打印；定时器 tick 稳定；屏幕可输出 |
| P2 | 物理内存 + 页表 + 堆 | `kmalloc` 可用；页表切换正常 |
| P3 | 内核线程 + 上下文切换 + 调度器 | 多任务交替；`ps` 可显示状态 |
| P4 | 用户态 + 系统调用 + ELF 加载 | ring 3 程序通过 syscall 输出 |
| P5 | AHCI + 块层 + FAT16 | 创建/读写文件；镜像可在 macOS 挂载验证 |
| P6 | mini-libc + shell + 用户程序 | shell 执行内置命令和外部程序 |
| P7 | ISO + VMware 验证 + 文档 | 目标机器上完整演示 |

---

## 9. 风险与对策

| 风险 | 概率 | 对策 |
|---|---|---|
| VMware 固件与 OVMF 内存布局不同 | 中 | PIE 加载；不写死物理地址 |
| Secure Boot 默认开启 | 中 | 部署文档注明关闭；首次启动检查 |
| VMware 未提供串口 | 高 | 虚拟机设置中手动添加串口，输出到文件 |
| GOP 像素格式不同 | 中 | 从固件读取格式字段，不假设 |
| PE 结构体偏移写错 | 中 | 对照权威头文件；关键偏移加静态断言 |
| 重定位类型不止 RELATIVE | 低 | 构建期用 `llvm-readelf -r` 检查 |
| 无本地编译反馈 | 高 | 代码分小步提交；每次同步后先在 WSL2 全量构建 |

---

## 10. 待确认项

| # | 决策 | 建议 | 影响 |
|---|---|---|---|
| 1 | 块设备 | 先 RAM disk 打通 FS，AHCI 作为加分项 | 「磁盘文件系统」的成色 |
| 2 | 文件系统格式 | FAT16（可被 macOS 挂载验证） | 实现难度与可验证性 |
| 3 | fork | 做简化 fork | shell 能否跑外部程序 |
| 4 | 调度档位 | RR → 优先级 → MLFQ 递进 | 报告亮点 |
| 5 | 用户程序格式 | ELF64 + mini-libc | 工作量 |

---

## 11. 参考项目

- NoviumOS（本仓库 `Finished/`）：启动链、调度器、VFS 分层的结构参考；**32 位 BIOS，不能直接复用代码**
- xv6：进程、页表、系统调用的经典实现
- OSDev Wiki：UEFI、AHCI、FAT 的规范细节
