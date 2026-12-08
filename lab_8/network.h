#ifndef NETWORK_H
#define NETWORK_H

#include <stdint.h>
#include <sys/types.h>
#include <zmq.h>

enum {
    READY,
    EXECUTE,
    ANSWER,
    BAD_INPUT,
    UNAVAILABLE,
    HEARTBIT,
    BEAT,
    LAST_MESSAGE
};

typedef struct {
    int type;
    pid_t pid;
    size_t route_size;
    size_t hop;
    uint64_t request;
    int64_t value;
} Packet;

/* The wire layout is Packet, an array of process IDs, and optional command text. */
void *open_router(void *context, const char *directory, pid_t pid);
void *open_dealer(void *context, const char *directory, pid_t parent);
int send_down(void *router, pid_t pid, zmq_msg_t *message);
int send_up(void *dealer, const Packet *packet);
int receive_packet(void *socket, int router, zmq_msg_t *message);
int read_header(zmq_msg_t *message, Packet *packet);
int64_t now_ms(void);
int parse_int(char **cursor, int *value);
int at_end(const char *text);

#endif
