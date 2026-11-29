#pragma once

/* Build-selected process-control seam: astia uses the direct syscalls,
 * while host tests raw-syscall the host kernel — never by libc name,
 * because the test binaries contain *this* libc's getpid/waitpid too
 * and a named call would bind to our own definitions and recurse.
 * Every function returns >= 0 or the negated error code, matching the
 * astia ABI convention. */
#pragma GCC visibility push(default)
#include <astia/api/signal.h>

#include <stddef.h>
#include <stdint.h>
extern _Thread_local unsigned int __astia_signal_handler_depth;
struct astia_itimerval;
struct utsname;
void __astia_process_exit(int status);
long __astia_process_getpid(void);
long __astia_process_getppid(void);
long __astia_process_gettid(void);
long __astia_process_fchdir(int fd);
long __astia_process_chroot(const char* path);
long __astia_process_uname(struct utsname* name);
long __astia_process_getuid(void);
long __astia_process_geteuid(void);
long __astia_process_getgid(void);
long __astia_process_getegid(void);
long __astia_process_getgroups(int count, unsigned int* groups);
long __astia_process_setgroups(int count, const unsigned int* groups);
long __astia_process_alarm(unsigned int seconds);
long __astia_process_setitimer(int which, const struct astia_itimerval* value,
                               struct astia_itimerval* old_value);
long __astia_process_getitimer(int which, struct astia_itimerval* value);
long __astia_process_getpgrp(void);
long __astia_process_getpgid(int pid);
long __astia_process_setpgid(int pid, int process_group);
long __astia_process_kill(int pid, int signal);
long __astia_process_yield(void);
long __astia_process_waitpid(int pid, int* status, int options);
long __astia_process_spawnve(const char* path, char* const argv[], char* const envp[]);
long __astia_process_execve(const char* path, char* const argv[], char* const envp[]);
long __astia_process_fork(void);
long __astia_process_sigsuspend(const unsigned int* mask);
long __astia_process_sigaction(int signal, const struct astia_sigaction* action,
                               struct astia_sigaction* old_action);
long __astia_process_sigprocmask(int how, unsigned int set, unsigned int* old_set);
long __astia_process_sigwait(const unsigned int* set, int* signal);
long __astia_process_sigtimedwait(const unsigned int* set, astia_siginfo_t* info,
                                  const void* timeout);
long __astia_process_futex(unsigned int* address, unsigned int operation,
                           unsigned int value, const int64_t* timeout);
long __astia_process_thread_create(void (*entry)(void*), void* stack_top, void* argument);
long __astia_process_thread_create2(void (*entry)(void*, void*), void* stack_top,
                                    void* argument0, void* argument1, void* stack_addr,
                                    size_t stack_size);
long __astia_process_thread_create_owned(void (*entry)(void*, void*), void* stack_top,
                                         void* argument0, void* argument1,
                                         void* stack_addr, size_t stack_size);
long __astia_process_thread_getattr(unsigned long tid, void* output);
void __astia_process_thread_exit(void* result);
long __astia_process_thread_join(unsigned long tid, void** result);
long __astia_process_thread_detach(unsigned long tid);
long __astia_process_thread_cancel(unsigned long tid);
long __astia_process_thread_cancel_pending(void);
long __astia_process_thread_exists(unsigned long tid);
long __astia_process_thread_kill(unsigned long tid, int signal);
long __astia_process_sigpending(unsigned int* set);
#pragma GCC visibility pop
