#include "parse_resp.h"
#include "hashmap/hashmap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define NULL_BULK_STR "$-1\r\n"
#define KEY_DELIM "\x1F"

enum resp_datatype parse_resp_datatype(char byte) {
  switch (byte) {
  case '+':
    return STR;
  case '-':
    return ERR;
  case ':':
    return INT;
  case '$':
    return BULK_STR;
  case '*':
    return ARR;
  case '_':
    return NULL_BYTE;
  case '#':
    return BOOL;
  case ',':
    return DOUBLE;
  default:
    return NULL_BYTE;
  }
}

void free_resp_request(resp_request *req) {
  if (!req)
    return;

  for (int i = 0; i < req->arg_count; i++) {
    free(req->args[i]);
  }

  free(req->args);
  req->args = NULL;
  req->arg_count = 0;
}

enum resp_command parse_resp_command(const char *str) {
  if (!str) {
    return UNKNOWN;
  }
  if (strcasecmp(str, "PING") == 0) {
    return PING;
  } else if (strcasecmp(str, "ECHO") == 0) {
    return ECHO;
  } else if (strcasecmp(str, "SET") == 0) {
    return SET;
  } else if (strcasecmp(str, "GET") == 0) {
    return GET;
  }
  return UNKNOWN;
}

// Helper to parse multi-digit numbers (e.g., "12\r\n" -> 12)
int parse_int(const char *buffer, int buf_size, int *currIdx) {
  int val = 0;
  int idx = *currIdx;
  while (idx < buf_size && buffer[idx] >= '0' && buffer[idx] <= '9') {
    val = (val * 10) + (buffer[idx] - '0');
    idx++;
  }
  *currIdx = idx;
  return val;
}

int skip_crlf(const char *buffer, int buf_size, int currIdx) {
  while (currIdx < buf_size &&
         (buffer[currIdx] == '\n' || buffer[currIdx] == '\r')) {
    currIdx++;
  }
  return currIdx;
}

// Returns the absolute expiry (Unix ms) for "PX|EX <ttl>", or -1 on error.
long long parse_expiry_ms(const char *ttl_format, const char *ttl) {
  // PX is ms | EX is second
  // strcasecmp returns 0 if the strings match (ignoring case)
  int is_ms = strcasecmp(ttl_format, "PX") == 0;
  int is_second = strcasecmp(ttl_format, "EX") == 0;
  if (!is_second && !is_ms) {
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
  return now_ms + (is_ms ? ttl_val : ttl_val * 1000);
}

void encode_resp_bulkstr(char *inp, char **output) {
  int to_append_buf_size =
      snprintf(NULL, 0, "$%zu\r\n%s\r\n", strlen(inp), inp);
  if (to_append_buf_size < 0)
    *output = NULL;

  *output = malloc(to_append_buf_size + 1);
  if (*output == NULL) {
    *output = NULL;
  }
  snprintf(*output, to_append_buf_size + 1, "$%zu\r\n%s\r\n", strlen(inp), inp);
}

int parse_resp_bulkstr(const char *buffer, int buf_size, int currIdx,
                       resp_request *req, char **output) {
  int len = parse_int(buffer, buf_size, &currIdx);
  currIdx = skip_crlf(buffer, buf_size, currIdx);

  if (currIdx + len > buf_size) {
    return -1;
  }

  char *inp = malloc(len + 1);
  if (!inp) {
    return -1;
  }

  for (int i = 0; i < len; ++i) {
    inp[i] = buffer[currIdx++];
  }
  inp[len] = '\0';

  currIdx = skip_crlf(buffer, buf_size, currIdx);

  enum resp_command cmd = parse_resp_command(inp);
  printf("INP: %s\n", inp);
  if (cmd != UNKNOWN && req->cmd == UNKNOWN) {
    free_resp_request(req);
    req->cmd = cmd;
    free(inp);
  } else {
    // add arg
    char **temp = realloc(req->args, (req->arg_count + 1) * sizeof(char *));
    if (!temp) {
      free(inp);
      return -1;
    }
    req->args = temp;
    req->args[req->arg_count] = inp;
    req->arg_count++;
  }
  return currIdx;
}

int parse_resp_array(const char *buffer, int buf_size, int currIdx,
                     resp_request *req, char **output) {
  int len = parse_int(buffer, buf_size, &currIdx);
  if (len < 1) {
    return currIdx;
  }

  for (int i = 0; i < len; ++i) {
    currIdx = skip_crlf(buffer, buf_size, currIdx);

    if (currIdx < buf_size &&
        parse_resp_datatype(buffer[currIdx]) == BULK_STR) {
      currIdx++;
      currIdx = parse_resp_bulkstr(buffer, buf_size, currIdx, req, output);
      if (currIdx < 0) {
        return -1;
      }
    }
  }
  if (req->cmd == PING && req->arg_count == 0) {
    *output = strdup("+PONG\r\n");

  } else if (req->cmd == ECHO && req->arg_count == 1) {
    char *arg = req->args[req->arg_count - 1];
    encode_resp_bulkstr(arg, output);
    if (*output == NULL)
      return -1;

  } else if (req->cmd == SET) {

    if (req->arg_count < 2) {
      *output = strdup("-ERR not enough arguments\r\n");
    } else if (req->arg_count == 2) {
      kv_set(req->args[0], req->args[1], 0);
      *output = strdup("+OK\r\n");
    } else if (req->arg_count >= 4) {
      // should be a forloop to determine what the actual args are
      long long expiry_ms = parse_expiry_ms(req->args[2], req->args[3]);
      if (expiry_ms < 0) {
        *output = strdup("-ERR syntax error\r\n");
      } else {
        kv_set(req->args[0], req->args[1], expiry_ms);
        *output = strdup("+OK\r\n");
      }
    }
  } else if (req->cmd == GET && req->arg_count == 1) {
    char *k = req->args[0];
    char *v = kv_get(k);
    if (v == NULL) {
      // can be null if k is expired also
      *output = strdup(NULL_BULK_STR);
    } else {
      // kv_get returns a copy of the value, in it strdup mallocs a copy, so we
      // free it here
      encode_resp_bulkstr(v, output);
      free(v);
    }
    if (*output == NULL)
      return -1;
  }
  return currIdx;
}

char *parse_resp(const char *buffer, int buf_size) {
  resp_request req = {UNKNOWN, 0, NULL};
  int currIdx = 0;
  char *output = NULL;

  while (currIdx < buf_size) {
    if (buffer[currIdx] == '\n' || buffer[currIdx] == '\r') {
      currIdx++;
      continue;
    }

    if (parse_resp_datatype(buffer[currIdx]) == ARR) {
      currIdx++;
      currIdx = parse_resp_array(buffer, buf_size, currIdx, &req, &output);
      if (currIdx < 0) {
        break;
      }
    } else {
      currIdx++;
    }
  }

  free_resp_request(&req);
  return output;
}
