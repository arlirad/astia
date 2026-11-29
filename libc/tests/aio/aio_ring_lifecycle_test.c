#define _POSIX_C_SOURCE 200809L

#include <astia/api/aio.h>

#include "internal/aio_ring_port.h"
#include "internal/file_port.h"
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/types.h>

#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    pool_slots      = 4,
    ring_entries    = 64,
    ring_cq_entries = 128,
    exec_cycles     = 256,
    fork_cycles     = 128,
};

struct test_ring {
    astia_rings   header;
    astia_sq_ring sq;
    astia_cq_ring cq;
    astia_sqe     sqes[ring_entries];
    astia_cqe     cqes[ring_cq_entries];
};

struct fake_slot {
    int              used;
    struct test_ring ring;
};

struct fake_pool {
    struct fake_slot slots[pool_slots];
    int              live;
    int              setups;
    int              destroys;
    int              max_live;
    int              invalid_destroys;
};

static struct fake_pool* g_pool;
static int32_t           g_result;

extern long syscall(long number, ...);

extern _Thread_local unsigned int __astia_signal_handler_depth;

static int failures;

static size_t report_append(char* out, size_t at, const char* text) {
    while (*text != '\0') {
        out[at++] = *text++;
    }

    return at;
}

static size_t report_append_int(char* out, size_t at, int value) {
    char digits[16];

    size_t count = 0;

    if (value < 0) {
        out[at++] = '-';
        value     = -value;
    }

    do {
        digits[count++] = (char) ('0' + value % 10);
        value /= 10;
    } while (value != 0);

    while (count != 0) {
        out[at++] = digits[--count];
    }

    return at;
}

static void report_failure(const char* file, int line, const char* condition) {
    char   out[256];
    size_t at = 0;

    at = report_append(out, at, "FAIL ");
    at = report_append(out, at, file);
    at = report_append(out, at, ":");
    at = report_append_int(out, at, line);
    at = report_append(out, at, ": ");
    at = report_append(out, at, condition);
    at = report_append(out, at, "\n");

    (void) syscall(SYS_write, (long) 2, out, (long) at);
}

#define CHECK(condition)                                    \
    do {                                                    \
        if (!(condition)) {                                 \
            report_failure(__FILE__, __LINE__, #condition); \
            ++failures;                                     \
        }                                                   \
    } while (0)

static void ring_init(struct test_ring* ring) {
    memset(ring, 0, sizeof *ring);

    ring->header.sq_entries = ring_entries;
    ring->header.cq_entries = ring_cq_entries;
    ring->header.sq_off     = (uint32_t) offsetof(struct test_ring, sq);
    ring->header.cq_off     = (uint32_t) offsetof(struct test_ring, cq);
    ring->header.sqes_off   = (uint32_t) offsetof(struct test_ring, sqes);
    ring->header.cqes_off   = (uint32_t) offsetof(struct test_ring, cqes);

    ring->sq.mask    = ring_entries - 1;
    ring->sq.entries = ring_entries;
    ring->cq.mask    = ring_cq_entries - 1;
    ring->cq.entries = ring_cq_entries;
}

static void pool_reset(void) {
    memset(g_pool, 0, sizeof *g_pool);

    g_result = 0;
}

static void reset_state(void) {
    __astia_fio_prepare_exec();

    pool_reset();
}

long fio_test_ring_setup(uint32_t entries, astia_rings** out) {
    (void) entries;

    if (out == NULL)
        return -EINVAL;

    for (int i = 0; i < pool_slots; ++i) {
        struct fake_slot* slot = &g_pool->slots[i];

        if (slot->used)
            continue;

        ring_init(&slot->ring);

        slot->used = 1;

        ++g_pool->live;
        ++g_pool->setups;

        if (g_pool->live > g_pool->max_live)
            g_pool->max_live = g_pool->live;

        *out = &slot->ring.header;

        return 0;
    }

    return -ENFILE;
}

long fio_test_ring_destroy(astia_rings* ring) {
    for (int i = 0; i < pool_slots; ++i) {
        struct fake_slot* slot = &g_pool->slots[i];

        if (slot->used && &slot->ring.header == ring) {
            slot->used = 0;

            --g_pool->live;
            ++g_pool->destroys;

            return 0;
        }
    }

    ++g_pool->invalid_destroys;

    return -EINVAL;
}

long fio_test_ring_submit(astia_rings* ring, uint32_t entries) {
    astia_sq_ring* sq   = astia_rings_sq(ring);
    astia_cq_ring* cq   = astia_rings_cq(ring);
    uint32_t       head = __atomic_load_n(&sq->head, __ATOMIC_RELAXED);
    uint32_t       tail = __atomic_load_n(&sq->tail, __ATOMIC_ACQUIRE);

    size_t count = 0;

    while (count < entries && head != tail) {
        const astia_sqe sqe = astia_rings_sqes(ring)[head & sq->mask];

        __atomic_store_n(&sq->head, head + 1, __ATOMIC_RELEASE);
        ++head;

        uint32_t ctail = __atomic_load_n(&cq->tail, __ATOMIC_RELAXED);

        astia_cqe* cqe = &astia_rings_cqes(ring)[ctail & cq->mask];

        cqe->user_data = sqe.user_data;
        cqe->result    = g_result;
        cqe->flags     = 0;

        __atomic_store_n(&cq->tail, ctail + 1, __ATOMIC_RELEASE);

        ++count;
    }

    return (long) count;
}

long fio_test_ring_yield(void) {
    return 0;
}

static long test_read(void) {
    unsigned char byte = 0;

    return __astia_fio_read(1, 0, &byte, sizeof byte);
}

static long test_signal_read(void) {
    long rc;

    ++__astia_signal_handler_depth;

    rc = test_read();

    --__astia_signal_handler_depth;

    return rc;
}

static void test_exec_tears_down_both_rings(void) {
    reset_state();

    CHECK(test_read() == 0);
    CHECK(g_pool->live == 1);

    CHECK(test_signal_read() == 0);
    CHECK(g_pool->live == 2);
    CHECK(g_pool->setups == 2);

    __astia_fio_prepare_exec();

    CHECK(g_pool->live == 0);
    CHECK(g_pool->destroys == 2);
    CHECK(g_pool->invalid_destroys == 0);

    CHECK(test_read() == 0);
    CHECK(g_pool->live == 1);
    CHECK(g_pool->setups == 3);

    __astia_fio_prepare_exec();

    CHECK(g_pool->live == 0);
}

static void test_fork_child_resets_without_touching_parent(void) {
    reset_state();

    CHECK(test_read() == 0);
    CHECK(test_signal_read() == 0);

    int parent_live = g_pool->live;

    CHECK(parent_live == 2);

    __astia_fio_after_fork();

    CHECK(g_pool->live == parent_live);
    CHECK(g_pool->destroys == 0);

    CHECK(test_read() == 0);
    CHECK(g_pool->live == parent_live + 1);

    __astia_fio_prepare_exec();

    CHECK(g_pool->live == parent_live);
    CHECK(g_pool->destroys == 1);
    CHECK(g_pool->invalid_destroys == 0);
}

static void test_repeated_exec_cycles_stay_bounded(void) {
    reset_state();

    for (int i = 0; i < exec_cycles; ++i) {
        CHECK(test_read() == 0);
        CHECK(test_signal_read() == 0);

        __astia_fio_prepare_exec();

        CHECK(g_pool->live == 0);
        CHECK(g_pool->max_live <= pool_slots);
    }

    CHECK(g_pool->setups == exec_cycles * 2);
    CHECK(g_pool->destroys == exec_cycles * 2);
    CHECK(g_pool->invalid_destroys == 0);
}

struct child_context {
    int live_at_start;
};

static void* fork_child(void* argument) {
    struct child_context* context = argument;

    __astia_fio_after_fork();

    if (g_pool->live != context->live_at_start)
        return (void*) (uintptr_t) 1;

    if (test_read() != 0)
        return (void*) (uintptr_t) 2;

    __astia_fio_prepare_exec();

    if (g_pool->live != context->live_at_start)
        return (void*) (uintptr_t) 3;

    return NULL;
}

static void test_repeated_fork_exec_cycles_stay_bounded(void) {
    reset_state();

    CHECK(test_read() == 0);
    CHECK(test_signal_read() == 0);

    struct child_context context = {.live_at_start = g_pool->live};

    CHECK(context.live_at_start == 2);

    for (int i = 0; i < fork_cycles; ++i) {
        pthread_t thread;
        void*     result = NULL;

        CHECK(pthread_create(&thread, NULL, fork_child, &context) == 0);
        CHECK(pthread_join(thread, &result) == 0);
        CHECK(result == NULL);
        CHECK(g_pool->live == context.live_at_start);
        CHECK(g_pool->invalid_destroys == 0);
    }

    CHECK(g_pool->max_live <= context.live_at_start + 1);
}

/* _Exit does not tear the ring down in libc: the kernel's io_exit_process()
   releases every slot the process owns.  A libc-level destroy here would be a
   second teardown of the same slot.  The child below exits through the raw ABI
   syscall (as __astia_process_exit does), so the shared pool proves whether the
   libc-side handles were destroyed before the process vanished. */
static void test_exit_release_is_kernel_owned(void) {
    reset_state();

    pid_t pid = (pid_t) syscall(SYS_fork);

    CHECK(pid >= 0);

    if (pid == 0) {
        if (test_read() == 0 && test_signal_read() == 0)
            syscall(SYS_exit, (long) 0);

        syscall(SYS_exit, (long) 1);
    }

    int status = 0;

    CHECK(pid > 0);

    if (pid > 0) {
        CHECK(syscall(SYS_wait4, (long) pid, &status, (long) 0, (long) 0) == pid);
        CHECK(status == 0);
    }

    CHECK(g_pool->live == 2);
    CHECK(g_pool->destroys == 0);
}

int main(void) {
    static struct fake_pool storage;

    g_pool = (struct fake_pool*) syscall(
        SYS_mmap, (long) 0, (long) sizeof *g_pool, (long) (PROT_READ | PROT_WRITE),
        (long) (MAP_SHARED | MAP_ANONYMOUS), (long) -1, (long) 0);

    if (g_pool == MAP_FAILED)
        g_pool = &storage;

    test_exec_tears_down_both_rings();
    test_fork_child_resets_without_touching_parent();
    test_repeated_exec_cycles_stay_bounded();
    test_repeated_fork_exec_cycles_stay_bounded();
    test_exit_release_is_kernel_owned();

    return failures != 0;
}
