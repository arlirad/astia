#include <errno.h>
#include <stddef.h>

/* Astia has no password database or DES implementation yet.  OpenSSH links
 * this through its compatibility xcrypt() helper; password authentication is
 * disabled in the port, so an honest failure is the correct result. */
char* crypt(const char* key, const char* salt) {
    (void) key;
    (void) salt;

    errno = ENOSYS;

    return NULL;
}
