#include <astia/api/aio.h>

#include <limits.h>

_Static_assert(IOV_MAX == ASTIA_IOV_MAX, "IOV_MAX must mirror the kernel ABI cap");

#include "internal/aio_cq.h"
#include "internal/aio_ring_port.h"
#include "internal/file_port.h"
#include "internal/process_port.h"
#include "internal/socket_wire.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>

/*
 * astia libc — the file port over the async I/O ring.
 *
 * The ABI has no synchronous read/write calls: every blocking primitive
 * is an SQE on an I/O ring.  Synchronous behavior is therefore built
 * here, one operation at a time:
 *
 *   fill SQE -> publish -> one astia_io_submit() kick -> reap the CQE by
 *   its user_data tag -> return
 *   cqe.result unchanged (negative = -errno: the port speaks the ABI's
 *   convention verbatim, file.c folds it into errno).
 *
 * The ring is set up lazily on the first file call in each thread. Signal
 * handlers use a separate thread-local ring while an interrupted operation
 * is still in flight.
 *
 * This translation unit only ever *executes* on astia (astia_raw6 is a
 * real trap there).  Host test binaries link tests/backend_host.c
 * instead; the file still compiles everywhere so the ABI never rots
 * silently — that compile is its check until a kernel-side ring exists
 * to run against.
 */

enum { RING_ENTRIES = 64, RING_CQ_ENTRIES = RING_ENTRIES * 2 };

ASTIA_STATIC_ASSERT((RING_ENTRIES & (RING_ENTRIES - 1)) == 0,
                    "ring entries must be a power of two for the CQ capacity contract");

/* Translate libc's native open word to the AIO OPENAT wire word.  Keeping
 * this table explicit prevents native values (notably O_CREAT/O_TRUNC and
 * O_DIRECTORY) from leaking into the ABI. */
static uint32_t aio_open_flags_from_native(int flags) {
    uint32_t wire = (flags & O_RDWR) == O_RDWR ? ASTIA_AIO_O_RDWR
                    : (flags & O_WRONLY)       ? ASTIA_AIO_O_WRONLY
                                               : ASTIA_AIO_O_RDONLY;

    if (flags & O_CREAT)
        wire |= ASTIA_AIO_O_CREAT;

    if (flags & O_EXCL)
        wire |= ASTIA_AIO_O_EXCL;

    if (flags & O_TRUNC)
        wire |= ASTIA_AIO_O_TRUNC;

    if (flags & O_APPEND)
        wire |= ASTIA_AIO_O_APPEND;

    if (flags & O_NONBLOCK)
        wire |= ASTIA_AIO_O_NONBLOCK;

    if (flags & O_CLOEXEC)
        wire |= ASTIA_AIO_O_CLOEXEC;

    if (flags & O_DIRECTORY)
        wire |= ASTIA_AIO_O_DIRECTORY;

    if (flags & O_NOFOLLOW)
        wire |= ASTIA_AIO_O_NOFOLLOW;

    return wire;
}

ASTIA_STATIC_ASSERT(FIO_OFF_APPEND == OFF_APPEND,
                    "port append offset must equal ABI OFF_APPEND");
ASTIA_STATIC_ASSERT(ASTIA_AIO_O_CREAT == 0x04 && ASTIA_AIO_O_TRUNC == 0x10 &&
                        ASTIA_AIO_O_APPEND == 0x20 && ASTIA_AIO_O_NONBLOCK == 0x100,
                    "AIO open flag wire values changed");
ASTIA_STATIC_ASSERT(sizeof(struct iovec) == sizeof(astia_iovec) &&
                        offsetof(struct iovec, iov_base) == offsetof(astia_iovec, base) &&
                        offsetof(struct iovec, iov_len) == offsetof(astia_iovec, len),
                    "port iovec must be the ABI's astia_iovec");

static _Thread_local astia_rings* g_ring;
static _Thread_local uint64_t     g_tag;
static _Thread_local astia_rings* g_signal_ring;
static _Thread_local uint64_t     g_signal_tag;
static _Thread_local uint64_t     g_signal_inflight;
static _Thread_local int          g_signal_transaction;
static _Thread_local uint64_t     g_inflight; /* 0: none.  Tag of an operation
                                   submitted but not yet settled: either its
                                   kick failed after publish, or it finished
                                   while the deferred table was full.  Its
                                   submission state is unknown, so it must be
                                   settled before any new SQE is written —
                                   otherwise the next enter could consume
                                   the stale entry and wait on a completion
                                   that never comes, or an append could be
                                   applied twice. */

ASTIA_STATIC_ASSERT(ASTIA_AIO_DEFERRED_CAPACITY == RING_CQ_ENTRIES,
                    "deferred table must hold every CQE the ring can produce");

static struct fio_cq_state               g_cq_state;
static _Thread_local struct fio_cq_state g_signal_cq_state;

static struct fio_cq_state* cq_state(void) {
    return g_signal_transaction ? &g_signal_cq_state : &g_cq_state;
}

static long ring_ensure(void) {
    if (g_ring == NULL) {
        astia_rings* r = NULL;

        long rc = FIO_RING_SETUP(RING_ENTRIES, &r);
        if (rc < 0)
            return rc;

        if (r == NULL)
            return -EIO;

        g_ring = r;
    }

    return 0;
}

/* Settle an operation with an unknown fate: reap its completion, kicking
 * with to_submit=1 when the queue looks empty — resubmission is
 * idempotent (an entry the kernel already consumed is not consumed
 * again).  Returns 0 once settled; the *result* is discarded, because
 * the call that lost the race has already reported its failure to its
 * caller.  Returns < 0 only when the ring cannot be waited on at all —
 * then g_inflight stays set and the next transaction stops at this same
 * gate instead of compounding the unknown state. */
static long settle(void) {
    struct fio_cq_state* state = cq_state();

    long result;

    for (;;) {
        astia_cqe* c;

        long rc;

        fio_cq_lock(state);

        if (fio_deferred_take(state, g_ring, g_inflight, &result)) {
            g_inflight = 0;

            fio_cq_unlock(state);

            return 0;
        }

        c = astia_cq_peek(g_ring);
        if (c != NULL) {
            int ours = (c->user_data == g_inflight);

            if (!ours && !fio_deferred_put(state, g_ring, c->user_data, c->result)) {
                fio_cq_unlock(state);

                return -EAGAIN;
            }

            astia_cq_consume(g_ring, 1);

            if (ours) {
                g_inflight = 0;

                fio_cq_unlock(state);

                return 0;
            }

            fio_cq_unlock(state);

            continue; /* not the tag we owe — keep reaping */
        }

        fio_cq_unlock(state);

        rc = FIO_RING_SUBMIT(g_ring, 1);
        if (rc < 0)
            return rc;

        (void) FIO_RING_YIELD();
    }
}

/* One operation, start to finish: the sync story of the async ring.
 * Exactly one SQE is in flight at a time, so the first completion we
 * find with our tag is ours and nothing else can be pending. */
static long transact(uint32_t op, int32_t fd, uint64_t off, const void* addr,
                     uint32_t len, uint32_t op_flags, uint32_t aux) {
    struct fio_cq_state* state;
    astia_rings*         r;
    astia_sqe*           s;
    astia_cqe*           c;
    uint64_t             tag;

    long rc;

    if (__astia_signal_handler_depth != 0 && !g_signal_transaction) {
        astia_rings* saved_ring     = g_ring;
        uint64_t     saved_tag      = g_tag;
        uint64_t     saved_inflight = g_inflight;

        g_signal_transaction = 1;
        g_ring               = g_signal_ring;
        g_tag                = g_signal_tag;
        g_inflight           = g_signal_inflight;
        rc                   = transact(op, fd, off, addr, len, op_flags, aux);
        g_signal_ring        = g_ring;
        g_signal_tag         = g_tag;
        g_signal_inflight    = g_inflight;
        g_ring               = saved_ring;
        g_tag                = saved_tag;
        g_inflight           = saved_inflight;
        g_signal_transaction = 0;

        return rc;
    }

    rc = ring_ensure();
    if (rc < 0)
        return rc;

    if (g_inflight != 0) { /* an earlier kick failed: settle it first */
        rc = settle();
        if (rc < 0)
            return rc;
    }

    state = cq_state();

    fio_cq_lock(state);

    const int deferred_full = state->count >= RING_CQ_ENTRIES;

    fio_cq_unlock(state);

    if (deferred_full)
        return -EAGAIN;

    r   = g_ring;
    tag = ++g_tag;

    s = astia_sqe_slot(r);
    if (s == NULL) {
        /* Full SQ means the kernel has not drained earlier entries —
           kick it and retry once.  Unreachable while operations are 1:1. */
        (void) FIO_RING_SUBMIT(r, 1);

        s = astia_sqe_slot(r);
        if (s == NULL)
            return -EBUSY;
    }

    memset(s, 0, sizeof *s);

    s->op        = op;
    s->fd        = fd;
    s->op_flags  = op_flags;
    s->offset    = off;
    s->address   = (uint64_t) (uintptr_t) addr;
    s->length    = len;
    s->aux       = aux;
    s->user_data = tag;

    astia_sq_publish(r, 1);

    rc = FIO_RING_SUBMIT(r, 1);
    if (rc < 0) {
        /* The kick failed after publish: the SQE may or may not be in
           flight.  One retry — resubmitting an already-consumed entry
           is a no-op — and if that fails too, record the tag and stop:
           the next transaction settles it before touching the queue,
           so no operation is ever applied twice and no waiter can hang
           on a completion that will never come. */
        rc = FIO_RING_SUBMIT(r, 1);
        if (rc < 0) {
            g_inflight = tag;

            return rc;
        }
    }

    for (;;) {
        fio_cq_lock(state);

        if (fio_deferred_take(state, r, tag, &rc)) {
            fio_cq_unlock(state);

            return rc;
        }

        c = astia_cq_peek(r);
        if (c == NULL) {
            fio_cq_unlock(state);

            rc = FIO_RING_SUBMIT(r, 0);
            if (rc < 0)
                return rc;

            (void) FIO_RING_YIELD();
            continue;
        }

        if (c->user_data == tag) {
            rc = c->result;

            astia_cq_consume(r, 1);

            fio_cq_unlock(state);

            return rc;
        }

        if (!fio_deferred_put(state, r, c->user_data, c->result)) {
            g_inflight = tag;

            fio_cq_unlock(state);

            return -EAGAIN;
        }

        astia_cq_consume(r, 1);

        fio_cq_unlock(state);
    }
}

static long aio_submit_op(uint32_t op, int fd, uint32_t op_flags, uint64_t off,
                          const void* address, uint32_t length, uint64_t* tag_out) {
    astia_rings* r;
    astia_sqe*   s;
    uint64_t     tag;

    long rc;

    if (tag_out == NULL)
        return -EINVAL;

    rc = ring_ensure();
    if (rc < 0)
        return rc;

    if (g_inflight != 0) {
        rc = settle();
        if (rc < 0)
            return rc;
    }

    r = g_ring;
    s = astia_sqe_slot(r);
    if (s == NULL) {
        rc = FIO_RING_SUBMIT(r, 0);
        if (rc < 0)
            return rc;

        s = astia_sqe_slot(r);
        if (s == NULL)
            return -EBUSY;
    }

    tag = ++g_tag;

    memset(s, 0, sizeof *s);

    s->op        = op;
    s->fd        = fd;
    s->op_flags  = op_flags;
    s->offset    = off;
    s->address   = (uint64_t) (uintptr_t) address;
    s->length    = length;
    s->user_data = tag;

    astia_sq_publish(r, 1);

    rc = FIO_RING_SUBMIT(r, 1);
    if (rc < 0) {
        rc = FIO_RING_SUBMIT(r, 1);
        if (rc < 0) {
            g_inflight = tag;

            return rc;
        }
    }

    if (rc != 1)
        return -EBUSY;

    *tag_out = tag;

    return 0;
}

long __astia_fio_aio_submit(int fd, uint64_t off, void* buf, size_t n, int write,
                            uint64_t* tag_out) {
    if (n > UINT32_MAX)
        return -EINVAL;

    return aio_submit_op(write ? OP_WRITE : OP_READ, fd, ASTIA_AIO_POSITIONED, off, buf,
                         (uint32_t) n, tag_out);
}

long __astia_fio_aio_fsync(int fd, uint64_t* tag_out) {
    return aio_submit_op(OP_FSYNC, fd, 0, 0, NULL, 0, tag_out);
}

long __astia_fio_aio_context(void** ring) {
    if (ring == NULL)
        return -EINVAL;

    *ring = g_ring;

    return 0;
}

long __astia_fio_aio_result(void* ring, uint64_t tag, long* result) {
    struct fio_cq_state* state = &g_cq_state;
    astia_rings*         r     = ring != NULL ? ring : g_ring;
    astia_cqe*           c;

    long rc;

    if (result == NULL)
        return -EINVAL;

    if (r == NULL)
        return 0;

    for (;;) {
        fio_cq_lock(state);

        if (fio_deferred_take(state, r, tag, result)) {
            fio_cq_unlock(state);

            return 1;
        }

        c = astia_cq_peek(r);
        if (c == NULL) {
            fio_cq_unlock(state);

            break;
        }

        if (c->user_data == tag) {
            *result = c->result;

            astia_cq_consume(r, 1);

            fio_cq_unlock(state);

            return 1;
        }

        if (!fio_deferred_put(state, r, c->user_data, c->result)) {
            fio_cq_unlock(state);

            return -EAGAIN;
        }

        astia_cq_consume(r, 1);

        fio_cq_unlock(state);
    }

    rc = FIO_RING_SUBMIT(r, 0);

    return rc < 0 ? rc : 0;
}

/* Destroy one lazily acquired ring and forget its handle.  Every acquired
   ring slot is process-owned and must be balanced with an explicit destroy:
   dropping the handle alone leaves the kernel slot and its mapping behind. */
static void fio_release_ring(astia_rings** ring) {
    if (*ring != NULL)
        (void) FIO_RING_DESTROY(*ring);

    *ring = NULL;
}

/* Tear down every ring this thread may hold — the normal ring and the
   separate signal-handler transaction ring — exactly once.  The two can
   never be the same slot, but guard the aliasing case so a future change
   cannot double-destroy. */
static void fio_release_rings(void) {
    if (g_signal_ring == g_ring)
        g_signal_ring = NULL;

    fio_release_ring(&g_ring);
    fio_release_ring(&g_signal_ring);

    g_inflight           = 0;
    g_tag                = 0;
    g_signal_tag         = 0;
    g_signal_inflight    = 0;
    g_signal_transaction = 0;

    fio_cq_reset(&g_signal_cq_state);
}

void __astia_fio_prepare_exec(void) {
    /* Exec replaces the image and the process keeps its identity.  Drop both
       handles before the kernel builds the new address space; the new image
       starts with clean counters and acquires its own ring lazily.  Exec is
       single-threaded by kernel contract, so the process-wide deferred table
       can be reset here too. */
    fio_release_rings();

    fio_cq_reset(&g_cq_state);
}

void __astia_fio_prepare_fork(void) {
    /* The ring mapping and its kernel slot are process-owned.  Do not carry
       either side of that ownership across fork: both continuations lazily
       acquire a private ring before their next file operation.  The global
       deferred table belongs to the forking process and is left for
       __astia_fio_after_fork() to reset in the child. */
    fio_release_rings();
}

long __astia_fio_open(const char* path, int flags, int mode) {
    uint32_t of;

    if ((flags & FIO_READ) && (flags & FIO_WRITE))
        of = ASTIA_AIO_O_RDWR;
    else if (flags & FIO_WRITE)
        of = ASTIA_AIO_O_WRONLY;
    else
        of = ASTIA_AIO_O_RDONLY;

    if (flags & FIO_CREAT)
        of |= ASTIA_AIO_O_CREAT;

    if (flags & FIO_EXCL)
        of |= ASTIA_AIO_O_EXCL;

    if (flags & FIO_TRUNC)
        of |= ASTIA_AIO_O_TRUNC;

    if (flags & FIO_APPEND)
        of |= ASTIA_AIO_O_APPEND;

    if (flags & FIO_NONBLOCK)
        of |= ASTIA_AIO_O_NONBLOCK;

    if (flags & FIO_CLOEXEC)
        of |= ASTIA_AIO_O_CLOEXEC;

    if (flags & FIO_DIRECTORY)
        of |= ASTIA_AIO_O_DIRECTORY;

    if (flags & FIO_NOFOLLOW)
        of |= ASTIA_AIO_O_NOFOLLOW;

    return transact(OP_OPENAT, AT_FDCWD, 0, path, 0, of, (uint32_t) mode);
}

long __astia_fio_openat(int dirfd, const char* path, int flags, int mode) {
    uint32_t of = aio_open_flags_from_native(flags);

    return transact(OP_OPENAT, dirfd, 0, path, 0, of, (uint32_t) mode);
}

long __astia_fio_read(int fd, uint64_t off, void* buf, size_t n) {
    if (n > UINT32_MAX)
        return -EINVAL;

    return transact(OP_READ, fd, off, buf, (uint32_t) n, 0, 0);
}

static void batch_unpublish(astia_rings* r, size_t entries) {
    astia_sq_ring* sq   = astia_rings_sq(r);
    uint32_t       tail = __atomic_load_n(&sq->tail, __ATOMIC_RELAXED);

    __atomic_store_n(&sq->tail, tail - (uint32_t) entries, __ATOMIC_RELEASE);
}

long __astia_fio_read_batch(struct astia_fio_batch_read* requests, size_t count) {
    struct fio_cq_state* state;
    astia_rings*         r;
    astia_sq_ring*       sq;

    unsigned char outstanding[RING_ENTRIES];

    uint64_t first;
    uint32_t head;
    uint32_t tail;
    uint32_t queued;
    uint32_t free_slots;

    size_t submitted;
    size_t accepted;
    size_t completed = 0;

    long rc;

    if (count == 0)
        return 0;

    if (count > RING_ENTRIES)
        return -EINVAL;

    if (requests == NULL)
        return -EFAULT;

    for (size_t i = 0; i < count; ++i) {
        if (requests[i].length > UINT32_MAX)
            return -EINVAL;

        requests[i].result = -EAGAIN;
    }

    rc = ring_ensure();
    if (rc < 0)
        return rc;

    if (g_inflight != 0) {
        rc = settle();
        if (rc < 0)
            return rc;
    }

    state = cq_state();
    r     = g_ring;
    sq    = astia_rings_sq(r);

    tail = __atomic_load_n(&sq->tail, __ATOMIC_RELAXED);
    head = __atomic_load_n(&sq->head, __ATOMIC_ACQUIRE);

    if (tail - head > sq->entries)
        return -EINVAL;

    queued     = tail - head;
    free_slots = sq->entries - queued;

    if (free_slots == 0)
        return -EAGAIN;

    submitted = count < free_slots ? count : free_slots;
    first     = g_tag + 1;

    for (size_t i = 0; i < submitted; ++i) {
        astia_sqe* s = astia_sqe_slot(r);
        if (s == NULL) {
            submitted = i;

            break;
        }

        memset(s, 0, sizeof *s);

        s->op        = OP_READ;
        s->fd        = requests[i].fd;
        s->offset    = requests[i].offset;
        s->address   = (uint64_t) (uintptr_t) requests[i].buffer;
        s->length    = (uint32_t) requests[i].length;
        s->user_data = ++g_tag;

        astia_sq_publish(r, 1);
    }

    if (submitted == 0)
        return -EAGAIN;

    rc = FIO_RING_SUBMIT(r, queued + (uint32_t) submitted);
    if (rc < 0) {
        batch_unpublish(r, submitted);

        return rc;
    }

    if ((uint32_t) rc <= queued) {
        batch_unpublish(r, submitted);

        return -EAGAIN;
    }

    accepted = (size_t) rc - queued;
    if (accepted > submitted)
        accepted = submitted;

    if (accepted < submitted)
        batch_unpublish(r, submitted - accepted);

    memset(outstanding, 1, accepted);

    while (completed < accepted) {
        astia_cqe* c;
        uint64_t   tag;

        long   result;
        size_t index = 0;
        int    ours  = 0;

        fio_cq_lock(state);

        for (size_t i = 0; i < accepted; ++i) {
            if (!outstanding[i] || !fio_deferred_take(state, r, first + i, &result))
                continue;

            requests[i].result = result;
            outstanding[i]     = 0;

            ++completed;
        }

        if (completed == accepted) {
            fio_cq_unlock(state);

            break;
        }

        c = astia_cq_peek(r);
        if (c == NULL) {
            fio_cq_unlock(state);

            rc = FIO_RING_SUBMIT(r, 0);
            if (rc < 0)
                return rc;

            (void) FIO_RING_YIELD();

            continue;
        }

        tag = c->user_data;

        if (tag >= first && tag - first < accepted) {
            index = (size_t) (tag - first);
            ours  = outstanding[index];
        }

        if (ours) {
            requests[index].result = c->result;
            outstanding[index]     = 0;

            ++completed;
        }
        else if (!fio_deferred_put(state, r, tag, c->result)) {
            fio_cq_unlock(state);

            return -EAGAIN;
        }

        astia_cq_consume(r, 1);
        fio_cq_unlock(state);
    }

    return (long) accepted;
}

/* POSIX: a write to a pipe or connected socket with no reader fails with
   EPIPE *and* raises SIGPIPE for the calling thread.  The kernel reports the
   error; the signal belongs to the process-facing layer that knows the
   caller's disposition and mask.  A handler must not change errno. */
static long pipe_signal(long result) {
    if (result == -EPIPE) {
        int saved = errno;

        (void) raise(SIGPIPE);

        errno = saved;
    }

    return result;
}

long __astia_fio_write(int fd, uint64_t off, const void* buf, size_t n) {
    if (n > UINT32_MAX)
        return -EINVAL;

    return pipe_signal(transact(OP_WRITE, fd, off, buf, (uint32_t) n, 0, 0));
}

long __astia_fio_ftruncate(int fd, uint64_t length) {
    return transact(OP_FTRUNCATE, fd, length, NULL, 0, 0, 0);
}

long __astia_fio_fsync(int fd) {
    return transact(OP_FSYNC, fd, 0, NULL, 0, 0, 0);
}

long __astia_fio_readv(int fd, uint64_t off, const struct iovec* iov, uint32_t count) {
    /* The layout assert above is what makes this cast sound; for
       READV/WRITEV the SQE's length is the entry *count*, and its
       address the list itself. */
    return transact(OP_READV, fd, off, iov, count, 0, 0);
}

long __astia_fio_writev(int fd, uint64_t off, const struct iovec* iov, uint32_t count) {
    return pipe_signal(transact(OP_WRITEV, fd, off, iov, count, 0, 0));
}

long __astia_fio_close(int fd) {
    return transact(OP_CLOSE, fd, 0, NULL, 0, 0, 0);
}

long __astia_fio_size(int fd, uint64_t* out) {
    astia_stat st;

    long rc;

    /* fstat convention pinned by the STATX row's footnote in
       <astia/api/aio.h>: address NULL -> fd is the stat target,
       offset the stat* out-parameter. */
    memset(&st, 0, sizeof st);

    rc = transact(OP_STATX, fd, (uint64_t) (uintptr_t) &st, NULL, (uint32_t) sizeof st, 0,
                  0);
    if (rc < 0)
        return rc;

    *out = st.size;

    return 0;
}

long __astia_fio_lseek(int fd, int64_t offset, int whence) {
    return astia_lseek(fd, offset, whence);
}

long __astia_fio_stat(const char* path, void* out, uint32_t length) {
    return transact(OP_STATX, -1, (uint64_t) (uintptr_t) out, path, length, 0, 0);
}

long __astia_fio_statat(int dirfd, const char* path, void* out, uint32_t length,
                        int flags) {
    return transact(OP_STATX, dirfd, (uint64_t) (uintptr_t) out, path, length,
                    flags & 0x100 ? STATX_NOFOLLOW : 0, 0);
}

long __astia_fio_lstat(const char* path, void* out, uint32_t length) {
    return transact(OP_STATX, -1, (uint64_t) (uintptr_t) out, path, length,
                    STATX_NOFOLLOW, 0);
}

long __astia_fio_fstat(int fd, void* out, uint32_t length) {
    return transact(OP_STATX, fd, (uint64_t) (uintptr_t) out, NULL, length, 0, 0);
}

long __astia_fio_mkdir(const char* path, int mode) {
    return transact(OP_MKDIRAT, -1, 0, path, 0, 0, (uint32_t) mode);
}

long __astia_fio_mkfifo(const char* path, int mode) {
    return transact(OP_MKFIFO, -1, 0, path, 0, 0, (uint32_t) mode);
}

long __astia_fio_chmod(const char* path, int mode) {
    return transact(OP_CHMOD, -1, 0, path, 0, 0, (uint32_t) mode);
}

long __astia_fio_fchmod(int fd, int mode) {
    return transact(OP_CHMOD, fd, 0, NULL, 0, 0, (uint32_t) mode);
}

long __astia_fio_chown(const char* path, unsigned int uid, unsigned int gid,
                       int nofollow) {
    return transact(OP_CHOWN, -1, gid, path, 0, nofollow ? STATX_NOFOLLOW : 0, uid);
}

long __astia_fio_fchown(int fd, unsigned int uid, unsigned int gid) {
    return transact(OP_CHOWN, fd, gid, NULL, 0, 0, uid);
}

long __astia_fio_utimensat(int dirfd, const char* path,
                           const struct astia_timespec times[2], int flags) {
    return transact(OP_UTIMENSAT, dirfd, (uint64_t) (uintptr_t) times, path, 0,
                    (uint32_t) flags, 0);
}

long __astia_fio_unlink(const char* path, int directory) {
    return transact(OP_UNLINKAT, -1, 0, path, 0, directory ? UNLINKAT_REMOVEDIR : 0, 0);
}

long __astia_fio_unlinkat(int dirfd, const char* path, int directory) {
    return transact(OP_UNLINKAT, dirfd, 0, path, 0, directory ? UNLINKAT_REMOVEDIR : 0,
                    0);
}

long __astia_fio_rename(const char* old_path, const char* new_path) {
    return transact(OP_RENAMEAT, -1, (uint64_t) (uintptr_t) new_path, old_path, 0, 0, 0);
}

long __astia_fio_renameat(int olddirfd, const char* old_path, int newdirfd,
                          const char* new_path) {
    return transact(OP_RENAMEAT, olddirfd, (uint64_t) (uintptr_t) new_path, old_path,
                    (uint32_t) newdirfd, 0, 0);
}

long __astia_fio_link(const char* old_path, const char* new_path) {
    return transact(OP_LINKAT, -1, (uint64_t) (uintptr_t) new_path, old_path, 0, 0, 0);
}

long __astia_fio_linkat(int olddirfd, const char* old_path, int newdirfd,
                        const char* new_path, int flags) {
    return transact(OP_LINKAT, olddirfd, (uint64_t) (uintptr_t) new_path, old_path,
                    (uint32_t) newdirfd, (uint32_t) flags, 0);
}

long __astia_fio_mkdirat(int dirfd, const char* path, int mode) {
    return transact(OP_MKDIRAT, dirfd, 0, path, 0, 0, (uint32_t) mode);
}

long __astia_fio_symlink(const char* target, const char* path) {
    size_t length = strlen(target);
    if (length > UINT32_MAX)
        return -EINVAL;

    return transact(OP_SYMLINKAT, -1, (uint64_t) (uintptr_t) path, target,
                    (uint32_t) length, 0, 0);
}

long __astia_fio_readlink(const char* path, char* buffer, size_t capacity) {
    if (capacity > UINT32_MAX)
        return -EINVAL;

    return transact(OP_READLINKAT, -1, (uint64_t) (uintptr_t) buffer, path,
                    (uint32_t) capacity, 0, 0);
}

long __astia_fio_readlinkat(int dirfd, const char* path, char* buffer, size_t capacity) {
    if (capacity > UINT32_MAX)
        return -EINVAL;

    return transact(OP_READLINKAT, dirfd, (uint64_t) (uintptr_t) buffer, path,
                    (uint32_t) capacity, 0, 0);
}

long __astia_fio_readdir(int fd, uint64_t index, astia_dirent* out) {
    return transact(OP_READDIR, fd, index, out, (uint32_t) sizeof *out,
                    ASTIA_AIO_READDIR_FD, 0);
}

long __astia_fio_ioctl(int fd, uint64_t request, void* arg, size_t length) {
    if (length > UINT32_MAX)
        return -EINVAL;

    return transact(OP_IOCTL, fd, request, arg, (uint32_t) length, 0, 0);
}

long __astia_fio_pipe(int fds[2]) {
    return transact(OP_PIPE, -1, 0, fds, 2u * sizeof(int), 0, 0);
}

long __astia_fio_socket(int domain, int type, int protocol) {
    return transact(OP_SOCKET, domain, 0, NULL, 0, (uint32_t) type, (uint32_t) protocol);
}

long __astia_fio_socketpair(int domain, int type, int protocol, int fds[2]) {
    return transact(OP_SOCKETPAIR, domain, 0, fds, 2 * sizeof(int), (uint32_t) type,
                    (uint32_t) protocol);
}

long __astia_fio_getsockopt(int fd, int level, int option, void* value, uint32_t capacity,
                            uint32_t* length) {
    return transact(OP_GETSOCKOPT, fd, (uint64_t) (uintptr_t) length, value, capacity,
                    (uint32_t) level, (uint32_t) option);
}

long __astia_fio_setsockopt(int fd, int level, int option, const void* value,
                            uint32_t length) {
    return transact(OP_SETSOCKOPT, fd, 0, value, length, (uint32_t) level,
                    (uint32_t) option);
}

long __astia_fio_getsockname(int fd, void* address, uint32_t length) {
    return transact(OP_GETSOCKNAME, fd, 0, address, length, 0, 0);
}

long __astia_fio_getpeername(int fd, void* address, uint32_t length) {
    return transact(OP_GETPEERNAME, fd, 0, address, length, 0, 0);
}

long __astia_fio_shutdown(int fd, int how) {
    return transact(OP_SHUTDOWN, fd, 0, NULL, 0, (uint32_t) how, 0);
}

long __astia_fio_bind(int fd, const void* address, uint32_t length) {
    return transact(OP_BIND, fd, 0, address, length, 0, 0);
}

long __astia_fio_listen(int fd, int backlog) {
    return transact(OP_LISTEN, fd, 0, NULL, 0, 0, (uint32_t) backlog);
}

long __astia_fio_accept(int fd, void* address, uint32_t* length) {
    astia_sockaddr* out = address;
    if (out == NULL)
        return transact(OP_ACCEPT, fd, 0, NULL, 0, 0, 0);

    if (length == NULL)
        return -EFAULT;

    out->len = *length;

    long rc = transact(OP_ACCEPT, fd, 0, out, 0, 0, 0);

    if (rc >= 0)
        *length = out->len;

    return rc;
}

long __astia_fio_connect(int fd, const void* address, uint32_t length) {
    return transact(OP_CONNECT, fd, 0, address, length, 0, 0);
}

long __astia_fio_send(int fd, const void* buf, size_t n, int flags) {
    (void) flags;

    if (n > UINT32_MAX)
        return -EINVAL;

    return pipe_signal(transact(OP_SEND, fd, OFF_APPEND, buf, (uint32_t) n, 0, 0));
}

long __astia_fio_recvfrom(int fd, void* buf, size_t n, int flags, void* addr,
                          uint32_t* alen);

long __astia_fio_recv(int fd, void* buf, size_t n, int flags) {
    if (n > UINT32_MAX)
        return -EINVAL;

    if (flags == 0)
        return transact(OP_RECV, fd, OFF_APPEND, buf, (uint32_t) n, 0, 0);

    /* OP_RECV is the generic read path and has no flag word.  A flagged
       recv (MSG_PEEK, ...) needs the socket opcode, and its source address
       is written to a scratch slot because recv() discards it. */
    astia_sockaddr source;
    uint32_t       capacity = sizeof source;

    return __astia_fio_recvfrom(fd, buf, n, flags, &source, &capacity);
}

long __astia_fio_sendto(int fd, const void* buf, size_t n, int flags, const void* addr,
                        uint32_t alen) {
    (void) flags;

    if (n > UINT32_MAX || alen != sizeof(astia_sockaddr))
        return -EINVAL;

    return transact(OP_SENDTO, fd, (uint64_t) (uintptr_t) addr, buf, (uint32_t) n, 0, 0);
}

long __astia_fio_recvfrom(int fd, void* buf, size_t n, int flags, void* addr,
                          uint32_t* alen) {
    if (n > UINT32_MAX || !addr || !alen)
        return -EINVAL;

    return transact(OP_RECVFROM, fd, (uint64_t) (uintptr_t) addr, buf, (uint32_t) n, 0,
                    (uint32_t) flags);
}

long __astia_fio_sendmsg(int fd, const void* buf, size_t n,
                         const struct __astia_socket_msghdr* header) {
    if (n > UINT32_MAX || header == NULL)
        return -EINVAL;

    return transact(OP_SENDMSG, fd, (uint64_t) (uintptr_t) header, buf, (uint32_t) n,
                    header->flags, 0);
}

long __astia_fio_recvmsg(int fd, void* buf, size_t n,
                         struct __astia_socket_msghdr* header) {
    if (n > UINT32_MAX || header == NULL)
        return -EINVAL;

    return transact(OP_RECVMSG, fd, (uint64_t) (uintptr_t) header, buf, (uint32_t) n,
                    header->flags, 0);
}

long __astia_fio_dup(int fd) {
    return transact(OP_DUP, fd, 0, NULL, 0, 0, 0);
}

long __astia_fio_dup2(int old_fd, int new_fd) {
    return transact(OP_DUP2, old_fd, (uint64_t) (uint32_t) new_fd, NULL, 0, 0, 0);
}

long __astia_fio_fcntl(int fd, int command, unsigned int argument) {
    return transact(OP_FCNTL, fd, 0, NULL, 0, (uint32_t) command, argument);
}

long __astia_fio_sleep(uint64_t nanoseconds, uint64_t* remaining_nanoseconds) {
    return transact(OP_SLEEP, -1, nanoseconds, remaining_nanoseconds,
                    remaining_nanoseconds == NULL ? 0 : sizeof *remaining_nanoseconds, 0,
                    0);
}

long __astia_fio_sleep_absolute(uint64_t deadline_nanoseconds) {
    return transact(OP_SLEEP, -1, deadline_nanoseconds, NULL, 0, SLEEP_ABSOLUTE, 0);
}

long __astia_fio_poll(struct pollfd* fds, size_t count, int timeout_ms) {
    struct fio_cq_state* state = cq_state();
    astia_rings*         r;
    uint64_t             tags[IO_MAX_ENTRIES];
    uint64_t             cancel_tags[IO_MAX_ENTRIES];

    unsigned char pending[IO_MAX_ENTRIES] = {0};

    uint64_t sleep_tag = 0;

    size_t submitted = 0, pending_count = 0, ready_count = 0;
    size_t cancel_count = 0, cancel_submitted = 0, cancel_acks = 0;
    size_t active        = 0;
    long   rc            = 0;
    long   wait_error    = 0;
    int    sleep_pending = 0;
    int    stop          = 0;
    int    probe         = timeout_ms == 0;

    if ((count != 0 && fds == NULL) || count > IO_MAX_ENTRIES || timeout_ms < -1)
        return -EINVAL;

    for (size_t i = 0; i < count; ++i) {
        fds[i].revents = 0;

        if (fds[i].fd >= 0)
            ++active;
    }

    if (active > RING_ENTRIES - (timeout_ms > 0 ? 1u : 0u))
        return -EINVAL;

    if (active == 0) {
        if (timeout_ms == 0)
            return 0;

        return __astia_fio_sleep(
            timeout_ms < 0 ? UINT64_MAX : (uint64_t) (unsigned) timeout_ms * 1000000ull,
            NULL);
    }

    rc = ring_ensure();
    if (rc < 0)
        return rc;

    if (g_inflight != 0) {
        rc = settle();
        if (rc < 0)
            return rc;
    }

    r = g_ring;

    for (size_t i = 0; i < count; ++i) {
        astia_sqe* s;

        if (fds[i].fd < 0)
            continue;

        s = astia_sqe_slot(r);
        if (s == NULL) {
            rc = -EBUSY;

            goto cancel;
        }

        tags[i]    = ++g_tag;
        pending[i] = 1;

        ++pending_count;
        memset(s, 0, sizeof *s);

        s->op        = OP_POLL_ADD;
        s->fd        = fds[i].fd;
        s->aux       = (uint32_t) (unsigned short) fds[i].events;
        s->user_data = tags[i];

        astia_sq_publish(r, 1);
        ++submitted;
    }

    if (timeout_ms > 0) {
        astia_sqe* s = astia_sqe_slot(r);
        if (s == NULL) {
            rc = -EBUSY;

            goto cancel;
        }

        sleep_tag     = ++g_tag;
        sleep_pending = 1;

        ++pending_count;
        memset(s, 0, sizeof *s);

        s->op        = OP_SLEEP;
        s->fd        = -1;
        s->offset    = (uint64_t) (unsigned) timeout_ms * 1000000ull;
        s->user_data = sleep_tag;

        astia_sq_publish(r, 1);
        ++submitted;
    }

    rc = FIO_RING_SUBMIT(r, (uint32_t) submitted);
    if (rc < 0)
        goto cancel;

    if ((size_t) rc != submitted) {
        rc = -EBUSY;

        goto cancel;
    }

    while (!stop && pending_count != 0) {
        astia_cqe* c;

        int blocked = 0;

        fio_cq_lock(state);

        while (!stop && (c = astia_cq_peek(r)) != NULL) {
            int matched = 0;

            for (size_t i = 0; i < count; ++i) {
                if (pending[i] && tags[i] == c->user_data) {
                    pending[i] = 0;

                    --pending_count;

                    if (c->result < 0) {
                        if (wait_error == 0)
                            wait_error = c->result;
                    }
                    else {
                        fds[i].revents = (short) c->result;

                        if (c->result != 0) {
                            ++ready_count;

                            if (!probe)
                                stop = 1;
                        }
                    }

                    matched = 1;

                    break;
                }
            }

            if (!matched && sleep_pending && sleep_tag == c->user_data) {
                sleep_pending = 0;

                --pending_count;

                if (c->result < 0 && wait_error == 0)
                    wait_error = c->result;

                stop    = 1;
                matched = 1;
            }

            if (!matched && !fio_deferred_put(state, r, c->user_data, c->result)) {
                blocked = 1;

                break;
            }

            astia_cq_consume(r, 1);
        }

        fio_cq_unlock(state);

        if (probe && !blocked) {
            /* The submit kick ran every handler inline, so a descriptor
               still parked has no event pending: reap it via the cancel
               path instead of waiting for readiness that is not there. */
            break;
        }

        if (blocked || !stop) {
            rc = FIO_RING_SUBMIT(r, 0);
            if (rc < 0)
                goto cancel;

            (void) FIO_RING_YIELD();
        }
    }

cancel:

    for (size_t i = 0; i < count; ++i) {
        if (!pending[i])
            continue;

        for (;;) {
            astia_sqe* s = astia_sqe_slot(r);
            if (s != NULL) {
                memset(s, 0, sizeof *s);

                s->op                       = OP_CANCEL;
                s->offset                   = tags[i];
                s->user_data                = ++g_tag;
                cancel_tags[cancel_count++] = s->user_data;

                astia_sq_publish(r, 1);
                break;
            }

            rc = FIO_RING_SUBMIT(r, 0);
            if (rc < 0)
                goto cancel_wait;

            (void) FIO_RING_YIELD();
        }
    }

    if (sleep_pending) {
        for (;;) {
            astia_sqe* s = astia_sqe_slot(r);
            if (s != NULL) {
                memset(s, 0, sizeof *s);

                s->op                       = OP_CANCEL;
                s->offset                   = sleep_tag;
                s->user_data                = ++g_tag;
                cancel_tags[cancel_count++] = s->user_data;

                astia_sq_publish(r, 1);
                break;
            }

            rc = FIO_RING_SUBMIT(r, 0);
            if (rc < 0)
                goto cancel_wait;

            (void) FIO_RING_YIELD();
        }
    }

cancel_wait:

    while (cancel_submitted < cancel_count || pending_count != 0 ||
           cancel_acks < cancel_count) {
        if (cancel_submitted < cancel_count) {
            rc = FIO_RING_SUBMIT(r, (uint32_t) (cancel_count - cancel_submitted));
            if (rc < 0)
                break;

            cancel_submitted += (size_t) rc;
        }

        astia_cqe* c;

        int blocked = 0;

        fio_cq_lock(state);

        while ((c = astia_cq_peek(r)) != NULL) {
            int matched = 0;

            for (size_t i = 0; i < count; ++i) {
                if (pending[i] && tags[i] == c->user_data) {
                    pending[i] = 0;

                    --pending_count;

                    if (c->result >= 0 && c->result != 0) {
                        fds[i].revents = (short) c->result;

                        ++ready_count;
                    }
                    else if (c->result < 0 && c->result != -ECANCELED &&
                             wait_error == 0) {
                        wait_error = c->result;
                    }

                    matched = 1;

                    break;
                }
            }

            if (!matched && sleep_pending && sleep_tag == c->user_data) {
                sleep_pending = 0;

                --pending_count;

                if (c->result < 0 && c->result != -ECANCELED && wait_error == 0)
                    wait_error = c->result;

                matched = 1;
            }

            if (!matched) {
                for (size_t i = 0; i < cancel_count; ++i) {
                    if (cancel_tags[i] == c->user_data) {
                        ++cancel_acks;

                        matched = 1;

                        break;
                    }
                }
            }

            if (!matched && !fio_deferred_put(state, r, c->user_data, c->result)) {
                blocked = 1;

                break;
            }

            astia_cq_consume(r, 1);
        }

        fio_cq_unlock(state);

        if (!blocked && cancel_submitted == cancel_count && pending_count == 0 &&
            cancel_acks == cancel_count)
            break;

        (void) FIO_RING_SUBMIT(r, 0);
        (void) FIO_RING_YIELD();
    }

    if (rc < 0 && ready_count == 0)
        return rc;

    if (wait_error < 0 && ready_count == 0)
        return wait_error;

    return (long) ready_count;
}

long __astia_fio_eventfd(unsigned int initial_value, int flags) {
    if ((flags & ~(ASTIA_EFD_NONBLOCK | ASTIA_EFD_CLOEXEC)) != 0)
        return -EINVAL;

    return transact(OP_EVENTFD_CREATE, -1, (uint64_t) initial_value, NULL, 0,
                    (uint32_t) flags, 0);
}

void __astia_fio_after_fork(void) {
    /* The ring's user alias belongs to the parent address space.  The child
       inherits libc data through CoW, so it must acquire its own ring before
       issuing any I/O. */
    g_ring               = NULL;
    g_inflight           = 0;
    g_tag                = 0;
    g_signal_ring        = NULL;
    g_signal_tag         = 0;
    g_signal_inflight    = 0;
    g_signal_transaction = 0;

    fio_cq_reset(&g_cq_state);
    fio_cq_reset(&g_signal_cq_state);

    __astia_aio_after_fork();
}

#ifdef ASTIA_FIO_RING_TEST

size_t __astia_fio_test_deferred_count(void) {
    struct fio_cq_state* state = &g_cq_state;

    size_t count;

    fio_cq_lock(state);

    count = state->count;

    fio_cq_unlock(state);

    return count;
}

int __astia_fio_test_deferred_take(astia_rings* ring, uint64_t tag, long* result) {
    struct fio_cq_state* state = &g_cq_state;

    int taken;

    fio_cq_lock(state);

    taken = fio_deferred_take(state, ring, tag, result);

    fio_cq_unlock(state);

    return taken;
}

void __astia_fio_test_deferred_reset(void) {
    fio_cq_lock(&g_cq_state);

    g_cq_state.count = 0;

    fio_cq_unlock(&g_cq_state);
}

#endif
