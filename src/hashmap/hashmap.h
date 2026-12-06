#ifndef HASHMAP_H
#define HASHMAP_H
#include "../parse-resp/parse_resp.h"

// expiry_ms is an absolute Unix timestamp in ms, 0 means no expiry
char* kv_set(const char *key, const char *value, set_cmd_argv set_argv);
// returns a malloc'd copy, or NULL if missing or expired (caller frees)
char *kv_get(const char *key);
void kv_remove(const char *key);
// current Unix time in ms, -1 on error
long long kv_now_ms(void);

#endif
