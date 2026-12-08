#define _POSIX_C_SOURCE 200809L
#include "../head/tcp_server.h"
#include "../head/command.h"
#include "../head/resp.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct {
    int client_fd;
    DBRegistry *reg;
    pthread_mutex_t *lock;
} ClientCtx;

static int send_all(int fd, const char *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static void *client_thread(void *arg) {
    ClientCtx *ctx = (ClientCtx *)arg;
    int fd = ctx->client_fd;
    DBRegistry *reg = ctx->reg;
    pthread_mutex_t *lock = ctx->lock;
    free(ctx);

    char *in_buf = NULL;
    size_t in_len = 0, in_cap = 0;
    char tmp[4096];

    while (1) {
        ssize_t n = recv(fd, tmp, sizeof(tmp), 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (n == 0) break;

        if (in_len + (size_t)n + 1 > in_cap) {
            size_t new_cap = in_cap ? in_cap * 2 : 4096;
            while (new_cap < in_len + (size_t)n + 1) new_cap *= 2;
            char *grown = realloc(in_buf, new_cap);
            if (!grown) break;
            in_buf = grown;
            in_cap = new_cap;
        }
        memcpy(in_buf + in_len, tmp, (size_t)n);
        in_len += (size_t)n;
        in_buf[in_len] = '\0';

        int close_after = 0;
        int proto_err = 0;

        while (1) {
            RespCommand cmd;
            int status = resp_parse_command(in_buf, in_len, &cmd);
            if (status == 0) break;
            if (status < 0) {
                RespBuf err_out;
                resp_buf_init(&err_out);
                resp_write_error(&err_out, "protocol error");
                if (err_out.data) send_all(fd, err_out.data, err_out.len);
                resp_buf_free(&err_out);
                proto_err = 1;
                break;
            }

            RespBuf out;
            resp_buf_init(&out);

            pthread_mutex_lock(lock);
            int exec_rc = execute_resp(reg, cmd.argc, cmd.argv, &out, &close_after);
            pthread_mutex_unlock(lock);

            size_t consumed = cmd.consumed;
            resp_command_free(&cmd);

            memmove(in_buf, in_buf + consumed, in_len - consumed);
            in_len -= consumed;
            in_buf[in_len] = '\0';

            if (exec_rc != 0 || send_all(fd, out.data, out.len) != 0) {
                resp_buf_free(&out);
                proto_err = 1;
                break;
            }
            resp_buf_free(&out);

            if (close_after) break;
        }

        if (proto_err || close_after) break;
    }

    free(in_buf);
    close(fd);
    return NULL;
}

int tcp_server_run(DBRegistry *reg, int port) {
    signal(SIGPIPE, SIG_IGN);

    int srv_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (srv_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(srv_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(srv_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(srv_fd);
        return 1;
    }

    if (listen(srv_fd, 64) < 0) {
        perror("listen");
        close(srv_fd);
        return 1;
    }

    pthread_mutex_t lock;
    pthread_mutex_init(&lock, NULL);

    printf("mini-redis TCP server listening on 0.0.0.0:%d\n", port);

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int cfd = accept(srv_fd, (struct sockaddr *)&client_addr, &client_len);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }

        ClientCtx *ctx = malloc(sizeof(ClientCtx));
        if (!ctx) {
            close(cfd);
            continue;
        }
        ctx->client_fd = cfd;
        ctx->reg = reg;
        ctx->lock = &lock;

        pthread_t tid;
        if (pthread_create(&tid, NULL, client_thread, ctx) != 0) {
            perror("pthread_create");
            free(ctx);
            close(cfd);
            continue;
        }
        pthread_detach(tid);
    }

    pthread_mutex_destroy(&lock);
    close(srv_fd);
    return 0;
}
