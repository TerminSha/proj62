# AI 辅助开发披露

按照赛事要求，对本项目中使用 AI 辅助开发的情况披露如下：

- 使用的工具：OpenCode 编程代理环境，底层模型 DeepSeek V4.1 Flash（1214）。
- 使用场景：
  1. 阅读赛题说明与官方测试脚本，梳理自动评测流程与输出标记要求；
  2. 辅助编写 freestanding init 测试运行器 `init/init.c`、initramfs 打包脚本
     `tools/mkcpio.py`；
  3. 辅助排查 RISC-V / LoongArch64 在 QEMU 直接内核启动过程中的问题（如
     RISC-V ELF 物理地址与 MROM 重叠、旧设备树 `riscv,isa` 兼容选项、FPU
     配置、LoongArch QEMU virt 直接启动时设备树地址回退等）；
  4. 辅助整理 Makefile、Dockerfile、设计文档与测试报告；
  5. 辅助生成和运行本地冒烟测试镜像/测试脚本；
  6. 辅助排查官方 pre-20250615 测试镜像兼容性问题（musl/glibc 动态加载器、
     libgcc_s、脚本权限/shebang、LTP runner 卡死、netperf 地址解析等）并
     根据实测日志修复 `init/init.c`、内核配置与 Dockerfile。
- 人工核对与测试：所有配置、补丁、内核构建和 QEMU/Docker 测试均在隔离的
  Ubuntu 24.04 虚拟机中实际执行并核对结果；AI 生成内容不作为未经测试的
  最终依据。
- 记录：开发过程可在项目文件修改记录及最终 git 提交历史中追溯；完整
  测试结果与已知限制见 `docs/test-results.md` 与 `docs/handoff.md`。
