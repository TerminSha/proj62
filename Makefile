# proj62 — Dual-architecture (RISC-V64 + LoongArch64) contest kernel
#
#   make all       -> produce kernel-rv and kernel-la (ELF); uses prebuilt
#                     images shipped in the repository when present
#   make rebuild   -> force a full source rebuild (extract Linux tarball,
#                     build both kernels and wrap RISC-V Image into ELF)
#   make clean     -> remove build artifacts and kernel images
#
# The kernel is a minimal Linux 6.12.123 kernel with our freestanding
# initramfs test-runner (init/init.c).  See README.md and docs/design.md.

SHELL := /bin/bash
PROJ := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
BUILD := $(PROJ)/build
JOBS ?= $(shell nproc 2>/dev/null || echo 4)

LINUX_VER := 6.12.123
# Source tarball is split into <100MB chunks to satisfy GitHub's file size limit.
LINUX_PARTS := $(sort $(wildcard $(PROJ)/kernel/linux-$(LINUX_VER).tar.xz.part*))
KERNEL_PATCHES := $(sort $(wildcard $(PROJ)/kernel/patches/*.patch))
LINUX_SRC := $(BUILD)/linux-$(LINUX_VER)

# Cross toolchain prefixes (override on the command line if needed)
RV_PREFIX ?= riscv64-linux-gnu-
LA_PREFIX ?= $(shell \
  if command -v loongarch64-linux-gnu-gcc >/dev/null 2>&1; then \
    echo loongarch64-linux-gnu-; \
  elif [ -x /opt/gcc-13.2.0-loongarch64-linux-gnu/bin/loongarch64-linux-gnu-gcc ]; then \
    echo /opt/gcc-13.2.0-loongarch64-linux-gnu/bin/loongarch64-linux-gnu-; \
  elif [ -x /opt/gcc-13.2.0-loongarch64-linux-gnu-nw/bin/loongarch64-linux-gnu-gcc ]; then \
    echo /opt/gcc-13.2.0-loongarch64-linux-gnu-nw/bin/loongarch64-linux-gnu-; \
  elif [ -x /opt/gcc-13.2.0-loongarch64-linux-gnu/bin/loongarch64-linux-gnu-gcc ]; then \
    echo /opt/gcc-13.2.0-loongarch64-linux-gnu/bin/loongarch64-linux-gnu-; \
  elif [ -x $(HOME)/tools/loongarch/gcc-13.2.0-loongarch64-linux-gnu-nw/bin/loongarch64-linux-gnu-gcc ]; then \
    echo $(HOME)/tools/loongarch/gcc-13.2.0-loongarch64-linux-gnu-nw/bin/loongarch64-linux-gnu-; \
  elif [ -x $(HOME)/tools/loongarch/gcc-13.2.0-loongarch64-linux-gnu/bin/loongarch64-linux-gnu-gcc ]; then \
    echo $(HOME)/tools/loongarch/gcc-13.2.0-loongarch64-linux-gnu/bin/loongarch64-linux-gnu-; \
  else \
    echo loongarch64-linux-gnu-; \
  fi)

RV_CC := $(RV_PREFIX)gcc
RV_OBJCOPY := $(RV_PREFIX)objcopy
RV_LD := $(RV_PREFIX)ld
LA_CC := $(LA_PREFIX)gcc

.PHONY: all rebuild build-rv build-la clean initramfs help

all:
	@if [ -f "$(PROJ)/kernel-rv" ] && [ -f "$(PROJ)/kernel-la" ] && [ "$${FORCE_REBUILD:-0}" != "1" ]; then \
	  echo "[proj62] kernel-rv and kernel-la already present (prebuilt, up to date)."; \
	  echo "[proj62] run 'make rebuild' or 'make clean && make all' to rebuild from source."; \
	else \
	  $(MAKE) --no-print-directory rebuild; \
	fi

rebuild: build-rv build-la

help:
	@echo "Targets: all (default), rebuild, clean, initramfs"

# ---------------------------------------------------------------------------
# Initramfs test runner (freestanding PID 1)
# ---------------------------------------------------------------------------
$(BUILD)/init-rv: init/init.c | $(BUILD)
	$(RV_CC) -Os -msmall-data-limit=0 -mno-relax -Wl,--no-relax \
	  -ffreestanding -fno-stack-protector -fno-builtin -nostdlib -static \
	  -no-pie -Wl,--build-id=none -Wl,-e,_start \
	  -march=rv64gc -mabi=lp64d -o $@ $<

$(BUILD)/init-la: init/init.c | $(BUILD)
	$(LA_CC) -Os -ffreestanding -fno-stack-protector -fno-builtin -nostdlib \
	  -static -no-pie -Wl,--build-id=none -Wl,-e,_start -o $@ $<

$(BUILD)/initramfs-rv.cpio: $(BUILD)/init-rv tools/mkcpio.py assets/vfat.img assets/libgcc_s-rv.so.1
	python3 tools/mkcpio.py $< $@ assets/vfat.img assets/libgcc_s-rv.so.1

$(BUILD)/initramfs-la.cpio: $(BUILD)/init-la tools/mkcpio.py assets/vfat.img assets/libgcc_s-la.so.1
	python3 tools/mkcpio.py $< $@ assets/vfat.img assets/libgcc_s-la.so.1

initramfs: $(BUILD)/initramfs-rv.cpio $(BUILD)/initramfs-la.cpio

$(BUILD):
	mkdir -p $@

# ---------------------------------------------------------------------------
# Kernel source preparation (extract tar + apply QEMU direct-boot fix)
# ---------------------------------------------------------------------------
$(BUILD)/.linux-src: $(LINUX_PARTS) | $(BUILD)
	cat $(LINUX_PARTS) | tar -xJf - -C $(BUILD)
	touch $@

$(BUILD)/.linux-patched: $(BUILD)/.linux-src $(KERNEL_PATCHES)
	cd $(LINUX_SRC) && for p in $(KERNEL_PATCHES); do \
	  echo "applying $$p"; patch -p1 --forward < $$p || exit 1; \
	done
	touch $@

# ---------------------------------------------------------------------------
# Kernel images
# ---------------------------------------------------------------------------
build-rv: $(BUILD)/.linux-patched $(BUILD)/initramfs-rv.cpio configs/rv.config configs/rv-wrap.ld
	@mkdir -p $(BUILD)/linux-rv
	@cp configs/rv.config $(BUILD)/linux-rv/.config
	@$(LINUX_SRC)/scripts/config --file $(BUILD)/linux-rv/.config \
	  --set-str INITRAMFS_SOURCE "$(BUILD)/initramfs-rv.cpio"
	@$(MAKE) -s -C $(LINUX_SRC) O=$(BUILD)/linux-rv ARCH=riscv CROSS_COMPILE=$(RV_PREFIX) olddefconfig >/dev/null
	$(MAKE) -C $(LINUX_SRC) O=$(BUILD)/linux-rv ARCH=riscv CROSS_COMPILE=$(RV_PREFIX) -j$(JOBS) Image
	mkdir -p $(BUILD)/wrap-rv
	cp $(BUILD)/linux-rv/arch/riscv/boot/Image $(BUILD)/wrap-rv/Image.bin
	cd $(BUILD)/wrap-rv && $(RV_OBJCOPY) -I binary -O elf64-littleriscv -B riscv:rv64 Image.bin Image.o
	$(RV_LD) -T configs/rv-wrap.ld -o $(PROJ)/kernel-rv $(BUILD)/wrap-rv/Image.o
	@echo "[proj62] built kernel-rv"

build-la: $(BUILD)/.linux-patched $(BUILD)/initramfs-la.cpio configs/la.config
	@mkdir -p $(BUILD)/linux-la
	@cp configs/la.config $(BUILD)/linux-la/.config
	@$(LINUX_SRC)/scripts/config --file $(BUILD)/linux-la/.config \
	  --set-str INITRAMFS_SOURCE "$(BUILD)/initramfs-la.cpio"
	@$(MAKE) -s -C $(LINUX_SRC) O=$(BUILD)/linux-la ARCH=loongarch CROSS_COMPILE=$(LA_PREFIX) olddefconfig >/dev/null
	$(MAKE) -C $(LINUX_SRC) O=$(BUILD)/linux-la ARCH=loongarch CROSS_COMPILE=$(LA_PREFIX) -j$(JOBS) vmlinux
	cp $(BUILD)/linux-la/vmlinux $(PROJ)/kernel-la
	@echo "[proj62] built kernel-la"

clean:
	rm -rf $(BUILD) kernel-rv kernel-la
