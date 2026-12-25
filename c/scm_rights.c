/* Thin Linux 64-bit C23 shim for AF_UNIX SCM_RIGHTS fd passing, memfd_create and linear dmabuf reads.
 * Intentionally avoids system `#include`s so NixOS glibc -> linux-headers symlinks
 * never trigger Blood 0.0.19's external-package include containment check.
 * All ABI constants and struct layouts below match Linux x86_64/aarch64 glibc. */

#if !defined(__linux__) || __SIZEOF_POINTER__ != 8
#error "bwl c/scm_rights.c requires 64-bit Linux"
#endif

typedef __INT32_TYPE__ int32_t;
typedef __INT64_TYPE__ int64_t;
typedef __UINT8_TYPE__ uint8_t;
typedef __UINT32_TYPE__ uint32_t;
typedef __UINT64_TYPE__ uint64_t;
typedef __SIZE_TYPE__ size_t;
typedef __PTRDIFF_TYPE__ ssize_t;
typedef __UINTPTR_TYPE__ uintptr_t;

enum {
    BWL_SCM_MAX_FDS = 64,
    BWL_SOL_SOCKET = 1,
    BWL_SCM_RIGHTS = 1,
    BWL_MSG_CTRUNC = 0x8,
    BWL_MSG_NOSIGNAL = 0x4000,
    BWL_MSG_CMSG_CLOEXEC = 0x40000000,
    BWL_MFD_CLOEXEC = 1,
    BWL_MFD_ALLOW_SEALING = 2,
    BWL_F_DUPFD_CLOEXEC = 1030,
    BWL_F_ADD_SEALS = 1033,
    BWL_F_SEAL_SEAL = 1,
    BWL_F_SEAL_SHRINK = 2,
    BWL_F_SEAL_GROW = 4,
    BWL_F_SEAL_WRITE = 8,
    BWL_SEEK_SET = 0,
    BWL_O_CLOEXEC = 02000000,
    BWL_O_NONBLOCK = 04000,
    BWL_PROT_READ = 1,
    BWL_MAP_SHARED = 1,
    BWL_EINTR = 4,
    BWL_EIO = 5,
    BWL_EAGAIN = 11,
    BWL_EINVAL = 22,
    BWL_ENOTTY = 25,
    BWL_EMSGSIZE = 90,
};

struct bwl_iovec {
    void *iov_base;
    size_t iov_len;
};

struct bwl_msghdr {
    void *msg_name;
    uint32_t msg_namelen;
    uint32_t _pad0;
    struct bwl_iovec *msg_iov;
    size_t msg_iovlen;
    void *msg_control;
    size_t msg_controllen;
    int32_t msg_flags;
    int32_t _pad1;
};

struct bwl_cmsghdr {
    size_t cmsg_len;
    int32_t cmsg_level;
    int32_t cmsg_type;
};

/* struct dma_buf_sync of <linux/dma-buf.h>, and its request DMA_BUF_IOCTL_SYNC = _IOW('b', 0, ...). */
struct bwl_dma_buf_sync {
    uint64_t flags;
};

constexpr unsigned long BWL_DMA_BUF_IOCTL_SYNC = 0x40086200ul;
constexpr uint64_t BWL_DMA_BUF_SYNC_READ = 1u;
constexpr uint64_t BWL_DMA_BUF_SYNC_START = 0u;
constexpr uint64_t BWL_DMA_BUF_SYNC_END = 4u;

/* struct stat of <sys/stat.h>; only st_rdev and st_size are used. */
struct bwl_stat {
    uint64_t st_dev;
    uint64_t st_ino;
#if defined(__x86_64__)
    uint64_t st_nlink;
    uint32_t st_mode;
    uint32_t st_uid;
    uint32_t st_gid;
    uint32_t _pad0;
    uint64_t st_rdev;
    int64_t st_size;
    uint8_t _rest[88];
#elif defined(__aarch64__)
    uint32_t st_mode;
    uint32_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    uint64_t st_rdev;
    uint64_t _pad0;
    int64_t st_size;
    uint8_t _rest[72];
#else
#error "bwl c/scm_rights.c knows struct stat only for x86_64 and aarch64"
#endif
};

#if defined(__x86_64__)
static_assert(sizeof(struct bwl_stat) == 144);
#else
static_assert(sizeof(struct bwl_stat) == 128);
#endif
static_assert(sizeof(struct bwl_iovec) == 16);
static_assert(sizeof(struct bwl_msghdr) == 56);
static_assert(sizeof(struct bwl_cmsghdr) == 16);

extern int *__errno_location(void);
extern ssize_t sendmsg(int fd, const struct bwl_msghdr *msg, int flags);
extern ssize_t recvmsg(int fd, struct bwl_msghdr *msg, int flags);
extern int memfd_create(const char *name, unsigned int flags);
extern int fcntl(int fd, int cmd, ...);
extern ssize_t write(int fd, const void *buf, size_t count);
extern int ftruncate(int fd, int64_t length);
extern ssize_t pwrite(int fd, const void *buf, size_t count, int64_t offset);
extern ssize_t pread(int fd, void *buf, size_t count, int64_t offset);
extern int pipe2(int pipefd[2], int flags);
extern int64_t lseek(int fd, int64_t offset, int whence);
extern int close(int fd);
extern int ioctl(int fd, unsigned long request, ...);
extern void *mmap(void *addr, size_t length, int prot, int flags, int fd, int64_t offset);
extern int munmap(void *addr, size_t length);
extern int fstat(int fd, struct bwl_stat *st);
extern int stat(const char *path, struct bwl_stat *st);

static inline size_t bwl_cmsg_align(size_t len) {
    return (len + sizeof(size_t) - 1u) & ~(sizeof(size_t) - 1u);
}

static inline size_t bwl_cmsg_len(size_t payload) {
    return bwl_cmsg_align(sizeof(struct bwl_cmsghdr)) + payload;
}

static inline size_t bwl_cmsg_space(size_t payload) {
    return bwl_cmsg_align(sizeof(struct bwl_cmsghdr)) + bwl_cmsg_align(payload);
}

static inline void bwl_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; ++i) {
        p[i] = 0;
    }
}

static inline void bwl_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; ++i) {
        d[i] = s[i];
    }
}

int64_t bwl_scm_send(
    int32_t fd,
    const uint8_t *data,
    size_t data_len,
    const int32_t *fds,
    size_t fd_count
) {
    if (data_len == 0 || data == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    if (fd_count > BWL_SCM_MAX_FDS) {
        *__errno_location() = BWL_EMSGSIZE;
        return -1;
    }
    if (fd_count > 0 && fds == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }

    struct bwl_iovec iov = {
        .iov_base = (void *)(uintptr_t)data,
        .iov_len = data_len,
    };

    alignas(struct bwl_cmsghdr) uint8_t cmsg_buf[16 + BWL_SCM_MAX_FDS * sizeof(int32_t) + 8];

    struct bwl_msghdr msg;
    bwl_zero(&msg, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    if (fd_count > 0) {
        size_t payload_bytes = fd_count * sizeof(int32_t);
        size_t space = bwl_cmsg_space(payload_bytes);
        bwl_zero(cmsg_buf, space);
        msg.msg_control = cmsg_buf;
        msg.msg_controllen = space;

        struct bwl_cmsghdr *cmsg = (struct bwl_cmsghdr *)cmsg_buf;
        cmsg->cmsg_level = BWL_SOL_SOCKET;
        cmsg->cmsg_type = BWL_SCM_RIGHTS;
        cmsg->cmsg_len = bwl_cmsg_len(payload_bytes);
        bwl_copy(cmsg_buf + bwl_cmsg_align(sizeof(struct bwl_cmsghdr)), fds, payload_bytes);
    }

    ssize_t n;
    do {
        n = sendmsg(fd, &msg, BWL_MSG_NOSIGNAL);
    } while (n < 0 && *__errno_location() == BWL_EINTR);

    return (int64_t)n;
}

int64_t bwl_scm_recv(
    int32_t fd,
    uint8_t *data,
    size_t data_cap,
    int32_t *fds,
    size_t fd_cap,
    uint64_t *fds_out
) {
    if (fds_out == nullptr || data == nullptr || data_cap == 0) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    *fds_out = 0;

    struct bwl_iovec iov = {
        .iov_base = data,
        .iov_len = data_cap,
    };

    alignas(struct bwl_cmsghdr) uint8_t cmsg_buf[16 + BWL_SCM_MAX_FDS * sizeof(int32_t) + 8];

    struct bwl_msghdr msg;
    bwl_zero(&msg, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cmsg_buf;
    msg.msg_controllen = sizeof(cmsg_buf);

    ssize_t n;
    do {
        n = recvmsg(fd, &msg, BWL_MSG_CMSG_CLOEXEC);
    } while (n < 0 && *__errno_location() == BWL_EINTR);

    if (n <= 0) {
        return (int64_t)n;
    }

    size_t received = 0;
    int overflow = 0;
    size_t off = 0;
    const size_t hdr_aligned = bwl_cmsg_align(sizeof(struct bwl_cmsghdr));
    while (off + sizeof(struct bwl_cmsghdr) <= msg.msg_controllen) {
        struct bwl_cmsghdr cmsg;
        bwl_copy(&cmsg, cmsg_buf + off, sizeof(cmsg));
        if (cmsg.cmsg_len < sizeof(struct bwl_cmsghdr) || cmsg.cmsg_len > msg.msg_controllen - off) {
            break;
        }
        if (cmsg.cmsg_level == BWL_SOL_SOCKET && cmsg.cmsg_type == BWL_SCM_RIGHTS && cmsg.cmsg_len >= hdr_aligned) {
            size_t payload_bytes = cmsg.cmsg_len - hdr_aligned;
            size_t count = payload_bytes / sizeof(int32_t);
            const uint8_t *src = cmsg_buf + off + hdr_aligned;
            for (size_t i = 0; i < count; ++i) {
                int32_t rfd = -1;
                bwl_copy(&rfd, src + i * sizeof(int32_t), sizeof(int32_t));
                if (fds != nullptr && received < fd_cap) {
                    fds[received++] = rfd;
                } else {
                    if (rfd >= 0) {
                        close(rfd);
                    }
                    overflow = 1;
                }
            }
        }
        size_t step = bwl_cmsg_align(cmsg.cmsg_len);
        if (step == 0 || step > msg.msg_controllen - off) {
            break;
        }
        off += step;
    }

    if ((msg.msg_flags & BWL_MSG_CTRUNC) != 0 || overflow) {
        for (size_t i = 0; i < received; ++i) {
            if (fds[i] >= 0) {
                close(fds[i]);
                fds[i] = -1;
            }
        }
        *fds_out = 0;
        *__errno_location() = BWL_EMSGSIZE;
        return -1;
    }

    *fds_out = (uint64_t)received;
    return (int64_t)n;
}

int32_t bwl_scm_memfd_create(const char *name, const uint8_t *data, size_t data_len, int32_t seal_ro) {
    if (name == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    if (data_len > 0 && data == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }

    unsigned int flags = (unsigned int)BWL_MFD_CLOEXEC | (seal_ro ? (unsigned int)BWL_MFD_ALLOW_SEALING : 0u);
    int fd = memfd_create(name, flags);
    if (fd < 0) {
        return -1;
    }

    size_t written = 0;
    while (written < data_len) {
        ssize_t w;
        do {
            w = write(fd, data + written, data_len - written);
        } while (w < 0 && *__errno_location() == BWL_EINTR);
        if (w <= 0) {
            int saved = (w == 0) ? BWL_EIO : *__errno_location();
            close(fd);
            *__errno_location() = saved;
            return -1;
        }
        written += (size_t)w;
    }

    if (lseek(fd, 0, BWL_SEEK_SET) < 0) {
        int saved = *__errno_location();
        close(fd);
        *__errno_location() = saved;
        return -1;
    }

    if (seal_ro) {
        int seals = BWL_F_SEAL_SHRINK | BWL_F_SEAL_GROW | BWL_F_SEAL_WRITE | BWL_F_SEAL_SEAL;
        if (fcntl(fd, BWL_F_ADD_SEALS, seals) < 0) {
            int saved = *__errno_location();
            close(fd);
            *__errno_location() = saved;
            return -1;
        }
    }

    return (int32_t)fd;
}

int32_t bwl_scm_dup_cloexec(int32_t fd) {
    return fcntl(fd, BWL_F_DUPFD_CLOEXEC, 0);
}

int32_t bwl_scm_memfd_alloc(const char *name, int64_t size) {
    if (name == nullptr || size <= 0) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    int fd = memfd_create(name, BWL_MFD_CLOEXEC);
    if (fd < 0) {
        return -1;
    }
    if (ftruncate(fd, size) < 0) {
        int saved = *__errno_location();
        close(fd);
        *__errno_location() = saved;
        return -1;
    }
    return fd;
}

int32_t bwl_scm_pwrite_exact(int32_t fd, const uint8_t *buf, size_t len, int64_t offset) {
    if (offset < 0 || len > (size_t)(__INT64_MAX__ - offset)) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    if (len == 0) {
        return 0;
    }
    if (buf == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    size_t done = 0;
    while (done < len) {
        ssize_t n;
        do {
            n = pwrite(fd, buf + done, len - done, offset + (int64_t)done);
        } while (n < 0 && *__errno_location() == BWL_EINTR);
        if (n < 0) {
            return -1;
        }
        if (n == 0) {
            *__errno_location() = BWL_EIO;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

int32_t bwl_scm_pread_exact(int32_t fd, uint8_t *buf, size_t len, int64_t offset) {
    if (fd < 0 || offset < 0) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    if (len == 0) {
        return 0;
    }
    if (buf == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    size_t done = 0;
    while (done < len) {
        ssize_t n;
        do {
            n = pread(fd, buf + done, len - done, offset + (int64_t)done);
        } while (n < 0 && *__errno_location() == BWL_EINTR);
        if (n < 0) {
            return -1;
        }
        if (n == 0) {
            *__errno_location() = BWL_EIO;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

int32_t bwl_scm_pipe_nonblock(int32_t *read_fd_out, int32_t *write_fd_out) {
    if (read_fd_out == nullptr || write_fd_out == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    int fds[2] = {-1, -1};
    if (pipe2(fds, BWL_O_CLOEXEC | BWL_O_NONBLOCK) < 0) {
        return -1;
    }
    *read_fd_out = (int32_t)fds[0];
    *write_fd_out = (int32_t)fds[1];
    return 0;
}

static int bwl_dma_buf_sync(int fd, uint64_t flags) {
    struct bwl_dma_buf_sync sync = {.flags = flags};
    int r;
    do {
        r = ioctl(fd, BWL_DMA_BUF_IOCTL_SYNC, &sync);
    } while (r < 0 && (*__errno_location() == BWL_EINTR || *__errno_location() == BWL_EAGAIN));
    return r;
}

/* Copies height rows of width 32-bit pixels, stride bytes apart from offset on, tightly packed into out.
 *
 * A dmabuf is mapped between DMA_BUF_IOCTL_SYNC start and end. Its size is fixed, so the mapping cannot
 * raise SIGBUS. Any other file, such as a memfd in tests, is read with pread instead: its owner may
 * truncate it at any time, also after the size check. */
int32_t bwl_scm_dmabuf_read_linear(
    int32_t fd,
    uint32_t offset,
    uint32_t stride,
    uint32_t width,
    uint32_t height,
    uint8_t *out,
    size_t out_len
) {
    const uint64_t row_bytes = (uint64_t)width * 4u;
    /* row_bytes is below 2^34 and height below 2^32, so the products need the checks. */
    uint64_t total;
    uint64_t map_end;
    if (fd < 0 || out == nullptr || width == 0 || height == 0 || stride < row_bytes
        || __builtin_mul_overflow(row_bytes, (uint64_t)height, &total) || out_len != total
        || __builtin_mul_overflow((uint64_t)(height - 1u), (uint64_t)stride, &map_end)
        || __builtin_add_overflow(map_end, (uint64_t)offset + row_bytes, &map_end)
        || map_end > (uint64_t)__INT64_MAX__) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }

    struct bwl_stat st;
    if (fstat(fd, &st) < 0) {
        return -1;
    }
    if (st.st_size > 0 && (uint64_t)st.st_size < map_end) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }

    if (bwl_dma_buf_sync(fd, BWL_DMA_BUF_SYNC_START | BWL_DMA_BUF_SYNC_READ) < 0) {
        if (*__errno_location() != BWL_ENOTTY && *__errno_location() != BWL_EINVAL) {
            return -1;
        }
        for (uint32_t y = 0; y < height; ++y) {
            const int64_t from = (int64_t)((uint64_t)offset + (uint64_t)y * stride);
            if (bwl_scm_pread_exact(fd, out + (size_t)y * row_bytes, row_bytes, from) < 0) {
                return -1;
            }
        }
        return 0;
    }

    void *base = mmap(nullptr, map_end, BWL_PROT_READ, BWL_MAP_SHARED, fd, 0);
    if ((uintptr_t)base == __UINTPTR_MAX__) {
        const int saved = *__errno_location();
        bwl_dma_buf_sync(fd, BWL_DMA_BUF_SYNC_END | BWL_DMA_BUF_SYNC_READ);
        *__errno_location() = saved;
        return -1;
    }
    const uint8_t *rows = (const uint8_t *)base + offset;
    for (uint32_t y = 0; y < height; ++y) {
        bwl_copy(out + (size_t)y * row_bytes, rows + (size_t)y * stride, row_bytes);
    }
    munmap(base, map_end);
    bwl_dma_buf_sync(fd, BWL_DMA_BUF_SYNC_END | BWL_DMA_BUF_SYNC_READ);
    return 0;
}

int32_t bwl_scm_stat_rdev(const char *path, uint64_t *rdev_out) {
    if (path == nullptr || rdev_out == nullptr) {
        *__errno_location() = BWL_EINVAL;
        return -1;
    }
    struct bwl_stat st;
    if (stat(path, &st) < 0) {
        return -1;
    }
    *rdev_out = st.st_rdev;
    return 0;
}
