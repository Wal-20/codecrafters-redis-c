#ifndef PARSE_RESP_H
#define PARSE_RESP_H

enum resp_datatype { STR, ERR, INT, BULK_STR, ARR, NULL_BYTE, BOOL, DOUBLE };

enum resp_command { PING, ECHO, SET, GET, UNKNOWN };

typedef struct {
  enum resp_command cmd;
  int arg_count;
  char **args;
} resp_request;

char *parse_resp(const char *buffer, int buf_size);
void free_resp_request(resp_request *req);

typedef struct set_cmd_argv {
    long long expiry_ms_timestamp;
    int keep_ttl; // normally SET removes ttl on key if exists
    int not_exists; // only write if key doesn't exist
    int exists; // only write if key exists
    int get; // return old value before setting
    char* error;
} set_cmd_argv;

set_cmd_argv parse_set_args(resp_request *req, char **args, int arg_count, int *flags);

long long parse_expiry_ms_timestamp(const char *ttl_format, const char *ttl);

#endif
