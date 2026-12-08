#include "../head/store.h"
#include "../head/util.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// 32-bit FNV-1a hash mapped to [0, table_size - 1]
static size_t hash_key(const char *key, size_t table_size) {
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)key; *p; p++) {
        hash ^= *p;
        hash *= 16777619u;
    }
    return (size_t)hash % table_size;
}

Store *store_create(const char *name, size_t size) {
    Store *s = malloc(sizeof(Store));
    if (!s) return NULL;
    s->name = dup_str(name);
    s->size = size;
    s->count = 0;
    s->buckets = calloc(size, sizeof(Entry *));
    s->next = NULL;
    if (!s->name || !s->buckets) {
        free(s->name);
        free(s->buckets);
        free(s);
        return NULL;
    }
    return s;
}

void store_flush(Store *s) {
    for (size_t i = 0; i < s->size; i++) {
        Entry *curr = s->buckets[i];
        while (curr) {
            Entry *next = curr->next;
            free(curr->key);
            free(curr->val);
            free(curr);
            curr = next;
        }
        s->buckets[i] = NULL;
    }
    s->count = 0;
}

void store_destroy(Store *s) {
    if (!s) return;
    store_flush(s);
    free(s->buckets);
    free(s->name);
    free(s);
}

void store_set(Store *s, const char *key, const char *val) {
    size_t idx = hash_key(key, s->size);
    for (Entry *e = s->buckets[idx]; e != NULL; e = e->next) {
        if (strcmp(e->key, key) == 0) {
            free(e->val);
            e->val = dup_str(val);
            return;
        }
    }
    Entry *entry = malloc(sizeof(Entry));
    entry->key = dup_str(key);
    entry->val = dup_str(val);
    entry->next = s->buckets[idx];
    s->buckets[idx] = entry;
    s->count++;
}

const char *store_get(const Store *s, const char *key) {
    size_t idx = hash_key(key, s->size);
    for (Entry *e = s->buckets[idx]; e != NULL; e = e->next) {
        if (strcmp(e->key, key) == 0) {
            return e->val;
        }
    }
    return NULL;
}

int store_del(Store *s, const char *key) {
    size_t idx = hash_key(key, s->size);
    Entry **curr = &s->buckets[idx];
    while (*curr) {
        Entry *entry = *curr;
        if (strcmp(entry->key, key) == 0) {
            *curr = entry->next;
            free(entry->key);
            free(entry->val);
            free(entry);
            s->count--;
            return 1;
        }
        curr = &entry->next;
    }
    return 0;
}