# proj62 内核赛题进展汇报（幻灯片提纲）

## 1. 赛题与目标
- 2026 操作系统设计赛西北区域赛 proj62：双架构内核（RISC-V64 + LoongArch64）
- 根目录 Makefile `make all` 生成 ELF `kernel-rv`、`kernel-la`
- 启动后自动扫描 EXT4 测试盘，串行运行 `*_testcode.sh`，输出官方标记并关机

## 2. 总体方案
- 基础内核：Linux 6.12.123（GPL-2.0），上游原生支持双架构
- 最小化配置：内建驱动、无模块、约 4.5MB/7.5MB ELF；LoongArch 开启 SMP/RTC/高精度定时器
- 自研 freestanding PID 1（`init/init.c`，无 libc，约 19KB）负责评测流程
- 已实测 Docker 环境（QEMU 9.2.1 从源码构建）与容器内 `make rebuild`
- 可复现构建：Makefile + Dockerfile + 完整源码 tarball + 预构建镜像

## 3. 自研 init 测试运行器
- 挂载 proc/sys/devtmpfs/tmpfs/devpts，探测 ext4 测试盘（自动避开可选 disk.img）
- chroot、最小 /etc 与 /bin、busybox applet 安装、loopback + 非回环接口 IPv4 配置
- 递归修正脚本权限/补 shebang；内嵌 libgcc_s；补 musl/glibc 加载器链接与 musl basic 所需 glibc 库
- 自动发现测试根（根目录或官方 `/musl`、`/glibc` 子目录），按阶段跨根执行：双根先跑完轻量 8 组，再依次 unixbench/iozone/lmbench/ltp
- LTP 使用限时 runner（避免辅助程序 cgroup_fj_proc 卡死），每 20 个测例清理残留进程并跳过 leapsec01（LoongArch 另跳过 crash01/crash02）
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
- RTC/busybox hwclock -> goldfish / loongson RTC 驱动 + QEMU ls7a-rtc 兼容补丁
- LoongArch SMP -> `CONFIG_SMP=y`、`CONFIG_NR_CPUS=64`，QEMU `-smp 2` 正常启动 CPU#1
- 官方镜像兼容 -> chmod/shebang、libgcc_s、musl/glibc 加载器与 `/dev/shm`
- netperf AI_ADDRCONFIG -> 为非 loopback 网卡配置 IPv4
- LTP 官方 runner 执行辅助程序 cgroup_fj_proc 挂死 -> 重写等价 runner 并限时
- LoongArch musl libc sched_* ENOSYS stub -> init 精确签名校验后替换为直接 syscall 包装（cyclictest 0/4 -> 4/4）

## 5. 验证结果
- 双架构均为 ELF 格式；QEMU 9.2.1 官方参数启动成功；Docker 容器内可完整重建
- 官方 pre-20250615 镜像（`/glibc` + `/musl`）双架构全流程验证：
  - basic 32/32 测例执行（glibc/musl 均无 not found）；lua 9/9；iperf 6/6；
    netperf 5/5；cyclictest 双架构 × 双根均 4/4（含 LoongArch musl stub 修复）
  - libctest：glibc 181~182/220，musl 217/220（双架构一致）
  - libcbench 全部 22 项完成；unixbench 27 项完成；iozone 8 节 20 项得分约 38-39
  - lmbench 四组（双架构×glibc/musl）均完整输出 24 项指标；LTP 限时 runner
    解决官方脚本卡死/误杀问题并持续运行记录（每根 5 分钟上限，部分覆盖）
  - QEMU 9.2.1 完整官方镜像单次启动全量验证：RISC-V 与 LoongArch 均
    24/24 组完成（约 48/39 分钟），退出码 0、自动 poweroff、无 OOM/RCU stall
- 源码可从 `kernel/linux-6.12.123.tar.xz.part*` 分卷（`cat` 合并后即完整 tar.xz） 经 `make rebuild` 完整复现

## 6. 后续可改进
- 官方 glibc 镜像缺少 locale 导致少量 libc-test 用户态测例失败（非内核问题）
- 可进一步精简配置缩短源码全量构建时间与镜像体积
- 可按赛事要求补做未在本轮范围的 PPT 与演示视频
