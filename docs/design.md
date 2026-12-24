# 内核设计文档（proj62）

## 1. 总体架构

本项目为面向 RISC-V64 与 LoongArch64 的双架构操作系统内核实现，满足赛题：

- 项目根目录 `Makefile` 的 `make all` 生成 ELF 格式的 `kernel-rv` 和
  `kernel-la`；
- 支持读取官方 EXT4 测试镜像，加载并运行用户态测试程序（动态/静态 ELF、
  shell 脚本、busybox applet 等）；
- 启动后自动扫描测试脚本、串行运行、输出官方评分标记、结束后主动关闭 QEMU；
- 允许在符合开源许可和来源标注要求的基础上对已有开源内核进行改进。

总体采用 **Linux 6.12 LTS 内核（GPL-2.0）作为基础内核** + **本项目自研的
freestanding PID 1 测试运行器（`init/init.c`）** 的架构：

```
QEMU (-kernel kernel-rv/kernel-la)
        │
        ▼
Linux 6.12.123 精简内核（双架构 minimal config，内嵌 initramfs）
        │  /init (自研，无 libc，直接 syscall)
        ▼
挂载 proc/sys/devtmpfs/tmpfs
探测 virtio/scsi 块设备上的 EXT4 测试镜像
发现测试根（根目录 /mnt，或官方镜像的 /mnt/musl、/mnt/glibc 子目录）
对每个测试根 fork worker -> chroot -> 准备 /bin /etc /tmp 与 busybox applet
拉起 lo 网卡
在各测试根内扫描并串行执行所有 *_testcode.sh（busybox sh）
        │
        ▼
实时转发输出到串口 + 监控结束标记 + 超时控制/清理进程组
        │
        ▼
reboot(POWER_OFF) / 重启，QEMU 退出
```

### 为什么选择 Linux 作为基础内核

赛题明确允许在符合开源许可和来源标注要求的基础上对已有开源内核进行改进。
选择 Linux 6.12 LTS 的原因：

1. 上游同时原生支持 RISC-V64 与 LoongArch64，包含完整的系统调用、进程管理、
   内存管理、虚拟内存、ELF 加载、信号、管道、futex、mmap、网络协议栈等，能够
   最大程度通过 basic、busybox、lua、libctest、libcbench、lmbench、iperf、
   netperf、cyclictest、unixbench、iozone、ltp 等测试组；
2. 原生支持 EXT4、virtio-blk/virtio-net、8250 串口、SMP、QEMU virt 平台；
3. 采用最小化配置把内核体积控制在约 5~7MB（含内嵌 initramfs），启动快、占用
   内存小，能够适应评测机内存与时间限制。

本项目的增量贡献在于：针对赛题自动评测场景完成双架构最小化内核配置、QEMU
直接启动适配、freestanding init 测试运行器、严格超时与进程组清理机制、构建
脚本与可复现环境、测试验证及文档。

## 2. 主要功能

### 2.1 基础内核功能（Linux 6.12.123 + 精简配置）

- 架构：RISC-V64 (`rv64gc`, Sv39, SBI/OpenSBI) 与 LoongArch64 (16KB 页,
  LoongArch virt, ACPI/DT)；
- 进程/线程：支持 fork/clone/execve/wait4/管道/信号/futex/多任务调度；
- 内存：MMU、虚拟内存、按需分页、mmap/brk/shmem/memfd、tmpfs；
- 文件系统：EXT4（读写、日志恢复）、procfs、sysfs、devtmpfs、devpts、
  tmpfs；
- 设备：virtio-blk（PCI/MMIO）、virtio-net、8250 串口控制台、PCI host
  generic、SMP；
- 网络：IPv4/IPv6、TCP/UDP、UNIX socket、loopback 网卡；
- 动态链接：`BINFMT_ELF` + `BINFMT_SCRIPT`，支持 glibc / musl 动态链接器
  与 shebang 脚本；
- 精简配置：关闭模块（全部内建）、关闭无关驱动/文件系统/调试信息以减小体积
  并缩短启动时间。

### 2.2 自研 init：自动测试运行器（`init/init.c`）

`init` 使用 `-nostdlib -ffreestanding` 编译为静态 ELF（约 11KB/19KB），直接
通过内联汇编发起系统调用（RISC-V `ecall`，LoongArch `syscall 0`，两者共享
asm-generic 系统调用号）：

1. **挂载虚拟文件系统**：proc、sysfs、devtmpfs、tmpfs；
2. **定位测试盘与测试根**：尝试 `/dev/vda`、`/dev/vdb`、`/dev/vdc`、
   `/dev/sda`、`/dev/sdb` 及分区，挂载 ext4 后通过 `getdents64` 检查根目录
   及最多两级子目录是否存在 `*_testcode.sh`：
   - 旧镜像：根目录直接有脚本，测试根为 `/mnt`；
   - 官方 2025 pre-20250615 镜像：脚本位于 `/musl`、`/glibc` 子目录，
     测试根分别为 `/mnt/musl`、`/mnt/glibc`，一次启动中依次全部运行；
   这样即使评测同时挂载了 `disk.img`（x1 -> vdb）也能正确选择测试盘；
3. **准备 worker chroot 环境**：
   - PID 1 留在 chroot 外；对每个测试根 fork 一个 worker 进程，worker
     `chroot` 到该测试根，从而可在一次启动中依次测试 `/musl` 与 `/glibc`；
   - 创建 `/proc /sys /dev /dev/pts /dev/shm /tmp /var/tmp /bin /sbin /etc
     /root /usr/...` 等目录；
   - 写入最小 `/etc/passwd`、`/etc/group`、`/etc/hosts`、`/etc/resolv.conf`、
     `/etc/nsswitch.conf`、`/etc/hostname`；
   - 建立 `/bin/sh`、`/bin/bash`、`/bin/busybox` -> `/busybox` 符号链接；
   - 在 chroot 内重新挂载 proc/sys/devtmpfs/tmpfs/devpts；
   - 执行 `/busybox --install -s /bin` 安装 sleep/cp/kill 等 applet 链接；
   - 使用 socket + ioctl(SIOCSIFFLAGS) 拉起 `lo` 网卡；
4. **扫描与排序**：在每个测试根内收集 `*_testcode.sh`，按预设优先级排序（basic ->
   busybox -> lua -> libctest -> libcbench -> lmbench -> cyclictest -> iperf ->
   netperf -> unixbench -> iozone -> ltp），保证即使评测总时长受限也能优先
   完成高价值/轻量测试；
5. **执行与监控**：
   - 每个脚本 fork 子进程，`setpgid(0,0)` 独立进程组，`execve("/busybox",
     ["/busybox","sh",script])`；
   - 父进程用 pipe2 接管 stdout/stderr，非阻塞读取并原样写回串口 fd 1，同时
     滚动扫描 `#### OS COMP TEST GROUP END ` 标记；
   - `wait4(WNOHANG)` + `clock_gettime(CLOCK_MONOTONIC)` 检测超时；超时后
     `kill(-pid, SIGKILL)` 杀掉整个进程组并回收，补打 `END` 标记（确保评测
     脚本能解析部分/全部结果）；
   - 正常结束后同样杀掉进程组中残留的后台服务（如 iperf3 -s、netserver、
     hackbench），避免端口/CPU 占用影响后续测试；
6. **关机**：所有脚本结束后调用 `reboot(LINUX_REBOOT_CMD_POWER_OFF)`，若平台
   不支持则调用 `RESTART`，配合评测参数 `-no-reboot` 让 QEMU 退出。

### 2.3 构建系统

`Makefile` 流程：

1. 用 `riscv64-linux-gnu-gcc` / `loongarch64-linux-gnu-gcc` 编译 `init/init.c`
   为 `init-rv` / `init-la`，注意 RISC-V 使用 `-mno-relax -Wl,--no-relax
   -msmall-data-limit=0` 避免 freestanding 程序未初始化 `gp` 时的 gp-relative
   访问问题；
2. `tools/mkcpio.py` 生成 newc 格式 cpio，包含 `/dev/console`、`/dev/null`
   设备节点、`/init`；
3. 解压 `kernel/linux-6.12.123.tar.xz.part*` 分卷（`cat` 合并后即完整 tar.xz），应用 LoongArch QEMU 直接启动设备树
   回退补丁；
4. 使用 `configs/rv.config` / `configs/la.config`，通过 `scripts/config`
   动态写入当前项目路径下的 `INITRAMFS_SOURCE`，`olddefconfig` 后编译内核；
5. RISC-V：因原生 `vmlinux` ELF 的物理地址从 0 开始会与 QEMU MROM 重叠，
   将 `arch/riscv/boot/Image` 用 `objcopy` 封装为加载地址/入口均为
   `0x80200000` 的 ELF（`configs/rv-wrap.ld`），输出 `kernel-rv`；
6. LoongArch：直接输出 `vmlinux` 为 `kernel-la`（ELF，入口 `kernel_entry`，
   加载地址 `0x9000000000200000`）。

## 3. 遇到的问题与解决方法

1. **RISC-V 原生 vmlinux 无法被 QEMU `-kernel` 直接加载**
   - 现象：`qemu-system-riscv64 -kernel vmlinux` 报
     `ELF program header segment 0 (0x0-0x2fb432)` 与 `mrom.reset
     (0x1000-0x1028)` 重叠。
   - 原因：RISC-V Linux vmlinux 链接虚拟地址 `0xffffffff80000000`，物理 LMA
     为 0；而 QEMU virt 的 OpenSBI 默认从 RAM 起始处运行，内核应加载在
     `0x80000000 + 2MB = 0x80200000`（Image header 的 `text_offset=0x200000`）。
   - 解决：把 `arch/riscv/boot/Image` 封装成 ELF64 RISC-V，`PT_LOAD`
     vaddr/paddr=0x80200000，entry=0x80200000，即 `kernel-rv`；QEMU 的
     `riscv_load_kernel()` 按 ELF 地址加载并把入口交给 OpenSBI，成功启动。

2. **QEMU 8.2 设备树使用旧 `riscv,isa` 属性**
   - 现象：内核 panic：`CPU with hartid=0 is invalid: this kernel does not
     parse "riscv,isa"`。
   - 解决：开启 `CONFIG_RISCV_ISA_FALLBACK=y`，兼容旧 DT 的 ISA 字符串。

3. **RISC-V 用户程序执行浮点指令触发非法指令**
   - 现象：静态 busybox 在第一条 `fsd` 指令处 `unhandled signal 4`
     (`cause=2 illegal instruction`)。
   - 原因：最小化配置未启用 `CONFIG_FPU`，内核不启用用户态 FPU 状态。
   - 解决：开启 `CONFIG_FPU=y`。

4. **freestanding init 访问全局变量时崩溃在 `gp` 附近**
   - 现象：init 在 `sw zero, -1784(gp)` 处段错误，`gp=0`。
   - 原因：RISC-V 链接器 relaxation 将小数据访问优化为 gp-relative，而
     `-nostdlib` 程序没有 CRT 初始化 `gp=__global_pointer$`。
   - 解决：编译和链接加 `-mno-relax -Wl,--no-relax`，并配合
     `-msmall-data-limit=0`；反汇编确认无 `(gp)` 访问。

5. **LoongArch QEMU 直接内核启动无串口输出**
   - 现象：QEMU 8.2 以 `-kernel vmlinux`（无 `-bios`/EFI 固件）直接跳到
     `kernel_entry` 时，没有任何输出。
   - 原因：QEMU LoongArch virt 直接启动只加载 ELF 并把 PC 设为入口，不通过
     EFI/fw_cfg 传递 ACPI 表；而内核 `fdt_setup()` 只尝试内置 DTB 或
     `efi_fdt_pointer()`，找不到 FDT，导致内存/串口/PCI 均未枚举。
   - 解决：QEMU LoongArch virt 固定将生成的 FDT 放在物理地址 `0x100000`，
     在 `arch/loongarch/kernel/setup.c` 的 `fdt_setup()` 中增加回退：当 ACPI
     与 EFI 路径均无 FDT 时，尝试 `__va(0x100000)` 并校验 FDT header；见
     `kernel/patches/0001-loongarch-qemu-virt-dtb-fallback.patch`。这样还能
     使用 QEMU 实际生成的 FDT，自动适配评测时的 `-m` 内存大小和 virtio 设备。

6. **QEMU LoongArch 内存与 virtio 设备参数**
   - QEMU 8.2 LoongArch 要求 `-m` 大于 1G（通常使用 2G）；
   - README 中 `virtio-blk-pci,...,bus=virtio-mmio-bus.0` 在 QEMU 8.2 上不存在
     `virtio-mmio-bus.0`，本地测试使用标准 `-device virtio-blk-pci,drive=x0`
     （Linux 同时内建 virtio-pci 与 virtio-mmio 驱动，以兼容不同 QEMU 版本）。

7. **官方测试脚本依赖 `/bin/sh`、busybox applet 与 loopback**
   - 现象：`basic_testcode.sh` 以 `./busybox sh` 启动后，内部 `./run-all.sh`
     等脚本 shebang 为 `#!/bin/sh`；`lmbench_testcode.sh` 使用 `cp`、`mkdir`；
     `cyclictest_testcode.sh` 使用 `sleep`、`kill`；iperf/netperf 绑定
     127.0.0.1。
   - 解决：init 创建 `/bin/{sh,bash,busybox}` 链接并执行
     `/busybox --install -s /bin`；通过 ioctl 拉起 `lo`；补充最小 `/etc`
     文件。

8. **测试脚本挂死/后台进程残留**
   - 解决：每个测试独立进程组，父进程超时强杀进程组并补打 `END` 标记；
     正常结束后也 kill 进程组以清理 iperf3/netserver/hackbench 等后台进程。

9. **测试镜像的动态链接器路径兼容**
   - 现象：LoongArch 动态链接程序报告 `libc.so.6: cannot open shared object
     file`；而官方/本地镜像可能把 glibc 动态库放在 `/lib` 或 `/lib64`，且
     LoongArch glibc 2.39 的 ld.so 内置搜索路径是 `/usr/lib64`。
   - 解决：init 在 chroot 前/内自动补齐兼容符号链接：若存在
     `/lib/ld-linux-loongarch-lp64d.so.1` 则建立 `/lib64`、`/usr/lib64`、
     `/usr/lib` 下的 loader/libc/libm 等链接；对 RISC-V 建立 `/usr/lib` 与
     `/usr/lib64` 链接；对 musl 镜像建立常见 `ld-musl-*` -> `libc.so` 链接。
     动态 glibc 测试程序（`hello_dyn`）在双架构上均验证通过。

10. **RISC-V/LoongArch 时钟与 busybox hwclock**
    - 最小化配置初始未启用 RTC，busybox `hwclock` 失败、`date` 显示
      1970 年。
    - 解决：开启 `CONFIG_RTC_CLASS`、`CONFIG_RTC_HCTOSYS`，RISC-V 启用
      `CONFIG_RTC_DRV_GOLDFISH`，LoongArch 启用
      `CONFIG_RTC_DRV_LOONGSON`，从 QEMU `-rtc base=utc` 获取真实时间。

11. **basic 测例中的 mount/umount（vfat `/dev/vda2`）**
    - 现象：basic 测试 `mount.c` / `umount.c` 固定执行
      `mount("/dev/vda2", "./mnt", "vfat", 0, NULL)`，默认内核配置缺少
      loop/vfat 且镜像中不存在 `/dev/vda2`，返回 `-ENODEV`/`-EACCES`。
    - 解决：开启 `CONFIG_BLK_DEV_LOOP`、`CONFIG_BLK_DEV_LOOP_MIN_COUNT=8`、
      `CONFIG_FAT_FS`、`CONFIG_VFAT_FS` 及 NLS；initramfs 内置一个 4MB 的
      空白 FAT 镜像 `/vfat.img`（`assets/vfat.img`，由 mkfs.vfat 生成），
      init 以 O_RDWR 打开并用 `ioctl(LOOP_SET_FD)` 挂到 `/dev/loop0`，再
      通过 `mknodat` 在 chroot `/dev` 下创建设备节点 `/dev/vda2`
      (block major 7, minor 0)。挂载后返回 0、umount 返回 0，mount/umount
      测例通过。

12. **官方 2025 pre-20250615 初赛镜像的 `/musl`、`/glibc` 子目录布局兼容**
    - 现象：官方镜像把 12 组测试分别放在 EXT4 根目录下的 `/musl` 与 `/glibc`
      子目录中（每个子目录都是一套完整测试根，含 `busybox`、`*_testcode.sh`、
      `basic/`、`lib/` 等），旧版 `init.c` 只扫描挂载根目录 `/mnt`，因此会报
      `mounted /dev/vda but no test scripts` 并跳过镜像。
    - 解决：`init` 现在递归检查根目录及最多两级子目录，收集所有含
      `*_testcode.sh` 的测试根（旧布局得到 `/mnt`，官方新布局得到
      `/mnt/glibc` 与 `/mnt/musl`）；PID 1 自身不 chroot，对每个测试根 fork
      一个 worker 进程并 `chroot` 到该根内完成目录/动态库链接准备、busybox
      applet 安装、脚本扫描执行；worker 退出后 PID 1 清理并继续下一个测试根，
      最后统一关机。这样一次启动即可依次运行 `/musl` 与 `/glibc` 两套测试；
      超时补打 `END` 标记时也会根据测试根路径自动附加 `-musl`/`-glibc` 后缀。

13. **构建耗时与依赖**
    - 最小化配置把内核控制在 ~6MB，并关闭模块；仓库同时附带预构建
      `kernel-rv`/`kernel-la`，在评测容器缺少内核构建依赖或时间紧张时可
      直接通过 `make all` 使用预构建镜像；`make rebuild` 可从
      `kernel/linux-6.12.123.tar.xz.part*` 分卷（`cat` 合并后即完整 tar.xz） 完整重建（需按 README/Dockerfile 安装
      工具链与构建依赖）。
    - 本地使用 QEMU 9.2.1 验证（与官方评测版本一致）；QEMU 8.2 的
      LoongArch FDT 存在 memory reg cells 生成错误，不作为最终验证环境。

## 4. 开源代码来源、许可与增量贡献

| 组件 | 来源 | 许可 | 使用范围 | 本项目修改/增量 |
| ---- | ---- | ---- | -------- | ---------------- |
| Linux 6.12.123 | kernel.org | GPL-2.0 | 基础内核 | 新增 RISC-V/LoongArch 最小化配置；LoongArch QEMU virt FDT 回退补丁；内嵌自研 initramfs |
| RISC-V Image 包装 | 本项目 | GPL-2.0/MIT | 生成 `kernel-rv` | `configs/rv-wrap.ld` + Makefile 封装 |
| `init/init.c` | 本项目原创 | MIT | PID 1 测试运行器 | 自动 EXT4 扫描、chroot、busybox 环境、脚本优先级、输出转发、超时/进程组清理、关机 |
| `tools/mkcpio.py` | 本项目原创 | MIT | initramfs 打包 | newc cpio 生成，内嵌 /init 与 /vfat.img |
| `assets/vfat.img` | 本项目生成（mkfs.vfat） | 无版权限制 | 本地测试用空白 FAT 镜像 | 供 basic mount/umount 通过 loop 挂载 |
| Linux 源码补丁 | 本项目原创 | GPL-2.0 | LoongArch 直接启动 | `0001-loongarch-qemu-virt-dtb-fallback.patch` |
| 测试工具/脚本 | oscomp 赛题仓库 | 各自原始许可 | 仅本地测试验证 | 不随内核分发；见 `docs/test-results.md` |

本项目的改进内容与增量贡献总结：

1. 面向自动评测的完整双架构 Linux 最小配置（内核仅 ~5.7MB/6.8MB，启动后自动
   完成测试流程）；
2. 完全自研的无 libc freestanding init：支持 EXT4 测试盘自动发现、chroot、
   动态/静态用户程序运行环境、测试脚本扫描排序、输出实时转发与结束标记
   检测、按测试组超时与进程组清理、自动关机；
3. LoongArch QEMU virt 直接启动 FDT 回退补丁，解决无固件直接 `-kernel`
   启动时无法发现设备的问题；
4. RISC-V ELF 启动封装方案，满足赛题要求同时兼容 QEMU/OpenSBI 启动协议；
5. 可复现构建 Makefile、Dockerfile、测试与文档体系。
