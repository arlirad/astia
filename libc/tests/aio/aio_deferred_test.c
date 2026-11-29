#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

#define ASTIA_AIO_DEFERRED_YIELD() sched_yield()

#include "internal/aio_cq.h"

enum {
    roundtrip_threads    = 4,
    roundtrip_iterations = 20000,
    handoff_entries      = 32,
    handoff_rings        = 2,
};

static _Atomic int failures;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            atomic_fetch_add(&failures, 1);                             \
        }                                                               \
    } while (0)

static const int ring_storage[roundtrip_threads];

struct roundtrip {
    struct fio_cq_state* state;
    int                  slot;
};

static int32_t entry_value(uint64_t tag) {
    return (int32_t) (tag * 2654435761u);
}

static void* roundtrip_worker(void* argument) {
    struct roundtrip* context = argument;

    const void* ring = &ring_storage[context->slot];

    for (int i = 0; i < roundtrip_iterations; ++i) {
        uint64_t tag   = (uint64_t) (context->slot + 1) * 1000000u + (uint64_t) i;
        int32_t  value = entry_value(tag);

        long result = 0;

        int stored;
        int taken;
        int again;

        fio_cq_lock(context->state);

        stored = fio_deferred_put(context->state, ring, tag, value);

        fio_cq_unlock(context->state);

        fio_cq_lock(context->state);

        taken = fio_deferred_take(context->state, ring, tag, &result);
        again = fio_deferred_take(context->state, ring, tag, &result);

        fio_cq_unlock(context->state);

        CHECK(stored == 1);
        CHECK(taken == 1);
        CHECK(again == 0);
        CHECK(result == value);
    }

    return NULL;
}

static void* handoff_producer(void* argument) {
    struct fio_cq_state* state = argument;

    for (int slot = 0; slot < handoff_rings; ++slot) {
        for (int i = 0; i < handoff_entries; ++i) {
            uint64_t tag   = (uint64_t) (slot + 1) * 100000u + (uint64_t) i;
            int32_t  value = entry_value(tag);

            int stored;

            fio_cq_lock(state);

            stored = fio_deferred_put(state, &ring_storage[slot], tag, value);

            fio_cq_unlock(state);

            CHECK(stored == 1);
        }
    }

    return NULL;
}

static void test_roundtrip(struct fio_cq_state* state) {
    struct roundtrip contexts[roundtrip_threads];
    pthread_t        threads[roundtrip_threads];

    fio_cq_reset(state);

    for (int i = 0; i < roundtrip_threads; ++i) {
        contexts[i].state = state;
        contexts[i].slot  = i;

        CHECK(pthread_create(&threads[i], NULL, roundtrip_worker, &contexts[i]) == 0);
    }

    for (int i = 0; i < roundtrip_threads; ++i) {
        CHECK(pthread_join(threads[i], NULL) == 0);
    }

    CHECK(state->count == 0);
}

static void test_cross_thread_handoff(struct fio_cq_state* state) {
    pthread_t producer;

    fio_cq_reset(state);

    CHECK(pthread_create(&producer, NULL, handoff_producer, state) == 0);
    CHECK(pthread_join(producer, NULL) == 0);

    for (int slot = 0; slot < handoff_rings; ++slot) {
        for (int i = 0; i < handoff_entries; ++i) {
            uint64_t tag   = (uint64_t) (slot + 1) * 100000u + (uint64_t) i;
            int32_t  value = entry_value(tag);

            long result = 0;
            int  taken;
            int  again;

            fio_cq_lock(state);

            taken = fio_deferred_take(state, &ring_storage[slot], tag, &result);
            again = fio_deferred_take(state, &ring_storage[slot], tag, &result);

            fio_cq_unlock(state);

            CHECK(taken == 1);
            CHECK(again == 0);
            CHECK(result == value);
        }
    }

    CHECK(state->count == 0);
}

static void test_capacity_backpressure(struct fio_cq_state* state) {
    long result = 0;
    int  taken;

    fio_cq_reset(state);

    for (int i = 0; i < ASTIA_AIO_DEFERRED_CAPACITY; ++i) {
        CHECK(fio_deferred_put(state, &ring_storage[0], (uint64_t) i, i) == 1);
    }

    CHECK(fio_deferred_put(state, &ring_storage[0], 9999, 0) == 0);

    taken = fio_deferred_take(state, &ring_storage[0], 0, &result);

    CHECK(taken == 1);
    CHECK(result == 0);
    CHECK(fio_deferred_put(state, &ring_storage[0], 9999, 0) == 1);

    fio_cq_reset(state);
}

int main(void) {
    struct fio_cq_state state;

    test_roundtrip(&state);
    test_cross_thread_handoff(&state);
    test_capacity_backpressure(&state);

    return atomic_load(&failures) != 0;
}
