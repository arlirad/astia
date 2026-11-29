#pragma once

#define ASTIA_STRERROR_TABLE(X)                           \
    X(EPERM, "Operation not permitted")                   \
    X(ENOENT, "No such file or directory")                \
    X(ESRCH, "No such process")                           \
    X(EINTR, "Interrupted function call")                 \
    X(EIO, "Input/output error")                          \
    X(ENXIO, "No such device or address")                 \
    X(E2BIG, "Argument list too long")                    \
    X(ENOEXEC, "Exec format error")                       \
    X(EBADF, "Bad file descriptor")                       \
    X(ECHILD, "No child processes")                       \
    X(EAGAIN, "Resource temporarily unavailable")         \
    X(ENOMEM, "Cannot allocate memory")                   \
    X(EACCES, "Permission denied")                        \
    X(EFAULT, "Bad address")                              \
    X(EBUSY, "Device or resource busy")                   \
    X(EEXIST, "File exists")                              \
    X(EXDEV, "Invalid cross-device link")                 \
    X(ENODEV, "No such device")                           \
    X(ENOTDIR, "Not a directory")                         \
    X(EISDIR, "Is a directory")                           \
    X(EINVAL, "Invalid argument")                         \
    X(ENFILE, "Too many open files in system")            \
    X(EMFILE, "Too many open files")                      \
    X(ENOTTY, "Inappropriate ioctl for device")           \
    X(EFBIG, "File too large")                            \
    X(ENOSPC, "No space left on device")                  \
    X(ESPIPE, "Illegal seek")                             \
    X(EROFS, "Read-only file system")                     \
    X(EMLINK, "Too many links")                           \
    X(EPIPE, "Broken pipe")                               \
    X(EDOM, "Numerical argument out of domain")           \
    X(ERANGE, "Numerical result out of range")            \
    X(EDEADLK, "Resource deadlock avoided")               \
    X(ENAMETOOLONG, "File name too long")                 \
    X(ENOSYS, "Function not implemented")                 \
    X(ENOTEMPTY, "Directory not empty")                   \
    X(ELOOP, "Too many levels of symbolic links")         \
    X(EOVERFLOW, "Value too large for defined data type") \
    X(EILSEQ, "Illegal byte sequence")                    \
    X(ENOTSOCK, "Socket operation on non-socket")         \
    X(EPROTOTYPE, "Protocol wrong type for socket")       \
    X(ENOPROTOOPT, "Protocol not available")              \
    X(EPROTONOSUPPORT, "Protocol not supported")          \
    X(EPFNOSUPPORT, "Protocol family not supported")      \
    X(EAFNOSUPPORT, "Address family not supported")       \
    X(EADDRINUSE, "Address already in use")               \
    X(ENETUNREACH, "Network is unreachable")              \
    X(ECONNABORTED, "Software caused connection abort")   \
    X(ECONNRESET, "Connection reset by peer")             \
    X(ENOTCONN, "Transport endpoint is not connected")    \
    X(EISCONN, "Transport endpoint is already connected") \
    X(ETIMEDOUT, "Connection timed out")                  \
    X(ECONNREFUSED, "Connection refused")                 \
    X(EINPROGRESS, "Operation now in progress")           \
    X(EALREADY, "Operation already in progress")          \
    X(ECANCELED, "Operation canceled")                    \
    X(ENOTSUP, "Operation not supported")
