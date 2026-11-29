/* The only consumer of __astia_fio_read_batch: no libc, utils, daemond or
   kernel code calls it.  These cases are therefore the contract a future
   caller inherits; see the note on the declaration in internal/file_port.h
   before changing either side. */

#define _POSIX_C_SOURCE 200809L

#include <astia/api/aio.h>

#include "internal/aio_ring_port.h"
#include "internal/file_port.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    test_ring_entries    = 4,
    test_ring_cq_entries = 8,
    test_batch_limit     = 8,
    test_buffer_size     = 16,
    test_foreign_tag     = 424242,
    test_foreign_result  = -123,
};

struct test_ring {
    _Alignas(64) astia_rings header;
    _Alignas(64) astia_sq_ring sq;
    _Alignas(64) astia_cq_ring cq;
    astia_sqe sqes[test_ring_entries];
    astia_cqe cqes[test_ring_cq_entries];
};

struct test_kick {
    uint32_t accept;
    int      reverse;
    long     foreign_tag;
    int32_t  foreign_result;
};

struct test_completion {
    uint64_t tag;
    int32_t  result;
};

static struct test_ring       g_ring;
static struct test_kick       g_kick;
static struct test_completion g_completions[test_ring_entries];
static int                    g_failures;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                               \
        }                                                               \
    } while (0)

static int32_t test_result(const astia_sqe* sqe) {
    return (int32_t) (1000 + (long) sqe->offset);
}

static void test_post(astia_rings* ring, uint64_t tag, int32_t result) {
    astia_cq_ring* cq   = astia_rings_cq(ring);
    uint32_t       tail = __atomic_load_n(&cq->tail, __ATOMIC_RELAXED);

    astia_cqe* cqe = &astia_rings_cqes(ring)[tail & cq->mask];

    cqe->user_data = tag;
    cqe->result    = result;
    cqe->flags     = 0;

    __atomic_store_n(&cq->tail, tail + 1, __ATOMIC_RELEASE);
}

static void test_reset(void) {
    memset(&g_ring.sq, 0, sizeof g_ring.sq);
    memset(&g_ring.cq, 0, sizeof g_ring.cq);
    memset(g_ring.sqes, 0, sizeof g_ring.sqes);
    memset(g_ring.cqes, 0, sizeof g_ring.cqes);

    g_ring.sq.mask    = test_ring_entries - 1;
    g_ring.sq.entries = test_ring_entries;
    g_ring.cq.mask    = test_ring_cq_entries - 1;
    g_ring.cq.entries = test_ring_cq_entries;

    g_kick = (struct test_kick){.accept = UINT32_MAX};

    __astia_fio_test_deferred_reset();
}

long fio_test_ring_setup(uint32_t entries, astia_rings** out) {
    (void) entries;

    memset(&g_ring, 0, sizeof g_ring);

    g_ring.header.sq_entries = test_ring_entries;
    g_ring.header.cq_entries = test_ring_cq_entries;
    g_ring.header.sq_off     = (uint32_t) offsetof(struct test_ring, sq);
    g_ring.header.cq_off     = (uint32_t) offsetof(struct test_ring, cq);
    g_ring.header.sqes_off   = (uint32_t) offsetof(struct test_ring, sqes);
    g_ring.header.cqes_off   = (uint32_t) offsetof(struct test_ring, cqes);

    if (out != NULL)
        *out = &g_ring.header;

    test_reset();

    return 0;
}

long fio_test_ring_submit(astia_rings* ring, uint32_t entries) {
    astia_sq_ring* sq    = astia_rings_sq(ring);
    uint32_t       head  = __atomic_load_n(&sq->head, __ATOMIC_RELAXED);
    uint32_t       tail  = __atomic_load_n(&sq->tail, __ATOMIC_ACQUIRE);
    uint32_t       limit = entries < g_kick.accept ? entries : g_kick.accept;

    size_t count = 0;

    while (count < limit && head != tail) {
        const astia_sqe sqe = astia_rings_sqes(ring)[head & sq->mask];

        __atomic_store_n(&sq->head, head + 1, __ATOMIC_RELEASE);
        ++head;

        g_completions[count].tag    = sqe.user_data;
        g_completions[count].result = test_result(&sqe);

        ++count;
    }

    if (count != 0 && g_kick.foreign_tag != 0)
        test_post(ring, (uint64_t) g_kick.foreign_tag, g_kick.foreign_result);

    for (size_t i = 0; i < count; ++i) {
        size_t at = g_kick.reverse ? count - 1 - i : i;

        test_post(ring, g_completions[at].tag, g_completions[at].result);
    }

    return (long) count;
}

long fio_test_ring_destroy(astia_rings* ring) {
    (void) ring;

    return 0;
}

long fio_test_ring_yield(void) {
    return 0;
}

static void test_requests(struct astia_fio_batch_read* requests,
                          char buffers[][test_buffer_size], size_t first, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        requests[i].fd     = 7;
        requests[i].offset = first + i + 1;
        requests[i].buffer = buffers[i];
        requests[i].length = test_buffer_size;
        requests[i].result = 0;
    }
}

static void test_partial_capacity(void) {
    char buffers[test_batch_limit][test_buffer_size];

    struct astia_fio_batch_read requests[test_batch_limit];

    long rc;

    test_reset();
    test_requests(requests, buffers, 0, test_batch_limit);

    rc = __astia_fio_read_batch(requests, test_batch_limit);

    CHECK(rc == test_ring_entries);
    CHECK(g_ring.sq.head == test_ring_entries);
    CHECK(g_ring.sq.tail == test_ring_entries);

    for (size_t i = 0; i < test_ring_entries; ++i) {
        CHECK(requests[i].result == 1000 + (long) (i + 1));
    }

    for (size_t i = test_ring_entries; i < test_batch_limit; ++i) {
        CHECK(requests[i].result == -EAGAIN);
    }

    CHECK(__astia_fio_test_deferred_count() == 0);
}

static void test_full_ring(void) {
    char buffers[2][test_buffer_size];

    struct astia_fio_batch_read requests[2];

    test_reset();
    test_requests(requests, buffers, 0, 2);

    astia_sq_publish(&g_ring.header, test_ring_entries);

    CHECK(__astia_fio_read_batch(requests, 2) == -EAGAIN);
    CHECK(g_ring.sq.head == 0);
    CHECK(g_ring.sq.tail == test_ring_entries);
    CHECK(__astia_fio_test_deferred_count() == 0);
}

static void test_short_kernel_accept(void) {
    char buffers[test_ring_entries][test_buffer_size];

    struct astia_fio_batch_read requests[test_ring_entries];

    long rc;

    test_reset();
    test_requests(requests, buffers, 0, test_ring_entries);

    g_kick.accept = 2;

    rc = __astia_fio_read_batch(requests, test_ring_entries);

    CHECK(rc == 2);
    CHECK(g_ring.sq.head == 2);
    CHECK(g_ring.sq.tail == 2);
    CHECK(requests[0].result == 1001);
    CHECK(requests[1].result == 1002);
    CHECK(requests[2].result == -EAGAIN);
    CHECK(requests[3].result == -EAGAIN);
    CHECK(__astia_fio_test_deferred_count() == 0);

    g_kick.accept = UINT32_MAX;

    rc = __astia_fio_read_batch(&requests[2], 2);

    CHECK(rc == 2);
    CHECK(g_ring.sq.head == test_ring_entries);
    CHECK(g_ring.sq.tail == test_ring_entries);
    CHECK(requests[2].result == 1003);
    CHECK(requests[3].result == 1004);
    CHECK(__astia_fio_test_deferred_count() == 0);
}

static void test_completion_mapping(void) {
    char buffers[test_ring_entries][test_buffer_size];

    struct astia_fio_batch_read requests[test_ring_entries];

    test_reset();
    test_requests(requests, buffers, 0, test_ring_entries);

    g_kick.reverse = 1;

    CHECK(__astia_fio_read_batch(requests, test_ring_entries) == test_ring_entries);

    for (size_t i = 0; i < test_ring_entries; ++i) {
        CHECK(requests[i].result == 1000 + (long) (i + 1));
    }

    CHECK(__astia_fio_test_deferred_count() == 0);
}

static void test_foreign_completion_deferred(void) {
    char buffers[2][test_buffer_size];

    struct astia_fio_batch_read requests[2];

    long result = 0;

    test_reset();
    test_requests(requests, buffers, 0, 2);

    g_kick.foreign_tag    = test_foreign_tag;
    g_kick.foreign_result = test_foreign_result;

    CHECK(__astia_fio_read_batch(requests, 2) == 2);
    CHECK(requests[0].result == 1001);
    CHECK(requests[1].result == 1002);
    CHECK(__astia_fio_test_deferred_count() == 1);
    CHECK(__astia_fio_test_deferred_take(&g_ring.header, test_foreign_tag, &result) == 1);
    CHECK(result == test_foreign_result);
    CHECK(__astia_fio_test_deferred_count() == 0);
}

int main(void) {
    test_partial_capacity();
    test_full_ring();
    test_short_kernel_accept();
    test_completion_mapping();
    test_foreign_completion_deferred();

    return g_failures != 0;
}
