FROM ubuntu:24.04 AS qemu-builder

ARG DEBIAN_FRONTEND=noninteractive
ARG APT_MIRROR=http://mirrors.tuna.tsinghua.edu.cn/ubuntu
ARG QEMU_SRC_URL=https://github.com/zhouzhouyi-hub/os-contest-image/raw/master/qemu-9.2.1.tar.xz

RUN rm -f /etc/apt/sources.list.d/ubuntu.sources && \
    printf 'Types: deb\nURIs: %s\nSuites: noble noble-updates noble-security\nComponents: main restricted universe multiverse\nSigned-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg\n' "${APT_MIRROR}" \
      > /etc/apt/sources.list.d/ubuntu.sources && \
    apt-get update && apt-get install -y --no-install-recommends \
      build-essential ninja-build pkg-config libglib2.0-dev libpixman-1-dev \
      libslirp-dev device-tree-compiler libfdt-dev git python3 python3-venv \
      ca-certificates curl xz-utils && \
    rm -rf /var/lib/apt/lists/*

# QEMU 9.2.1 matches the official contest test environment and includes the
# fixed LoongArch virt FDT memory-node generation (Ubuntu 24.04's QEMU 8.2
# has broken LoongArch virt memory reg cells).
RUN mkdir -p /tmp/qemu && \
    curl -L --retry 5 -o /tmp/qemu.tar.xz "${QEMU_SRC_URL}" && \
    tar xJf /tmp/qemu.tar.xz -C /tmp/qemu --strip-components=1 && \
    cd /tmp/qemu && \
    ./configure --prefix=/opt/qemu-9.2.1 \
      --target-list=riscv64-softmmu,loongarch64-softmmu \
      --enable-slirp --disable-docs --disable-werror && \
    ninja -C build -j"$(nproc)" && ninja -C build install && \
    rm -rf /tmp/qemu /tmp/qemu.tar.xz

FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive
ENV TZ=Asia/Shanghai

# Optional mirror override build args:
#   docker build --build-arg APT_MIRROR=http://mirrors.tuna.tsinghua.edu.cn/ubuntu .
ARG APT_MIRROR=http://mirrors.tuna.tsinghua.edu.cn/ubuntu

RUN rm -f /etc/apt/sources.list.d/ubuntu.sources && \
    printf 'Types: deb\nURIs: %s\nSuites: noble noble-updates noble-security\nComponents: main restricted universe multiverse\nSigned-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg\n' "${APT_MIRROR}" \
      > /etc/apt/sources.list.d/ubuntu.sources && \
    apt-get update && apt-get install -y --no-install-recommends \
      build-essential gcc-riscv64-linux-gnu binutils-riscv64-linux-gnu \
      flex bison libssl-dev libelf-dev bc cpio xz-utils python3 git patch \
      ca-certificates curl file e2fsprogs busybox-static dosfstools kmod \
      libglib2.0-0t64 libpixman-1-0 libslirp0 libfdt1 zlib1g && \
    rm -rf /var/lib/apt/lists/*

COPY --from=qemu-builder /opt/qemu-9.2.1 /opt/qemu-9.2.1

# LoongArch64 cross toolchain from the contest's public development image
# repository (same toolchain used by the official os-contest container).
ARG LA_TOOLCHAIN_URL=https://github.com/zhouzhouyi-hub/os-contest-image/raw/master/gcc-13.2.0-loongarch64-linux-gnu.tgz
RUN mkdir -p /opt && \
    curl -L --retry 5 -o /tmp/la-toolchain.tgz "${LA_TOOLCHAIN_URL}" && \
    tar xzf /tmp/la-toolchain.tgz -C /opt && \
    rm -f /tmp/la-toolchain.tgz

ENV PATH="/opt/qemu-9.2.1/bin:/opt/gcc-13.2.0-loongarch64-linux-gnu/bin:${PATH}"

WORKDIR /project
CMD ["/bin/bash"]
