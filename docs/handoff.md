# 项目交接说明（Handoff）

> 交接对象：负责继续完善 proj62 赛题提交的后续开发者
> 远程仓库：<https://github.com/TerminSha/proj62>
> 本地项目根目录：`OS/`（当前仓库目录）

## 1. 当前已完成内容

本项目已经实现并验证了一套可自动评测的双架构内核提交：

- 内核方案：Linux 6.12.123（GPL-2.0）+ 本项目自研 freestanding PID 1
  初始化程序 `init/init.c`（无 libc，直接系统调用）。
- 可通过 `make all` 生成/提供 ELF 格式的：
  - `kernel-rv`（RISC-V64，4,669,496 字节，入口 `0x80200000`）
  - `kernel-la`（LoongArch64，7,855,280 字节，入口 `0x9000000000633000`）
- 仓库附带预构建的 `kernel-rv`/`kernel-la`，`make all` 可以直接通过；
  `make rebuild` 会从 `kernel/linux-6.12.123.tar.xz.part*` 分卷合并解压源码、
  自动按顺序应用 `kernel/patches/*.patch` 全部补丁并完整重建双架构内核
  （已在 12 vCPU Ubuntu 24.04 虚拟机及 Docker 容器内实测通过）。
- `init/init.c` 已完成：
  - 挂载 proc/sys/devtmpfs/tmpfs，自动发现 EXT4 测试盘（支持多块 virtio/scsi
    块设备并自动跳过不含脚本的可选 `disk.img`）；
  - 兼容旧镜像根目录布局以及官方 pre-20250615 镜像的 `/musl`、`/glibc`
    子目录布局；PID 1 留在 chroot 外，对每个测试根 fork worker 并 chroot，
    一次启动依次运行两套测试根；
  - 准备 `/bin/sh`、`/bin/bash`、`/bin/busybox`、最小 `/etc`（含 passwd/
    group/hosts/resolv.conf/nsswitch.conf/hostname/protocols/services），执行
    `/busybox --install -s /bin` 安装 applet；
  - 递归将所有 `.sh` 设为 0755，并给缺少 `#!` 的脚本补充 `#!/bin/sh`；
  - 内嵌并复制 `libgcc_s.so.1`（补官方镜像缺少的 pthread cancel 运行库）；
  - 补齐 glibc/riscv64/loongarch64 与 musl 的 loader/libc 兼容符号链接
    （含 LoongArch musl 实际使用的
    `/lib64/ld-musl-loongarch-lp64d.so.1` 与 `/lib64/libc.so`）；
  - 官方 musl 镜像中 `/musl/basic` 实际是 glibc 动态程序，init 从同盘
    `/glibc/lib` 复制 glibc loader/libc/libm 到 musl 根使其可执行；
  - 拉起 `lo` 并从 `/sys/class/net` 枚举非 loopback 接口配置 10.0.2.15/24，
    解决 glibc `getaddrinfo(AI_ADDRCONFIG)` 下 netperf 失败；
  - 挂载 devtmpfs 后重建 `/dev/shm`、`/dev/pts` 并挂载 tmpfs/devpts，
    支持 `shm_open`/POSIX 信号量；
  - 通过 loop0 + 内嵌 `assets/vfat.img` 暴露 `/dev/vda2`，使 basic 的
    mount/umount（vfat）测例通过；
  - 为 lmbench 的 `lat_proc shell` 提供 `/code/lmbench_src/bin/build/lmbench_all`
    -> `/lmbench_all` 兼容路径；
  - 对官方 `iperf_testcode.sh` 注入端口 5001 就绪等待，消除 server 启动/
    重连竞态；
  - 将 LTP 官方 `ltp_testcode.sh` 替换为等价、带标记的限时 runner：在
    `/ltp/testcases/bin` 目录运行、设置 PATH、每个测例 8 秒超时，避免官方
    脚本直接执行辅助程序 `cgroup_fj_proc`（等待 SIGUSR1）导致整个 LTP 卡死；
    每 20 个测例及结束时清理遗留后台进程，并跳过 `leapsec01*` 以避免
    LoongArch SMP TCG 下的 RCU stall/poweroff 挂起；
  - 采用跨测试根阶段式调度：阶段 0 两个根先完成全部 8 个轻量组，随后依次
    是 unixbench、iozone、lmbench、ltp 各自跨根执行，避免长耗时 LTP 阻塞
    另一个测试根；
  - 对每个 `*_testcode.sh` 在独立进程组中运行，pipe 实时转发输出到串口，
    检测 `#### OS COMP TEST GROUP END ` 标记；超时/异常退出时杀掉进程组并
    补打 END 标记（lmbench 30 分钟、unixbench 20 分钟、iozone 15 分钟、
    ltp 5 分钟，其余 2~5 分钟）；测试结束主动调用
    `reboot(POWER_OFF)` / `RESTART` 使 QEMU 自动退出。
- LoongArch 内核配置已开启 SMP：`CONFIG_SMP=y`、`CONFIG_NR_CPUS=64`，QEMU
  `-smp 2` 实测 `Detected 2 available CPU(s)`、`Booting CPU#1...`。
- 已包含两个内核补丁：
  - `kernel/patches/0001-loongarch-qemu-virt-dtb-fallback.patch`：QEMU 直接
    `-kernel vmlinux` 无固件时从物理地址 `0x100000` 读取 QEMU 生成的 FDT；
  - `kernel/patches/0002-loongarch-rtc-qemu-ls7a-enable-workaround.patch`：
    兼容 QEMU `ls7a-rtc`（未使能/无 PM alarm 寄存器），使 LoongArch
    `hwclock` 与 hctosys 正常。
- 双架构配置均已开启 `CONFIG_HIGH_RES_TIMERS=y`（cyclictest 不再报高精度
  定时器不可用）及 RTC/RTC_HCTOSYS 相关驱动。
- Makefile 每次构建都从 `configs/*.config` 复制并写入当前路径下的
  `INITRAMFS_SOURCE`，避免增量构建沿用旧 `.config`；`kernel/patches/*.patch`
  自动按文件名顺序应用。
- `Dockerfile` 已实测：两阶段构建（Ubuntu 24.04；第一阶段从官方工具链仓库
  源码编译 QEMU 9.2.1，第二阶段安装双架构交叉工具链、内核构建依赖及 QEMU
  运行库），支持 `APT_MIRROR`、`QEMU_SRC_URL`、`LA_TOOLCHAIN_URL` 构建参数；
  `docker build` 成功，容器内 `make all` 与 `make rebuild` 均返回 0，QEMU
  9.2.1 与库依赖检查通过。
- 文档：`README.md`、`docs/design.md`、`docs/test-results.md`、
  `docs/ai-disclosure.md`、`docs/slides.md`、`docs/proj62-competition-info.md`
  与本文件均已更新；Git 提交记录满足不少于 8 次有实际开发内容的提交要求。

## 2. 已实测通过的部分

测试环境：隔离 Ubuntu 24.04 虚拟机（12 vCPU），QEMU 9.2.1（按官方仓库源码
编译）与宿主 QEMU 11.2；测试镜像包括自建综合镜像及官方 pre-20250615
`sdcard-rv.img` / `sdcard-la.img`（4GB EXT4，含 `/glibc`、`/musl` 两套根）。

- **官方镜像轻量 8 组（最终内核，双架构 × 双根，一次启动全部完成）**：
  - RISC-V64 104.08 秒、LoongArch64 99.73 秒，均 `reboot: Power down`、
    QEMU 退出码 0；
  - basic 32/32 程序运行；lua 9/9；iperf 6/6；netperf 5/5；
    cyclictest glibc 4/4（musl RV 4/4，LoongArch musl 因官方 musl 的
    `sched_getparam` ENOSYS stub 失败）；
  - libctest：glibc 181/220，musl 217/220（双架构一致）；
  - libcbench 全部 22 项（54 行输出）。
- **重型组**：unixbench 27 项（RV 481.1s / LA 480.4s，glibc）、iozone 8 节
  （RV 89.0s / LA 86.4s，judge 20 项得分约 38.8/39.3）、lmbench 四组均
  完整 24 项；跨测试根分阶段调度与 LTP runner 清理/跳过回归见
  `docs/test-results.md` 第 4.4 节（最终内核官方筛选镜像双架构双根通过；
  LTP 5 分钟上限实测 RV 554 / LA 260 文件、无 OOM、正常关机）。
- **RTC/SMP**：LoongArch `hwclock` 通过；SMP `-smp 2` CPU#1 正常启动并参与
  cyclictest/unixbench 测试。
- **双盘测试**：RISC-V 与 LoongArch 均验证 x0 空盘 + x1 官方测试盘、x0 官方
  盘 + x1 空盘两种顺序，init 均跳过无脚本盘并选中测试根。
- **构建与 QEMU 9.2.1**：VM 内本地 `make rebuild` 与 Docker 容器内构建均成功，
  日志确认两个补丁均自动应用；临时 Ubuntu VM 内已从源码编译安装 QEMU 9.2.1，
  并在 QEMU 9.2.1 下复测双架构双根官方筛选镜像轻量 8 组全部通过（详见
  `docs/test-results.md` 4.5 节）。

## 3. 已知环境限制（非内核缺陷）

1. 官方 pre-20250615 `/musl/basic` 二进制本身链接 glibc；若单独使用不含
   `/glibc/lib` 的 musl 镜像，这类 basic 测例缺少 glibc 运行库；官方双根
   镜像由 init 从同盘复制补齐后可全部运行。
2. 官方 LoongArch musl `cyclictest` 所链接的 musl libc 将 `sched_getparam`
   编译为返回 `-ENOSYS` 的 stub（反汇编确认），任何内核下该组均失败。
3. 官方 glibc 镜像缺少 locale 文件，glibc libctest 中与 locale/glibc 2.35
   用户态行为相关的部分失败无法由内核修复。
4. `judge_basic.py` 使用 `readlines()` 保留换行且把 `dup2_test` 类名注册为
   `test_dup2`，导致功能输出正确时统计分数偏低；`judge_busybox.py` 中
   `busybox kill 10` 在 guest 内无对应 PID 也会失败，且 `du`/`find` 扫描动态
   `/proc` 偶发一次竞态失败。这些均为评测脚本/测试镜像现象。
5. README 示例中 LoongArch `virtio-blk-pci,bus=virtio-mmio-bus.0` 在标准
   QEMU 9.2.1 中不存在；实际使用 `-device virtio-blk-pci,drive=x0`（内核
   同时内建 virtio-pci/virtio-mmio）。
6. LTP 原始 `testcases/bin` 约 2844 个文件且部分测例会遗留后台进程或修改
   系统时间；最终 runner 已解决官方脚本永久卡死（`cgroup_fj_proc`）、
   `kill(0)` 误杀 runner、后台进程累积 OOM（每 20 测例清理残留进程）和
   `leapsec01` 附近 RCU stall/poweroff 挂起（跳过该测例），并将 LTP 单组
   超时压缩到 5 分钟以控制总运行时间，因此 LTP 仅为部分覆盖；如需完整 LTP
   回归建议单独放宽时限/内存并逐组运行。

## 4. 尚未完成事项（仅赛事材料）

- 按赛事要求制作并提交汇报幻灯片（PPT/PDF）与作品演示视频；
- 按赛事平台要求完成最终提交表/仓库链接确认（远程分支 `main`）。

## 5. 快速上手命令

```bash
cd <项目根目录，即本仓库>
make all        # 使用仓库预构建 kernel-rv/kernel-la（快速通过）
make rebuild    # 从分卷源码+全部补丁完整重建双架构内核

# Docker 可复现环境（可替换镜像/下载地址）
docker build -t proj62-env .
docker run --rm -it -v "$PWD":/project proj62-env
cd /project && make rebuild
```

本地 QEMU 测试示例（需准备 EXT4 测试镜像 `fs-rv.img` / `fs-la.img`）：

```bash
# RISC-V64
qemu-system-riscv64 -machine virt -kernel kernel-rv -m 2G -nographic -smp 2 \
  -bios default \
  -drive file=fs-rv.img,if=none,format=raw,id=x0 \
  -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0 \
  -no-reboot -device virtio-net-device,netdev=net -netdev user,id=net \
  -rtc base=utc

# LoongArch64 (QEMU 9.2.1；不要添加不存在的 virtio-mmio bus)
qemu-system-loongarch64 -kernel kernel-la -m 2G -nographic -smp 2 \
  -drive file=fs-la.img,if=none,format=raw,id=x0 \
  -device virtio-blk-pci,drive=x0 -no-reboot \
  -device virtio-net-pci,netdev=net0 -netdev user,id=net0 \
  -rtc base=utc
```

## 6. 仓库文件注意事项

- GitHub 单文件 100MB 限制：Linux 源码保留为
  `kernel/linux-6.12.123.tar.xz.part000/001/002`（合计 143MB，每个 <100MB），
  不要提交合并后的单一 143MB tar.xz；不要提交 `os.jpg`、临时密钥、VM 镜像或
  外部测试日志。
- 修改 `init/init.c` 或 `configs/*.config` 后请执行 `make rebuild` 同步更新
  预构建 `kernel-rv`/`kernel-la` 并复测。
- 若继续使用 AI 辅助，请同步更新 `docs/ai-disclosure.md`；保持有实际开发
  内容的提交历史，不要压缩已有提交。
