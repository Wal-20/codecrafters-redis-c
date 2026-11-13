#include "hashmap.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define NUM_BUCKETS 1024

typedef struct entry {
  char *key;
  char *value;
  struct entry *next;
} entry;

static entry *buckets[NUM_BUCKETS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// djb2
static unsigned long hash(const char *s) {
  unsigned long h = 5381;
  while (*s)
    h = h * 33 + (unsigned char)*s++;
  return h % NUM_BUCKETS;
}

// Separate chaining
void kv_set(const char *key, const char *value) {
  unsigned long idx = hash(key);
  pthread_mutex_lock(&lock);

  for (entry *e = buckets[idx]; e; e = e->next) {
    if (strcmp(e->key, key) == 0) { // overwrite existing
      char *copy = strdup(value);
      if (copy) {
        free(e->value);
        e->value = copy;
      }
      pthread_mutex_unlock(&lock);
      return;
    }
  }

  entry *e = malloc(sizeof(entry)); // new entry at the head of the chain
  if (e) {
    e->key = strdup(key);
    e->value = strdup(value);
    e->next = buckets[idx];
    buckets[idx] = e;
  }
  pthread_mutex_unlock(&lock);
}

char *kv_get(const char *key) {
  unsigned long idx = hash(key);
  char *result = NULL;

  pthread_mutex_lock(&lock);
  for (entry *e = buckets[idx]; e; e = e->next) {
    if (strcmp(e->key, key) == 0) {
      result = strdup(e->value);
      break;
    }
  }
  pthread_mutex_unlock(&lock);
  return result;
}
