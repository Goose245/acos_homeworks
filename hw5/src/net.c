#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

void fail(const char *operation) {
    perror(operation);
    exit(EXIT_FAILURE);
}

int number(const char *text, int low, int high) {
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno || end == text || *end || value < low || value > high) {
        fprintf(stderr, "Параметр %s вне диапазона [%d, %d]\n", text, low, high);
        exit(EXIT_FAILURE);
    }
    return (int)value;
}

int open_udp(const char *ip, const char *port, int server) {
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)number(port, 1, 65535));
    if (inet_pton(AF_INET, ip, &address.sin_addr) != 1) {
        fprintf(stderr, "Некорректный IPv4-адрес: %s\n", ip);
        exit(EXIT_FAILURE);
    }
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        fail("socket");
    }
    if (server) {
        if (bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
            fail("bind");
        }
    }
    else{
        if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
            fail("connect");
        }
    }

    return fd;
}

long long now_ms(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) < 0) {
        fail("clock_gettime");
    }
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void pause_ms(int duration) {
    struct timespec t = {
        duration / 1000,
        (duration % 1000) * 1000000L
    };
    while (nanosleep(&t, &t) < 0 && errno == EINTR) {
    }
}

void exchange(int fd, const char *request, char reply[PACKET]) {
    struct pollfd p = {fd, POLLIN, 0};
    long long deadline = now_ms() + 10000;
    while (now_ms() < deadline) {
        if (send(fd, request, strlen(request), 0) < 0 &&
            errno != ECONNREFUSED && errno != EINTR) {
            fail("send");
        }
        int ready = poll(&p, 1, 200);
        if (ready < 0 && errno != EINTR) {
            fail("poll");
        }
        if (ready > 0) {
            ssize_t n = recv(fd, reply, PACKET - 1, 0);

            if (n > 0) {
                reply[n] = '\0';
                return;
            }
        }
        pause_ms(20);
    }
    fprintf(stderr, "Сервер не ответил за 10 секунд\n");
    exit(EXIT_FAILURE);
}