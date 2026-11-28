/*
 * Host port of the process futex seam the shipping pthread mutexes call.
 * FUTEX_WAIT takes a relative timeout, while the seam carries an absolute
 * CLOCK_MONOTONIC deadline (and a cancellation bit the host does not have),
 * so the conversion and errno translation happen here, exactly as the astia
 * kernel does them on the other side.
 */

#include "internal/process_port.h"
#include <sys/syscall.h>

#include <errno.h>
#include <stddef.h>
#include <time.h>

extern long syscall(long number, ...);
extern int* __errno_location(void); /* glibc's errno, without its header */
#define HOST_ERRNO (*__errno_location())

enum {
    FUTEX_WAIT_PRIVATE_HOST = 128,
    FUTEX_WAKE_PRIVATE_HOST = 129,
    FUTEX_CANCELABLE_MASK   = 256,
};

/*
 * The mutex test uses host pthreads only as its thread source, so the
 * thread-control seam has no work to do; it exists so the shipping
 * translation unit links.  The mutex entry points themselves never reach
 * these paths.
 */
long __astia_process_thread_create2(void (*entry)(void*, void*), void* stack_top,
                                    void* argument0, void* argument1, void* stack_addr,
                                    size_t stack_size) {
    (void) entry;
    (void) stack_top;
    (void) argument0;
    (void) argument1;
    (void) stack_addr;
    (void) stack_size;

    return -ENOTSUP;
}

long __astia_process_thread_create_owned(void (*entry)(void*, void*), void* stack_top,
                                         void* argument0, void* argument1,
                                         void* stack_addr, size_t stack_size) {
    (void) entry;
    (void) stack_top;
    (void) argument0;
    (void) argument1;
    (void) stack_addr;
    (void) stack_size;

    return -ENOTSUP;
}

long __astia_process_thread_getattr(unsigned long tid, void* output) {
    (void) tid;
    (void) output;

    return -ENOTSUP;
}

void __astia_process_thread_exit(void* result) {
    (void) result;

    __builtin_trap();
}

long __astia_process_thread_join(unsigned long tid, void** result) {
    (void) tid;
    (void) result;

    return -ENOTSUP;
}

long __astia_process_thread_detach(unsigned long tid) {
    (void) tid;

    return -ENOTSUP;
}

long __astia_process_thread_cancel(unsigned long tid) {
    (void) tid;

    return -ENOTSUP;
}

long __astia_process_thread_cancel_pending(void) {
    return 0;
}

long __astia_process_thread_exists(unsigned long tid) {
    (void) tid;

    return -ENOTSUP;
}

long __astia_process_thread_kill(unsigned long tid, int signal) {
    (void) tid;
    (void) signal;

    return -ENOTSUP;
}

long __astia_process_futex(unsigned int* address, unsigned int operation,
                           unsigned int value, const int64_t* timeout) {
    struct timespec now;
    struct timespec relative;

    const unsigned int host_operation = operation & ~FUTEX_CANCELABLE_MASK;

    long rc;

    if (host_operation == FUTEX_WAIT_PRIVATE_HOST && timeout != NULL) {
        if (syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &now) != 0)
            return -HOST_ERRNO;

        relative.tv_sec  = timeout[0] - now.tv_sec;
        relative.tv_nsec = timeout[1] - now.tv_nsec;

        if (relative.tv_nsec < 0) {
            relative.tv_sec--;

            relative.tv_nsec += 1000000000L;
        }

        if (relative.tv_sec < 0 || (relative.tv_sec == 0 && relative.tv_nsec <= 0))
            return -ETIMEDOUT;

        rc = syscall(SYS_futex, address, host_operation, value, &relative, NULL, 0);
    }
    else {
        rc = syscall(SYS_futex, address, host_operation, value, NULL, NULL, 0);
    }

    if (rc < 0)
        return -HOST_ERRNO;

    return rc;
}
