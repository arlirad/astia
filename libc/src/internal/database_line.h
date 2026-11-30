#pragma once

#include <stddef.h>
#include <stdio.h>

enum database_line_status {
    DATABASE_LINE_EOF       = 0,
    DATABASE_LINE_READY     = 1,
    DATABASE_LINE_TRUNCATED = -1,
    DATABASE_LINE_ERROR     = -2
};

enum database_line_status __astia_database_line_read(FILE* file, char* line,
                                                     size_t capacity);
