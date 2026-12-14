#include "net.h"
#include <errno.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum { MAX_BARBERS = 64, MAX_VISITORS = 10000, LINE = 320 };

typedef struct {
    int online;
    struct sockaddr_in peer;
    int visitor;
    int duration;
    int started;
} Barber;

static Barber staff[MAX_BARBERS];
static int queue[MAX_VISITORS];
static int first, waiting, arrived, served, lost, online;
static int barbers, chairs, visitors;
static int gap_min, gap_max, cut_min, cut_max, day, lifo;
static int opened, closed, finished;
static long long opening, next_arrival, last_activity;
static char (*history)[LINE];
static int records;

static const char *event(const char *format, ...) {
    char *line = history[records++];
    int prefix = snprintf(line, LINE, "[%lld мс] ", now_ms() - opening);
    va_list args;
    va_start(args, format);
    vsnprintf(line + prefix, LINE - (size_t)prefix, format, args);
    va_end(args);
    return line;
}

static int between(int low, int high) {
    return low + rand() % (high - low + 1);
}

static void invite(int index, int visitor) {
    Barber *b = &staff[index];
    b->visitor = visitor;
    b->duration = between(cut_min, cut_max);
    b->started = 0;
    event("Парикмахер %d приглашает посетителя %d в кресло",
          index + 1, visitor);
}

static void arrive(void) {
    int visitor = ++arrived;
    puts(event("Пришёл посетитель %d", visitor));
    for (int i = 0; i < barbers; ++i) {
        if (staff[i].visitor == 0) {
            event("Парикмахер %d проснулся", i + 1);
            invite(i, visitor);
            return;
        }
    }
    if (waiting < chairs) {
        queue[first + waiting++] = visitor;
        puts(event("Посетитель %d занял стул. Ожидают %d из %d", visitor, waiting, chairs));
    }
    else{
        ++lost;
        puts(event("Посетитель %d ушёл без стрижки. Свободных стульев нет", visitor));
    }
}

static void complete(int index) {
    Barber *b = &staff[index];
    event("Парикмахер %d закончил стрижку посетителя %d", index + 1, b->visitor);
    event("Посетитель %d освободил кресло и ушёл", b->visitor);
    ++served;
    b->visitor = 0;
    if (waiting > 0) {
        int position;
        if (lifo) {
            position = first + waiting - 1;
        }
        else{
            position = first++;
        }
        --waiting;
        invite(index, queue[position]);
    }
    else{
        event("Парикмахер %d заснул", index + 1);
    }
}

static void advance(long long now) {
    if (!opened || finished) {
        return;
    }
    while (!closed && arrived < visitors && next_arrival <= now && next_arrival < opening + day) {
        arrive();
        next_arrival += between(gap_min, gap_max);
    }
    if (!closed && (arrived == visitors || now >= opening + day)) {
        closed = 1;
        puts(event("Приём новых посетителей закончен"));
    }
    if (closed && served + lost == arrived) {
        finished = 1;
        last_activity = now;
        puts(event("Итог. Пришли %d, обслужены %d, ушли без места %d",
                   arrived, served, lost));
    }
}

static void worker(int id, int done, const struct sockaddr_in *peer, char *reply) {
    if (id < 1 || id > barbers) {
        strcpy(reply, "ERROR неверный номер парикмахера");
        return;
    }
    Barber *b = &staff[id - 1];
    if (!b->online) {
        b->peer = *peer;
        b->online = 1;
        ++online;
        printf("Зарегистрирован парикмахер %d\n", id);
        if (online == barbers) {
            opened = 1;
            opening = now_ms();
            next_arrival = opening;
            event("Парикмахерская открыта");
            for (int i = 1; i <= barbers; ++i) {
                event("Парикмахер %d спит", i);
            }
            advance(opening);
        }
    }
    if (peer->sin_port != b->peer.sin_port ||
        peer->sin_addr.s_addr != b->peer.sin_addr.s_addr) {
        strcpy(reply, "ERROR номер парикмахера уже занят");
        return;
    }
    if (b->visitor && b->started && done == b->visitor) {
        complete(id - 1);
        advance(now_ms());
    }
    if (finished) {
        strcpy(reply, "STOP");
    }
    else if (b->visitor) {
        if (!b->started) {
            b->started = 1;
            event("Парикмахер %d начал стрижку посетителя %d на %d мс", id, b->visitor, b->duration);
        }
        snprintf(reply, PACKET, "CUT %d %d %d", done, b->visitor, b->duration);
    }
    else{
        strcpy(reply, "WAIT");
    }
}

static void handle(const char *request, const struct sockaddr_in *peer, char *reply) {
    int id, done, cursor;
    if (sscanf(request, "BARBER %d %d", &id, &done) == 2) {
        worker(id, done, peer, reply);
    }
    else if (sscanf(request, "WATCH %d", &cursor) == 1 && cursor >= 0 && cursor <= records) {
        if (cursor < records) {
            snprintf(reply, PACKET, "EVENT %d %s", cursor, history[cursor]);
        }
        else{
            strcpy(reply, finished ? "STOP" : "WAIT");
        }
    }
    else{
        strcpy(reply, "ERROR неизвестный запрос");
    }
}

int main(int argc, char **argv) {
    if (argc != 12) {
        fprintf(stderr,
                "server IP PORT BARBERS CHAIRS VISITORS "
                "GAP_MIN GAP_MAX CUT_MIN CUT_MAX DAY fifo|lifo\n");
        return 1;
    }
    barbers = number(argv[3], 1, MAX_BARBERS);
    chairs = number(argv[4], 0, MAX_VISITORS);
    visitors = number(argv[5], 0, MAX_VISITORS);
    gap_min = number(argv[6], 0, 3600000);
    gap_max = number(argv[7], gap_min, 3600000);
    cut_min = number(argv[8], 1, 3600000);
    cut_max = number(argv[9], cut_min, 3600000);
    day = number(argv[10], 1, 86400000);
    lifo = strcmp(argv[11], "lifo") == 0;
    if (!lifo && strcmp(argv[11], "fifo") != 0) {
        fprintf(stderr, "Стратегия должна быть fifo или lifo\n");
        return 1;
    }
    history = calloc((size_t)(8 * visitors + barbers + 4), sizeof(*history));
    if (!history) {
        fail("calloc");
    }
    srand((unsigned)time(NULL));
    int fd = open_udp(argv[1], argv[2], 1);
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("Ожидаются парикмахеры с номерами от 1 до %d\n", barbers);
    struct pollfd p = {fd, POLLIN, 0};
    for (;;) {
        long long now = now_ms();
        advance(now);
        if (finished && now - last_activity >= 5000) {
            break;
        }
        int ready = poll(&p, 1, 20);
        if (ready < 0 && errno != EINTR) {
            fail("poll");
        }
        if (ready <= 0) {
            continue;
        }
        struct sockaddr_in peer;
        socklen_t size = sizeof(peer);
        char request[PACKET], reply[PACKET];
        ssize_t n = recvfrom(fd, request, sizeof(request) - 1, 0, (struct sockaddr *)&peer, &size);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            fail("recvfrom");
        }
        request[n] = '\0';
        last_activity = now_ms();
        advance(last_activity);
        handle(request, &peer, reply);
        if (sendto(fd, reply, strlen(reply), 0,
                   (struct sockaddr *)&peer, size) < 0) {
            perror("sendto");
        }
    }
    free(history);
    close(fd);
    return 0;
}