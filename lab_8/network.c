#include "network.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int endpoint(char *text, size_t size, const char *directory, pid_t pid)
{
    int length = snprintf(text, size, "ipc://%s/%ld", directory, (long)pid);
    if (length < 0 || (size_t)length >= size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return 0;
}

static int tune_socket(void *socket)
{
    int zero = 0, timeout = 40;
    if (zmq_setsockopt(socket, ZMQ_LINGER, &zero, sizeof zero) == -1)
        return -1;
    return zmq_setsockopt(socket, ZMQ_SNDTIMEO, &timeout, sizeof timeout);
}

void *open_router(void *context, const char *directory, pid_t pid)
{
    char address[108];
    if (endpoint(address, sizeof address, directory, pid) == -1)
        return NULL;
    void *socket = zmq_socket(context, ZMQ_ROUTER);
    if (socket == NULL)
        return NULL;

    int on = 1;
    if (tune_socket(socket) == 0 &&
        zmq_setsockopt(socket, ZMQ_ROUTER_MANDATORY, &on, sizeof on) == 0 &&
        zmq_bind(socket, address) == 0)
        return socket;

    perror("bind ROUTER");
    zmq_close(socket);
    return NULL;
}

void *open_dealer(void *context, const char *directory, pid_t parent)
{
    char address[108];
    if (endpoint(address, sizeof address, directory, parent) == -1)
        return NULL;
    void *socket = zmq_socket(context, ZMQ_DEALER);
    if (socket == NULL)
        return NULL;

    char identity[32];
    int length = snprintf(identity, sizeof identity, "%ld", (long)getpid());
    int on = 1;
    if (tune_socket(socket) == 0 &&
        zmq_setsockopt(socket, ZMQ_IMMEDIATE, &on, sizeof on) == 0 &&
        zmq_setsockopt(socket, ZMQ_ROUTING_ID, identity, (size_t)length) == 0 &&
        zmq_connect(socket, address) == 0)
        return socket;

    perror("connect DEALER");
    zmq_close(socket);
    return NULL;
}

int send_down(void *router, pid_t pid, zmq_msg_t *message)
{
    char identity[32];
    int length = snprintf(identity, sizeof identity, "%ld", (long)pid);
    if (zmq_send(router, identity, (size_t)length, ZMQ_SNDMORE) == -1)
        return -1;
    return zmq_msg_send(message, router, 0) == -1 ? -1 : 0;
}

int send_up(void *dealer, const Packet *packet)
{
    return zmq_send(dealer, packet, sizeof *packet, 0) == -1 ? -1 : 0;
}

int receive_packet(void *socket, int router, zmq_msg_t *message)
{
    if (zmq_msg_init(message) == -1)
        return -1;
    if (router) {
        if (zmq_msg_recv(message, socket, ZMQ_DONTWAIT) == -1 ||
            !zmq_msg_more(message)) {
            zmq_msg_close(message);
            return -1;
        }
    }

    if (zmq_msg_recv(message, socket, ZMQ_DONTWAIT) == -1) {
        zmq_msg_close(message);
        return -1;
    }
    return 0;
}

int read_header(zmq_msg_t *message, Packet *packet)
{
    size_t size = zmq_msg_size(message);
    if (size < sizeof *packet)
        return -1;

    /* ZeroMQ message storage is a byte buffer and may be unaligned. */
    memcpy(packet, zmq_msg_data(message), sizeof *packet);
    if (packet->route_size > (size - sizeof *packet) / sizeof(pid_t) ||
        packet->hop > packet->route_size ||
        packet->type < READY || packet->type >= LAST_MESSAGE)
        return -1;
    return 0;
}

int64_t now_ms(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time) == -1) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (int64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

int parse_int(char **cursor, int *value)
{
    char *end;
    errno = 0;
    long parsed = strtol(*cursor, &end, 10);
    if (errno || end == *cursor || parsed < INT_MIN || parsed > INT_MAX ||
        (*end && !isspace((unsigned char)*end)))
        return -1;
    *cursor = end;
    *value = (int)parsed;
    return 0;
}

int at_end(const char *text)
{
    while (isspace((unsigned char)*text))
        ++text;
    return *text == '\0';
}
