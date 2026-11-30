/* The ring-backed poll path: a negative descriptor must never reach the
   kernel, must leave revents at zero, and must not consume a ring slot. */

#define _POSIX_C_SOURCE 200809L

#include <astia/api/aio.h>

#include "internal/aio_ring_port.h"
#include "internal/file_port.h"
#include <sys/syscall.h>

#include <poll.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    test_ring_entries    = 64,
    test_ring_cq_entries = 128,
    test_submission_cap  = 128,
};

extern long syscall(long number, ...);

#define STRINGIFY_INNER(value) #value
#define STRINGIFY(value) STRINGIFY_INNER(value)

struct test_ring {
    _Alignas(64) astia_rings header;
    _Alignas(64) astia_sq_ring sq;
    _Alignas(64) astia_cq_ring cq;
    astia_sqe sqes[test_ring_entries];
    astia_cqe cqes[test_ring_cq_entries];
};

struct test_kick {
    int   fd;
    short result;
};

static struct test_ring g_ring;
static struct test_kick g_kick;
static uint32_t         g_seen_op[test_submission_cap];
static int              g_seen_fd[test_submission_cap];
static size_t           g_seen_count;
static int              g_failures;

static void report_failure(const char* file_line, const char* condition) {
    const char* parts[4];

    size_t lengths[4];

    parts[0] = "FAIL ";
    parts[1] = file_line;
    parts[2] = ": ";
    parts[3] = condition;

    for (int i = 0; i < 4; ++i) {
        lengths[i] = strlen(parts[i]);
    }

    for (int i = 0; i < 4; ++i) {
        (void) syscall(SYS_write, 2, parts[i], lengths[i]);
    }

    {
        static const char newline = '\n';

        (void) syscall(SYS_write, 2, &newline, 1);
    }
}

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            report_failure(__FILE__ ":" STRINGIFY(__LINE__), #condition); \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

static int32_t test_result(const astia_sqe* sqe) {
    if (sqe->op == OP_POLL_ADD)
        return sqe->fd == g_kick.fd ? g_kick.result : 0;

    if (sqe->op == OP_SLEEP)
        return 0;

    return 0;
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

    g_kick = (struct test_kick){.fd = -1};

    g_seen_count = 0;

    memset(g_seen_op, 0, sizeof g_seen_op);
    memset(g_seen_fd, 0, sizeof g_seen_fd);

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

    g_ring.sq.mask    = test_ring_entries - 1;
    g_ring.sq.entries = test_ring_entries;
    g_ring.cq.mask    = test_ring_cq_entries - 1;
    g_ring.cq.entries = test_ring_cq_entries;

    return 0;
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

long fio_test_ring_submit(astia_rings* ring, uint32_t entries) {
    astia_sq_ring* sq   = astia_rings_sq(ring);
    uint32_t       head = __atomic_load_n(&sq->head, __ATOMIC_RELAXED);
    uint32_t       tail = __atomic_load_n(&sq->tail, __ATOMIC_ACQUIRE);

    size_t count = 0;

    while (count < entries && head != tail) {
        const astia_sqe sqe = astia_rings_sqes(ring)[head & sq->mask];

        __atomic_store_n(&sq->head, head + 1, __ATOMIC_RELEASE);
        ++head;

        if (g_seen_count < test_submission_cap) {
            g_seen_op[g_seen_count] = sqe.op;
            g_seen_fd[g_seen_count] = (int) sqe.fd;
        }

        ++g_seen_count;

        test_post(ring, sqe.user_data, test_result(&sqe));

        ++count;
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

static void test_negative_descriptor_is_filtered(void) {
    struct pollfd fds[3] = {{0}};

    test_reset();

    g_kick.fd     = 42;
    g_kick.result = POLLIN;

    fds[0].fd     = -1;
    fds[0].events = POLLIN;

    fds[1].fd     = 42;
    fds[1].events = POLLIN;

    fds[2].fd     = -1;
    fds[2].events = POLLIN;

    CHECK(__astia_fio_poll(fds, 3, 0) == 1);
    CHECK(fds[0].revents == 0);
    CHECK(fds[1].revents == POLLIN);
    CHECK(fds[2].revents == 0);
    CHECK(g_seen_count == 1);
    CHECK(g_seen_op[0] == OP_POLL_ADD);
    CHECK(g_seen_fd[0] == 42);
}

static void test_negative_descriptors_do_not_consume_slots(void) {
    struct pollfd fds[test_ring_entries + 1] = {{0}};

    test_reset();

    g_kick.fd     = 42;
    g_kick.result = POLLIN;

    for (size_t i = 0; i < test_ring_entries; ++i) {
        fds[i].fd     = -1;
        fds[i].events = POLLIN;
    }

    fds[test_ring_entries].fd     = 42;
    fds[test_ring_entries].events = POLLIN;

    CHECK(__astia_fio_poll(fds, test_ring_entries + 1, 0) == 1);
    CHECK(fds[test_ring_entries].revents == POLLIN);
    CHECK(g_seen_count == 1);
    CHECK(g_seen_fd[0] == 42);
}

static void test_all_negative_probe_submits_nothing(void) {
    struct pollfd fds[2] = {{0}};

    test_reset();

    fds[0].fd     = -1;
    fds[0].events = POLLIN;

    fds[1].fd     = -3;
    fds[1].events = POLLOUT;

    CHECK(__astia_fio_poll(fds, 2, 0) == 0);
    CHECK(fds[0].revents == 0);
    CHECK(fds[1].revents == 0);
    CHECK(g_seen_count == 0);
    CHECK(g_ring.sq.head == 0);
}

static void test_all_negative_timeout_sleeps(void) {
    struct pollfd fds[2] = {{0}};

    test_reset();

    fds[0].fd     = -1;
    fds[0].events = POLLIN;

    fds[1].fd     = -1;
    fds[1].events = POLLOUT;

    CHECK(__astia_fio_poll(fds, 2, 5) == 0);
    CHECK(fds[0].revents == 0);
    CHECK(fds[1].revents == 0);
    CHECK(g_seen_count == 1);
    CHECK(g_seen_op[0] == OP_SLEEP);
}

static void test_closed_descriptor_still_reports_nval(void) {
    struct pollfd fd = {0};

    test_reset();

    g_kick.fd     = 7;
    g_kick.result = POLLNVAL;

    fd.fd     = 7;
    fd.events = POLLIN;

    CHECK(__astia_fio_poll(&fd, 1, 0) == 1);
    CHECK(fd.revents == POLLNVAL);
    CHECK(g_seen_count == 1);
    CHECK(g_seen_fd[0] == 7);
}

int main(void) {
    test_negative_descriptor_is_filtered();
    test_negative_descriptors_do_not_consume_slots();
    test_all_negative_probe_submits_nothing();
    test_all_negative_timeout_sleeps();
    test_closed_descriptor_still_reports_nval();

    return g_failures != 0;
}
