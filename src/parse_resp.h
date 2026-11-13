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

#endif
