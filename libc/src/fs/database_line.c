#include "internal/database_line.h"

#include <limits.h>
#include <string.h>

enum database_line_status __astia_database_line_read(FILE* file, char* line,
                                                     size_t capacity) {
    size_t length;
    int    next;

    if (file == NULL || line == NULL || capacity < 2)
        return DATABASE_LINE_ERROR;

    if (capacity > INT_MAX)
        capacity = INT_MAX;

    if (fgets(line, (int) capacity, file) == NULL)
        return ferror(file) != 0 ? DATABASE_LINE_ERROR : DATABASE_LINE_EOF;

    length = strlen(line);

    if (length != 0 && line[length - 1] == '\n')
        return DATABASE_LINE_READY;

    next = fgetc(file);
    if (next == '\n')
        return DATABASE_LINE_READY;

    if (next == EOF)
        return ferror(file) != 0 ? DATABASE_LINE_ERROR : DATABASE_LINE_READY;

    while (next != EOF && next != '\n') {
        next = fgetc(file);
    }

    return DATABASE_LINE_TRUNCATED;
}
