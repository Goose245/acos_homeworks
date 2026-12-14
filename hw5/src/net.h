#ifndef NET_H
#define NET_H

#include <netinet/in.h>
#include <stddef.h>

enum { PACKET = 512 };

int number(const char *text, int low, int high);
int open_udp(const char *ip, const char *port, int server);
long long now_ms(void);
void pause_ms(int duration);
void exchange(int fd, const char *request, char reply[PACKET]);
void fail(const char *operation);

#endif