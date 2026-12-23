/* Thin Linux 64-bit C23 shim for AF_UNIX SCM_RIGHTS fd passing and memfd_create.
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
    BWL_EINTR = 4,
    BWL_EIO = 5,
    BWL_EINVAL = 22,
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
