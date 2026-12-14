#include "net.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc != 4) {
    fprintf(stderr, "barber SERVER_IP PORT ID\n");
    return 1;
  }
  int id = number(argv[3], 1, 64);
  int fd = open_udp(argv[1], argv[2], 0);
  int done = 0;
  setvbuf(stdout, NULL, _IOLBF, 0);
  printf("Парикмахер %d готов к работе\n", id);
  for (;;) {
    char request[64], reply[PACKET];
    snprintf(request, sizeof(request), "BARBER %d %d", id, done);
    exchange(fd, request, reply);
    if (strcmp(reply, "STOP") == 0) {
      break;
    }
    if (strncmp(reply, "ERROR", 5) == 0) {
      fprintf(stderr, "%s\n", reply);
      close(fd);
      return 1;
    }
    int previous, visitor, duration;
    if (sscanf(reply, "CUT %d %d %d", &previous, &visitor, &duration) == 3 && previous == done && visitor != done) {
      printf("Парикмахер %d стрижёт посетителя %d\n", id, visitor);
      pause_ms(duration);
      printf("Парикмахер %d закончил стрижку посетителя %d\n", id, visitor);
      done = visitor;
    }
    else{
      pause_ms(25);
    }
  }
  printf("Парикмахер %d завершил работу\n", id);
  close(fd);
  return 0;
}