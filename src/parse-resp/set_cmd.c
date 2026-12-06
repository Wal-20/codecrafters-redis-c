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
  if (now_ms < 0) return -1;

  return (
      is_ms ? now_ms + ttl_val :
      is_second ? now_ms + ttl_val * 1000 :
      is_ms_at ? ttl_val : ttl_val * 1000
  );
}

set_cmd_argv parse_set_args(resp_request* req, char **args, int arg_count, int *flags) {
  set_cmd_argv argv = {0};

  if (args == NULL || flags == NULL || arg_count < 3) {
      argv.error = "-ERR syntax error\r\n";
      return argv;
  }
  *flags = OBJ_NO_FLAGS;

  for (int i = 2; i < arg_count; ++i) {
    char *arg = args[i];
    if (arg == NULL) {
      argv.error = "-ERR syntax error\r\n";
      return argv;
    }

    if (strcasecmp(arg, "NX") == 0) {
      if (*flags & OBJ_SET_XX) {
        argv.error = "-ERR syntax error\r\n";
        return argv;
      }
      *flags |= OBJ_SET_NX;
      argv.not_exists = 1;
    } else if (strcasecmp(arg, "XX") == 0) {
      if (*flags & OBJ_SET_NX) {
        argv.error = "-ERR syntax error\r\n";
        return argv;
      }
      *flags |= OBJ_SET_XX;
      argv.exists = 1;

    } else if (strcasecmp(arg, "EX") == 0 ||
               strcasecmp(arg, "PX") == 0 ||
               strcasecmp(arg, "EXAT") == 0 ||
               strcasecmp(arg, "PXAT") == 0) {

      if (*flags & (OBJ_SET_EX | OBJ_SET_PX | OBJ_SET_EXAT | OBJ_SET_PXAT | OBJ_SET_KEEPTTL)) {
        argv.error = "-ERR syntax error\r\n";
        return argv;
      }
      if (i + 1 >= arg_count || args[i + 1] == NULL) {
        argv.error = "-ERR syntax error\r\n";
        return argv;
      }
      *flags |= strcasecmp(arg, "EX") == 0 ? OBJ_SET_EX :
                strcasecmp(arg, "PX") == 0 ? OBJ_SET_PX :
                strcasecmp(arg, "EXAT") == 0 ? OBJ_SET_EXAT : OBJ_SET_PXAT;

      argv.expiry_ms_timestamp = parse_expiry_ms_timestamp(arg, args[i + 1]);
      if (argv.expiry_ms_timestamp < 0) {
        argv.error = "-ERR invalid expire time in 'set' command\r\n";
        return argv;
      }
      ++i;
    } else if (strcasecmp(arg, "KEEPTTL") == 0) {
      if (*flags & (OBJ_SET_EX | OBJ_SET_PX | OBJ_SET_EXAT | OBJ_SET_PXAT | OBJ_SET_KEEPTTL)) {
        argv.error = "-ERR syntax error\r\n";
        return argv;
      }
      *flags |= OBJ_SET_KEEPTTL;
      argv.keep_ttl = 1;
    } else if (strcasecmp(arg, "GET") == 0) {
      if (*flags & OBJ_SET_GET) {
        argv.error = "-ERR syntax error\r\n";
        return argv;
      }
      *flags |= OBJ_SET_GET;
      argv.get = 1;

    } else {
      argv.error = "-ERR syntax error\r\n";
      return argv;
    }
  }
  return argv;
}
