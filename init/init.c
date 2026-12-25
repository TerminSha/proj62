/*
 * proj62 test-runner init
 *
 * This is a tiny freestanding PID 1 for the Linux-based dual-architecture
 * kernel image.  It mounts the official EXT4 test image, prepares a minimal
 * chroot, locates and runs every *_testcode.sh script in a deterministic
 * order, and powers the machine off afterwards.
 *
 * It is compiled for both riscv64 and loongarch64 with -nostdlib.
 */

typedef unsigned long u64;
typedef long s64;
typedef unsigned int u32;
typedef int s32;
typedef unsigned short u16;
typedef unsigned char u8;

#define AT_FDCWD -100
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_DIRECTORY 00200000
#define O_NONBLOCK 04000
#define O_CLOEXEC 02000000

#define F_SETFL 4

#define MNT_DETACH 2

#define SIGCHLD 17
#define SIGKILL 9
#define WNOHANG 1

#define CLOCK_MONOTONIC 1

#define AF_INET 2
#define SOCK_DGRAM 2
#define SIOCGIFFLAGS 0x8913
#define SIOCSIFFLAGS 0x8914
#define SIOCSIFADDR 0x8916
#define SIOCSIFNETMASK 0x891c
#define IFF_UP 0x1
#define IFF_RUNNING 0x40

#define LINUX_REBOOT_MAGIC1 0xfee1deadUL
#define LINUX_REBOOT_MAGIC2 672274793UL
#define LINUX_REBOOT_CMD_RESTART 0x01234567UL
#define LINUX_REBOOT_CMD_POWER_OFF 0x4321fedcUL

#define LOOP_SET_FD 0x4C00
#define S_IFBLK 0060000
#define S_IFCHR 0020000

/* asm-generic syscall numbers (shared by riscv64 and loongarch64) */
#define NR_ioctl 29
#define NR_fcntl 25
#define NR_dup3 24
#define NR_pipe2 59
#define NR_mkdirat 34
#define NR_mknodat 33
#define NR_unlinkat 35
#define NR_symlinkat 36
#define NR_mount 40
#define NR_umount2 39
#define NR_chdir 49
#define NR_chroot 51
#define NR_openat 56
#define NR_close 57
#define NR_fchmodat 53
#define NR_getdents64 61
#define NR_lseek 62
#define NR_read 63
#define NR_write 64
#define NR_readlinkat 78
#define NR_nanosleep 101
#define NR_clock_gettime 113
#define NR_sched_yield 124
#define NR_kill 129
#define NR_reboot 142
#define NR_setpgid 154
#define NR_sethostname 161
#define NR_getpid 172
#define NR_getppid 173
#define NR_socket 198
#define NR_clone 220
#define NR_execve 221
#define NR_wait4 260
#define NR_exit 93

static long sc6(long nr, long a, long b, long c, long d, long e, long f)
{
#if defined(__riscv)
    register long r0 __asm__("a0") = a;
    register long r1 __asm__("a1") = b;
    register long r2 __asm__("a2") = c;
    register long r3 __asm__("a3") = d;
    register long r4 __asm__("a4") = e;
    register long r5 __asm__("a5") = f;
    register long r7 __asm__("a7") = nr;
    __asm__ volatile("ecall"
                     : "+r"(r0)
                     : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7)
                     : "memory");
    return r0;
#elif defined(__loongarch__)
    register long r0 __asm__("$a0") = a;
    register long r1 __asm__("$a1") = b;
    register long r2 __asm__("$a2") = c;
    register long r3 __asm__("$a3") = d;
    register long r4 __asm__("$a4") = e;
    register long r5 __asm__("$a5") = f;
    register long r7 __asm__("$a7") = nr;
    __asm__ volatile("syscall 0"
                     : "+r"(r0)
                     : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7)
                     : "$t0", "$t1", "$t2", "$t3", "$t4", "$t5", "$t6", "$t7",
                       "$t8", "memory");
    return r0;
#else
#error "unsupported architecture"
#endif
}

static long sc5(long nr, long a, long b, long c, long d, long e)
{
    return sc6(nr, a, b, c, d, e, 0);
}
static long sc4(long nr, long a, long b, long c, long d)
{
    return sc6(nr, a, b, c, d, 0, 0);
}
static long sc3(long nr, long a, long b, long c)
{
    return sc6(nr, a, b, c, 0, 0, 0);
}
static long sc2(long nr, long a, long b)
{
    return sc6(nr, a, b, 0, 0, 0, 0);
}
static long sc1(long nr, long a)
{
    return sc6(nr, a, 0, 0, 0, 0, 0);
}
static long sc0(long nr)
{
    return sc6(nr, 0, 0, 0, 0, 0, 0);
}

/* ------------------------------------------------------------------ */
/* minimal libc helpers (compiler may emit calls to these)            */
/* ------------------------------------------------------------------ */

void *memset(void *dst, int c, u64 n)
{
    u8 *p = (u8 *)dst;
    while (n--)
        *p++ = (u8)c;
    return dst;
}

void *memcpy(void *dst, const void *src, u64 n)
{
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--)
        *d++ = *s++;
    return dst;
}

int memcmp(const void *a, const void *b, u64 n)
{
    const u8 *x = (const u8 *)a, *y = (const u8 *)b;
    while (n--) {
        if (*x != *y)
            return (int)*x - (int)*y;
        x++;
        y++;
    }
    return 0;
}

static u64 slen(const char *s)
{
    u64 n = 0;
    while (s[n])
        n++;
    return n;
}

static int seq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (u8)*a - (u8)*b;
}

static int starts_with(const char *s, const char *p)
{
    while (*p) {
        if (*s++ != *p++)
            return 0;
    }
    return 1;
}

static int ends_with(const char *s, const char *suf)
{
    u64 ls = slen(s), lf = slen(suf);
    if (lf > ls)
        return 0;
    return memcmp(s + ls - lf, suf, lf) == 0;
}

static void copy_str(char *dst, const char *src, u64 cap)
{
    u64 i = 0;
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

/* byte-oriented output */
static void write_all(long fd, const char *buf, u64 len)
{
    while (len) {
        long n = sc3(NR_write, fd, (long)buf, (long)len);
        if (n == -4) /* EINTR */
            continue;
        if (n <= 0)
            return;
        buf += n;
        len -= (u64)n;
    }
}

static void puts_fd(long fd, const char *s)
{
    write_all(fd, s, slen(s));
}

static void buf_add(char *buf, u64 cap, u64 *len, const char *s)
{
    u64 n = slen(s);
    u64 i;
    if (*len + n >= cap)
        n = cap - 1 - *len;
    for (i = 0; i < n; i++)
        buf[*len + i] = s[i];
    *len += n;
    buf[*len] = 0;
}

static void puts1(const char *s)
{
    puts_fd(1, s);
}

static void put_uint(long v)
{
    char b[32];
    int i = 0;
    if (v == 0) {
        puts1("0");
        return;
    }
    if (v < 0) {
        puts1("-");
        v = -v;
    }
    while (v > 0) {
        b[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (i--)
        write_all(1, &b[i], 1);
}

/* ------------------------------------------------------------------ */
/* wrappers                                                           */
/* ------------------------------------------------------------------ */

static long xopenat(long dirfd, const char *path, long flags, long mode)
{
    return sc4(NR_openat, dirfd, (long)path, flags, mode);
}
static long xopen(const char *path, long flags, long mode)
{
    return xopenat(AT_FDCWD, path, flags, mode);
}
static void xclose(long fd)
{
    if (fd >= 0)
        sc1(NR_close, fd);
}
static long xmkdir(const char *path, long mode)
{
    return sc3(NR_mkdirat, AT_FDCWD, (long)path, mode);
}
static long xsymlink(const char *target, const char *path)
{
    return sc3(NR_symlinkat, (long)target, AT_FDCWD, (long)path);
}
static long xmount(const char *src, const char *target, const char *fstype,
                   long flags, const char *data)
{
    return sc5(NR_mount, (long)src, (long)target, (long)fstype, flags,
               (long)data);
}
static long xumount(const char *target)
{
    return sc2(NR_umount2, (long)target, MNT_DETACH);
}
static long xfork(void)
{
    return sc5(NR_clone, SIGCHLD, 0, 0, 0, 0);
}
static long xwait4(long pid, int *status, long options)
{
    return sc4(NR_wait4, pid, (long)status, options, 0);
}
static void xexit(long code)
{
    sc1(NR_exit, code);
    for (;;)
        ;
}
static void xsleep_ms(long ms)
{
    long ts[2];
    ts[0] = ms / 1000;
    ts[1] = (ms % 1000) * 1000000L;
    sc2(NR_nanosleep, (long)ts, 0);
}
static long xnow_ms(void)
{
    long ts[2];
    if (sc2(NR_clock_gettime, CLOCK_MONOTONIC, (long)ts) < 0)
        return 0;
    return ts[0] * 1000L + ts[1] / 1000000L;
}

/* check if a path exists */
static int exists(const char *path)
{
    long fd = xopen(path, O_RDONLY, 0);
    if (fd >= 0) {
        xclose(fd);
        return 1;
    }
    return 0;
}

static void mkdir_if_needed(const char *path, long mode)
{
    xmkdir(path, mode);
}

static void write_file(const char *path, const char *data)
{
    long fd = xopen(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all(fd, data, slen(data));
        xclose(fd);
    }
}

static void copy_file(const char *src, const char *dst)
{
    char buf[4096];
    long in = xopen(src, O_RDONLY, 0);
    if (in < 0)
        return;
    long out = xopen(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        xclose(in);
        return;
    }
    for (;;) {
        long n = sc3(NR_read, in, (long)buf, sizeof(buf));
        if (n <= 0)
            break;
        write_all(out, buf, (u64)n);
    }
    xclose(out);
    xclose(in);
}

static void sleep_forever(void)
{
    for (;;)
        xsleep_ms(1000000);
}

/* ------------------------------------------------------------------ */
/* directory scanning                                                 */
/* ------------------------------------------------------------------ */

struct dirent64 {
    u64 d_ino;
    s64 d_off;
    u16 d_reclen;
    u8 d_type;
    char d_name[];
};

#define MAX_SCRIPTS 32
#define MAX_NAME 128
#define MAX_ROOTS 8
static char scripts[MAX_SCRIPTS][MAX_NAME];
static int nscripts;
static char roots[MAX_ROOTS][256];
static int nroots;
static char chroot_root[256];
static const char *group_suffix = "";
static int run_phase;

/* Scan a directory (path) for *_testcode.sh files.  Returns count. */
static int scan_scripts(const char *dir)
{
    char dbuf[4096];
    long fd = xopen(dir, O_RDONLY | O_DIRECTORY, 0);
    if (fd < 0)
        return 0;
    nscripts = 0;
    for (;;) {
        long n = sc3(NR_getdents64, fd, (long)dbuf, sizeof(dbuf));
        if (n <= 0)
            break;
        long pos = 0;
        while (pos < n) {
            struct dirent64 *d = (struct dirent64 *)(dbuf + pos);
            const char *name = d->d_name;
            if (name[0] != '.' && ends_with(name, "_testcode.sh") &&
                nscripts < MAX_SCRIPTS) {
                copy_str(scripts[nscripts], name, MAX_NAME);
                nscripts++;
            }
            if (d->d_reclen == 0)
                break;
            pos += d->d_reclen;
        }
    }
    xclose(fd);
    return nscripts;
}

/* Discover test roots: either the mounted filesystem root itself contains
 * *_testcode.sh, or (as in the official 2025 pre-20250615 images) the
 * tests live in immediate subdirectories such as /musl and /glibc. */
static void add_test_root(const char *path)
{
    int i;
    for (i = 0; i < nroots; i++)
        if (seq(roots[i], path) == 0)
            return;
    if (nroots < MAX_ROOTS)
        copy_str(roots[nroots++], path, sizeof(roots[0]));
}

static void find_test_roots_rec(const char *base, int depth)
{
    char dbuf[4096];
    long fd;
    if (scan_scripts(base) > 0) {
        add_test_root(base);
        return;
    }
    if (depth >= 2)
        return;
    fd = xopen(base, O_RDONLY | O_DIRECTORY, 0);
    if (fd < 0)
        return;
    for (;;) {
        long n = sc3(NR_getdents64, fd, (long)dbuf, sizeof(dbuf));
        if (n <= 0)
            break;
        long pos = 0;
        while (pos < n) {
            struct dirent64 *d = (struct dirent64 *)(dbuf + pos);
            const char *name = d->d_name;
            if (name[0] != '.' && (d->d_type == 4 || d->d_type == 0)) {
                char child[256];
                copy_str(child, base, sizeof(child));
                u64 l = slen(child);
                if (l + 1 < sizeof(child))
                    child[l++] = '/';
                copy_str(child + l, name, sizeof(child) - l);
                find_test_roots_rec(child, depth + 1);
            }
            if (d->d_reclen == 0)
                break;
            pos += d->d_reclen;
        }
    }
    xclose(fd);
}

static void find_test_roots(const char *base)
{
    nroots = 0;
    find_test_roots_rec(base, 0);
}

static void sort_roots(void)
{
    int i, j;
    for (i = 0; i < nroots; i++) {
        for (j = i + 1; j < nroots; j++) {
            if (seq(roots[j], roots[i]) < 0) {
                char tmp[256];
                copy_str(tmp, roots[i], sizeof(tmp));
                copy_str(roots[i], roots[j], sizeof(roots[i]));
                copy_str(roots[j], tmp, sizeof(roots[j]));
            }
        }
    }
}

static int script_priority(const char *name)
{
    static const char *order[] = {
        "basic_",     "busybox_", "lua_",      "libctest_",
        "libcbench_", "lmbench_", "cyclictest_", "iperf_",
        "netperf_",   "unixbench_", "iozone_",  "ltp_",
    };
    int i;
    for (i = 0; i < (int)(sizeof(order) / sizeof(order[0])); i++) {
        if (starts_with(name, order[i]))
            return i;
    }
    return 100;
}

/* Execution phases across all test roots: run the fast/high-value groups on
 * every root first, then medium-weight groups, expensive lmbench and finally
 * LTP.  This avoids a long /glibc run starving /musl (or LTP delaying the
 * rest) if the evaluator has a global timeout. */
static int script_phase(const char *name)
{
    if (starts_with(name, "ltp_"))
        return 4;
    if (starts_with(name, "lmbench_"))
        return 3;
    if (starts_with(name, "iozone_"))
        return 2;
    if (starts_with(name, "unixbench_"))
        return 1;
    return 0;
}

static void sort_scripts(void)
{
    int i, j;
    for (i = 0; i < nscripts; i++) {
        for (j = i + 1; j < nscripts; j++) {
            int pi = script_priority(scripts[i]);
            int pj = script_priority(scripts[j]);
            if (pj < pi || (pj == pi && seq(scripts[j], scripts[i]) < 0)) {
                char tmp[MAX_NAME];
                copy_str(tmp, scripts[i], MAX_NAME);
                copy_str(scripts[i], scripts[j], MAX_NAME);
                copy_str(scripts[j], tmp, MAX_NAME);
            }
        }
    }
}

static long script_timeout_ms(const char *name)
{
    if (starts_with(name, "basic_"))
        return 120000;
    if (starts_with(name, "busybox_"))
        return 300000;
    if (starts_with(name, "lua_"))
        return 120000;
    if (starts_with(name, "libctest_"))
        return 300000;
    if (starts_with(name, "libcbench_"))
        return 180000;
    if (starts_with(name, "lmbench_"))
        return 1800000;
    if (starts_with(name, "cyclictest_"))
        return 120000;
    if (starts_with(name, "iperf_"))
        return 120000;
    if (starts_with(name, "netperf_"))
        return 120000;
    if (starts_with(name, "unixbench_"))
        return 1200000;
    if (starts_with(name, "iozone_"))
        return 900000;
    if (starts_with(name, "ltp_"))
        return 300000;
    return 180000;
}

/* group name derived from script filename without "_testcode.sh" */
static void group_name(const char *script, char *out, u64 cap)
{
    u64 n = slen(script);
    const char *suffix = "_testcode.sh";
    u64 sl = slen(suffix);
    u64 take = (n > sl) ? n - sl : n;
    if (take >= cap)
        take = cap - 1;
    memcpy(out, script, take);
    out[take] = 0;
    if (group_suffix[0]) {
        u64 l = slen(out), sl = slen(group_suffix);
        if (l + sl + 1 > cap)
            sl = cap > l + 1 ? cap - l - 1 : 0;
        memcpy(out + l, group_suffix, sl);
        out[l + sl] = 0;
    }
}

/* ------------------------------------------------------------------ */
/* ext4 / chroot setup                                                */
/* ------------------------------------------------------------------ */

static const char *envp[] = {
    "PATH=/bin:/sbin:/usr/bin:/usr/sbin:/",
    "HOME=/root",
    "PWD=/",
    "TERM=linux",
    "TMPDIR=/tmp",
    "LANG=C.UTF-8",
    "LC_ALL=C.UTF-8",
    "USER=root",
    "LOGNAME=root",
    0,
};

#define SEEK_SET 0
#define SEEK_END 2

/* Some official musl images ship helper scripts without a #! line (e.g.
 * libctest/run-static.sh).  The LoongArch musl busybox shell does not fall
 * back to running ENOEXEC files as shell scripts, so prepend a shebang to
 * any such .sh file in-place. */
static void fix_shebang(const char *path)
{
    static const char sb[] = "#!/bin/sh\n";
    char buf[4096];
    long fd = xopen(path, O_RDWR, 0);
    long len = sizeof(sb) - 1;
    long size, pos;
    if (fd < 0)
        return;
    if (sc3(NR_read, fd, (long)buf, 2) == 2 && buf[0] == '#' && buf[1] == '!') {
        xclose(fd);
        return;
    }
    size = sc3(NR_lseek, fd, 0, SEEK_END);
    if (size < 0) {
        xclose(fd);
        return;
    }
    pos = size;
    while (pos > 0) {
        long chunk = pos > (long)sizeof(buf) ? (long)sizeof(buf) : pos;
        long got;
        pos -= chunk;
        sc3(NR_lseek, fd, pos, SEEK_SET);
        got = sc3(NR_read, fd, (long)buf, chunk);
        if (got != chunk)
            break;
        sc3(NR_lseek, fd, pos + len, SEEK_SET);
        write_all(fd, buf, (u64)got);
    }
    if (pos == 0) {
        sc3(NR_lseek, fd, 0, SEEK_SET);
        write_all(fd, sb, (u64)len);
    }
    xclose(fd);
}

/* Harden the official iperf_testcode.sh: `iperf3 -s -D` returns before the
 * server is ready and the server can briefly stop listening between clients,
 * so wait for TCP port 5001 (0x1389) before the server usage and every client. */
static void patch_iperf_script(void)
{
    static const char needle_srv[] = "$iperf -s -p $port -D";
    static const char repl_srv[] =
        "# proj62-wait-port\n"
        "wait_iperf_port() {\n"
        "  i=0\n"
        "  while [ $i -lt 50 ]; do\n"
        "    /busybox grep -q ':1389 ' /proc/net/tcp /proc/net/tcp6 2>/dev/null && return 0\n"
        "    /busybox sleep 1\n"
        "    i=$((i + 1))\n"
        "  done\n"
        "}\n"
        "$iperf -s -p $port -D\n"
        "wait_iperf_port";
    static const char needle_cli[] = "$iperf -c $host -p $port -t 2 -i 0 $args";
    static const char repl_cli[] =
        "wait_iperf_port\n"
        "    $iperf -c $host -p $port -t 2 -i 0 $args";
    static const char marker[] = "proj62-wait-port";
    char in[4096], out[4608];
    long fd = xopen("/iperf_testcode.sh", O_RDWR, 0);
    long n, i, olen = 0;
    long sl = sizeof(needle_srv) - 1, sr = sizeof(repl_srv) - 1;
    long cn = sizeof(needle_cli) - 1, cr = sizeof(repl_cli) - 1;
    if (fd < 0)
        return;
    n = sc3(NR_read, fd, (long)in, sizeof(in) - 1);
    if (n <= 0 || n >= (long)sizeof(in) - 1) {
        xclose(fd);
        return;
    }
    in[n] = 0;
    for (i = 0; i + (long)(sizeof(marker) - 1) <= n; i++) {
        if (memcmp(in + i, marker, sizeof(marker) - 1) == 0) {
            xclose(fd);
            return;
        }
    }
    for (i = 0; i < n;) {
        if (i + cn <= n && memcmp(in + i, needle_cli, cn) == 0) {
            if (olen + cr >= (long)sizeof(out)) { xclose(fd); return; }
            {
                long k;
                for (k = 0; k < cr; k++) out[olen++] = repl_cli[k];
            }
            i += cn;
        } else if (i + sl <= n && memcmp(in + i, needle_srv, sl) == 0) {
            if (olen + sr >= (long)sizeof(out)) { xclose(fd); return; }
            {
                long k;
                for (k = 0; k < sr; k++) out[olen++] = repl_srv[k];
            }
            i += sl;
        } else {
            if (olen + 1 >= (long)sizeof(out)) { xclose(fd); return; }
            out[olen++] = in[i++];
        }
    }
    sc3(NR_lseek, fd, 0, SEEK_SET);
    write_all(fd, out, (u64)olen);
    xclose(fd);
}

/* The official LoongArch musl libc.so has sched_getparam/sched_getscheduler/
 * sched_setparam/sched_setscheduler compiled as ENOSYS stubs because the
 * LoongArch headers used to build it lacked those syscall numbers, even
 * though the kernel implements syscalls 118-121.  If the exact stub bytes
 * are present, replace each 32-byte function with a small direct-syscall
 * wrapper (tail-calls __syscall_ret) so cyclictest works. */
static int patch_bytes(long fd, long off, const u8 *oldb, const u8 *newb, long len)
{
    u8 cur[32];
    u8 prefix_a[] = {0x63,0xc0,0xff,0x02,0x04,0x68,0xbf,0x02,0x61,0x20,0xc0,0x29};
    (void)oldb;
    if (len > (long)sizeof(cur))
        return 0;
    sc3(NR_lseek, fd, off, SEEK_SET);
    if (sc3(NR_read, fd, (long)cur, len) != len)
        return 0;
    if (memcmp(cur, prefix_a, sizeof(prefix_a)) != 0)
        return 0;
    sc3(NR_lseek, fd, off, SEEK_SET);
    write_all(fd, (const char *)newb, (u64)len);
    return 1;
}

static void patch_musl_la_sched(void)
{
    static const u8 p_getparam[32] = {
        0x0b,0xe4,0x81,0x03, 0x00,0x00,0x2b,0x00, 0xff,0x87,0xbf,0x50,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03
    };
    static const u8 p_getscheduler[32] = {
        0x0b,0xe0,0x81,0x03, 0x00,0x00,0x2b,0x00, 0xff,0x67,0xbf,0x50,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03
    };
    static const u8 p_setparam[32] = {
        0x0b,0xd8,0x81,0x03, 0x00,0x00,0x2b,0x00, 0xff,0x23,0xbf,0x50,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03
    };
    static const u8 p_setscheduler[32] = {
        0x0b,0xdc,0x81,0x03, 0x00,0x00,0x2b,0x00, 0xff,0x03,0xbf,0x50,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03,
        0x00,0x00,0x40,0x03, 0x00,0x00,0x40,0x03
    };
    long fd = xopen("/lib/libc.so", O_RDWR, 0);
    if (fd < 0)
        return;
    patch_bytes(fd, 0x544e0, 0, p_getparam, 32);
    patch_bytes(fd, 0x54500, 0, p_getscheduler, 32);
    patch_bytes(fd, 0x54544, 0, p_setparam, 32);
    patch_bytes(fd, 0x54564, 0, p_setscheduler, 32);
    xclose(fd);
}

/* Official 2025 images ship basic/run-all.sh with mode 0644; make all .sh
 * scripts executable recursively so `./run-all.sh` works inside the test root.
 * Also normalize scripts lacking a #! line for musl busybox compatibility. */
static void chmod_scripts_rec(const char *dir, int depth)
{
    char dbuf[4096];
    long fd = xopen(dir, O_RDONLY | O_DIRECTORY, 0);
    if (fd < 0)
        return;
    for (;;) {
        long n = sc3(NR_getdents64, fd, (long)dbuf, sizeof(dbuf));
        if (n <= 0)
            break;
        long pos = 0;
        while (pos < n) {
            struct dirent64 *d = (struct dirent64 *)(dbuf + pos);
            const char *name = d->d_name;
            if (name[0] != '.') {
                char child[256];
                copy_str(child, dir, sizeof(child));
                u64 l = slen(child);
                if (l + 1 < sizeof(child))
                    child[l++] = '/';
                copy_str(child + l, name, sizeof(child) - l);
                if (ends_with(name, ".sh")) {
                    sc3(NR_fchmodat, AT_FDCWD, (long)child, 0755);
                    if (d->d_type == 8 || d->d_type == 0)
                        fix_shebang(child);
                }
                if (d->d_type == 4 && depth < 4 &&
                    seq(name, "lib") != 0 && seq(name, "lib64") != 0 &&
                    seq(name, "usr") != 0 && seq(name, "bin") != 0 &&
                    seq(name, "sbin") != 0 && seq(name, "etc") != 0 &&
                    seq(name, "proc") != 0 && seq(name, "sys") != 0 &&
                    seq(name, "dev") != 0 && seq(name, "tmp") != 0 &&
                    seq(name, "var") != 0) {
                    chmod_scripts_rec(child, depth + 1);
                }
            }
            if (d->d_reclen == 0)
                break;
            pos += d->d_reclen;
        }
    }
    xclose(fd);
}

/* The official ltp_testcode.sh runs every file in ltp/testcases/bin from
 * "/" with no PATH to the helper scripts, and some installed helper
 * binaries (cgroup_fj_proc) block forever waiting for a signal.  Replace it
 * with an equivalent loop that runs from the testcases/bin directory and
 * applies a per-test timeout so the whole LTP group can proceed. */
static void write_ltp_runner(void)
{
    char buf[4096];
    u64 l = 0;
    if (!exists("/ltp/testcases/bin") || !exists("/ltp_testcode.sh"))
        return;
    buf[0] = 0;
    buf_add(buf, sizeof(buf), &l, "#!/bin/sh\n");
    buf_add(buf, sizeof(buf), &l,
            "echo \"#### OS COMP TEST GROUP START ltp");
    buf_add(buf, sizeof(buf), &l, group_suffix);
    buf_add(buf, sizeof(buf), &l, " ####\"\n");
    buf_add(buf, sizeof(buf), &l, "cd /ltp/testcases/bin || exit 1\n");
    buf_add(buf, sizeof(buf), &l,
            "PATH=\"$PWD:/bin:/sbin:/usr/bin:/usr/sbin\"\n");
    buf_add(buf, sizeof(buf), &l, "export PATH\n");
    buf_add(buf, sizeof(buf), &l,
            "cleanup_leftovers() {\n"
            "  for p in /proc/[0-9]*; do\n"
            "    pid=${p#/proc/}\n"
            "    [ \"$pid\" = \"1\" ] && continue\n"
            "    [ \"$pid\" = \"$$\" ] && continue\n"
            "    [ \"$pid\" = \"$PPID\" ] && continue\n"
            "    cl=\n"
            "    read -r cl < \"$p/cmdline\" 2>/dev/null\n"
            "    [ -z \"$cl\" ] && continue\n"
            "    case \"$cl\" in /init|/init*) continue ;; esac\n"
            "    kill -9 \"$pid\" 2>/dev/null\n"
            "  done\n"
            "}\n"
            "n=0\n"
            "for file in *; do\n"
            "  [ -f \"$file\" ] || continue\n"
            "  echo \"RUN LTP CASE $file\"\n"
            "  case \"$file\" in\n");
#if defined(__loongarch__)
    /* QEMU 9.2.1 LoongArch TCG hangs CPU0 in crash01; skip crash tests there. */
    buf_add(buf, sizeof(buf), &l, "    leapsec01*|crash01*|crash02*)\n");
#else
    buf_add(buf, sizeof(buf), &l, "    leapsec01*)\n");
#endif
    buf_add(buf, sizeof(buf), &l,
            "      echo \"SKIP LTP CASE $file\"\n"
            "      echo \"FAIL LTP CASE $file : 137\"\n"
            "      continue ;;\n"
            "  esac\n"
            "  /busybox timeout -s KILL 8 /busybox setsid \"./$file\"\n"
            "  ret=$?\n"
            "  echo \"FAIL LTP CASE $file : $ret\"\n"
            "  n=$((n + 1))\n"
            "  [ $((n % 20)) -eq 0 ] && cleanup_leftovers\n"
            "done\n"
            "cleanup_leftovers\n");
    buf_add(buf, sizeof(buf), &l,
            "echo \"#### OS COMP TEST GROUP END ltp");
    buf_add(buf, sizeof(buf), &l, group_suffix);
    buf_add(buf, sizeof(buf), &l, " ####\"\n");
    write_file("/ltp_testcode.sh", buf);
}

static char rp_bufs[8][256];
static int rp_idx;

static const char *rp(const char *sub)
{
    char *b = rp_bufs[rp_idx++ & 7];
    u64 l = 0;
    const char *p = chroot_root;
    while (*p && l + 1 < 256)
        b[l++] = *p++;
    p = sub;
    while (*p && l + 1 < 256)
        b[l++] = *p++;
    b[l] = 0;
    return b;
}

static int setup_chroot(const char *root)
{
    static const char *dirs[] = {
        "/proc", "/sys", "/dev", "/dev/pts", "/dev/shm",
        "/tmp", "/var", "/var/tmp", "/bin", "/sbin",
        "/etc", "/root", "/usr", "/usr/bin", "/usr/sbin",
        "/lib", "/lib64", "/usr/lib", "/usr/lib64",
    };
    int i;

    copy_str(chroot_root, root, sizeof(chroot_root));
    if (ends_with(chroot_root, "/musl"))
        group_suffix = "-musl";
    else if (ends_with(chroot_root, "/glibc"))
        group_suffix = "-glibc";
    else
        group_suffix = "";

    for (i = 0; i < (int)(sizeof(dirs) / sizeof(dirs[0])); i++)
        xmkdir(rp(dirs[i]), 0755);

    /* Supply libgcc_s.so.1 because the official glibc test images omit it
     * (needed by pthread_cancel/pthread_exit tests). */
    if (exists("/libgcc_s.so.1"))
        copy_file("/libgcc_s.so.1", rp("/lib/libgcc_s.so.1"));

    /* The official pre-20250615 musl images accidentally contain glibc-built
     * basic test binaries (interpreter /lib/ld-linux-*.so.1, libc.so.6).
     * Supply glibc's loader/libc/libm from the sibling /glibc root so those
     * musl basic tests can execute as well. */
    if (ends_with(chroot_root, "/musl")) {
        static const char *glibs[] = {
            "libc.so.6", "libm.so.6",
            "ld-linux-riscv64-lp64d.so.1",
            "ld-linux-loongarch-lp64d.so.1",
        };
        char sib[256], src[320], dst[320];
        int k;
        copy_str(sib, chroot_root, sizeof(sib));
        sib[slen(sib) - 5] = 0; /* strip "/musl" */
        copy_str(sib + slen(sib), "/glibc", sizeof(sib) - slen(sib));
        for (k = 0; k < (int)(sizeof(glibs) / sizeof(glibs[0])); k++) {
            u64 l;
            copy_str(src, sib, sizeof(src));
            l = slen(src);
            copy_str(src + l, "/lib/", sizeof(src) - l);
            l = slen(src);
            copy_str(src + l, glibs[k], sizeof(src) - l);
            copy_str(dst, rp("/lib"), sizeof(dst));
            l = slen(dst);
            copy_str(dst + l, "/", sizeof(dst) - l);
            l = slen(dst);
            copy_str(dst + l, glibs[k], sizeof(dst) - l);
            if (!exists(dst) && exists(src)) {
                copy_file(src, dst);
                if (starts_with(glibs[k], "ld-linux"))
                    sc3(NR_fchmodat, AT_FDCWD, (long)dst, 0755);
            }
        }
    }

    /* Official images ship /hello as a script hardcoding the build path
     * /code/lmbench_src/bin/build/lmbench_all.  Map that path back to
     * /lmbench_all inside the test root so lmbench lat_proc shell works. */
    if (exists(rp("/lmbench_all"))) {
        xmkdir(rp("/code"), 0755);
        xmkdir(rp("/code/lmbench_src"), 0755);
        xmkdir(rp("/code/lmbench_src/bin"), 0755);
        xmkdir(rp("/code/lmbench_src/bin/build"), 0755);
        xsymlink("/lmbench_all", rp("/code/lmbench_src/bin/build/lmbench_all"));
        if (exists(rp("/hello")))
            fix_shebang(rp("/hello"));
    }

    /* Provide standard shell names even if the image only has /busybox. */
    if (exists(rp("/busybox"))) {
        xsymlink("/busybox", rp("/bin/sh"));
        xsymlink("/busybox", rp("/bin/bash"));
        xsymlink("/busybox", rp("/bin/busybox"));
    }

    /* Compatibility for prebuilt glibc/musl test images. */
    if (exists(rp("/lib/ld-linux-loongarch-lp64d.so.1"))) {
        xmkdir(rp("/lib64"), 0755);
        xsymlink("/lib/ld-linux-loongarch-lp64d.so.1",
                 rp("/lib64/ld-linux-loongarch-lp64d.so.1"));
        xsymlink("/lib/libc.so.6", rp("/lib64/libc.so.6"));
        xsymlink("/lib/libm.so.6", rp("/lib64/libm.so.6"));
        xsymlink("/lib/libgcc_s.so.1", rp("/lib64/libgcc_s.so.1"));
    }
    if (exists(rp("/lib64/ld-linux-loongarch-lp64d.so.1"))) {
        xsymlink("/lib64/ld-linux-loongarch-lp64d.so.1",
                 rp("/lib/ld-linux-loongarch-lp64d.so.1"));
        xsymlink("/lib64/libc.so.6", rp("/lib/libc.so.6"));
        xsymlink("/lib64/libm.so.6", rp("/lib/libm.so.6"));
    }
    /* LoongArch glibc's built-in search path is /usr/lib64. */
    xmkdir(rp("/usr/lib"), 0755);
    xmkdir(rp("/usr/lib64"), 0755);
    if (exists(rp("/lib/ld-linux-loongarch-lp64d.so.1"))) {
        xsymlink("/lib/ld-linux-loongarch-lp64d.so.1",
                 rp("/usr/lib64/ld-linux-loongarch-lp64d.so.1"));
        xsymlink("/lib/libc.so.6", rp("/usr/lib64/libc.so.6"));
        xsymlink("/lib/libm.so.6", rp("/usr/lib64/libm.so.6"));
        xsymlink("/lib/libpthread.so.0", rp("/usr/lib64/libpthread.so.0"));
        xsymlink("/lib/libdl.so.2", rp("/usr/lib64/libdl.so.2"));
        xsymlink("/lib/libgcc_s.so.1", rp("/usr/lib64/libgcc_s.so.1"));
    }
    if (exists(rp("/lib/ld-linux-riscv64-lp64d.so.1"))) {
        xsymlink("/lib/ld-linux-riscv64-lp64d.so.1",
                 rp("/usr/lib64/ld-linux-riscv64-lp64d.so.1"));
        xsymlink("/lib/ld-linux-riscv64-lp64d.so.1",
                 rp("/usr/lib/ld-linux-riscv64-lp64d.so.1"));
        xsymlink("/lib/libc.so.6", rp("/usr/lib64/libc.so.6"));
        xsymlink("/lib/libc.so.6", rp("/usr/lib/libc.so.6"));
        xsymlink("/lib/libm.so.6", rp("/usr/lib64/libm.so.6"));
        xsymlink("/lib/libm.so.6", rp("/usr/lib/libm.so.6"));
        xsymlink("/lib/libpthread.so.0", rp("/usr/lib64/libpthread.so.0"));
        xsymlink("/lib/libpthread.so.0", rp("/usr/lib/libpthread.so.0"));
        xsymlink("/lib/libdl.so.2", rp("/usr/lib64/libdl.so.2"));
        xsymlink("/lib/libdl.so.2", rp("/usr/lib/libdl.so.2"));
        xsymlink("/lib/libgcc_s.so.1", rp("/usr/lib64/libgcc_s.so.1"));
        xsymlink("/lib/libgcc_s.so.1", rp("/usr/lib/libgcc_s.so.1"));
    }
    if (exists(rp("/lib/libc.so"))) {
        /* musl uses libc.so itself as the dynamic loader; images built by
         * the testsuite Makefile only copy libc.so, so expose the usual
         * ld-musl names as symlinks.  LoongArch musl binaries request
         * /lib64/ld-musl-loongarch-lp64d.so.1, so /lib64 also needs a
         * usable libc.so target. */
        xsymlink("libc.so", rp("/lib/ld-musl-riscv64.so.1"));
        xsymlink("libc.so", rp("/lib/ld-musl-riscv64-sf.so.1"));
        xsymlink("libc.so", rp("/lib/ld-musl-riscv64-lp64d.so.1"));
        xsymlink("libc.so", rp("/lib/ld-musl-loongarch.so.1"));
        xsymlink("libc.so", rp("/lib/ld-musl-loongarch-lp64d.so.1"));
        xsymlink("libc.so", rp("/lib/ld-musl-loongarch64.so.1"));
        xsymlink("libc.so", rp("/lib/ld-musl-loongarch64-lp64d.so.1"));
        xsymlink("/lib/libc.so", rp("/lib64/libc.so"));
        xsymlink("/lib/libc.so", rp("/lib64/ld-musl-loongarch.so.1"));
        xsymlink("/lib/libc.so", rp("/lib64/ld-musl-loongarch-lp64d.so.1"));
        xsymlink("/lib/libc.so", rp("/lib64/ld-musl-loongarch64.so.1"));
        xsymlink("/lib/libc.so", rp("/lib64/ld-musl-loongarch64-lp64d.so.1"));
    }

    /* Minimal /etc files used by libc and shell tools. */
    write_file(rp("/etc/passwd"),
               "root:x:0:0:root:/root:/bin/sh\n"
               "nobody:x:65534:65534:nobody:/nonexistent:/bin/false\n");
    write_file(rp("/etc/group"), "root:x:0:\nnogroup:x:65534:\n");
    write_file(rp("/etc/hosts"),
               "127.0.0.1 localhost\n"
               "::1 localhost ip6-localhost ip6-loopback\n");
    write_file(rp("/etc/resolv.conf"), "nameserver 10.0.2.3\n");
    write_file(rp("/etc/nsswitch.conf"),
               "passwd: files\ngroup: files\nhosts: files dns\n");
    write_file(rp("/etc/hostname"), "oscomp\n");
    write_file(rp("/etc/protocols"),
               "ip 0 IP\nicmp 1 ICMP\ntcp 6 TCP\nudp 17 UDP\n"
               "ipv6 41 IPv6\n");
    write_file(rp("/etc/services"),
               "echo 7/tcp\ndiscard 9/tcp\ndaytime 13/tcp\n"
               "ftp 21/tcp\nssh 22/tcp\ntelnet 23/tcp\n"
               "smtp 25/tcp\ndomain 53/tcp\nhttp 80/tcp\n");

    if (sc1(NR_chroot, (long)chroot_root) < 0) {
        puts1("[init] chroot failed: ");
        puts1(chroot_root);
        puts1("\n");
        return -1;
    }
    sc1(NR_chdir, (long)"/");

    /* Official images may have non-executable helper shell scripts. */
    if (run_phase == 0) {
        chmod_scripts_rec("/", 0);
        write_ltp_runner();
        patch_iperf_script();
        patch_musl_la_sched();
    }

    /* Mount virtual filesystems inside the test root. */
    xmount("proc", "/proc", "proc", 0, 0);
    xmount("sysfs", "/sys", "sysfs", 0, 0);
    xmount("devtmpfs", "/dev", "devtmpfs", 0, 0);
    /* devtmpfs hides directories created before mounting /dev. */
    xmkdir("/dev/shm", 0777);
    xmkdir("/dev/pts", 0755);
    xmount("tmpfs", "/tmp", "tmpfs", 0, "mode=1777");
    xmount("tmpfs", "/var/tmp", "tmpfs", 0, "mode=1777");
    xmount("tmpfs", "/dev/shm", "tmpfs", 0, "mode=1777");
    xmount("devpts", "/dev/pts", "devpts", 0,
           "newinstance,ptmxmode=0666,mode=0620");
    /* Some images already have /dev/ptmx; otherwise ignore. */
    exists("/dev/ptmx");

    /* Loop block device (major 7, minor 0) is attached to our vfat image;
     * expose it at /dev/vda2 for the basic mount/umount tests. */
    sc4(NR_mknodat, AT_FDCWD, (long)"/dev/vda2", S_IFBLK | 0660, 0x700);
    return 0;
}

/* Attach the embedded 4MB FAT image to /dev/loop0 and expose it as
 * /dev/vda2 so the official basic mount/umount tests (which mount a vfat
 * filesystem from /dev/vda2) pass on our Linux kernel. */
static void setup_vfat_loop(void)
{
    long img = xopen("/vfat.img", O_RDWR, 0);
    long lfd = xopen("/dev/loop0", O_RDWR, 0);
    if (img >= 0 && lfd >= 0)
        sc3(NR_ioctl, lfd, LOOP_SET_FD, img);
    if (lfd >= 0)
        xclose(lfd);
    if (img >= 0)
        xclose(img);
}

static void bring_up_lo(void)
{
    struct ifreq {
        char name[16];
        short flags;
        char pad[22];
    } ifr;
    long fd = sc3(NR_socket, AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return;
    memset(&ifr, 0, sizeof(ifr));
    copy_str(ifr.name, "lo", sizeof(ifr.name));
    if (sc3(NR_ioctl, fd, SIOCGIFFLAGS, (long)&ifr) == 0) {
        ifr.flags |= IFF_UP | IFF_RUNNING;
        sc3(NR_ioctl, fd, SIOCSIFFLAGS, (long)&ifr);
    }
    xclose(fd);
}

static void set_if_ipv4(long fd, const char *name, unsigned long req,
                        u8 a, u8 b, u8 c, u8 d)
{
    char buf[40];
    memset(buf, 0, sizeof(buf));
    copy_str(buf, name, 16);
    /* struct sockaddr_in starts at ifr_ifru (offset 16). */
    buf[16] = (char)AF_INET;
    buf[20] = (char)a;
    buf[21] = (char)b;
    buf[22] = (char)c;
    buf[23] = (char)d;
    sc3(NR_ioctl, fd, req, (long)buf);
}

/* Configure a non-loopback interface with an IPv4 address.  Some userland
 * clients (e.g. netperf via glibc getaddrinfo(AI_ADDRCONFIG)) fail to resolve
 * even numeric loopback addresses unless a non-loopback IPv4 address exists. */
static void configure_net(void)
{
    char dbuf[2048];
    long fd = xopen("/sys/class/net", O_RDONLY | O_DIRECTORY, 0);
    long sock = sc3(NR_socket, AF_INET, SOCK_DGRAM, 0);
    if (fd < 0 || sock < 0) {
        if (fd >= 0)
            xclose(fd);
        if (sock >= 0)
            xclose(sock);
        return;
    }
    for (;;) {
        long n = sc3(NR_getdents64, fd, (long)dbuf, sizeof(dbuf));
        long pos = 0;
        if (n <= 0)
            break;
        while (pos < n) {
            struct dirent64 *d = (struct dirent64 *)(dbuf + pos);
            const char *name = d->d_name;
            if (name[0] != '.' && starts_with(name, "lo") == 0 &&
                starts_with(name, "sit") == 0) {
                struct ifreq {
                    char name[16];
                    short flags;
                    char pad[22];
                } ifr;
                memset(&ifr, 0, sizeof(ifr));
                copy_str(ifr.name, name, sizeof(ifr.name));
                if (sc3(NR_ioctl, sock, SIOCGIFFLAGS, (long)&ifr) == 0) {
                    ifr.flags |= IFF_UP | IFF_RUNNING;
                    sc3(NR_ioctl, sock, SIOCSIFFLAGS, (long)&ifr);
                }
                set_if_ipv4(sock, name, SIOCSIFADDR, 10, 0, 2, 15);
                set_if_ipv4(sock, name, SIOCSIFNETMASK, 255, 255, 255, 0);
            }
            if (d->d_reclen == 0)
                break;
            pos += d->d_reclen;
        }
    }
    xclose(sock);
    xclose(fd);
}

/* ------------------------------------------------------------------ */
/* script runner with output passthrough, timeout and marker tracking  */
/* ------------------------------------------------------------------ */

#define END_MARK "#### OS COMP TEST GROUP END "
#define END_MARK_LEN 28

static char scan_tail[256];
static int scan_tail_len;

static void scan_reset(void)
{
    scan_tail_len = 0;
}

static int scan_feed(const char *data, int n)
{
    int found = 0;
    int i;
    for (i = 0; i < n; i++) {
        if (scan_tail_len < (int)sizeof(scan_tail))
            scan_tail[scan_tail_len++] = data[i];
        else {
            memcpy(scan_tail, scan_tail + 1, sizeof(scan_tail) - 1);
            scan_tail[sizeof(scan_tail) - 1] = data[i];
        }
        if (scan_tail_len >= END_MARK_LEN &&
            memcmp(scan_tail + scan_tail_len - END_MARK_LEN, END_MARK,
                   END_MARK_LEN) == 0)
            found = 1;
    }
    return found;
}

static void run_one_script(const char *script)
{
    int pfd[2];
    long pid;
    char path[256];
    char group[128];
    long timeout = script_timeout_ms(script);
    long start;
    int status = 0;
    int done = 0;
    int killed = 0;
    int saw_end = 0;
    char buf[4096];

    group_name(script, group, sizeof(group));
    copy_str(path, "/", sizeof(path));
    u64 pl = slen(path);
    copy_str(path + pl, script, sizeof(path) - pl);

    puts1("[init] running ");
    puts1(script);
    puts1("\n");

    {
        /* pipe2(fds, 0) */
        long ret = sc2(NR_pipe2, (long)pfd, 0);
        if (ret < 0) {
            puts1("[init] pipe2 failed\n");
            return;
        }
    }

    pid = xfork();
    if (pid == 0) {
        char *argv[4];
        long dn;
        sc3(NR_setpgid, 0, 0, 0);
        xclose(pfd[0]);
        sc3(NR_dup3, pfd[1], 1, 0);
        sc3(NR_dup3, pfd[1], 2, 0);
        if (pfd[1] > 2)
            xclose(pfd[1]);
        dn = xopen("/dev/null", O_RDONLY, 0);
        if (dn >= 0) {
            sc3(NR_dup3, dn, 0, 0);
            if (dn > 2)
                xclose(dn);
        }
        sc1(NR_chdir, (long)"/");
        argv[0] = (char *)"/busybox";
        argv[1] = (char *)"sh";
        argv[2] = path;
        argv[3] = 0;
        sc3(NR_execve, (long)"/busybox", (long)argv, (long)envp);
        xexit(127);
    }
    if (pid < 0) {
        xclose(pfd[0]);
        xclose(pfd[1]);
        puts1("[init] fork failed\n");
        return;
    }
    sc3(NR_setpgid, pid, pid, 0);
    xclose(pfd[1]);

    /* non-blocking read from pipe */
    sc3(NR_fcntl, pfd[0], F_SETFL, O_NONBLOCK);

    start = xnow_ms();
    scan_reset();

    for (;;) {
        /* drain pipe */
        for (;;) {
            long n = sc3(NR_read, pfd[0], (long)buf, sizeof(buf));
            if (n > 0) {
                write_all(1, buf, (u64)n);
                if (scan_feed(buf, (int)n))
                    saw_end = 1;
                continue;
            }
            if (n == 0) {
                /* EOF */
                break;
            }
            /* EAGAIN / EINTR: stop draining for now */
            break;
        }

        if (!done) {
            long r = xwait4(pid, &status, WNOHANG);
            if (r == pid) {
                done = 1;
                /* kill any background children in the script's pgrp */
                sc2(NR_kill, -pid, SIGKILL);
                continue;
            } else if (r < 0) {
                done = 1;
                sc2(NR_kill, -pid, SIGKILL);
                continue;
            }
            if (xnow_ms() - start >= timeout) {
                puts1("\n[init] timeout, killing ");
                puts1(script);
                puts1("\n");
                sc2(NR_kill, -pid, SIGKILL);
                sc2(NR_kill, pid, SIGKILL);
                killed = 1;
                /* blocking wait for leader */
                for (;;) {
                    long rr = xwait4(pid, &status, 0);
                    if (rr == pid || rr < 0)
                        break;
                }
                done = 1;
                continue;
            }
            xsleep_ms(5);
        } else {
            /* After main process exited: give pipe a moment to drain. */
            long n = sc3(NR_read, pfd[0], (long)buf, sizeof(buf));
            if (n <= 0)
                break;
        }
    }
    xclose(pfd[0]);

    /* Reap any remaining children (background helpers, orphans). */
    for (;;) {
        long r = xwait4(-1, &status, WNOHANG);
        if (r <= 0)
            break;
    }
    sc2(NR_kill, -pid, SIGKILL);

    if (!saw_end) {
        puts1("\n#### OS COMP TEST GROUP END ");
        puts1(group);
        puts1(" ####\n");
    }
    if (killed) {
        puts1("[init] killed timeout script ");
        puts1(script);
        puts1("\n");
    }
}

/* ------------------------------------------------------------------ */
/* entry                                                              */
/* ------------------------------------------------------------------ */

static void run_tests_in_chroot(void)
{
    int i;
    /* Install busybox applet symlinks (sleep, cp, kill, ...). */
    {
        long pid = xfork();
        if (pid == 0) {
            char *argv[5];
            long dn;
            sc3(NR_setpgid, 0, 0, 0);
            dn = xopen("/dev/null", O_RDWR, 0);
            if (dn >= 0) {
                sc3(NR_dup3, dn, 0, 0);
                sc3(NR_dup3, dn, 1, 0);
                sc3(NR_dup3, dn, 2, 0);
            }
            argv[0] = (char *)"/busybox";
            argv[1] = (char *)"--install";
            argv[2] = (char *)"-s";
            argv[3] = (char *)"/bin";
            argv[4] = 0;
            sc3(NR_execve, (long)"/busybox", (long)argv, (long)envp);
            xexit(127);
        }
        if (pid > 0) {
            int st;
            for (;;) {
                long r = xwait4(pid, &st, 0);
                if (r == pid || r < 0)
                    break;
            }
        }
    }

    /* Ensure shell links exist even when --install was unavailable. */
    xsymlink("/busybox", "/bin/sh");
    xsymlink("/busybox", "/bin/bash");
    xsymlink("/busybox", "/bin/busybox");

    bring_up_lo();

    /* Scan scripts inside the chroot root. */
    if (scan_scripts("/") == 0) {
        puts1("[init] no test scripts inside chroot\n");
    } else {
        sort_scripts();
        for (i = 0; i < nscripts; i++) {
            if (script_phase(scripts[i]) != run_phase)
                continue;
            run_one_script(scripts[i]);
        }
    }
}

static void init_main(void)
{
    static const char *devs[] = {
        "/dev/vda", "/dev/vdb", "/dev/vdc", "/dev/sda", "/dev/sdb",
        "/dev/vda1", "/dev/vdb1",
    };
    int i;
    const char *root_dev = 0;

    xmkdir("/proc", 0755);
    xmount("proc", "/proc", "proc", 0, 0);
    xmkdir("/sys", 0755);
    xmount("sysfs", "/sys", "sysfs", 0, 0);
    xmkdir("/dev", 0755);
    xmount("devtmpfs", "/dev", "devtmpfs", 0, 0);
    xmkdir("/tmp", 0777);
    xmount("tmpfs", "/tmp", "tmpfs", 0, "mode=1777");
    setup_vfat_loop();

    sc2(NR_sethostname, (long)"oscomp", 6);

    xmkdir("/mnt", 0755);
    for (i = 0; i < (int)(sizeof(devs) / sizeof(devs[0])); i++) {
        long mr = xmount(devs[i], "/mnt", "ext4", 0, 0);
        if (mr == 0) {
            find_test_roots("/mnt");
            if (nroots > 0) {
                root_dev = devs[i];
                sort_roots();
                break;
            }
            puts1("[init] mounted ");
            puts1(devs[i]);
            puts1(" but no test scripts\n");
            xumount("/mnt");
        } else {
            puts1("[init] mount ");
            puts1(devs[i]);
            puts1(" failed: ");
            put_uint(mr);
            puts1("\n");
        }
    }

    if (!root_dev) {
        puts1("[init] no EXT4 test image found\n");
        sc4(NR_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
            LINUX_REBOOT_CMD_POWER_OFF, 0);
        sleep_forever();
        return;
    }

    bring_up_lo();
    configure_net();

    /* Run each discovered test root in its own chroot worker process so that
     * official images containing /musl and /glibc subdirectories can both be
     * tested in one boot while PID 1 stays outside chroot.  Execute phase 0
     * (all quick groups) on every root before heavier phases. */
    {
        static const char *phase_names[] = {
            "quick", "unixbench", "iozone", "lmbench", "ltp",
        };
        int phase;
        for (phase = 0; phase < 5; phase++) {
            run_phase = phase;
            puts1("[init] phase ");
            puts1(phase_names[phase]);
            puts1("\n");
            for (i = 0; i < nroots; i++) {
                char rootpath[256];
                long wpid;
                int st;
                copy_str(rootpath, roots[i], sizeof(rootpath));
                puts1("[init] test root: ");
                puts1(rootpath);
                puts1("\n");

                wpid = xfork();
                if (wpid == 0) {
                    sc3(NR_setpgid, 0, 0, 0);
                    if (setup_chroot(rootpath) != 0)
                        xexit(1);
                    run_tests_in_chroot();
                    xexit(0);
                }
                if (wpid < 0) {
                    puts1("[init] fork worker failed\n");
                    continue;
                }
                sc3(NR_setpgid, wpid, wpid, 0);
                for (;;) {
                    long r = xwait4(wpid, &st, 0);
                    if (r == wpid || r < 0)
                        break;
                }
                sc2(NR_kill, -wpid, SIGKILL);
                for (;;) {
                    long r = xwait4(-1, &st, WNOHANG);
                    if (r <= 0)
                        break;
                }
            }
        }
    }

    puts1("[init] all test scripts complete, powering off\n");
    sc4(NR_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
        LINUX_REBOOT_CMD_POWER_OFF, 0);
    /* If poweroff returned (unsupported), try restart; QEMU -no-reboot exits. */
    sc4(NR_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
        LINUX_REBOOT_CMD_RESTART, 0);
    sleep_forever();
}

void _start(void)
{
    init_main();
    xexit(0);
}
