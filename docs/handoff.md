# 项目交接说明（Handoff）

> 交接对象：负责继续完善 proj62 赛题提交的后续开发者
> 远程仓库：<https://github.com/TerminSha/proj62>
> 本地项目根目录：`OS/`（当前仓库目录）

## 1. 当前已完成内容

本项目已经实现并验证了一套可自动评测的双架构内核提交：

- 内核方案：Linux 6.12.123（GPL-2.0）+ 本项目自研 freestanding PID 1
  初始化程序 `init/init.c`（无 libc，直接系统调用）。
- 可通过 `make all` 生成/提供 ELF 格式的：
  - `kernel-rv`（RISC-V64，4,587,576 字节，入口 `0x80200000`）
  - `kernel-la`（LoongArch64，7,296,920 字节，入口
    `0x90000000005ef000`）
- 仓库附带预构建的 `kernel-rv`/`kernel-la`，`make all` 可以直接通过；
  `make rebuild` 会从 `kernel/linux-6.12.123.tar.xz.part*` 合并解压源码、
  应用补丁并完整重建双架构内核（已在 12 vCPU Ubuntu 24.04 虚拟机实测通过）。
- `init/init.c` 已完成：
  - 挂载 proc/sys/devtmpfs/tmpfs，自动发现 EXT4 测试盘（支持多块 virtio/scsi
    块设备并避开可选 `disk.img`）；
  - `chroot` 到测试盘，准备 `/bin/sh`、`/bin/bash`、`/bin/busybox`、最小
    `/etc` 文件，执行 `/busybox --install -s /bin` 安装 applet；
  - 兼容 glibc `/lib64`、`/usr/lib64` 及 musl `ld-musl-*` 动态加载器链接；
  - 拉起 loopback 网卡 `lo`，支持 iperf/netperf 的 127.0.0.1 测试；
  - 通过 loop0 + 内嵌 `assets/vfat.img` 暴露 `/dev/vda2`，使 basic 的
    mount/umount（vfat）测例通过；
  - 自动发现测试根：兼容旧镜像根目录直接有脚本，以及官方 2025 pre-20250615
    镜像把测试放在 `/musl`、`/glibc` 子目录的布局（递归根目录及最多两级
    子目录收集所有测试根）；
  - PID 1 保持在 chroot 外，对每个测试根 fork worker 并 chroot 运行，因此
    一次启动可依次运行 `/musl` 与 `/glibc` 两套测试；每个 worker 内按优先级
    串行运行 `*_testcode.sh`（basic、busybox、lua、libctest、libcbench、
    lmbench、cyclictest、iperf、netperf、unixbench、iozone、ltp），超时补打
    END 时按测试根自动附加 `-musl`/`-glibc` 后缀；
  - 实时转发子进程 stdout/stderr 到串口，检测 `#### OS COMP TEST GROUP END `
    标记，按组超时并杀掉整个进程组，超时/异常退出时补打 END 标记；
  - 测试结束调用 `reboot(POWER_OFF)` / `RESTART`，使 QEMU 自动退出。
- 已应用 LoongArch QEMU virt 直接启动 FDT 回退补丁：
  `kernel/patches/0001-loongarch-qemu-virt-dtb-fallback.patch`
  （QEMU 直接 `-kernel vmlinux` 无固件时，从物理地址 `0x100000` 读取 QEMU
  生成的设备树）。
- 已包含文档：
  - `README.md`：项目说明、构建、运行 QEMU 命令；
  - `docs/design.md`：架构、功能、问题与解决、开源来源与增量贡献；
  - `docs/test-results.md`：双平台测试结果与性能数据；
  - `docs/ai-disclosure.md`：AI 辅助开发披露；
  - `docs/slides.md`：进展汇报幻灯片提纲；
  - `docs/proj62-competition-info.md`：赛题页面完整信息整理；
  - 本文件：交接说明。
- Git 提交记录：已满足不少于 8 次有实际开发内容的提交要求（当前 11+ 次）。

## 2. 已实测通过的部分

测试环境：临时 Ubuntu 24.04 虚拟机（12 vCPU/16GB，KVM），QEMU 9.2.1
（按赛题工具链仓库 `qemu-9.2.1.tar.xz` 编译），Linux 6.12.123。

- **RISC-V64**（`qemu-system-riscv64 -machine virt -m 512M -smp 1 -bios default`）：
  - 自建综合测试盘（basic 32 个用户态程序 + 静态 busybox 命令测试 + 动态
    glibc 程序 + smoke 脚本）完整运行，5.96 秒完成并自动关机，退出码 0；
  - basic 32/32 功能通过（含 mount/umount）；`hwclock` 通过；动态 glibc 通过；
  - busybox 命令 57 条中 54 条 success（其余 3 条为测试镜像命令清单与评测
    judge 脚本版本差异，不是内核问题）。
- **LoongArch64**（`qemu-system-loongarch64 -m 2G -smp 1`，QEMU 9.2.1）：
  - 同一综合测试盘完整运行，5.20 秒完成并自动关机，退出码 0；
  - basic 32/32 功能通过（含 mount/umount）；动态 glibc 通过；
  - `hwclock` 仍失败（见未完成清单）。
  - 已验证 `-smp 2` 下 UP 内核可正常启动并完成测试（仅使用 CPU0）。
- **官方测试盘嵌套布局兼容性**（新增修复并实测）：
  - 使用 QEMU 11.2 在 HOST 上验证新构建的 `kernel-rv`/`kernel-la`；
  - 自建 A/B 测试镜像：根目录不含脚本，`/glibc` 与 `/musl` 子目录各含静态
    busybox 和 `basic_testcode.sh`/`smoke_testcode.sh`；
  - RISC-V 与 LoongArch 均正确输出 `[init] test root: /mnt/glibc` ->
    `[init] test root: /mnt/musl`，两套测试组的 START/END 标记完整、脚本中
    `sleep`/`pwd` 等 busybox applet 正常、最后 `reboot: Power down` 且
    QEMU 退出码 0；
  - 同时回归测试旧布局（脚本直接在根目录）双架构均通过。

## 3. 未完成 / 需要继续处理的事项（按优先级）

### P0：用官方完整初赛测例镜像做双平台全量验证

官方 pre-20250615 的 `/musl`、`/glibc` 子目录布局兼容性已经修复并用嵌套
合成镜像在双架构验证通过；但仍需在**官方完整测试镜像**上跑完 12 个测试组
（含 glibc/musl 两套，共 24 组脚本）并核对评测输出：

- basic（自建版本已通过，需用官方最终版镜像再确认）
- busybox
- lua
- libctest（static + dynamic）
- libcbench
- lmbench
- cyclictest
- iperf
- netperf
- unixbench
- iozone
- ltp

建议步骤：

1. 获取官方测试集磁盘镜像（通过赛题 Docker 镜像
   `docker.educg.net/cg/os-contest:20250624` 或按
   `testsuits-for-oskernel` 的 Makefile 构建），分别得到 RISC-V/LoongArch
   的 glibc/musl 测试镜像；
2. 对每个平台、每个镜像执行官方 QEMU 命令，串行跑完所有 `*_testcode.sh`；
3. 检查每组输出标记 `#### OS COMP TEST GROUP START xxx ####` / `END xxx ####`
   是否被评测脚本正确解析，特别关注 pre-2025 Makefile 会把标记改成
   `basic-glibc`/`basic-musl` 等形式；
4. 对照 `oskernel-testsuits-cooperation/judge/judge_*.py` 计算得分，根据实际
   超时和失败情况继续修改 `init/init.c` 或内核配置。

### P0：确认官方实际 QEMU 启动命令与 `disk.img`

- 赛题 README 中 LoongArch 示例命令包含
  `-device virtio-blk-pci,drive=x0,bus=virtio-mmio-bus.0`，在标准 QEMU 9.2.1
  中会报 `Bus 'virtio-mmio-bus.0' not found`；当前测试使用的是
  `-device virtio-blk-pci,drive=x0`（内核同时内建 virtio-pci 与
  virtio-mmio 驱动）。需要确认评测平台实际 QEMU 版本/命令（可能是 patched
  QEMU 10.0.2）并按其参数复测。
- 需要验证同时挂载可选第二块盘 `disk.img` / `disk-la.img` 时，init 能正确
  跳过并选中含 `*_testcode.sh` 的测试盘（逻辑已实现，但未用官方真实镜像验证）。
- RISC-V 官方命令挂载 `disk.img` 时使用 virtio-mmio-bus.1，需要确认内核
  virtio-mmio 设备枚举正常（QEMU 会生成 `/dev/vdb`）。

### P1：LoongArch `hwclock` RTC 问题

- 现象：LoongArch 测试镜像中 busybox `hwclock` 报
  `hwclock: RTC_RD_TIME: Invalid argument`；
  kernel log：`loongson-rtc 100d0100.rtc: hctosys: unable to read the hardware clock`。
- 已启用 `CONFIG_RTC_CLASS`、`CONFIG_RTC_HCTOSYS`、
  `CONFIG_RTC_DRV_LOONGSON`，RISC-V goldfish RTC 正常。
- 待排查：QEMU 9.2.1 `ls7a-rtc` 模型与 Linux `rtc-loongson` 驱动兼容性，
  或 QEMU 10 patched 版本差异；必要时工作区提供兼容方案/确认不影响评分。

### P1：LoongArch SMP 支持

- 当前 `configs/la.config` 中 `# CONFIG_SMP is not set`（UP 内核），
  `-smp >1` 时只使用 CPU0；功能测例可运行但多线程/性能类测试（如
  cyclictest `-t8`、unixbench 多任务、性能评分）可能受影响。
- 如评测机器提供多核，建议开启 `CONFIG_SMP=y` 并重新构建，测试 QEMU
  LoongArch virt 下 FDT/ACPI 的 CPU 启动路径（可能需确认 CPU 枚举方式），
  同时重新运行双平台测试并更新文档和预构建 `kernel-la`。

### P1：Dockerfile / 评测容器环境实测

- `Dockerfile` 已编写但**尚未实际执行 `docker build` 与容器内 `make rebuild`**；
  需要验证：
  - Ubuntu 24.04 apt 源、`gcc-riscv64-linux-gnu`、QEMU 9.2.1 安装；
  - Dockerfile 中 LoongArch 工具链下载 URL 是否可用/速度是否可接受，必要时
    换镜像或提供下载缓存；
  - 容器内 `make rebuild` 耗时（本地 12 vCPU 约 2 分钟，容器资源可能更少）；
  - 若无 flex/bison 等依赖，确认 `make all` 使用预构建镜像即可通过评测。

### P1：超时与运行时优化

- `init/init.c` 中各测试组的 per-group timeout 目前为估算值：
  basic 120s、busybox 300s、lua 120s、libctest 300s、libcbench 180s、
  lmbench 300s、cyclictest 120s、iperf 120s、netperf 120s、unixbench 480s、
  iozone 480s、ltp 600s。
- 需按官方评测总时限与真实 QEMU（TCG）速度调整，避免前面组占用过多时间
  导致后续高分组未执行；同时验证超时补打 `END` 标记对 judge 脚本是否有效。
- 可进一步精简内核配置缩短 `make rebuild` 时间/减小体积（当前约 4.4MB/7.0MB）。

### P2：文档、演示与提交材料

- 已有 `docs/slides.md` 提纲，但赛事要求的**汇报幻灯片（PPT/PDF）**、
  **作品演示视频**尚未制作，需要补齐并放到仓库/提交平台；
- 需要按赛事平台要求完成最终提交（仓库 URL、分支 `main`、可能需要的
  Docker/文档附件、提交表等）；
- 如果后续继续使用 AI 辅助，请同步更新 `docs/ai-disclosure.md`；
- 当前仓库已有 8+ 次提交记录，后续修改请保持有意义的提交信息，不要覆盖/
  压缩历史（赛事要求不少于 8 次有实际开发内容的提交记录）。

### P2：仓库与文件注意事项

- 由于 GitHub 单文件 100MB 限制，Linux 源码 tar 拆分为
  `kernel/linux-6.12.123.tar.xz.part000/001/002`（合计 143MB，每个 <100MB）；
  `Makefile` 会自动 `cat` 合并解压。**不要直接提交恢复后的单一 143MB 的
  `linux-6.12.123.tar.xz`**，否则 push 会被 GitHub 拒绝。若必须用 Git LFS，
  请先确认评测环境是否支持 LFS。
- `configs/rv.config` / `configs/la.config` 中的 `CONFIG_INITRAMFS_SOURCE`
  会被 `Makefile` 每次构建时自动替换为当前项目路径，无需手工维护。
- 预构建二进制 `kernel-rv`/`kernel-la` 已提交；如果修改源码或配置，请重新
  `make rebuild` 并同步更新预构建镜像和测试文档。
- 公开仓库中已检查无密码、私钥、Cookie、Token 等敏感信息；后续提交前请继续
  保持（不要提交 `/tmp` 临时密钥、VM 镜像、用户 Cookie 等）。

## 4. 快速上手命令

```bash
cd <项目根目录，即本仓库>
make all        # 使用仓库预构建 kernel-rv/kernel-la（快速通过）
make rebuild    # 从分卷源码重新构建双架构内核（需要交叉工具链与内核依赖）
```

本地测试示例（需先准备 EXT4 测试镜像 `fs-rv.img` / `fs-la.img`）：

```bash
# RISC-V64
qemu-system-riscv64 -machine virt -kernel kernel-rv -m 512M -nographic -smp 1 \
  -bios default \
  -drive file=fs-rv.img,if=none,format=raw,id=x0 \
  -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0 \
  -no-reboot -device virtio-net-device,netdev=net -netdev user,id=net \
  -rtc base=utc

# LoongArch64 (QEMU 9.2.1)
qemu-system-loongarch64 -kernel kernel-la -m 2G -nographic -smp 1 \
  -drive file=fs-la.img,if=none,format=raw,id=x0 \
  -device virtio-blk-pci,drive=x0 -no-reboot \
  -device virtio-net-pci,netdev=net0 -netdev user,id=net0 \
  -rtc base=utc
```

> 说明：原先的临时 Ubuntu 24.04 开发虚拟机已关机清理，临时工具链/QEMU
> 构建产物未保留在宿主机；继续开发可用仓库 `Dockerfile` 或重新准备
> Ubuntu 24.04 + 工具链 + QEMU 9.2.1 环境。
