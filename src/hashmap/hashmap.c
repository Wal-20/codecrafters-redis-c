#include "hashmap.h"
#include "../parse-resp/parse_resp.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define NUM_BUCKETS 1024

typedef struct entry {
  char *key;
  char *value;
  long long expiry_ms; // absolute Unix timestamp in ms, 0 = never expires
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

// Absolute timestamp in ms
long long kv_now_ms(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
    return -1;
  }
  return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

// Caller must hold the lock.
static int check_expired(long long expiry_ms) {
  if (expiry_ms == 0) {
    return 0;
  }
  long long now = kv_now_ms();
  if (now < 0) {
    return 0;
  }
  return now >= expiry_ms;
}

// Unlinks and frees *link's entry. Caller must hold the lock.
static void remove_entry(entry **link) {
  entry *e = *link;
  *link = e->next; // the head or the previous node now skips e
  free(e->key);
  free(e->value);
  free(e);
}

// Separate chaining
void kv_set(const char *key, const char *value, set_cmd_argv set_argv) {
  unsigned long idx = hash(key);
  pthread_mutex_lock(&lock);

  for (entry *e = buckets[idx]; e; e = e->next) {
    if (strcmp(e->key, key) == 0) { // overwrite existing
      char *copy = strdup(value);
      if (copy) {
        free(e->value);
        e->value = copy;
        e->expiry_ms = set_argv.expiry_ms_timestamp;
      }
      pthread_mutex_unlock(&lock);
      return;
    }
  }

  entry *e = malloc(sizeof(entry)); // new entry at the head of the chain
  if (e) {
    e->key = strdup(key);
    e->value = strdup(value);
    e->expiry_ms = set_argv.expiry_ms_timestamp;
    e->next = buckets[idx];
    buckets[idx] = e;
  }
  pthread_mutex_unlock(&lock);
}

void kv_remove(const char *key) {
  unsigned long idx = hash(key);
  pthread_mutex_lock(&lock);

  // points at whichever pointer references the current entry
  for (entry **link = &buckets[idx]; *link; link = &(*link)->next) {
    if (strcmp((*link)->key, key) == 0) {
      remove_entry(link);
      break;
    }
  }

  pthread_mutex_unlock(&lock);
}

char *kv_get(const char *key) {
  unsigned long idx = hash(key);
  char *result = NULL;

  pthread_mutex_lock(&lock);
  for (entry **link = &buckets[idx]; *link; link = &(*link)->next) {
    entry *e = *link;
    if (strcmp(e->key, key) == 0) {
      if (check_expired(e->expiry_ms)) {
        remove_entry(link);
      } else {
        // malloc a copy and not use the pointer itself because of thread
        // safety, other threads might free the pointer, preventing
        // use-after-free
        result = strdup(e->value);
      }
      break;
    }
  }
  pthread_mutex_unlock(&lock);
  return result;
}
