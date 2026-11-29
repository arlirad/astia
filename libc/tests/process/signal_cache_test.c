#include "internal/process_port.h"

#include <errno.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>

#if defined(__GNUC__)
#include_next <pthread.h>
#else
#include <pthread.h>
#endif

#include <sched.h>

static int fails;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++fails;                                                    \
        }                                                               \
    } while (0)

enum {
    tested_signal = SIGUSR1,
    handler_a     = 1,
    handler_b     = 2,
    swap_count    = 50000,
};

static _Atomic uintptr_t kernel_handlers[NSIG];
static _Atomic uint32_t  kernel_masks[NSIG];
static _Atomic uint32_t  kernel_flags[NSIG];
static _Atomic uintptr_t kernel_restorers[NSIG];

static _Thread_local int handler_observed;
static _Atomic int       handler_a_calls;
static _Atomic int       handler_b_calls;

static _Atomic int stall_active;
static _Atomic int stall_entered;
static _Atomic int stall_release;
static _Atomic int stall_signal;
static _Atomic int fail_next_install;

static void observe_handler(int handler) {
    handler_observed = handler;
}

static void handler_a_entry(int signal_number, siginfo_t* info, void* context) {
    (void) signal_number;
    (void) info;
    (void) context;

    atomic_fetch_add_explicit(&handler_a_calls, 1, memory_order_relaxed);
    observe_handler(handler_a);
}

static void handler_b_entry(int signal_number, siginfo_t* info, void* context) {
    (void) signal_number;
    (void) info;
    (void) context;

    atomic_fetch_add_explicit(&handler_b_calls, 1, memory_order_relaxed);
    observe_handler(handler_b);
}

long __astia_process_sigaction(int signal, const astia_sigaction_t* action,
                               astia_sigaction_t* old_action) {
    if (old_action != NULL) {
        old_action->handler =
            atomic_load_explicit(&kernel_handlers[signal], memory_order_acquire);
        old_action->mask =
            atomic_load_explicit(&kernel_masks[signal], memory_order_acquire);
        old_action->flags =
            atomic_load_explicit(&kernel_flags[signal], memory_order_acquire);
        old_action->restorer =
            atomic_load_explicit(&kernel_restorers[signal], memory_order_acquire);
    }

    if (action != NULL) {
        if (atomic_exchange_explicit(&fail_next_install, 0, memory_order_acq_rel) != 0)
            return -EINVAL;

        atomic_store_explicit(&kernel_handlers[signal], action->handler,
                              memory_order_release);
        atomic_store_explicit(&kernel_masks[signal], action->mask, memory_order_release);
        atomic_store_explicit(&kernel_flags[signal], action->flags, memory_order_release);
        atomic_store_explicit(&kernel_restorers[signal], action->restorer,
                              memory_order_release);

        if (atomic_load_explicit(&stall_active, memory_order_acquire) != 0 &&
            signal == atomic_load_explicit(&stall_signal, memory_order_acquire)) {
            atomic_store_explicit(&stall_entered, 1, memory_order_release);

            while (atomic_load_explicit(&stall_release, memory_order_acquire) == 0) {
                sched_yield();
            }
        }
    }

    return 0;
}

long __astia_process_sigprocmask(int how, unsigned int set, unsigned int* old_set) {
    (void) how;
    (void) set;

    if (old_set != NULL)
        *old_set = 0;

    return 0;
}

long __astia_process_sigsuspend(const unsigned int* mask) {
    (void) mask;

    return -EINTR;
}

long __astia_process_sigwait(const unsigned int* set, int* signal) {
    (void) set;
    (void) signal;

    return -ENOSYS;
}

long __astia_process_sigtimedwait(const unsigned int* set, astia_siginfo_t* info,
                                  const void* timeout) {
    (void) set;
    (void) info;
    (void) timeout;

    return -ENOSYS;
}

long __astia_process_sigpending(unsigned int* set) {
    if (set != NULL)
        *set = 0;

    return 0;
}

long __astia_process_kill(int pid, int signal) {
    (void) pid;
    (void) signal;

    return 0;
}

long __astia_process_gettid(void) {
    return 1;
}

long __astia_process_thread_kill(unsigned long tid, int signal) {
    (void) tid;
    (void) signal;

    return 0;
}

static int install_handler(sigaction_handler_t handler, int extra_flags) {
    struct sigaction action = {0};

    action.sa_sigaction = handler;
    action.sa_flags     = SA_SIGINFO | extra_flags;

    if (sigemptyset(&action.sa_mask) != 0)
        return -1;

    return sigaction(tested_signal, &action, NULL);
}

static int install_ignore(void) {
    struct sigaction action = {0};

    action.sa_handler = SIG_IGN;

    return sigaction(tested_signal, &action, NULL);
}

static int deliver_once(void) {
    const uintptr_t handler =
        atomic_load_explicit(&kernel_handlers[tested_signal], memory_order_acquire);

    if (handler == (uintptr_t) ASTIA_SIG_DFL || handler == (uintptr_t) ASTIA_SIG_IGN)
        return 0;

    siginfo_t info = {0};

    int context = 0;

    handler_observed = 0;

    ((sigaction_handler_t) (uintptr_t) handler)(tested_signal, &info, &context);

    return handler_observed;
}

static void begin_stall(int signal) {
    atomic_store_explicit(&stall_release, 0, memory_order_release);
    atomic_store_explicit(&stall_entered, 0, memory_order_release);
    atomic_store_explicit(&stall_signal, signal, memory_order_release);
    atomic_store_explicit(&stall_active, 1, memory_order_release);
}

static int wait_for_stall(void) {
    for (int attempt = 0; attempt < 100000; ++attempt) {
        if (atomic_load_explicit(&stall_entered, memory_order_acquire) != 0)
            return 1;

        sched_yield();
    }

    return 0;
}

static void end_stall(pthread_t thread) {
    atomic_store_explicit(&stall_release, 1, memory_order_release);
    (void) pthread_join(thread, NULL);
    atomic_store_explicit(&stall_active, 0, memory_order_release);
}

static void* install_handler_b(void* argument) {
    (void) argument;
    (void) install_handler(handler_b_entry, 0);

    return NULL;
}

static void* install_ignore_entry(void* argument) {
    (void) argument;
    (void) install_ignore();

    return NULL;
}

static _Atomic int swap_stop;

static void* swap_handlers(void* argument) {
    (void) argument;

    for (int iteration = 0; iteration < swap_count; ++iteration) {
        if ((iteration & 1) == 0)
            (void) install_handler(handler_a_entry, 0);
        else
            (void) install_handler(handler_b_entry, SA_NODEFER);
    }

    atomic_store_explicit(&swap_stop, 1, memory_order_release);

    return NULL;
}

static void* swap_handler_and_ignore(void* argument) {
    (void) argument;

    for (int iteration = 0; iteration < swap_count; ++iteration) {
        if ((iteration & 1) == 0)
            (void) install_handler(handler_a_entry, 0);
        else
            (void) install_ignore();
    }

    atomic_store_explicit(&swap_stop, 1, memory_order_release);

    return NULL;
}

struct delivery_result {
    long delivered;
    long missing;
    long unexpected;
    long samples;
    int  allow_none;
};

static void* delivery_worker(void* argument) {
    struct delivery_result* result = argument;

    while (atomic_load_explicit(&swap_stop, memory_order_acquire) == 0) {
        const int observed = deliver_once();

        ++result->samples;

        if (observed == handler_a || observed == handler_b)
            ++result->delivered;
        else if (observed == 0)
            result->missing += result->allow_none ? 0 : 1;
        else
            ++result->unexpected;
    }

    return NULL;
}

static void test_handler_is_visible_before_kernel_update(void) {
    pthread_t thread;

    CHECK(install_handler(handler_a_entry, 0) == 0);
    CHECK(deliver_once() == handler_a);

    begin_stall(tested_signal);

    CHECK(pthread_create(&thread, NULL, install_handler_b, NULL) == 0);
    CHECK(wait_for_stall() != 0);
    CHECK(deliver_once() == handler_b);

    end_stall(thread);

    CHECK(deliver_once() == handler_b);
}

static void test_ignore_is_fully_new_mid_delivery(void) {
    pthread_t thread;

    CHECK(install_handler(handler_a_entry, 0) == 0);
    CHECK(deliver_once() == handler_a);

    begin_stall(tested_signal);

    CHECK(pthread_create(&thread, NULL, install_ignore_entry, NULL) == 0);
    CHECK(wait_for_stall() != 0);
    CHECK(deliver_once() == 0);

    end_stall(thread);

    CHECK(deliver_once() == 0);
}

static void test_failed_install_keeps_previous_handler(void) {
    CHECK(install_handler(handler_a_entry, 0) == 0);
    CHECK(deliver_once() == handler_a);

    atomic_store_explicit(&fail_next_install, 1, memory_order_release);

    errno = 0;

    CHECK(install_handler(handler_b_entry, 0) == -1 && errno == EINVAL);
    CHECK(deliver_once() == handler_a);
}

static void test_old_action_is_a_complete_snapshot(void) {
    struct sigaction old = {0};

    CHECK(install_handler(handler_a_entry, SA_RESTART) == 0);
    CHECK(sigaction(tested_signal, NULL, &old) == 0);
    CHECK((uintptr_t) old.sa_sigaction == (uintptr_t) handler_a_entry);
    CHECK((old.sa_flags & (SA_SIGINFO | SA_RESTART)) == (SA_SIGINFO | SA_RESTART));

    CHECK(install_ignore() == 0);
    CHECK(sigaction(tested_signal, NULL, &old) == 0);
    CHECK(old.sa_handler == SIG_IGN);

    atomic_store_explicit(&fail_next_install, 0, memory_order_release);
    CHECK(deliver_once() == 0);
}

static void test_concurrent_swap_delivers_a_complete_handler(void) {
    pthread_t writer;
    pthread_t first_reader;
    pthread_t second_reader;

    struct delivery_result first  = {0};
    struct delivery_result second = {0};

    CHECK(install_handler(handler_a_entry, 0) == 0);

    atomic_store_explicit(&swap_stop, 0, memory_order_release);

    CHECK(pthread_create(&writer, NULL, swap_handlers, NULL) == 0);
    CHECK(pthread_create(&first_reader, NULL, delivery_worker, &first) == 0);
    CHECK(pthread_create(&second_reader, NULL, delivery_worker, &second) == 0);

    (void) pthread_join(writer, NULL);
    (void) pthread_join(first_reader, NULL);
    (void) pthread_join(second_reader, NULL);

    CHECK(first.samples + second.samples > 0);
    CHECK(first.delivered + second.delivered > 0);
    CHECK(first.missing + second.missing == 0);
    CHECK(first.unexpected + second.unexpected == 0);
}

static void test_concurrent_ignore_never_runs_old_handler(void) {
    pthread_t writer;
    pthread_t reader;

    struct delivery_result result = {.allow_none = 1};

    CHECK(install_handler(handler_a_entry, 0) == 0);

    atomic_store_explicit(&swap_stop, 0, memory_order_release);

    CHECK(pthread_create(&writer, NULL, swap_handler_and_ignore, NULL) == 0);
    CHECK(pthread_create(&reader, NULL, delivery_worker, &result) == 0);

    (void) pthread_join(writer, NULL);
    (void) pthread_join(reader, NULL);

    CHECK(result.samples > 0);
    CHECK(result.unexpected == 0);
}

int main(void) {
    test_handler_is_visible_before_kernel_update();
    test_ignore_is_fully_new_mid_delivery();
    test_failed_install_keeps_previous_handler();
    test_old_action_is_a_complete_snapshot();
    test_concurrent_swap_delivers_a_complete_handler();
    test_concurrent_ignore_never_runs_old_handler();

    return fails != 0;
}
