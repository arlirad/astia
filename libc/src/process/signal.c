#include <astia/api/signal.h>
#include <astia/api/syscalls.h>

#include "internal/process_port.h"

#include <errno.h>
#include <signal.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>

_Thread_local unsigned int __astia_signal_handler_depth;

/* Signal delivery runs asynchronously to sigaction(), so the handler the
 * kernel will call is published as one atomic word: a single store and a
 * single acquire load in the dispatcher.  A custom handler carries the
 * SA_SIGINFO bit in the low bit of the word, which keeps the function
 * pointer and the calling convention in one indivisible snapshot.  The
 * special values SIG_DFL (0) and SIG_IGN (1) stand for themselves. */
static _Atomic(uintptr_t) astia_signal_handlers[NSIG];

#define ASTIA_SIGNAL_HANDLER_DEFAULT ((uintptr_t) SIG_DFL)
#define ASTIA_SIGNAL_HANDLER_IGNORE ((uintptr_t) SIG_IGN)
#define ASTIA_SIGNAL_SIGINFO_MARKER ((uintptr_t) 1)

static uintptr_t astia_signal_requested_handler(const struct sigaction* action) {
    return (uintptr_t) ((action->sa_flags & SA_SIGINFO) != 0
                            ? (uintptr_t) action->sa_sigaction
                            : (uintptr_t) action->sa_handler);
}

static int astia_signal_uses_dispatch(uintptr_t handler) {
    return handler != ASTIA_SIGNAL_HANDLER_DEFAULT &&
           handler != ASTIA_SIGNAL_HANDLER_IGNORE;
}

static uintptr_t astia_signal_encode(uintptr_t handler, int flags) {
    if (!astia_signal_uses_dispatch(handler))
        return handler;

    return handler | ((flags & SA_SIGINFO) != 0 ? ASTIA_SIGNAL_SIGINFO_MARKER : 0);
}

static uintptr_t astia_signal_decode(uintptr_t encoded) {
    return encoded & ~(uintptr_t) ASTIA_SIGNAL_SIGINFO_MARKER;
}

static void astia_signal_publish(int signal_number, uintptr_t encoded) {
    atomic_store_explicit(&astia_signal_handlers[signal_number], encoded,
                          memory_order_release);
}

static void astia_signal_dispatch(int signal_number, siginfo_t* info, void* context) {
    const uintptr_t encoded =
        atomic_load_explicit(&astia_signal_handlers[signal_number], memory_order_acquire);

    if (encoded == ASTIA_SIGNAL_HANDLER_DEFAULT || encoded == ASTIA_SIGNAL_HANDLER_IGNORE)
        return;

    const uintptr_t handler = astia_signal_decode(encoded);

    ++__astia_signal_handler_depth;

    if ((encoded & ASTIA_SIGNAL_SIGINFO_MARKER) != 0)
        ((sigaction_handler_t) handler)(signal_number, info, context);
    else
        ((sighandler_t) handler)(signal_number);

    --__astia_signal_handler_depth;
}

__attribute__((noreturn, naked, visibility("hidden"))) void
astia_signal_trampoline(void) {
    __asm__ volatile("leaq (%rsp), %rdi\n"
                     "movl $29, %eax\n"
                     "syscall\n"
                     "ud2\n");
}

int sigemptyset(sigset_t* set) {
    if (set == NULL) {
        errno = EINVAL;

        return -1;
    }

    *set = 0;

    return 0;
}

int sigfillset(sigset_t* set) {
    if (set == NULL) {
        errno = EINVAL;

        return -1;
    }

    *set = 0xFFFFFFFEu;

    return 0;
}

int sigaddset(sigset_t* set, int signal_number) {
    if (set == NULL || signal_number <= 0 || signal_number >= NSIG) {
        errno = EINVAL;

        return -1;
    }

    *set |= 1u << signal_number;

    return 0;
}

int sigdelset(sigset_t* set, int signal_number) {
    if (set == NULL || signal_number <= 0 || signal_number >= NSIG) {
        errno = EINVAL;

        return -1;
    }

    *set &= ~(1u << signal_number);

    return 0;
}

int sigismember(const sigset_t* set, int signal_number) {
    if (set == NULL || signal_number <= 0 || signal_number >= NSIG) {
        errno = EINVAL;

        return -1;
    }

    return (*set & (1u << signal_number)) != 0;
}

int sigaction(int signal_number, const struct sigaction* action,
              struct sigaction* old_action) {
    astia_sigaction_t        next_value;
    astia_sigaction_t        previous         = {0};
    const astia_sigaction_t* next             = NULL;
    uintptr_t                previous_handler = 0;
    uintptr_t                encoded          = 0;

    int publish_before = 0;

    const int valid = signal_number > 0 && signal_number < NSIG;
    if (!valid) {
        errno = EINVAL;

        return -1;
    }

    if (action != NULL) {
        const uintptr_t handler = astia_signal_requested_handler(action);

        encoded            = astia_signal_encode(handler, action->sa_flags);
        next_value.handler = astia_signal_uses_dispatch(handler)
                                 ? (uintptr_t) &astia_signal_dispatch
                                 : handler;
        next_value.mask    = action->sa_mask;
        next_value.flags   = (uint32_t) action->sa_flags;
        /* sa_restorer is not part of the POSIX interface.  In particular,
           callers such as zsh initialize the handler, mask, and flags but
           leave this extension member indeterminate.  Do not pass that
           stack garbage to the kernel: the libc trampoline is the ABI
           restorer for every ordinary sigaction call. */
        next_value.restorer = (uintptr_t) &astia_signal_trampoline;
        next                = &next_value;
        /* A new handler must be visible before the kernel can deliver to
           its trampoline, otherwise the dispatcher would still run the
           previous handler.  Ignoring or defaulting the signal may publish
           after the kernel call: a delivery in that window either runs the
           old handler or does not run one at all. */
        publish_before = astia_signal_uses_dispatch(handler);
    }

    previous_handler =
        atomic_load_explicit(&astia_signal_handlers[signal_number], memory_order_acquire);

    if (publish_before)
        astia_signal_publish(signal_number, encoded);

    const long rc = __astia_process_sigaction(signal_number, next,
                                              old_action == NULL ? NULL : &previous);
    if (rc < 0) {
        if (publish_before)
            astia_signal_publish(signal_number, previous_handler);

        errno = (int) -rc;

        return -1;
    }

    if (action != NULL && !publish_before)
        astia_signal_publish(signal_number, encoded);

    if (old_action != NULL) {
        const uintptr_t old_handler = astia_signal_uses_dispatch(previous.handler)
                                          ? previous_handler
                                          : previous.handler;

        old_action->sa_handler  = astia_signal_uses_dispatch(old_handler)
                                      ? (sighandler_t) astia_signal_decode(old_handler)
                                      : (sighandler_t) old_handler;
        old_action->sa_mask     = previous.mask;
        old_action->sa_flags    = (int) previous.flags;
        old_action->sa_restorer = previous.restorer;
    }

    return 0;
}

int sigaltstack(const stack_t* stack, stack_t* old_stack) {
    astia_stack_t        next;
    astia_stack_t        old;
    const astia_stack_t* input = NULL;

    if (stack != NULL) {
        next.sp       = (uintptr_t) stack->ss_sp;
        next.size     = stack->ss_size;
        next.flags    = stack->ss_flags;
        next.reserved = 0;
        input         = &next;
    }

    const long rc = astia_sigaltstack(input, old_stack == NULL ? NULL : &old);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    if (old_stack != NULL) {
        old_stack->ss_sp    = (void*) old.sp;
        old_stack->ss_size  = old.size;
        old_stack->ss_flags = old.flags;
    }

    return 0;
}

int sigprocmask(int how, const sigset_t* set, sigset_t* old_set) {
    const uint32_t value = set == NULL ? 0 : *set;

    const int  operation = set == NULL ? SIG_BLOCK : how;
    const long rc = __astia_process_sigprocmask(operation, value, (uint32_t*) old_set);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    return 0;
}

int sigpending(sigset_t* set) {
    const long rc = __astia_process_sigpending((unsigned int*) set);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    return 0;
}

static int astia_valid_signal_number(int signal_number) {
    return signal_number > 0 && signal_number < NSIG;
}

int sighold(int signal_number) {
    sigset_t set;

    if (!astia_valid_signal_number(signal_number)) {
        errno = EINVAL;

        return -1;
    }

    if (sigemptyset(&set) < 0 || sigaddset(&set, signal_number) < 0)
        return -1;

    return sigprocmask(SIG_BLOCK, &set, NULL);
}

int sigrelse(int signal_number) {
    sigset_t set;

    if (!astia_valid_signal_number(signal_number)) {
        errno = EINVAL;

        return -1;
    }

    if (sigemptyset(&set) < 0 || sigaddset(&set, signal_number) < 0)
        return -1;

    return sigprocmask(SIG_UNBLOCK, &set, NULL);
}

int sigwait(const sigset_t* set, int* signal) {
    const long rc = __astia_process_sigwait(set, signal);

    return rc < 0 ? (int) -rc : 0;
}

static void astia_copy_siginfo(siginfo_t* destination, const astia_siginfo_t* source) {
    destination->si_signo  = source->signo;
    destination->si_errno  = source->errno_value;
    destination->si_code   = source->code;
    destination->si_pid    = source->pid;
    destination->si_uid    = source->uid;
    destination->si_status = source->status;
    destination->si_addr   = (void*) source->addr;
}

int sigwaitinfo(const sigset_t* set, siginfo_t* info) {
    astia_siginfo_t observed = {0};

    const long rc =
        __astia_process_sigtimedwait(set, info == NULL ? NULL : &observed, NULL);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    if (info != NULL)
        astia_copy_siginfo(info, &observed);

    return (int) rc;
}

int sigtimedwait(const sigset_t* set, siginfo_t* info, const struct timespec* timeout) {
    astia_siginfo_t       observed = {0};
    astia_timespec        requested;
    const astia_timespec* requested_ptr = NULL;

    if (timeout != NULL) {
        requested.tv_sec  = timeout->tv_sec;
        requested.tv_nsec = timeout->tv_nsec;
        requested_ptr     = &requested;
    }

    const long rc =
        __astia_process_sigtimedwait(set, info == NULL ? NULL : &observed, requested_ptr);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    if (info != NULL)
        astia_copy_siginfo(info, &observed);

    return (int) rc;
}

int sigignore(int signal_number) {
    struct sigaction action = {.sa_handler = SIG_IGN};

    return sigaction(signal_number, &action, NULL);
}

int sigpause(int signal_number) {
    sigset_t mask;

    if (sigprocmask(SIG_BLOCK, NULL, &mask) < 0)
        return -1;

    if (sigdelset(&mask, signal_number) < 0)
        return -1;

    return sigsuspend(&mask);
}

int kill(int pid, int signal_number) {
    const long rc = __astia_process_kill(pid, signal_number);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    return 0;
}

int killpg(int process_group, int signal_number) {
    if (process_group < 0) {
        errno = EINVAL;

        return -1;
    }

    return kill(-process_group, signal_number);
}

int raise(int signal_number) {
    if (signal_number < 0 || signal_number >= NSIG) {
        errno = EINVAL;

        return -1;
    }

    const long tid = __astia_process_gettid();
    if (tid < 0) {
        errno = (int) -tid;

        return -1;
    }

    const long rc = __astia_process_thread_kill((unsigned long) tid, signal_number);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    return 0;
}

int sigsuspend(const sigset_t* mask) {
    const long rc = __astia_process_sigsuspend(mask);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    /* POSIX sigsuspend only returns after interruption. */
    errno = EINTR;

    return -1;
}

sighandler_t signal(int signal_number, sighandler_t handler) {
    struct sigaction next = {.sa_handler = handler};
    struct sigaction old  = {.sa_handler = SIG_DFL};

    if (sigaction(signal_number, &next, &old) != 0)
        return SIG_ERR;

    return old.sa_handler;
}
