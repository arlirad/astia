#include <astia/api/syscalls.h>

#include "internal/process_port.h"

__attribute__((weak)) long __astia_process_setitimer(int                           which,
                                                     const struct astia_itimerval* value,
                                                     struct astia_itimerval* old_value) {
    return astia_setitimer(which, value, old_value);
}

__attribute__((weak)) long __astia_process_getitimer(int                     which,
                                                     struct astia_itimerval* value) {
    return astia_getitimer(which, value);
}
