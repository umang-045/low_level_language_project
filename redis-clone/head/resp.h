#ifndef RESP_H
#define RESP_H

#include <stddef.h>

typedef struct {
    char **argv;
    int argc;
    size_t consumed;
} RespCommand;

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} RespBuf;

int resp_parse_command(const char *buf, size_t buf_len, RespCommand *out);
void resp_command_free(RespCommand *cmd);

void resp_buf_init(RespBuf *b);
void resp_buf_free(RespBuf *b);
int resp_buf_append(RespBuf *b, const char *s, size_t n);
int resp_buf_append_str(RespBuf *b, const char *s);

int resp_write_simple(RespBuf *b, const char *s);
int resp_write_error(RespBuf *b, const char *msg);
int resp_write_integer(RespBuf *b, long long v);
int resp_write_bulk(RespBuf *b, const char *s);
int resp_write_null(RespBuf *b);
int resp_write_array_hdr(RespBuf *b, int count);

#endif
