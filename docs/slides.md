# proj62 内核赛题进展汇报（幻灯片提纲）

## 1. 赛题与目标
- 2026 操作系统设计赛西北区域赛 proj62：双架构内核（RISC-V64 + LoongArch64）
- 根目录 Makefile `make all` 生成 ELF `kernel-rv`、`kernel-la`
- 启动后自动扫描 EXT4 测试盘，串行运行 `*_testcode.sh`，输出官方标记并关机

## 2. 总体方案
- 基础内核：Linux 6.12.123（GPL-2.0），上游原生支持双架构
- 最小化配置：内建驱动、无模块、约 4~7MB ELF
- 自研 freestanding PID 1（`init/init.c`，无 libc，约 15KB/19KB）负责评测流程
- 可复现构建：Makefile + Dockerfile + 完整源码 tarball + 预构建镜像

## 3. 自研 init 测试运行器
- 挂载 proc/sys/devtmpfs/tmpfs，探测 ext4 测试盘（自动避开可选 disk.img）
- chroot、最小 /etc 与 /bin、busybox applet 安装、loopback 拉起
- 自动发现测试根（根目录或官方 `/musl`、`/glibc` 子目录），worker chroot 后按优先级运行 `*_testcode.sh`
- pipe 实时转发输出、检测 END 标记、按组超时、进程组清理、失败补打 END
- 结束时 poweroff / restart，保证 QEMU 自动退出

## 4. 关键技术问题与解决
- RISC-V vmlinux LMA=0 与 QEMU MROM 重叠 -> 封装 Image 为入口 0x80200000 ELF
- QEMU 8.2 旧 `riscv,isa` -> `CONFIG_RISCV_ISA_FALLBACK`
- RISC-V 用户态浮点非法指令 -> `CONFIG_FPU=y`
- freestanding init gp-relative 崩溃 -> `-mno-relax -Wl,--no-relax`
- LoongArch QEMU 直接 kernel 启动无输出 -> `fdt_setup()` 回退读取 0x100000 FDT
- LoongArch 动态库搜索路径 -> 补齐 `/lib64`、`/usr/lib64`、musl loader 链接
- basic mount/umount -> loop0 + 内嵌 vfat 绑定 `/dev/vda2`
- RTC/busybox hwclock -> goldfish / loongson RTC 驱动

## 5. 验证结果
- 双架构均为 ELF 格式；QEMU 9.2.1 官方参数启动成功
- RISC-V 512MB 启动；LoongArch 2GB 启动；均自动扫描 EXT4 并关机
- basic 32/32 功能通过（含 mount/umount）；动态 glibc 通过；busybox 54/57
  （其余为测试清单版本差异）；LoongArch 综合镜像耗时约 6.25s
- 源码可从 `kernel/linux-6.12.123.tar.xz.part*` 分卷（`cat` 合并后即完整 tar.xz） 经 `make rebuild` 完整复现

## 6. 后续可改进
- 更多测试组（lua/libctest/lmbench/iozone/ltp）在完整官方镜像上的长跑验证
- 精简配置进一步缩短源码全量构建时间与镜像体积
- 完善 LoongArch RTC（QEMU ls7a-rtc）兼容
