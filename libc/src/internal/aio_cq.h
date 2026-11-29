#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef ASTIA_AIO_DEFERRED_CAPACITY
#define ASTIA_AIO_DEFERRED_CAPACITY 128
#endif

#ifndef ASTIA_AIO_DEFERRED_YIELD
#include <astia/api/syscalls.h>
#define ASTIA_AIO_DEFERRED_YIELD() astia_yield()
#endif

struct fio_deferred {
    const void* ring;
    uint64_t    user_data;
    int32_t     result;
};

struct fio_cq_state {
    volatile int        lock;
    size_t              count;
    struct fio_deferred entries[ASTIA_AIO_DEFERRED_CAPACITY];
};

static inline void fio_cq_lock(struct fio_cq_state* state) {
    while (__atomic_exchange_n(&state->lock, 1, __ATOMIC_ACQUIRE) != 0) {
        (void) ASTIA_AIO_DEFERRED_YIELD();
    }
}

static inline void fio_cq_unlock(struct fio_cq_state* state) {
    __atomic_store_n(&state->lock, 0, __ATOMIC_RELEASE);
}

static inline int fio_deferred_take(struct fio_cq_state* state, const void* ring,
                                    uint64_t user_data, long* result) {
    size_t i;

    for (i = 0; i < state->count; ++i) {
        if (state->entries[i].ring == ring && state->entries[i].user_data == user_data) {
            *result = state->entries[i].result;

            --state->count;

            for (; i < state->count; ++i) {
                state->entries[i] = state->entries[i + 1];
            }

            return 1;
        }
    }

    return 0;
}

static inline int fio_deferred_put(struct fio_cq_state* state, const void* ring,
                                   uint64_t user_data, int32_t result) {
    if (state->count >= ASTIA_AIO_DEFERRED_CAPACITY)
        return 0;

    state->entries[state->count].ring      = ring;
    state->entries[state->count].user_data = user_data;
    state->entries[state->count].result    = result;

    ++state->count;

    return 1;
}

static inline void fio_cq_reset(struct fio_cq_state* state) {
    state->count = 0;
    state->lock  = 0;
}
