# 微型操作系统（课程设计）

x86_64 / UEFI / 从零实现。目标机器：Windows 11 + VMware（UEFI 固件）。

## 当前状态

Phase 0 进行中：

- [x] 最小 UEFI 应用：串口输出
- [ ] 引导程序加载 `kernel.elf`
- [ ] 最小内核
- [ ] ISO 在 VMware 中启动

## 依赖（WSL2 / Ubuntu）

```bash
sudo apt update
sudo apt install -y gcc gnu-efi qemu-system-x86 ovmf xorriso mtools make
```

> loader 使用 gnu-efi，**必须在 x86_64 的 Linux 上构建**。
> ARM 主机（如 Orange Pi）生成的会是 AArch64 EFI，无法在 x86 VMware 上运行。

## 构建与运行

```bash
make          # 生成 build/os.iso
make run      # QEMU + OVMF，串口输出到终端
make test     # 无头启动，抓串口日志并断言
make clean
```

预期输出：

```
----- serial -----
[boot] alive
------------------
TEST PASS
```

## 目录

```
boot/      UEFI 引导程序（PE/COFF）
kernel/    内核（Phase 0 尚未接入）
arch/      架构相关代码
mm/        内存管理
sched/     调度
drivers/   驱动
fs/        文件系统
syscall/   系统调用
lib/       通用工具
user/      用户程序
tools/     构建脚本
docs/      设计文档
```

详细设计见 `docs/DESIGN.md`。

> 注：`efi/` 目录是早期讨论时留下的草稿，将在实现完整 loader 时合并进 `boot/`。
