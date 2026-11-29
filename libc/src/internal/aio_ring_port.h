#pragma once

#include <astia/api/aio.h>

#include <stddef.h>
#include <stdint.h>

/*
 * The ring calls the batch path needs.  Production expands to the ABI's
 * inline wrappers; ASTIA_FIO_RING_TEST re-points them at a simulated ring so
 * a host test can run the real submission and completion code.
 */

#ifdef ASTIA_FIO_RING_TEST

long fio_test_ring_setup(uint32_t entries, astia_rings** out);
long fio_test_ring_submit(astia_rings* ring, uint32_t entries);
long fio_test_ring_destroy(astia_rings* ring);
long fio_test_ring_yield(void);

size_t __astia_fio_test_deferred_count(void);
int    __astia_fio_test_deferred_take(astia_rings* ring, uint64_t tag, long* result);
void   __astia_fio_test_deferred_reset(void);

#define ASTIA_AIO_DEFERRED_YIELD() fio_test_ring_yield()

#define FIO_RING_SETUP(entries, out) fio_test_ring_setup((entries), (out))
#define FIO_RING_SUBMIT(ring, entries) fio_test_ring_submit((ring), (entries))
#define FIO_RING_DESTROY(ring) fio_test_ring_destroy((ring))
#define FIO_RING_YIELD() fio_test_ring_yield()

#else

#define FIO_RING_SETUP(entries, out) astia_io_setup((entries), 0, (out))
#define FIO_RING_SUBMIT(ring, entries) astia_io_submit((ring), (entries))
#define FIO_RING_DESTROY(ring) astia_io_destroy((ring))
#define FIO_RING_YIELD() astia_yield()

#endif
