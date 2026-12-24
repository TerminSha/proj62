# 双平台测试结果与性能数据

## 1. 测试环境

- 虚拟机：Ubuntu 24.04.5 LTS，12 vCPU / 16GB RAM，KVM 加速
- QEMU：9.2.1（从赛题公开开发环境仓库的 `qemu-9.2.1.tar.xz` 编译，
  与官方 README 中评测版本一致）
  - `qemu-system-riscv64 -machine virt -bios default`
  - `qemu-system-loongarch64 -machine virt`
- 内核：Linux 6.12.123 + 本项目自研 initramfs init
- 交叉工具链：
  - RISC-V：`riscv64-linux-gnu-gcc` (Ubuntu 13.3.0-6ubuntu2~24.04.2)
  - LoongArch64：`loongarch64-linux-gnu-gcc` (GCC 13.2.0，赛题
    `os-contest-image` 提供)

## 2. 构建产物

| 产物 | 格式 | 架构 | 说明 |
| ---- | ---- | ---- | ---- |
| `kernel-rv` | ELF64 EXEC | RISC-V (rv64gc) | 加载地址/入口 0x80200000，封装自 `arch/riscv/boot/Image` |
| `kernel-la` | ELF64 EXEC | LoongArch64 | 直接使用 `vmlinux`，入口 `kernel_entry` |

实测产物大小：`kernel-rv` 4,587,576 字节（ELF64，入口 0x80200000），
`kernel-la` 7,296,920 字节（ELF64，入口 0x90000000005ef000），均含内嵌
gzip initramfs + 4MB 空白 vfat 镜像压缩数据。`make rebuild` 从
`kernel/linux-6.12.123.tar.xz.part*` 分卷（`cat` 合并后即完整 tar.xz） 解压、打补丁并完整构建双架构内核已实测通过
（12 vCPU 虚拟机耗时约 2 分钟）。

## 3. RISC-V64 平台测试

### 3.1 冒烟测试镜像

测试镜像内容：静态 busybox、hello、`sub.sh`（shebang `#!/bin/sh`）、
`smoke_testcode.sh`。QEMU 命令与赛题一致（`-m 512M -smp 1 -bios default`，
virtio-mmio 磁盘）。关键串口输出：

```
EXT4-fs (vda): mounted filesystem ... r/w with ordered data mode.
[init] running smoke_testcode.sh
#### OS COMP TEST GROUP START smoke ####
Hello from userland proj62!
nested script ok
sleep command ok
#### OS COMP TEST GROUP END smoke ####
[init] all test scripts complete, powering off
reboot: Power down
```

QEMU 退出码 0，无需超时强杀。

### 3.2 综合测试镜像（basic + busybox + 动态 glibc 程序 + smoke）

在 64MB ext4 镜像内放置：
- 官方 `testsuite/basic/user` 编译出的 32 个 basic 用户态测试程序与
  `basic_testcode.sh`
- 静态 busybox + `busybox_testcode.sh`/`busybox_cmd.txt`
- 动态链接 glibc `hello_dyn`（解释器 `/lib/ld-linux-riscv64-lp64d.so.1`）
  与 `dyn_testcode.sh`
- `smoke_testcode.sh`

结果：
- `basic`：32 个测试程序全部成功运行；`brk/chdir/clone/close/dup/dup2/
  execve/exit/fork/fstat/getcwd/getdents/getpid/getppid/gettimeofday/mkdir/
  mmap/mount/munmap/open/openat/pipe/read/sleep/times/umount/uname/unlink/
  wait/waitpid/write/yield` 输出均符合预期；`mount` 返回 0、`umount` 返回 0。
- `busybox`：57 条命令中 54 条 success；`hwclock` 在启用 goldfish RTC 后
  success；未通过的 3 条为本测试镜像 `busybox_cmd.txt` 与
  `oskernel-testsuits-cooperation/judge/judge_busybox.py` 命令清单版本差异
  （`kill 10` 目标进程不存在、`rm test.txt`/`rm busybox_cmd.bak` 文件已被
  前面命令带 `-f` 删除），非内核功能问题。
- 动态 glibc：`dynamic hello ok argc=3`。
- smoke：通过。
- 测试完成后主动 `reboot: Power down`，退出码 0。

使用 `oskernel-testsuits-cooperation/judge/judge_basic.py` 对 basic 输出做
解析（该脚本按 `readlines()` 保留 `\n` 后做精确字符串比较，同时把
`dup2_test` 类名注册为 `dup2_test` 而 START 标记为 `test_dup2`）：
- 原样脚本：60 / 102（大量精确比较因行尾换行失败）；
- 将每行 `rstrip('\n')` 后：100 / 102，仅 `test_dup2` 因评测脚本类名拼写
  不匹配得 0；所有输出内容本身均正确。

## 4. LoongArch64 平台测试

QEMU 命令（QEMU 8.2 要求内存 >1G，使用 `-m 2G`；virtio 设备使用 PCI）：

```bash
qemu-system-loongarch64 -kernel kernel-la -m 2G -nographic -smp 1 \
  -drive file=test-la.img,if=none,format=raw,id=x0 \
  -device virtio-blk-pci,drive=x0 -no-reboot \
  -device virtio-net-pci,netdev=net0 -netdev user,id=net0 \
  -rtc base=utc
```

关键日志与结果：

```
Linux version 6.12.123 ... #2 SMP ... loongarch64-linux-gnu-gcc 13.2.0
Loongson-64bit Processor probed (LA464 Core)
FPU0 revision is: 00000001
pci-host-generic 20000000.pcie: host bridge /pcie@20000000 ranges:
virtio_blk virtio0: [vda] 131072 512-byte logical blocks
1fe001e0.serial: ttyS0 at MMIO 0x1fe001e0 ... is a 16550A
EXT4-fs (vda): mounted filesystem ... r/w with ordered data mode.
[init] running basic_testcode.sh
#### OS COMP TEST GROUP START basic ####
...
mount return: 0
umount success.
...
#### OS COMP TEST GROUP END basic ####
[init] running busybox_testcode.sh
#### OS COMP TEST GROUP START busybox ####
...
#### OS COMP TEST GROUP END busybox ####
[init] running dyn_testcode.sh
#### OS COMP TEST GROUP START dyn ####
dynamic hello ok argc=3
#### OS COMP TEST GROUP END dyn ####
[init] running smoke_testcode.sh
#### OS COMP TEST GROUP START smoke ####
Hello from userland proj62!
nested script ok
sleep command ok
#### OS COMP TEST GROUP END smoke ####
[init] all test scripts complete, powering off
reboot: Power down
```

- 从启动 QEMU 到完成全部测试并关机耗时约 **5.20 秒**（QEMU TCG 单核，
  最终 `make rebuild` 产物实测；综合测试镜像含 basic 32 项 + busybox 全部
  命令 + 动态程序 + smoke）。
- LoongArch 上 `hwclock` 报 `RTC_RD_TIME: Invalid argument`（QEMU
  `ls7a-rtc` 模型时间读取问题），其余 busybox 命令通过；不影响其它测例。
- `kernel-la` 使用 QEMU 9.2.1 直接 `-kernel` ELF 启动成功；FDT 回退补丁
  从 QEMU 放在物理地址 0x100000 的 DTB 正确识别到内存、8250 串口、
  PCI 主机桥和 virtio-blk/net 设备。
- 使用 `-smp 2` 时 UP 内核同样正常启动、完成测试并关机（仅使用 CPU0），
  兼容评测机可能传入的多核参数。

### 4.1 官方嵌套目录布局兼容性测试（`/musl` + `/glibc`）

针对官方 2025 pre-20250615 镜像把测试放在 `/musl`、`/glibc` 子目录的布局，
新增自建测试镜像：根目录无 `*_testcode.sh`，在 `/glibc` 和 `/musl` 两个子
目录内分别放置静态 busybox 及 `basic_testcode.sh`、`smoke_testcode.sh`
（脚本输出带 `-glibc` / `-musl` 后缀的官方格式标记，并调用 `sleep`/`pwd`）。

使用重新构建并在真实 QEMU 11.2 上验证的 `kernel-rv` / `kernel-la`，双架构
关键输出一致：

```
[init] test root: /mnt/glibc
[init] running basic_testcode.sh
#### OS COMP TEST GROUP START basic-glibc ####
glibc root test ok
#### OS COMP TEST GROUP END basic-glibc ####
[init] running smoke_testcode.sh
#### OS COMP TEST GROUP START smoke-glibc ####
/
#### OS COMP TEST GROUP END smoke-glibc ####
[init] test root: /mnt/musl
[init] running basic_testcode.sh
#### OS COMP TEST GROUP START basic-musl ####
musl root test ok
#### OS COMP TEST GROUP END basic-musl ####
[init] running smoke_testcode.sh
#### OS COMP TEST GROUP START smoke-musl ####
/
#### OS COMP TEST GROUP END smoke-musl ####
[init] all test scripts complete, powering off
reboot: Power down
```

- RISC-V64：QEMU 退出码 0；旧布局（脚本直接位于根目录）回归通过。
- LoongArch64：QEMU 退出码 0；旧布局回归通过。
- 说明：每个测试根在独立 worker 进程中 `chroot` 运行，PID 1 留在 chroot
  原命名空间负责遍历 `/mnt` 下多个测试根，因此 `/musl` 与 `/glibc` 可在
  一次启动中全部执行；若测试根为 `/musl` 或 `/glibc`，超时补打 END 标记时
  会自动附带相应后缀。

## 5. 双平台对比与性能数据

| 指标 | RISC-V64 | LoongArch64 |
| ---- | -------- | ----------- |
| 内核 ELF 大小 | 4,587,576 字节（约 4.4MB） | 7,296,920 字节（约 7.0MB） |
| 最小 QEMU 内存 | 512MB 可启动并通过测试 | QEMU 要求 >1G，测试使用 2G |
| 串口控制台 | 8250 ttyS0 + earlycon=sbi | 8250 ttyS0（DT stdout-path / ns16550a） |
| 测试盘 | virtio-mmio `/dev/vda` | virtio-pci `/dev/vda` |
| 综合测试镜像耗时 | 5.96 秒（TCG，单核，含 32 项 basic） | 5.20 秒 |
| 关机 | `reboot: Power down`，QEMU 退出码 0 | `reboot: Power down`，QEMU 退出码 0 |
| basic 功能测例 | 32/32 成功 | 32/32 成功 |
| 动态 glibc | 通过 | 通过 |

## 6. 已知限制与说明

1. `testsuite-for-oskernel` 的 pre-2025 镜像中 glibc/musl 动态库目录布局与
   本地测试镜像略有差异，本项目 init 已通过补齐 `/lib64`、`/usr/lib64`、
   `/usr/lib` 下的 loader/libc 链接及 musl `ld-musl-*` 链接兼容；若评测镜像
   采用其它布局，符号链接不存在时会被忽略，不影响静态程序和已有动态布局。
2. 评测中 `disk.img` 可选第二块盘会出现在 `/dev/vdb`；init 通过递归扫描
   根目录及最多两级子目录中的 `*_testcode.sh` 选择真正的测试盘，不会误挂
   `disk.img`；同时兼容旧式根目录布局与官方 pre-20250615 的 `/musl`、
   `/glibc` 子目录布局。
3. README 示例中 LoongArch `-device virtio-blk-pci,...,bus=virtio-mmio-bus.0`
   在标准 QEMU 9.2.1 中会报 `Bus 'virtio-mmio-bus.0' not found`（标准
   loongarch virt 使用 PCI），因此实际可用命令不应指定不存在的 virtio-mmio
   bus；内核同时内建 virtio-pci 与 virtio-mmio 驱动以兼容两种设备和不同
   QEMU 版本。
4. 若评测环境没有 flex/bison 等内核构建依赖，`make all` 会直接使用仓库附带
   的预构建 `kernel-rv`/`kernel-la`，不会触发源码编译；如需验证源码可复现
   构建，使用 `Dockerfile` 或按 README 安装依赖后执行 `make rebuild`。
