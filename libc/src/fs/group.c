#include "internal/account_fields.h"
#include "internal/database_line.h"

#include <errno.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { INITGROUPS_MAX_GROUPS = 16 };

static FILE*        group_file;
static char         group_line[1024];
static char         group_name[256], group_passwd[256];
static char**       group_members;
static size_t       group_members_capacity;
static struct group group_result;

enum group_parse_result { GROUP_PARSE_SKIP, GROUP_PARSE_OK, GROUP_PARSE_ERROR };

__attribute__((weak, noinline)) const char* __astia_group_database_path(void) {
    return "/etc/group";
}

static int group_list_contains(const gid_t* groups, int count, gid_t gid) {
    int i;

    for (i = 0; i < count; ++i) {
        if (groups[i] == gid)
            return 1;
    }

    return 0;
}

static int group_members_reserve(size_t capacity) {
    char** grown;

    if (capacity <= group_members_capacity)
        return 0;

    grown = realloc(group_members, capacity * sizeof *grown);
    if (grown == NULL) {
        errno = ENOMEM;

        return -1;
    }

    group_members          = grown;
    group_members_capacity = capacity;

    return 0;
}

static enum group_parse_result parse_group(char* line, struct group** result) {
    char* fields[4];
    char* end;

    size_t capacity;
    size_t count;
    size_t i;
    size_t members = 0;

    unsigned long id;

    if (line[0] == '#' || line[0] == '\n' || line[0] == '\0')
        return GROUP_PARSE_SKIP;

    count = __astia_account_field_split(line, ':', fields, 4);

    if (count < 3 || count > 4)
        return GROUP_PARSE_SKIP;

    if (fields[0][0] == '\0' || fields[2][0] == '\0')
        return GROUP_PARSE_SKIP;

    id = strtoul(fields[2], &end, 10);

    if (*end != '\0')
        return GROUP_PARSE_SKIP;

    strncpy(group_name, fields[0], sizeof group_name - 1);

    group_name[sizeof group_name - 1] = '\0';

    strncpy(group_passwd, fields[1], sizeof group_passwd - 1);

    group_passwd[sizeof group_passwd - 1] = '\0';

    capacity = 1;

    if (count == 4 && fields[3][0] != '\0') {
        for (i = 0; fields[3][i] != '\0'; ++i) {
            if (fields[3][i] == ',')
                ++capacity;
        }
    }

    ++capacity;

    if (group_members_reserve(capacity) != 0)
        return GROUP_PARSE_ERROR;

    if (count == 4 && fields[3][0] != '\0') {
        char* member = strtok(fields[3], ",");

        while (member != NULL) {
            group_members[members++] = member;
            member                   = strtok(NULL, ",");
        }
    }

    group_members[members] = NULL;

    group_result.gr_name   = group_name;
    group_result.gr_passwd = group_passwd;
    group_result.gr_gid    = (gid_t) id;
    group_result.gr_mem    = group_members;

    *result = &group_result;

    return GROUP_PARSE_OK;
}

void setgrent(void) {
    if (group_file == NULL)
        group_file = fopen(__astia_group_database_path(), "r");
    else
        rewind(group_file);
}

void endgrent(void) {
    if (group_file != NULL) {
        fclose(group_file);

        group_file = NULL;
    }
}

struct group* getgrent(void) {
    enum database_line_status line_status;
    enum group_parse_result   status;
    struct group*             result;

    if (group_file == NULL)
        setgrent();

    while (group_file != NULL) {
        line_status =
            __astia_database_line_read(group_file, group_line, sizeof group_line);

        if (line_status == DATABASE_LINE_EOF || line_status == DATABASE_LINE_ERROR)
            break;

        if (line_status == DATABASE_LINE_TRUNCATED)
            continue;

        result = NULL;
        status = parse_group(group_line, &result);

        if (status == GROUP_PARSE_ERROR) {
            endgrent();

            return NULL;
        }

        if (status == GROUP_PARSE_OK)
            return result;
    }

    /* Keep exhausted account files out of subsequently forked children. */
    endgrent();

    return NULL;
}

struct group* getgrnam(const char* name) {
    struct group* result;

    if (name == NULL)
        return NULL;

    setgrent();

    while ((result = getgrent()) != NULL) {
        if (strcmp(result->gr_name, name) == 0) {
            endgrent();

            return result;
        }
    }

    endgrent();

    return NULL;
}

struct group* getgrgid(gid_t gid) {
    struct group* result;

    setgrent();

    while ((result = getgrent()) != NULL) {
        if (result->gr_gid == gid) {
            endgrent();

            return result;
        }
    }

    endgrent();

    return NULL;
}

int initgroups(const char* user, gid_t group) {
    gid_t groups[INITGROUPS_MAX_GROUPS];

    int count = 0;

    struct group* entry;

    if (user == NULL) {
        errno = EINVAL;

        return -1;
    }

    groups[count++] = group;

    setgrent();

    while ((entry = getgrent()) != NULL) {
        char** member;

        for (member = entry->gr_mem; *member != NULL; ++member) {
            if (strcmp(*member, user) != 0)
                continue;

            if (!group_list_contains(groups, count, entry->gr_gid)) {
                if (count == INITGROUPS_MAX_GROUPS) {
                    endgrent();

                    errno = EINVAL;

                    return -1;
                }

                groups[count++] = entry->gr_gid;
            }

            break;
        }
    }

    endgrent();

    return setgroups(count, groups);
}
