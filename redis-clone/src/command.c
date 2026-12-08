#include "../head/command.h"
#include "../head/store.h"
#include "../head/util.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_help(void) {
    printf("Table Commands:\n"
           "  CREATE <name> <size>   Create a table with <size> buckets and switch to it\n"
           "  USE <name>             Switch active table\n"
           "  TABLES                 List all tables, bucket sizes, and key counts\n"
           "  DROP <name>            Delete a table and free its memory\n"
           "Key-Value Commands:\n"
           "  SET <key> <value>      Store key-value pair (supports spaces)\n"
           "  GET <key>              Retrieve value for key\n"
           "  DEL <key>              Delete key\n"
           "  EXISTS <key>           Check if key exists (1 or 0)\n"
           "  MSET <k1> <v1> ...     Set multiple single-word key-value pairs\n"
           "  MGET <k1> <k2> ...     Get multiple keys at once\n"
           "  INCR <key> / DECR <key> Increment or decrement integer value\n"
           "  APPEND <key> <text>    Append text to existing value\n"
           "  STRLEN <key>           Get byte length of stored value\n"
           "  KEYS                   List all keys in active table\n"
           "  DBSIZE                 Show total keys in active table\n"
           "  FLUSHDB                Delete all keys in active table\n"
           "  INFO                   Show bucket usage and load factor\n"
           "  PING / HELP / EXIT     Health check, command list, or quit\n");
}

int execute(DBRegistry *reg, char *line) {
    char *cmd = strtok(line, " \t\r\n");
    if (!cmd) return 1;
    str_upper(cmd);

    Store *s = reg->active;

    if (strcmp(cmd, "EXIT") == 0 || strcmp(cmd, "QUIT") == 0) {
        return 0;
    } else if (strcmp(cmd, "HELP") == 0) {
        print_help();
    } else if (strcmp(cmd, "PING") == 0) {
        printf("PONG\n");

    // --- Table Management ---
    } else if (strcmp(cmd, "CREATE") == 0) {
        char *name = strtok(NULL, " \t\r\n");
        char *size_str = strtok(NULL, " \t\r\n");
        if (!name || !size_str) {
            printf("ERR usage: CREATE <table_name> <bucket_size>\n");
            return 1;
        }
        char *end = NULL;
        errno = 0;
        unsigned long long sz = strtoull(size_str, &end, 10);
        if (errno != 0 || end == size_str || *end != '\0' || sz == 0 || sz > MAX_TABLE_SIZE) {
            printf("ERR bucket size must be between 1 and %d\n", MAX_TABLE_SIZE);
            return 1;
        }
        if (registry_find(reg, name)) {
            printf("ERR table '%s' already exists\n", name);
            return 1;
        }
        Store *created = store_create(name, (size_t)sz);
        if (!created) {
            printf("ERR out of memory\n");
            return 1;
        }
        registry_add(reg, created);
        printf("OK (created and switched to '%s' with %zu buckets)\n", created->name, created->size);

    } else if (strcmp(cmd, "USE") == 0) {
        char *name = strtok(NULL, " \t\r\n");
        if (!name) {
            printf("ERR usage: USE <table_name>\n");
            return 1;
        }
        Store *target = registry_find(reg, name);
        if (!target) {
            printf("ERR no such table '%s'\n", name);
            return 1;
        }
        reg->active = target;
        printf("OK\n");

    } else if (strcmp(cmd, "TABLES") == 0) {
        for (Store *curr = reg->head; curr != NULL; curr = curr->next) {
            printf("%s %-16s (buckets: %zu, keys: %zu)\n",
                   (curr == reg->active) ? "*" : " ",
                   curr->name, curr->size, curr->count);
        }

    } else if (strcmp(cmd, "DROP") == 0) {
        char *name = strtok(NULL, " \t\r\n");
        if (!name) {
            printf("ERR usage: DROP <table_name>\n");
            return 1;
        }
        if (strcmp(name, "default") == 0) {
            printf("ERR cannot drop 'default' table (use FLUSHDB instead)\n");
            return 1;
        }
        if (registry_drop(reg, name)) {
            printf("OK (active table: '%s')\n", reg->active->name);
        } else {
            printf("ERR no such table '%s'\n", name);
        }

    // --- Key-Value Commands ---
    } else if (strcmp(cmd, "SET") == 0) {
        char *key = strtok(NULL, " \t\r\n");
        char *val = parse_rest_value();
        if (!key || !val) {
            printf("ERR wrong number of arguments for 'SET'\n");
            return 1;
        }
        store_set(s, key, val);
        printf("OK\n");

    } else if (strcmp(cmd, "GET") == 0) {
        char *key = strtok(NULL, " \t\r\n");
        if (!key) {
            printf("ERR wrong number of arguments for 'GET'\n");
            return 1;
        }
        const char *val = store_get(s, key);
        if (val) printf("\"%s\"\n", val);
        else printf("(nil)\n");

    } else if (strcmp(cmd, "DEL") == 0) {
        char *key = strtok(NULL, " \t\r\n");
        if (!key) {
            printf("ERR wrong number of arguments for 'DEL'\n");
            return 1;
        }
        printf("(integer) %d\n", store_del(s, key));

    } else if (strcmp(cmd, "EXISTS") == 0) {
        char *key = strtok(NULL, " \t\r\n");
        if (!key) {
            printf("ERR wrong number of arguments for 'EXISTS'\n");
            return 1;
        }
        printf("(integer) %d\n", store_get(s, key) != NULL ? 1 : 0);

    } else if (strcmp(cmd, "MSET") == 0) {
        int pairs = 0;
        while (1) {
            char *k = strtok(NULL, " \t\r\n");
            if (!k) break;
            char *v = strtok(NULL, " \t\r\n");
            if (!v) {
                printf("ERR wrong number of arguments for 'MSET'\n");
                return 1;
            }
            store_set(s, k, v);
            pairs++;
        }
        if (pairs == 0) printf("ERR wrong number of arguments for 'MSET'\n");
        else printf("OK\n");

    } else if (strcmp(cmd, "MGET") == 0) {
        int idx = 1;
        char *k = strtok(NULL, " \t\r\n");
        if (!k) {
            printf("ERR wrong number of arguments for 'MGET'\n");
            return 1;
        }
        while (k) {
            const char *val = store_get(s, k);
            if (val) printf("%d) \"%s\"\n", idx++, val);
            else printf("%d) (nil)\n", idx++);
            k = strtok(NULL, " \t\r\n");
        }

    } else if (strcmp(cmd, "INCR") == 0 || strcmp(cmd, "DECR") == 0) {
        long long delta = (strcmp(cmd, "INCR") == 0) ? 1 : -1;
        char *key = strtok(NULL, " \t\r\n");
        if (!key) {
            printf("ERR wrong number of arguments for '%s'\n", cmd);
            return 1;
        }
        const char *existing = store_get(s, key);
        long long num = 0;
        if (existing && !parse_int64(existing, &num)) {
            printf("ERR value is not an integer or out of range\n");
            return 1;
        }
        num += delta;
        char buf[32];
        snprintf(buf, sizeof(buf), "%lld", num);
        store_set(s, key, buf);
        printf("(integer) %lld\n", num);

    } else if (strcmp(cmd, "APPEND") == 0) {
        char *key = strtok(NULL, " \t\r\n");
        char *suffix = parse_rest_value();
        if (!key || !suffix) {
            printf("ERR wrong number of arguments for 'APPEND'\n");
            return 1;
        }
        const char *existing = store_get(s, key);
        if (!existing) {
            store_set(s, key, suffix);
            printf("(integer) %zu\n", strlen(suffix));
        } else {
            size_t len1 = strlen(existing);
            size_t len2 = strlen(suffix);
            char *combined = malloc(len1 + len2 + 1);
            memcpy(combined, existing, len1);
            memcpy(combined + len1, suffix, len2 + 1);
            store_set(s, key, combined);
            free(combined);
            printf("(integer) %zu\n", len1 + len2);
        }

    } else if (strcmp(cmd, "STRLEN") == 0) {
        char *key = strtok(NULL, " \t\r\n");
        if (!key) {
            printf("ERR wrong number of arguments for 'STRLEN'\n");
            return 1;
        }
        const char *val = store_get(s, key);
        printf("(integer) %zu\n", val ? strlen(val) : 0);

    } else if (strcmp(cmd, "KEYS") == 0) {
        size_t n = 1;
        for (size_t i = 0; i < s->size; i++) {
            for (Entry *e = s->buckets[i]; e != NULL; e = e->next) {
                printf("%zu) \"%s\"\n", n++, e->key);
            }
        }
        if (n == 1) printf("(empty list)\n");

    } else if (strcmp(cmd, "DBSIZE") == 0) {
        printf("(integer) %zu\n", s->count);

    } else if (strcmp(cmd, "FLUSHDB") == 0) {
        store_flush(s);
        printf("OK\n");

    } else if (strcmp(cmd, "INFO") == 0) {
        size_t used_buckets = 0;
        size_t max_chain = 0;
        for (size_t i = 0; i < s->size; i++) {
            if (s->buckets[i]) {
                used_buckets++;
                size_t chain = 0;
                for (Entry *e = s->buckets[i]; e != NULL; e = e->next) chain++;
                if (chain > max_chain) max_chain = chain;
            }
        }
        printf("table:        %s\n"
               "bucket_size:  %zu\n"
               "keys_stored:  %zu\n"
               "used_buckets: %zu\n"
               "max_chain:    %zu\n"
               "load_factor:  %.2f\n",
               s->name, s->size, s->count, used_buckets, max_chain,
               (double)s->count / (double)s->size);

    } else {
        printf("ERR unknown command '%s' (type HELP for commands)\n", cmd);
    }

    return 1;
}
int execute_resp(DBRegistry *reg, int argc, char **argv, RespBuf *out, int *should_close) {
    if (should_close) *should_close = 0;
    if (argc <= 0 || !argv || !argv[0]) return 0;

    char *cmd = dup_str(argv[0]);
    if (!cmd) return resp_write_error(out, "out of memory");
    str_upper(cmd);

    Store *s = reg->active;
    int rc = 0;

    if (strcmp(cmd, "QUIT") == 0) {
        if (should_close) *should_close = 1;
        rc = resp_write_simple(out, "OK");
    } else if (strcmp(cmd, "PING") == 0) {
        if (argc == 2) rc = resp_write_bulk(out, argv[1]);
        else rc = resp_write_simple(out, "PONG");
    } else if (strcmp(cmd, "COMMAND") == 0) {
        rc = resp_write_array_hdr(out, 0);
    } else if (strcmp(cmd, "CREATE") == 0) {
        if (argc != 3) {
            rc = resp_write_error(out, "usage: CREATE <table_name> <bucket_size>");
        } else {
            char *end = NULL;
            errno = 0;
            unsigned long long sz = strtoull(argv[2], &end, 10);
            if (errno != 0 || end == argv[2] || *end != '\0' || sz == 0 || sz > MAX_TABLE_SIZE) {
                rc = resp_write_error(out, "invalid bucket size");
            } else if (registry_find(reg, argv[1])) {
                rc = resp_write_error(out, "table already exists");
            } else {
                Store *created = store_create(argv[1], (size_t)sz);
                if (!created) {
                    rc = resp_write_error(out, "out of memory");
                } else {
                    registry_add(reg, created);
                    rc = resp_write_simple(out, "OK");
                }
            }
        }
    } else if (strcmp(cmd, "USE") == 0) {
        if (argc != 2) {
            rc = resp_write_error(out, "usage: USE <table_name>");
        } else {
            Store *target = registry_find(reg, argv[1]);
            if (!target) rc = resp_write_error(out, "no such table");
            else {
                reg->active = target;
                rc = resp_write_simple(out, "OK");
            }
        }
    } else if (strcmp(cmd, "DROP") == 0) {
        if (argc != 2) {
            rc = resp_write_error(out, "usage: DROP <table_name>");
        } else if (strcmp(argv[1], "default") == 0) {
            rc = resp_write_error(out, "cannot drop 'default' table");
        } else if (registry_drop(reg, argv[1])) {
            rc = resp_write_simple(out, "OK");
        } else {
            rc = resp_write_error(out, "no such table");
        }
    } else if (strcmp(cmd, "SET") == 0) {
        if (argc < 3) {
            rc = resp_write_error(out, "wrong number of arguments for 'set' command");
        } else {
            store_set(s, argv[1], argv[2]);
            rc = resp_write_simple(out, "OK");
        }
    } else if (strcmp(cmd, "GET") == 0) {
        if (argc != 2) {
            rc = resp_write_error(out, "wrong number of arguments for 'get' command");
        } else {
            const char *val = store_get(s, argv[1]);
            rc = val ? resp_write_bulk(out, val) : resp_write_null(out);
        }
    } else if (strcmp(cmd, "DEL") == 0) {
        if (argc < 2) {
            rc = resp_write_error(out, "wrong number of arguments for 'del' command");
        } else {
            long long deleted = 0;
            for (int i = 1; i < argc; i++) deleted += store_del(s, argv[i]);
            rc = resp_write_integer(out, deleted);
        }
    } else if (strcmp(cmd, "EXISTS") == 0) {
        if (argc < 2) {
            rc = resp_write_error(out, "wrong number of arguments for 'exists' command");
        } else {
            long long found = 0;
            for (int i = 1; i < argc; i++) {
                if (store_get(s, argv[i]) != NULL) found++;
            }
            rc = resp_write_integer(out, found);
        }
    } else if (strcmp(cmd, "MSET") == 0) {
        if (argc < 3 || (argc - 1) % 2 != 0) {
            rc = resp_write_error(out, "wrong number of arguments for 'mset' command");
        } else {
            for (int i = 1; i + 1 < argc; i += 2) {
                store_set(s, argv[i], argv[i + 1]);
            }
            rc = resp_write_simple(out, "OK");
        }
    } else if (strcmp(cmd, "MGET") == 0) {
        if (argc < 2) {
            rc = resp_write_error(out, "wrong number of arguments for 'mget' command");
        } else {
            rc = resp_write_array_hdr(out, argc - 1);
            for (int i = 1; i < argc && rc == 0; i++) {
                const char *val = store_get(s, argv[i]);
                rc = val ? resp_write_bulk(out, val) : resp_write_null(out);
            }
        }
    } else if (strcmp(cmd, "INCR") == 0 || strcmp(cmd, "DECR") == 0) {
        if (argc != 2) {
            rc = resp_write_error(out, "wrong number of arguments");
        } else {
            long long delta = (strcmp(cmd, "INCR") == 0) ? 1 : -1;
            const char *existing = store_get(s, argv[1]);
            long long num = 0;
            if (existing && !parse_int64(existing, &num)) {
                rc = resp_write_error(out, "value is not an integer or out of range");
            } else {
                num += delta;
                char buf[32];
                snprintf(buf, sizeof(buf), "%lld", num);
                store_set(s, argv[1], buf);
                rc = resp_write_integer(out, num);
            }
        }
    } else if (strcmp(cmd, "APPEND") == 0) {
        if (argc != 3) {
            rc = resp_write_error(out, "wrong number of arguments for 'append' command");
        } else {
            const char *existing = store_get(s, argv[1]);
            if (!existing) {
                store_set(s, argv[1], argv[2]);
                rc = resp_write_integer(out, (long long)strlen(argv[2]));
            } else {
                size_t l1 = strlen(existing), l2 = strlen(argv[2]);
                char *comb = malloc(l1 + l2 + 1);
                if (!comb) {
                    rc = resp_write_error(out, "out of memory");
                } else {
                    memcpy(comb, existing, l1);
                    memcpy(comb + l1, argv[2], l2 + 1);
                    store_set(s, argv[1], comb);
                    free(comb);
                    rc = resp_write_integer(out, (long long)(l1 + l2));
                }
            }
        }
    } else if (strcmp(cmd, "STRLEN") == 0) {
        if (argc != 2) {
            rc = resp_write_error(out, "wrong number of arguments for 'strlen' command");
        } else {
            const char *val = store_get(s, argv[1]);
            rc = resp_write_integer(out, val ? (long long)strlen(val) : 0);
        }
    } else if (strcmp(cmd, "DBSIZE") == 0) {
        rc = resp_write_integer(out, (long long)s->count);
    } else if (strcmp(cmd, "FLUSHDB") == 0) {
        store_flush(s);
        rc = resp_write_simple(out, "OK");
    } else if (strcmp(cmd, "KEYS") == 0) {
        size_t total = s->count;
        rc = resp_write_array_hdr(out, (int)total);
        for (size_t i = 0; i < s->size && rc == 0; i++) {
            for (Entry *e = s->buckets[i]; e != NULL && rc == 0; e = e->next) {
                rc = resp_write_bulk(out, e->key);
            }
        }
    } else {
        char msg[128];
        snprintf(msg, sizeof(msg), "unknown command '%s'", cmd);
        rc = resp_write_error(out, msg);
    }

    free(cmd);
    return rc;
}
