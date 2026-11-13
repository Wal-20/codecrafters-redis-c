#ifndef HASHMAP_H
#define HASHMAP_H

void kv_set(const char *key, const char *value);
char *kv_get(const char *key); // returns a malloc'd copy, or NULL if missing
                               // (caller frees)

#endif
