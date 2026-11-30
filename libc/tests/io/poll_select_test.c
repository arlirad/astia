#define _POSIX_C_SOURCE 200809L

#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

enum {
    probe_repetitions         = 1000,
    probe_wall_budget_ms      = 2000,
    blocking_writer_delay_ms  = 20,
    blocking_wait_floor_ms    = 10,
    negative_timeout_ms       = 30,
    negative_timeout_floor_ms = 15,
};

static int closed_descriptor_fails(int set_index) {
    struct timeval immediate = {0, 0};
    fd_set         read_set, write_set, except_set;
    fd_set*        sets[3];

    int result = -1;
    int pipe_fds[2];

    if (pipe(pipe_fds) != 0)
        return -1;

    FD_ZERO(&read_set);
    FD_ZERO(&write_set);
    FD_ZERO(&except_set);

    sets[0] = &read_set;
    sets[1] = &write_set;
    sets[2] = &except_set;

    FD_SET(pipe_fds[0], sets[set_index]);
    FD_SET(pipe_fds[1], &write_set);

    if (close(pipe_fds[0]) != 0)
        goto out;

    errno = 0;

    if (select(pipe_fds[1] + 1, &read_set, &write_set, &except_set, &immediate) == -1 &&
        errno == EBADF)
        result = 0;

out:
    close(pipe_fds[1]);

    return result;
}

static int duplicate_ready_sets_count(void) {
    struct timeval immediate = {0, 0};
    fd_set         read_set, write_set;

    int result = -1;
    int pair[2];
    int ready;

    if (socketpair(AF_UNIX, SOCK_DGRAM, 0, pair) != 0)
        return -1;

    if (send(pair[1], "x", 1, 0) != 1)
        goto out;

    FD_ZERO(&read_set);
    FD_ZERO(&write_set);
    FD_SET(pair[0], &read_set);
    FD_SET(pair[0], &write_set);

    ready = select(pair[0] + 1, &read_set, &write_set, NULL, &immediate);

    if (ready == 1 && FD_ISSET(pair[0], &read_set) && FD_ISSET(pair[0], &write_set))
        result = 0;

out:
    close(pair[0]);
    close(pair[1]);

    return result;
}

static int two_descriptors_one_in_both_sets_counts_two(void) {
    struct timeval immediate = {0, 0};
    fd_set         read_set, write_set;

    int result = -1;
    int dual[2], single[2];
    int ready, max_fd;

    if (socketpair(AF_UNIX, SOCK_DGRAM, 0, dual) != 0)
        return -1;

    if (socketpair(AF_UNIX, SOCK_DGRAM, 0, single) != 0) {
        close(dual[0]);
        close(dual[1]);

        return -1;
    }

    if (send(dual[1], "x", 1, 0) != 1 || send(single[1], "x", 1, 0) != 1)
        goto out;

    FD_ZERO(&read_set);
    FD_ZERO(&write_set);
    FD_SET(dual[0], &read_set);
    FD_SET(dual[0], &write_set);
    FD_SET(single[0], &read_set);

    max_fd = dual[0] > single[0] ? dual[0] : single[0];
    ready  = select(max_fd + 1, &read_set, &write_set, NULL, &immediate);

    if (ready == 2 && FD_ISSET(dual[0], &read_set) && FD_ISSET(dual[0], &write_set) &&
        FD_ISSET(single[0], &read_set) && !FD_ISSET(single[0], &write_set))
        result = 0;

out:
    close(dual[0]);
    close(dual[1]);
    close(single[0]);
    close(single[1]);

    return result;
}

static int exceptional_ready_counts_once_across_sets(void) {
    struct timeval immediate = {0, 0};
    fd_set         read_set, write_set, except_set;

    int result = -1;
    int pair[2];
    int ready;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0)
        return -1;

    if (send(pair[0], "!", 1, MSG_OOB) != 1)
        goto out;

    FD_ZERO(&read_set);
    FD_ZERO(&write_set);
    FD_ZERO(&except_set);
    FD_SET(pair[1], &read_set);
    FD_SET(pair[1], &write_set);
    FD_SET(pair[1], &except_set);

    ready = select(pair[1] + 1, &read_set, &write_set, &except_set, &immediate);

    if (ready == 1 && FD_ISSET(pair[1], &write_set) && FD_ISSET(pair[1], &except_set))
        result = 0;

out:
    close(pair[0]);
    close(pair[1]);

    return result;
}

static int zero_timeout_counts_ready_descriptors(void) {
    struct timeval immediate = {0, 0};
    fd_set         read_set;

    int result = -1;
    int ready_pipe[2], idle_pipe[2];
    int ready, max_fd;

    if (pipe(ready_pipe) != 0)
        return -1;

    if (pipe(idle_pipe) != 0) {
        close(ready_pipe[0]);
        close(ready_pipe[1]);

        return -1;
    }

    if (write(ready_pipe[1], "x", 1) != 1)
        goto out;

    FD_ZERO(&read_set);
    FD_SET(ready_pipe[0], &read_set);
    FD_SET(idle_pipe[0], &read_set);

    max_fd = ready_pipe[0] > idle_pipe[0] ? ready_pipe[0] : idle_pipe[0];
    ready  = select(max_fd + 1, &read_set, NULL, NULL, &immediate);

    if (ready == 1 && FD_ISSET(ready_pipe[0], &read_set) &&
        !FD_ISSET(idle_pipe[0], &read_set))
        result = 0;

out:
    close(ready_pipe[0]);
    close(ready_pipe[1]);
    close(idle_pipe[0]);
    close(idle_pipe[1]);

    return result;
}

static int hangup_and_input_count_once(void) {
    struct timeval immediate = {0, 0};
    fd_set         read_set, write_set, except_set;

    int result = -1;
    int pipe_fds[2];
    int ready;

    if (pipe(pipe_fds) != 0)
        return -1;

    if (write(pipe_fds[1], "x", 1) != 1) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);

        return -1;
    }

    if (close(pipe_fds[1]) != 0) {
        close(pipe_fds[0]);

        return -1;
    }

    FD_ZERO(&read_set);
    FD_ZERO(&write_set);
    FD_ZERO(&except_set);
    FD_SET(pipe_fds[0], &read_set);
    FD_SET(pipe_fds[0], &write_set);
    FD_SET(pipe_fds[0], &except_set);

    ready = select(pipe_fds[0] + 1, &read_set, &write_set, &except_set, &immediate);

    if (ready == 1 && FD_ISSET(pipe_fds[0], &read_set) &&
        !FD_ISSET(pipe_fds[0], &write_set) && !FD_ISSET(pipe_fds[0], &except_set))
        result = 0;

    close(pipe_fds[0]);

    return result;
}

static int error_condition_not_exceptional(void) {
    struct timeval immediate = {0, 0};
    fd_set         read_set, except_set;

    int result = -1;
    int pipe_fds[2];
    int ready;

    if (pipe(pipe_fds) != 0)
        return -1;

    if (close(pipe_fds[0]) != 0)
        goto out;

    FD_ZERO(&read_set);
    FD_ZERO(&except_set);
    FD_SET(pipe_fds[1], &read_set);
    FD_SET(pipe_fds[1], &except_set);

    ready = select(pipe_fds[1] + 1, &read_set, NULL, &except_set, &immediate);

    if (ready == 1 && FD_ISSET(pipe_fds[1], &read_set) &&
        !FD_ISSET(pipe_fds[1], &except_set))
        result = 0;

out:
    close(pipe_fds[1]);

    return result;
}

static int hung_up_read_end_is_readable(void) {
    struct timeval immediate = {0, 0};
    fd_set         read_set, except_set;

    int result = -1;
    int pipe_fds[2];
    int ready;

    if (pipe(pipe_fds) != 0)
        return -1;

    FD_ZERO(&read_set);
    FD_ZERO(&except_set);
    FD_SET(pipe_fds[0], &read_set);
    FD_SET(pipe_fds[0], &except_set);

    if (close(pipe_fds[1]) != 0)
        goto out;

    ready = select(pipe_fds[0] + 1, &read_set, NULL, &except_set, &immediate);

    if (ready == 1 && FD_ISSET(pipe_fds[0], &read_set) &&
        !FD_ISSET(pipe_fds[0], &except_set))
        result = 0;

out:
    close(pipe_fds[0]);

    return result;
}

static int out_of_band_data_is_exceptional(void) {
    struct timeval immediate = {0, 0};
    fd_set         except_set;

    int result = -1;
    int pair[2];
    int ready;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0)
        return -1;

    if (send(pair[0], "!", 1, MSG_OOB) != 1)
        goto out;

    FD_ZERO(&except_set);
    FD_SET(pair[1], &except_set);

    ready = select(pair[1] + 1, NULL, NULL, &except_set, &immediate);

    if (ready == 1 && FD_ISSET(pair[1], &except_set))
        result = 0;

out:
    close(pair[0]);
    close(pair[1]);

    return result;
}

static int elapsed_ms(const struct timespec* start, const struct timespec* end) {
    long long milliseconds = (long long) (end->tv_sec - start->tv_sec) * 1000 +
                             (end->tv_nsec - start->tv_nsec) / 1000000;

    return (int) milliseconds;
}

static int ready_probe_reports_ready(void) {
    struct pollfd fd = {0};

    int pipe_fds[2];

    if (pipe(pipe_fds) != 0)
        return -1;

    if (write(pipe_fds[1], "x", 1) != 1) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);

        return -1;
    }

    fd.fd     = pipe_fds[0];
    fd.events = POLLIN;

    for (int i = 0; i < probe_repetitions; ++i) {
        fd.revents = 0;

        if (poll(&fd, 1, 0) != 1 || fd.revents != POLLIN) {
            close(pipe_fds[0]);
            close(pipe_fds[1]);

            return -1;
        }
    }

    close(pipe_fds[0]);

    return close(pipe_fds[1]) == 0 ? 0 : -1;
}

static int idle_probe_returns_immediately(void) {
    struct timespec start, end;
    struct pollfd   fd = {0};

    int pipe_fds[2];

    if (pipe(pipe_fds) != 0)
        return -1;

    fd.fd     = pipe_fds[0];
    fd.events = POLLIN;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);

        return -1;
    }

    for (int i = 0; i < probe_repetitions; ++i) {
        fd.revents = 0;

        if (poll(&fd, 1, 0) != 0 || fd.revents != 0) {
            close(pipe_fds[0]);
            close(pipe_fds[1]);

            return -1;
        }
    }

    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);

        return -1;
    }

    close(pipe_fds[0]);

    if (close(pipe_fds[1]) != 0)
        return -1;

    return elapsed_ms(&start, &end) <= probe_wall_budget_ms ? 0 : -1;
}

static int probe_reports_only_ready_descriptors(void) {
    struct pollfd fds[2] = {{0}};

    int ready_pipe[2], idle_pipe[2];
    int result = -1;

    if (pipe(ready_pipe) != 0)
        return -1;

    if (pipe(idle_pipe) != 0) {
        close(ready_pipe[0]);
        close(ready_pipe[1]);

        return -1;
    }

    if (write(ready_pipe[1], "x", 1) != 1)
        goto out;

    fds[0].fd     = ready_pipe[0];
    fds[0].events = POLLIN;

    fds[1].fd     = idle_pipe[0];
    fds[1].events = POLLIN;

    if (poll(fds, 2, 0) == 1 && fds[0].revents == POLLIN && fds[1].revents == 0)
        result = 0;

out:
    close(ready_pipe[0]);
    close(ready_pipe[1]);
    close(idle_pipe[0]);
    close(idle_pipe[1]);

    return result;
}

static int writable_socket_probe_reports_out(void) {
    struct pollfd fd = {0};

    int pair[2];
    int result = -1;
    int ready;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0)
        return -1;

    fd.fd     = pair[0];
    fd.events = POLLIN | POLLOUT;

    ready = poll(&fd, 1, 0);

    if (ready == 1 && (fd.revents & POLLOUT) != 0 && (fd.revents & POLLIN) == 0)
        result = 0;

    close(pair[0]);
    close(pair[1]);

    return result;
}

static int negative_descriptor_is_ignored(void) {
    struct pollfd fd = {.fd = -1, .events = POLLIN};

    if (poll(&fd, 1, 0) != 0 || fd.revents != 0)
        return -1;

    fd.fd      = -7;
    fd.revents = 1;

    if (poll(&fd, 1, 0) != 0 || fd.revents != 0)
        return -1;

    return 0;
}

static int negative_descriptor_beside_ready(void) {
    struct pollfd fds[2] = {{0}};

    int pipe_fds[2];
    int result = -1;

    if (pipe(pipe_fds) != 0)
        return -1;

    if (write(pipe_fds[1], "x", 1) != 1)
        goto out;

    fds[0].fd     = -1;
    fds[0].events = POLLIN;

    fds[1].fd     = pipe_fds[0];
    fds[1].events = POLLIN;

    if (poll(fds, 2, 0) == 1 && fds[0].revents == 0 && fds[1].revents == POLLIN)
        result = 0;

out:
    close(pipe_fds[0]);
    close(pipe_fds[1]);

    return result;
}

static int negative_descriptor_in_middle(void) {
    struct pollfd fds[3] = {{0}};

    int ready_pipe[2], idle_pipe[2];
    int result = -1;

    if (pipe(ready_pipe) != 0)
        return -1;

    if (pipe(idle_pipe) != 0) {
        close(ready_pipe[0]);
        close(ready_pipe[1]);

        return -1;
    }

    if (write(ready_pipe[1], "x", 1) != 1)
        goto out;

    fds[0].fd     = ready_pipe[0];
    fds[0].events = POLLIN;

    fds[1].fd     = -1;
    fds[1].events = POLLIN;

    fds[2].fd     = idle_pipe[0];
    fds[2].events = POLLIN;

    if (poll(fds, 3, 0) == 1 && fds[0].revents == POLLIN && fds[1].revents == 0 &&
        fds[2].revents == 0)
        result = 0;

out:
    close(ready_pipe[0]);
    close(ready_pipe[1]);
    close(idle_pipe[0]);
    close(idle_pipe[1]);

    return result;
}

static int all_negative_descriptors_sleep(void) {
    struct pollfd   fds[2] = {{0}};
    struct timespec start, end;

    int ready;

    fds[0].fd     = -1;
    fds[0].events = POLLIN;

    fds[1].fd     = -1;
    fds[1].events = POLLOUT;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0)
        return -1;

    ready = poll(fds, 2, negative_timeout_ms);

    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0)
        return -1;

    if (ready != 0 || fds[0].revents != 0 || fds[1].revents != 0)
        return -1;

    return elapsed_ms(&start, &end) >= negative_timeout_floor_ms &&
                   elapsed_ms(&start, &end) <= probe_wall_budget_ms
               ? 0
               : -1;
}

static int zero_count_sleeps(void) {
    struct timespec start, end;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0)
        return -1;

    if (poll(NULL, 0, negative_timeout_ms) != 0)
        return -1;

    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0)
        return -1;

    return elapsed_ms(&start, &end) >= negative_timeout_floor_ms &&
                   elapsed_ms(&start, &end) <= probe_wall_budget_ms
               ? 0
               : -1;
}

static int closed_descriptor_reports_nval(void) {
    struct pollfd fd = {0};

    int pipe_fds[2];

    if (pipe(pipe_fds) != 0)
        return -1;

    fd.fd = pipe_fds[0];

    if (close(pipe_fds[0]) != 0)
        return -1;

    fd.events  = POLLIN;
    fd.revents = 0;

    if (poll(&fd, 1, 0) != 1 || fd.revents != POLLNVAL) {
        close(pipe_fds[1]);

        return -1;
    }

    return close(pipe_fds[1]) == 0 ? 0 : -1;
}

static void delay_milliseconds(int milliseconds) {
    (void) poll(NULL, 0, milliseconds);
}

struct delayed_writer {
    int fd;
    int written;
};

static void* delayed_write(void* argument) {
    struct delayed_writer* writer = argument;

    delay_milliseconds(blocking_writer_delay_ms);

    writer->written = write(writer->fd, "x", 1) == 1;

    return NULL;
}

static int blocking_wait_returns_when_ready(void) {
    struct delayed_writer writer = {0};
    struct timespec       start, end;
    struct pollfd         fd = {0};
    pthread_t             thread;

    int pipe_fds[2];
    int result = -1;
    int ready;

    if (pipe(pipe_fds) != 0)
        return -1;

    writer.fd = pipe_fds[1];

    fd.fd     = pipe_fds[0];
    fd.events = POLLIN;

    if (pthread_create(&thread, NULL, delayed_write, &writer) != 0) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);

        return -1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0)
        goto join;

    ready = poll(&fd, 1, -1);

    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0)
        goto join;

    if (ready == 1 && fd.revents == POLLIN &&
        elapsed_ms(&start, &end) >= blocking_wait_floor_ms)
        result = 0;

join:
    (void) pthread_join(thread, NULL);

    if (!writer.written)
        result = -1;

    close(pipe_fds[0]);
    close(pipe_fds[1]);

    return result;
}

int main(void) {
    struct timeval zero = {0, 0};

    if (poll(NULL, 0, 0) != 0)
        return 1;

    if (select(0, NULL, NULL, NULL, &zero) != 0)
        return 2;

    if (duplicate_ready_sets_count() != 0)
        return 7;

    if (two_descriptors_one_in_both_sets_counts_two() != 0)
        return 17;

    if (exceptional_ready_counts_once_across_sets() != 0)
        return 18;

    if (zero_timeout_counts_ready_descriptors() != 0)
        return 19;

    if (hangup_and_input_count_once() != 0)
        return 20;

    for (int set_index = 0; set_index < 3; ++set_index) {
        if (closed_descriptor_fails(set_index) != 0)
            return 8;
    }

    if (error_condition_not_exceptional() != 0)
        return 9;

    if (hung_up_read_end_is_readable() != 0)
        return 10;

    if (out_of_band_data_is_exceptional() != 0)
        return 11;

    if (ready_probe_reports_ready() != 0)
        return 12;

    if (idle_probe_returns_immediately() != 0)
        return 13;

    if (probe_reports_only_ready_descriptors() != 0)
        return 14;

    if (writable_socket_probe_reports_out() != 0)
        return 15;

    if (blocking_wait_returns_when_ready() != 0)
        return 16;

    {
        struct pollfd fd;

        int pipe_fds[2];

        if (pipe(pipe_fds) != 0)
            return 6;

        fd.fd      = pipe_fds[0];
        fd.events  = POLLIN;
        fd.revents = 0;

        if (poll(&fd, 1, 0) != 0 || close(pipe_fds[0]) != 0 || close(pipe_fds[1]) != 0)
            return 6;
    }

    if (poll(NULL, 0, -2) != -1 || errno != EINVAL)
        return 3;

    zero.tv_usec = 1000;

    if (poll(NULL, 0, 1) != 0)
        return 4;

    if (select(0, NULL, NULL, NULL, &zero) != 0)
        return 5;

    if (negative_descriptor_is_ignored() != 0)
        return 21;

    if (negative_descriptor_beside_ready() != 0)
        return 22;

    if (negative_descriptor_in_middle() != 0)
        return 23;

    if (all_negative_descriptors_sleep() != 0)
        return 24;

    if (zero_count_sleeps() != 0)
        return 25;

    if (closed_descriptor_reports_nval() != 0)
        return 26;

    puts("poll/select zero-fd tests ok");

    return 0;
}
