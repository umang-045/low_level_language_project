#include "../head/util.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

char *dup_str(const char *s) {
    size_t len = strlen(s) + 1;
    char *copy = malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}

void str_upper(char *s) {
    for (; *s; s++) {
        *s = (char)toupper((unsigned char)*s);
    }
}

char *parse_rest_value(void) {
    char *val = strtok(NULL, "\r\n");
    if (!val) return NULL;
    while (*val == ' ' || *val == '\t') val++;
    size_t len = strlen(val);
    while (len > 0 && (val[len - 1] == ' ' || val[len - 1] == '\t')) {
        val[--len] = '\0';
    }
    if (len >= 2 && val[0] == '"' && val[len - 1] == '"') {
        val[len - 1] = '\0';
        val++;
    }
    return (*val == '\0') ? NULL : val;
}

int parse_int64(const char *s, long long *out) {
    if (!s || *s == '\0') return 0;
    char *end = NULL;
    errno = 0;
    long long v = strtoll(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') return 0;
    *out = v;
    return 1;
}