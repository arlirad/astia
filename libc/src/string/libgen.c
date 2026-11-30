#include <libgen.h>
#include <string.h>

static char dot[]   = ".";
static char slash[] = "/";

char* basename(char* path) {
    if (path == NULL || path[0] == '\0')
        return dot;

    char* end = path + strlen(path);

    while (end > path + 1 && end[-1] == '/') {
        --end;
    }

    if (end == path + 1 && path[0] == '/')
        return slash;

    char* start = end;

    while (start > path && start[-1] != '/') {
        --start;
    }

    *end = '\0';

    return start;
}

char* dirname(char* path) {
    if (path == NULL || path[0] == '\0')
        return dot;

    size_t length = strlen(path);

    while (length > 1 && path[length - 1] == '/') {
        --length;
    }

    path[length] = '\0';

    char* last = strrchr(path, '/');

    if (last == NULL)
        return dot;

    while (last > path && last[-1] == '/') {
        --last;
    }

    if (last == path)
        return path[0] == '/' ? slash : dot;

    *last = '\0';

    return path;
}
