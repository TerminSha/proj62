# proj62 内核赛题：双架构（RISC-V64 + LoongArch64）操作系统内核

本项目面向 2026 年全国大学生计算机系统能力大赛操作系统设计赛西北区域赛
“内核赛题（需提交自动评测）”（proj62）。项目在项目根目录提供 `Makefile`，
执行 `make all` 生成两个 ELF 格式的内核镜像：

- `kernel-rv`：QEMU RISC-V64 (`qemu-system-riscv64 -machine virt`) 内核 ELF
- `kernel-la`：QEMU LoongArch64 (`qemu-system-loongarch64`) 内核 ELF

内核启动后会自动探测挂载在 QEMU 上的 EXT4 测试镜像，在 chroot 环境中扫描
根目录的 `*_testcode.sh` 测试脚本，依次运行测试点并把输出直接打印到串口，
最后主动调用 `reboot(POWER_OFF)` / 重启使 QEMU 退出，便于自动评测脚本捕获
`#### OS COMP TEST GROUP START ... ####` / `END` 标记并评分。

## 1. 目录结构

```
.
├── Makefile                    # make all / make clean / make initramfs
├── Dockerfile                  # 可复现构建环境（Ubuntu 24.04 + 双架构工具链 + QEMU 9.2.1）
├── .dockerignore               # 仅向 Docker 构建阶段发送 Dockerfile
├── README.md
├── init/
│   └── init.c                  # 自研 freestanding PID 1 测试运行器（无 libc）
├── tools/
│   └── mkcpio.py               # 生成内嵌 initramfs (newc cpio)
├── assets/
│   ├── vfat.img                # 内嵌 4MB 空白 FAT 镜像（供 basic mount/umount 测例）
│   ├── libgcc_s-rv.so.1        # 内嵌 libgcc_s（补官方镜像缺少的 pthread cancel 运行库）
│   └── libgcc_s-la.so.1        # 同上（LoongArch64）
├── configs/
│   ├── rv.config               # Linux 6.12.123 最小化 RISC-V 内核配置
│   ├── la.config               # Linux 6.12.123 最小化 LoongArch 内核配置（SMP + RTC）
│   └── rv-wrap.ld              # 将 RISC-V Image 封装为加载于 0x80200000 的 ELF
├── kernel/
│   ├── linux-6.12.123.tar.xz.part*  # 完整 Linux 6.12.123 源码（分卷 <100MB）
│   └── patches/
│       ├── 0001-loongarch-qemu-virt-dtb-fallback.patch
│       └── 0002-loongarch-rtc-qemu-ls7a-enable-workaround.patch
├── docs/
│   ├── design.md               # 内核设计文档（架构、功能、问题与解决、来源与增量）
│   ├── test-results.md         # 双平台测试结果与性能数据
│   ├── proj62-competition-info.md # 赛题页面完整信息整理
│   ├── handoff.md              # 项目交接说明与未完成事项
│   ├── slides.md               # 进展汇报幻灯片提纲
│   └── ai-disclosure.md        # AI 辅助开发披露
├── kernel-rv                   # 预构建的内核 ELF（RISC-V64）
└── kernel-la                   # 预构建的内核 ELF（LoongArch64）
```

## 2. 快速开始

### 2.1 构建

在带有双架构交叉工具链和内核构建依赖的环境中：

```bash
make all
```

生成：

```bash
file kernel-rv kernel-la
# kernel-rv: ELF 64-bit LSB executable, UCB RISC-V ...
# kernel-la: ELF 64-bit LSB executable, LoongArch ...
```

> 仓库已经附带经过测试的预构建 `kernel-rv` / `kernel-la`，因此评测环境直接
> 执行 `make all` 会快速通过并保留预构建镜像；如果需要强制从源码重建，可执行
> `make rebuild` 或 `make clean && make all`，会从
> `kernel/linux-6.12.123.tar.xz.part*` 分卷（`cat` 合并后即完整 tar.xz） 解压并构建两个架构内核（首次构建需要几分钟，
> 需要 gcc、make、flex、bison、bc、libssl-dev、libelf-dev、python3、patch、
> tar、xz 以及 `riscv64-linux-gnu-gcc`、`loongarch64-linux-gnu-gcc`）。
>
> 交叉工具链前缀可以通过变量覆盖，例如：
> `make RV_PREFIX=riscv64-linux-gnu- LA_PREFIX=/opt/gcc-13.2.0-loongarch64-linux-gnu/bin/loongarch64-linux-gnu-`

### 2.2 Docker 开发环境

```bash
docker build -t proj62-env .
docker run --rm -it -v "$PWD":/project proj62-env
# 容器内：
cd /project && make all
```

`Dockerfile` 使用 Ubuntu 24.04：第一阶段从源码编译与官方一致的 QEMU 9.2.1
（`riscv64-softmmu`、`loongarch64-softmmu`，支持 slirp），第二阶段安装
RISC-V 交叉工具链、内核构建依赖及 QEMU 运行库，并下载赛题官方开发环境仓库
中的 LoongArch64 GCC 13.2 工具链。可通过 `--build-arg APT_MIRROR=...`、
`QEMU_SRC_URL=...`、`LA_TOOLCHAIN_URL=...` 替换镜像/下载地址。该镜像已实测
`docker build` 成功，容器内可执行 `make all` 与从分卷源码的 `make rebuild`。

### 2.3 运行官方 QEMU 命令

RISC-V64（与赛题 README 一致，可用 `-smp 2` 验证 SMP）：

```bash
qemu-system-riscv64 -machine virt -kernel kernel-rv -m 512M -nographic -smp 1 \
  -bios default \
  -drive file=fs-rv.img,if=none,format=raw,id=x0 \
  -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0 \
  -no-reboot -device virtio-net-device,netdev=net -netdev user,id=net \
  -rtc base=utc \
  -drive file=disk.img,if=none,format=raw,id=x1 \
  -device virtio-blk-device,drive=x1,bus=virtio-mmio-bus.1
```

LoongArch64（内存需要大于 1G；驱动设备使用 virtio-blk/net PCI；内核已开启
`CONFIG_SMP=y`、`CONFIG_NR_CPUS=64`，可用 `-smp 2`）：

```bash
qemu-system-loongarch64 -kernel kernel-la -m 2G -nographic -smp 2 \
  -drive file=fs-la.img,if=none,format=raw,id=x0 \
  -device virtio-blk-pci,drive=x0 \
  -no-reboot -device virtio-net-pci,netdev=net0 \
  -netdev user,id=net0,hostfwd=tcp::5555-:5555,hostfwd=udp::5555-:5555 \
  -rtc base=utc
```

其中 `fs-rv.img` / `fs-la.img` 为评测提供的 EXT4 测试镜像（根目录含
`*_testcode.sh` 与 `busybox` 等文件；官方 pre-20250615 镜像根目录下为
`/glibc`、`/musl` 两套测试根，init 会依次全部运行）。可选第二块
`disk.img` 不含测试脚本时会被自动跳过；RISC-V 与 LoongArch 两种盘序均已
实测通过。

## 3. 测试镜像扫描与执行格式

`init`（PID 1）执行流程：

1. 挂载 `/proc`、`/sys`、`/dev`（devtmpfs）、`/tmp`；
2. 依次探测 `/dev/vda`、`/dev/vdb`、`/dev/vdc`、`/dev/sda` 等 virtio/scsi
   块设备，尝试 `mount(..., "ext4", ...)`，选择包含 `*_testcode.sh` 的
   文件系统；会同时兼容：
   - 旧布局：脚本直接位于测试盘根目录；
   - 官方 2025 pre-20250615 布局：测试脚本位于 `/musl` 与 `/glibc`
     子目录中（`init` 会递归检查根目录及最多两级子目录并收集全部测试根）；
   其它可选盘（如 `disk.img`）不含脚本，不会干扰选择；
3. 对每个测试根分别 fork worker 进程并 `chroot` 到该根：创建 `/bin`、`/dev`、
   `/tmp`、`/var/tmp`、`/dev/shm` 等目录和 `/etc/passwd`、`/etc/hosts`、
   `/etc/protocols`、`/etc/services` 等最小文件，设置 `/bin/sh` `/bin/bash`
   `/bin/busybox` 链接；递归把所有 `.sh` 设为可执行并给缺少 `#!` 的脚本补充
   `#!/bin/sh`；补齐 glibc `/lib64`、`/usr/lib64` 与 musl `ld-musl-*`（包括
   LoongArch 的 `/lib64/ld-musl-loongarch-lp64d.so.1`）动态加载器兼容链接；
   官方 pre-20250615 musl 镜像中的 basic 测试实际是 glibc 动态程序，init 会
   从同盘 `/glibc/lib` 复制 loader/libc/libm 到 musl 根使其可运行；同时内嵌
   `libgcc_s.so.1` 解决官方镜像缺少 pthread_cancel 运行库的问题；对官方
   LoongArch musl `libc.so` 中 4 个 sched_* ENOSYS stub 做精确签名校验后
   替换为直接 syscall 包装，修复 musl cyclictest（0/4 -> 4/4）；PID 1 自身
   留在 chroot 外，从而可以在一次启动中依次运行 `/musl` 和 `/glibc` 两套测试；
4. 在 worker 的 chroot 内挂载 proc/sys/devtmpfs/tmpfs/devpts（在挂载
   devtmpfs 后重新创建 `/dev/shm`、`/dev/pts` 并挂载 tmpfs/devpts），执行
   `/busybox --install -s /bin` 安装常用 applet 链接；用 ioctl 拉起 loopback
   `lo`，并从 `/sys/class/net` 枚举非 loopback 接口配置静态 IPv4 地址
   10.0.2.15/24（解决 glibc `getaddrinfo(AI_ADDRCONFIG)` 下 netperf 无法解析
   127.0.0.1 的问题）；同时把内置的 4MB 空白 FAT 镜像通过 loop0 暴露为
   `/dev/vda2`，使 basic 测例中的 mount/umount（vfat）能够通过；
5. 在测试根内扫描所有 `*_testcode.sh`，按**跨测试根阶段**串行运行：
   - 阶段 0（quick）：每个测试根都先跑 basic、busybox、lua、libctest、
     libcbench、cyclictest、iperf、netperf（以及未知脚本）；
   - 阶段 1：unixbench（先 `/glibc` 后 `/musl`）；
   - 阶段 2：iozone；
   - 阶段 3：lmbench；
   - 阶段 4：ltp。
   这样即使评测总时限较短，也能保证两个测试根的高价值轻量组先完成；若
   测试根为 `/musl` 或 `/glibc`，超时补打 END 标记时会自动附加相应
   `-musl` / `-glibc` 后缀。对 LTP 使用等价格式但更健壮的 runner：在
   `/ltp/testcases/bin` 目录中运行并设置 PATH，每个测例通过
   `timeout -s KILL 8 setsid` 在独立会话中运行，每 20 个测例及结束时清理
   残留的后台进程，并跳过会修改系统时间/触发 CPU stall 的 `leapsec01*`
   （LoongArch 另跳过 `crash01*`/`crash02*`）；
6. 对每个脚本用 `/busybox sh <script>` 在独立进程组中运行，父进程通过 pipe
   实时转发 stdout/stderr 到串口，同时检测 `#### OS COMP TEST GROUP END `
   标记；超时或脚本异常退出时杀掉整个进程组并补打 END 标记，避免一个测试
   卡死影响后续测试点（lmbench 30 分钟、unixbench 20 分钟、iozone 15 分钟、
   ltp 5 分钟，其余 2~5 分钟）；
7. 全部测试结束后调用 `reboot(LINUX_REBOOT_CMD_POWER_OFF)`，若平台不支持则
   尝试 `RESTART`，配合评测参数 `-no-reboot` 使 QEMU 退出。

## 4. 开源来源与许可

- Linux kernel 6.12.123（GPL-2.0）：<https://www.kernel.org/>
- GCC libgcc_s.so.1 运行时库（GCC Runtime Library Exception）：从交叉工具链
  提取并内嵌，供官方镜像 pthread_cancel/pthread_exit 测试使用
- QEMU（GPL-2.0，仅用于测试，不随内核分发）
- 赛题测试集与说明：<https://github.com/oscomp/testsuits-for-oskernel/tree/pre-2025>
- 工具链参考：<https://github.com/zhouzhouyi-hub/os-contest-image>
- BusyBox（GPL-2.0，仅用于本地测试镜像）

本项目的增量贡献、修改点与设计细节见 `docs/design.md`。AI 辅助开发披露见
`docs/ai-disclosure.md`。
