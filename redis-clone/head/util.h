#ifndef UTIL_H
#define UTIL_H

char *dup_str(const char *s);
void str_upper(char *s);
char *parse_rest_value(void);
int parse_int64(const char *s, long long *out);

#endif