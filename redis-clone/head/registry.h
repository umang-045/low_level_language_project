#ifndef REGISTRY_H
#define REGISTRY_H

#include "store.h"

typedef struct {
    Store *head;
    Store *active;
} DBRegistry;

int registry_init(DBRegistry *reg, size_t default_size);
Store *registry_find(DBRegistry *reg, const char *name);
void registry_add(DBRegistry *reg, Store *s);
int registry_drop(DBRegistry *reg, const char *name);
void registry_free_all(DBRegistry *reg);

#endif