#define _POSIX_C_SOURCE 200809L
#include "../head/resp.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *find_crlf(const char *p, size_t len) {
    if (len < 2) return NULL;
    for (size_t i = 0; i + 1 < len; i++) {
        if (p[i] == '\r' && p[i + 1] == '\n') return p + i;
    }
    return NULL;
}

static int parse_int_line(const char *start, const char *crlf, long *out) {
    size_t n = (size_t)(crlf - start);
    if (n == 0 || n >= 32) return -1;
    char tmp[32];
    memcpy(tmp, start, n);
    tmp[n] = '\0';

    char *end = NULL;
    errno = 0;
    long v = strtol(tmp, &end, 10);
    if (errno != 0 || end == tmp || *end != '\0') return -1;
    *out = v;
    return 0;
}

void resp_command_free(RespCommand *cmd) {
    if (!cmd || !cmd->argv) return;
    for (int i = 0; i < cmd->argc; i++) {
        free(cmd->argv[i]);
    }
    free(cmd->argv);
    cmd->argv = NULL;
    cmd->argc = 0;
    cmd->consumed = 0;
}

int resp_parse_command(const char *buf, size_t buf_len, RespCommand *out) {
    memset(out, 0, sizeof(*out));
    if (buf_len == 0) return 0;

    if (buf[0] != '*') {
        const char *crlf = find_crlf(buf, buf_len);
        if (!crlf) return 0;
        size_t line_len = (size_t)(crlf - buf);
        char *copy = malloc(line_len + 1);
        if (!copy) return -1;
        memcpy(copy, buf, line_len);
        copy[line_len] = '\0';

        int cap = 8, argc = 0;
        char **argv = malloc((size_t)cap * sizeof(char *));
        if (!argv) {
            free(copy);
            return -1;
        }

        char *save = NULL;
        char *tok = strtok_r(copy, " \t", &save);
        while (tok) {
            if (argc == cap) {
                cap *= 2;
                char **tmp = realloc(argv, (size_t)cap * sizeof(char *));
                if (!tmp) {
                    for (int i = 0; i < argc; i++) free(argv[i]);
                    free(argv);
                    free(copy);
                    return -1;
                }
                argv = tmp;
            }
            argv[argc] = strdup(tok);
            if (!argv[argc]) {
                for (int i = 0; i < argc; i++) free(argv[i]);
                free(argv);
                free(copy);
                return -1;
            }
            argc++;
            tok = strtok_r(NULL, " \t", &save);
        }

        free(copy);
        out->argv = argv;
        out->argc = argc;
        out->consumed = line_len + 2;
        return 1;
    }

    const char *first_crlf = find_crlf(buf, buf_len);
    if (!first_crlf) return 0;

    long arr_len = 0;
    if (parse_int_line(buf + 1, first_crlf, &arr_len) != 0 || arr_len <= 0 || arr_len > 100000) {
        return -1;
    }

    const char *cur = first_crlf + 2;
    size_t rem = buf_len - (size_t)(cur - buf);

    char **argv = calloc((size_t)arr_len, sizeof(char *));
    if (!argv) return -1;

    for (int i = 0; i < (int)arr_len; i++) {
        if (rem == 0) {
            for (int k = 0; k < i; k++) free(argv[k]);
            free(argv);
            return 0;
        }
        if (cur[0] != '$') {
            for (int k = 0; k < i; k++) free(argv[k]);
            free(argv);
            return -1;
        }
        const char *len_crlf = find_crlf(cur, rem);
        if (!len_crlf) {
            for (int k = 0; k < i; k++) free(argv[k]);
            free(argv);
            return 0;
        }
        long bulk_len = 0;
        if (parse_int_line(cur + 1, len_crlf, &bulk_len) != 0 || bulk_len < 0) {
            for (int k = 0; k < i; k++) free(argv[k]);
            free(argv);
            return -1;
        }

        const char *data_start = len_crlf + 2;
        size_t after_hdr = (size_t)(data_start - cur);
        if (rem < after_hdr + (size_t)bulk_len + 2) {
            for (int k = 0; k < i; k++) free(argv[k]);
            free(argv);
            return 0;
        }
        if (data_start[bulk_len] != '\r' || data_start[bulk_len + 1] != '\n') {
            for (int k = 0; k < i; k++) free(argv[k]);
            free(argv);
            return -1;
        }

        argv[i] = malloc((size_t)bulk_len + 1);
        if (!argv[i]) {
            for (int k = 0; k < i; k++) free(argv[k]);
            free(argv);
            return -1;
        }
        memcpy(argv[i], data_start, (size_t)bulk_len);
        argv[i][bulk_len] = '\0';

        size_t item_total = after_hdr + (size_t)bulk_len + 2;
        cur += item_total;
        rem -= item_total;
    }

    out->argv = argv;
    out->argc = (int)arr_len;
    out->consumed = (size_t)(cur - buf);
    return 1;
}

void resp_buf_init(RespBuf *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

void resp_buf_free(RespBuf *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

int resp_buf_append(RespBuf *b, const char *s, size_t n) {
    if (b->len + n + 1 > b->cap) {
        size_t new_cap = b->cap ? b->cap * 2 : 256;
        while (new_cap < b->len + n + 1) new_cap *= 2;
        char *tmp = realloc(b->data, new_cap);
        if (!tmp) return -1;
        b->data = tmp;
        b->cap = new_cap;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 0;
}

int resp_buf_append_str(RespBuf *b, const char *s) {
    return resp_buf_append(b, s, strlen(s));
}

int resp_write_simple(RespBuf *b, const char *s) {
    return resp_buf_append_str(b, "+") ||
           resp_buf_append_str(b, s) ||
           resp_buf_append_str(b, "\r\n");
}

int resp_write_error(RespBuf *b, const char *msg) {
    return resp_buf_append_str(b, "-ERR ") ||
           resp_buf_append_str(b, msg) ||
           resp_buf_append_str(b, "\r\n");
}

int resp_write_integer(RespBuf *b, long long v) {
    char tmp[64];
    int n = snprintf(tmp, sizeof(tmp), ":%lld\r\n", v);
    return (n < 0) ? -1 : resp_buf_append(b, tmp, (size_t)n);
}

int resp_write_bulk(RespBuf *b, const char *s) {
    if (!s) return resp_write_null(b);
    size_t slen = strlen(s);
    char hdr[64];
    int n = snprintf(hdr, sizeof(hdr), "$%zu\r\n", slen);
    if (n < 0) return -1;
    return resp_buf_append(b, hdr, (size_t)n) ||
           resp_buf_append(b, s, slen) ||
           resp_buf_append_str(b, "\r\n");
}

int resp_write_null(RespBuf *b) {
    return resp_buf_append_str(b, "$-1\r\n");
}

int resp_write_array_hdr(RespBuf *b, int count) {
    char hdr[64];
    int n = snprintf(hdr, sizeof(hdr), "*%d\r\n", count);
    return (n < 0) ? -1 : resp_buf_append(b, hdr, (size_t)n);
}
