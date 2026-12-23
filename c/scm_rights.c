/* Thin Linux C23 shim for AF_UNIX SCM_RIGHTS fd passing and memfd_create.
 * Everything above this boundary (Wayland wire codec, XML codegen, server/client
 * state machines, software compositing) lives in pure Blood. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

enum { BWL_SCM_MAX_FDS = 64 };

int64_t bwl_scm_send(
    int32_t fd,
    const uint8_t *data,
    size_t data_len,
    const int32_t *fds,
    size_t fd_count
) {
    if (data_len == 0 || data == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (fd_count > BWL_SCM_MAX_FDS) {
        errno = EMSGSIZE;
        return -1;
    }
    if (fd_count > 0 && fds == NULL) {
        errno = EINVAL;
        return -1;
    }

    struct iovec iov = {
        .iov_base = (void *)(uintptr_t)data,
        .iov_len = data_len,
    };

    union {
        char buf[CMSG_SPACE(sizeof(int32_t) * BWL_SCM_MAX_FDS)];
        struct cmsghdr align;
    } cmsg_buf;

    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    if (fd_count > 0) {
        size_t payload_bytes = fd_count * sizeof(int32_t);
        memset(&cmsg_buf, 0, sizeof(cmsg_buf));
        msg.msg_control = cmsg_buf.buf;
        msg.msg_controllen = CMSG_SPACE(payload_bytes);

        struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
        cmsg->cmsg_level = SOL_SOCKET;
        cmsg->cmsg_type = SCM_RIGHTS;
        cmsg->cmsg_len = CMSG_LEN(payload_bytes);
        memcpy(CMSG_DATA(cmsg), fds, payload_bytes);
    }

    ssize_t n;
    do {
        n = sendmsg(fd, &msg, MSG_NOSIGNAL);
    } while (n < 0 && errno == EINTR);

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
    if (fds_out == NULL || data == NULL || data_cap == 0) {
        errno = EINVAL;
        return -1;
    }
    *fds_out = 0;

    struct iovec iov = {
        .iov_base = data,
        .iov_len = data_cap,
    };

    union {
        char buf[CMSG_SPACE(sizeof(int32_t) * BWL_SCM_MAX_FDS)];
        struct cmsghdr align;
    } cmsg_buf;

    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cmsg_buf.buf;
    msg.msg_controllen = sizeof(cmsg_buf.buf);

    ssize_t n;
    do {
        n = recvmsg(fd, &msg, MSG_CMSG_CLOEXEC);
    } while (n < 0 && errno == EINTR);

    if (n <= 0) {
        return (int64_t)n;
    }

    size_t received = 0;
    int overflow = 0;
    for (struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
         cmsg != NULL;
         cmsg = CMSG_NXTHDR(&msg, cmsg)) {
        if (cmsg->cmsg_level == SOL_SOCKET && cmsg->cmsg_type == SCM_RIGHTS) {
            if (cmsg->cmsg_len < CMSG_LEN(0)) {
                continue;
            }
            size_t payload_bytes = cmsg->cmsg_len - CMSG_LEN(0);
            size_t count = payload_bytes / sizeof(int32_t);
            const unsigned char *src = CMSG_DATA(cmsg);
            for (size_t i = 0; i < count; ++i) {
                int32_t rfd = -1;
                memcpy(&rfd, src + i * sizeof(int32_t), sizeof(int32_t));
                if (fds != NULL && received < fd_cap) {
                    fds[received++] = rfd;
                } else {
                    if (rfd >= 0) {
                        close(rfd);
                    }
                    overflow = 1;
                }
            }
        }
    }

    if ((msg.msg_flags & MSG_CTRUNC) != 0 || overflow) {
        for (size_t i = 0; i < received; ++i) {
            if (fds[i] >= 0) {
                close(fds[i]);
                fds[i] = -1;
            }
        }
        *fds_out = 0;
        errno = EMSGSIZE;
        return -1;
    }

    *fds_out = (uint64_t)received;
    return (int64_t)n;
}

int32_t bwl_scm_memfd_create(const char *name, const uint8_t *data, size_t data_len, int32_t seal_ro) {
    if (name == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (data_len > 0 && data == NULL) {
        errno = EINVAL;
        return -1;
    }

    unsigned int flags = MFD_CLOEXEC | (seal_ro ? MFD_ALLOW_SEALING : 0u);
    int fd = memfd_create(name, flags);
    if (fd < 0) {
        return -1;
    }

    size_t written = 0;
    while (written < data_len) {
        ssize_t w;
        do {
            w = write(fd, data + written, data_len - written);
        } while (w < 0 && errno == EINTR);
        if (w <= 0) {
            int saved = (w == 0) ? EIO : errno;
            close(fd);
            errno = saved;
            return -1;
        }
        written += (size_t)w;
    }

    if (lseek(fd, 0, SEEK_SET) < 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }

    if (seal_ro) {
        int seals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL;
        if (fcntl(fd, F_ADD_SEALS, seals) < 0) {
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
    }

    return (int32_t)fd;
}
