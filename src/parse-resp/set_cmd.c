#include "../hashmap/hashmap.h"
#include "parse_resp.h"
#include <stdlib.h>
#include <strings.h>
#define OBJ_NO_FLAGS 0
#define OBJ_SET_NX (1 << 0)
#define OBJ_SET_XX (1 << 1)
#define OBJ_SET_EX (1 << 2)
#define OBJ_SET_PX (1 << 3)
#define OBJ_SET_KEEPTTL (1 << 4)
#define OBJ_SET_GET (1 << 5)
#define OBJ_SET_EXAT (1 << 6)
#define OBJ_SET_PXAT (1 << 7)

// Returns the absolute expiry (Unix ms) for "PX|EX <ttl>", or -1 on error.
long long parse_expiry_ms_timestamp(const char *ttl_format, const char *ttl) {
  // PX is ms | EX is second
  // strcasecmp returns 0 if the strings match (ignoring case)
  int is_ms = strcasecmp(ttl_format, "PX") == 0;
  int is_second = strcasecmp(ttl_format, "EX") == 0;
  int is_ms_at = strcasecmp(ttl_format, "PXAT") == 0;
  int is_second_at = strcasecmp(ttl_format, "EXAT") == 0;
  if (!is_second && !is_ms && !is_ms_at && !is_second_at) {
    return -1;
  }

  char *end;
  long long ttl_val = strtoll(ttl, &end, 10);
  if (end == ttl || *end != '\0' || ttl_val <= 0) {
    return -1;
  }

  // use ms internally so PX keeps its precision
  long long now_ms = kv_now_ms();
  if (now_ms < 0) {
    return -1;
  }
  return (
      is_ms ? now_ms + ttl_val :
      is_second ? now_ms + ttl_val * 1000 :
      is_ms_at ? ttl_val : ttl_val * 1000
  );
}

set_cmd_argv parse_set_args(resp_request* req, char **args, int arg_count, int *flags) {
  set_cmd_argv argv = {0}; // all args are 0 (not provided by default)
  if (args == NULL || flags == NULL) return argv;
  for (int i = 2; i < arg_count; ++i) {
    char *arg = args[i];
    if (arg == NULL)
      continue;

    if (strcasecmp(arg, "NX") == 0) {
      *flags |= OBJ_SET_NX;
    } else if (strcasecmp(arg, "XX") == 0) {
      *flags |= OBJ_SET_XX;
    } else if (strcasecmp(arg, "EX") == 0) {
      *flags |= OBJ_SET_EX;
      argv.expiry_ms_timestamp = parse_expiry_ms_timestamp("EX", args[i + 1]);
      if (i + 1 < arg_count) ++i;
    } else if (strcasecmp(arg, "PX") == 0) {
      *flags |= OBJ_SET_PX;
      argv.expiry_ms_timestamp = parse_expiry_ms_timestamp("PX", args[i + 1]);
      if (argv.expiry_ms_timestamp < 0) {
        argv.error = "-ERR syntax error\r\n";
      }
      if (i + 1 < arg_count) ++i;
    } else if (strcasecmp(arg, "KEEPTTL") == 0) {
      *flags |= OBJ_SET_KEEPTTL;
      argv.keep_ttl = 1;
    } else if (strcasecmp(arg, "GET") == 0) {
      *flags |= OBJ_SET_GET;
      argv.get = 1;
    } else if (strcasecmp(arg, "EXAT") == 0) {
      *flags |= OBJ_SET_EXAT;
      argv.expiry_ms_timestamp = parse_expiry_ms_timestamp("EXAT", args[i + 1]);
      if (argv.expiry_ms_timestamp < 0) {
        argv.error = "-ERR syntax error\r\n";
      }
      if (i + 1 < arg_count) ++i;
    } else if (strcasecmp(arg, "PXAT") == 0) {
      *flags |= OBJ_SET_PXAT;
      argv.expiry_ms_timestamp = parse_expiry_ms_timestamp("PXAT", args[i + 1]);
      if (argv.expiry_ms_timestamp < 0) {
        argv.error = "-ERR syntax error\r\n";
      }
      if (i + 1 < arg_count) ++i;
    }
  }
  return argv;
}
