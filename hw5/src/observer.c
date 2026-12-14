#include "net.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "observer SERVER_IP PORT\n");
    return 1;
  }
  int fd = open_udp(argv[1], argv[2], 0);
  int cursor = 0;
  setvbuf(stdout, NULL, _IOLBF, 0);
  for (;;) {
    char request[64], reply[PACKET];
    snprintf(request, sizeof(request), "WATCH %d", cursor);
    exchange(fd, request, reply);
    if (strcmp(reply, "STOP") == 0) {
      break;
    }
    if (strncmp(reply, "ERROR", 5) == 0) {
      fprintf(stderr, "%s\n", reply);
      close(fd);
      return 1;
    }
    int index, offset = 0;
    if (sscanf(reply, "EVENT %d %n", &index, &offset) == 1 && offset && index == cursor) {
      printf("%04d %s\n", cursor + 1, reply + offset);
      ++cursor;
    }
    else{
      pause_ms(50);
    }
  }
  close(fd);
  return 0;
}