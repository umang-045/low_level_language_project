#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "head/command.h"
#include "head/registry.h"
#include "head/store.h"
#include "head/tcp_server.h"

int main(int argc, char **argv) {
    DBRegistry reg = {0};
    if (!registry_init(&reg, DEFAULT_TABLE_SIZE)) {
        fprintf(stderr, "Failed to initialize default store\n");
        return 1;
    }

    if (argc > 1 && strcmp(argv[1], "--cli") == 0) {
        char buf[1024];
        printf("mini-redis [%s]> ", reg.active->name);
        while (fgets(buf, sizeof(buf), stdin)) {
            if (!execute(&reg, buf)) break;
            printf("mini-redis [%s]> ", reg.active->name);
        }
    } else {
        int port = 6379;
        if (argc > 1) {
            port = atoi(argv[1]);
            if (port <= 0 || port > 65535) {
                fprintf(stderr, "Invalid port: %s\n", argv[1]);
                registry_free_all(&reg);
                return 1;
            }
        }
        tcp_server_run(&reg, port);
    }

    registry_free_all(&reg);
    return 0;
}
