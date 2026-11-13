#include "hashmap/hashmap.h"
#include "parse_resp.h"
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define NUM_THREADS 10

int handle_input(char *buffer, int client_fd, int buffer_size) {
  memset(buffer, 0, 1024);

  // when client disconnects, OS sends disconnect signal recieved in recv, and
  // sets bytes_read to 0
  ssize_t bytes_read = recv(client_fd, buffer, buffer_size, 0);
  if (bytes_read <= 0)
    return 0;

  buffer[bytes_read] = '\0';
  char *output = parse_resp(buffer, buffer_size);
  printf("OUTPUT: %s\n", output);
  send(client_fd, output, strlen(output), 0);
  free(output);
  return 1;
}

int server_fd;

void *handle_conn(void *arg) {
  long thread_id = (long)arg;
  struct sockaddr_in client_addr;
  socklen_t client_addr_len = sizeof(client_addr);

  while (1) {
    int client_fd =
        accept(server_fd, (struct sockaddr *)&client_addr, &client_addr_len);

    if (client_fd == -1) {
      printf("[Thread %ld] Accept failed: %s\n", thread_id, strerror(errno));
      break;
    }

    printf("[Thread %ld] Accepted a new client connection on FD %d\n",
           thread_id, client_fd);

    char buffer[1024];
    while (1) {
      int status = handle_input(buffer, client_fd, 1023);
      if (status <= 0) {
        printf("[Thread %ld] Client on FD %d disconnected.\n", thread_id,
               client_fd);
        break;
      }
    }
    close(client_fd);
  }

  pthread_exit(NULL);
}

int init_server_socket() {
  server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd == -1) {
    printf("Socket creation failed: %s\n", strerror(errno));
    return -1;
  }

  int reuse = 1;
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) <
      0) {
    printf("SO_REUSEADDR failed: %s\n", strerror(errno));
    close(server_fd);
    return -1;
  }

  struct sockaddr_in serv_addr = {
      .sin_family = AF_INET,
      .sin_port = htons(6379),
      .sin_addr = {htonl(INADDR_ANY)},
  };

  if (bind(server_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) != 0) {
    printf("Bind failed: %s\n", strerror(errno));
    close(server_fd);
    return -1;
  }

  int connection_backlog = 10;
  if (listen(server_fd, connection_backlog) != 0) {
    printf("Listen failed: %s\n", strerror(errno));
    close(server_fd);
    return -1;
  }

  printf("Server successfully listening on port 6379...\n");
  return 0;
}

int init_threads() {
  pthread_t threads[NUM_THREADS];
  int result;

  for (long i = 0; i < NUM_THREADS; i++) {
    result = pthread_create(&threads[i], NULL, handle_conn, (void *)i);
    if (result != 0) {
      printf("Error creating thread %ld. Code: %d\n", i, result);
      return 1;
    }
  }

  for (int i = 0; i < NUM_THREADS; i++) {
    pthread_join(threads[i], NULL);
  }
  return 0;
}

int main() {
  setbuf(stdout, NULL);
  setbuf(stderr, NULL);

  printf("Logs from your program will appear here!\n");

  if (init_server_socket() != 0) {
    return 1;
  }
  init_threads();
  close(server_fd);
  return 0;
}
