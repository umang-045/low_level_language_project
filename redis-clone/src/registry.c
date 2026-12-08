#include "../head/registry.h"
#include <string.h>

int registry_init(DBRegistry *reg, size_t default_size) {
    Store *default_store = store_create("default", default_size);
    if (!default_store) return 0;
    reg->head = default_store;
    reg->active = default_store;
    return 1;
}

Store *registry_find(DBRegistry *reg, const char *name) {
    for (Store *s = reg->head; s != NULL; s = s->next) {
        if (strcmp(s->name, name) == 0) return s;
    }
    return NULL;
}

void registry_add(DBRegistry *reg, Store *s) {
    s->next = reg->head;
    reg->head = s;
    reg->active = s;
}

int registry_drop(DBRegistry *reg, const char *name) {
    Store **curr = &reg->head;
    while (*curr) {
        Store *target = *curr;
        if (strcmp(target->name, name) == 0) {
            *curr = target->next;
            if (reg->active == target) {
                reg->active = registry_find(reg, "default");
            }
            store_destroy(target);
            return 1;
        }
        curr = &target->next;
    }
    return 0;
}

void registry_free_all(DBRegistry *reg) {
    Store *curr = reg->head;
    while (curr) {
        Store *next = curr->next;
        store_destroy(curr);
        curr = next;
    }
    reg->head = NULL;
    reg->active = NULL;
}