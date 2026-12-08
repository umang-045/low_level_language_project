#ifndef STORE_H
#define STORE_H

#include <stddef.h>

#define DEFAULT_TABLE_SIZE 1024
#define MAX_TABLE_SIZE     10000000

typedef struct Entry {
    char *key;
    char *val;
    struct Entry *next;
} Entry;

typedef struct Store {
    char *name;
    size_t size;        // Custom number of buckets
    size_t count;       // Total keys currently stored
    Entry **buckets;    // Dynamically allocated array of Entry* pointers
    struct Store *next; // Next table in the registry
} Store;

Store *store_create(const char *name, size_t size);
void store_flush(Store *s);
void store_destroy(Store *s);

void store_set(Store *s, const char *key, const char *val);
const char *store_get(const Store *s, const char *key);
int store_del(Store *s, const char *key);

#endif