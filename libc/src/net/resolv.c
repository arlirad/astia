#include <errno.h>
#include <netdb.h>
#include <resolv.h>

struct __res_state _res;

int res_init(void) {
    errno = ENOSYS;

    return -1;
}

int res_query(const char* name, int dns_class, int dns_type, unsigned char* answer,
              int answer_length) {
    (void) name;
    (void) dns_class;
    (void) dns_type;
    (void) answer;
    (void) answer_length;

    h_errno = NO_RECOVERY;
    errno   = ENOSYS;

    return -1;
}

int dn_expand(const unsigned char* message, const unsigned char* message_end,
              const unsigned char* compressed, char* destination,
              int destination_length) {
    (void) message;
    (void) message_end;
    (void) compressed;
    (void) destination;
    (void) destination_length;

    errno = ENOSYS;

    return -1;
}
