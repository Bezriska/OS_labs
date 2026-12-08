#include "network.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/prctl.h>
#include <signal.h>
#include <limits.h>

typedef struct Job {
    zmq_msg_t message;
    Packet packet;
    struct Job *next;
    char *cursor;
    int remaining;
    int64_t sum;
} Job;

typedef struct {
    Job *first;
    Job *last;
} Queue;

static void reply(void *dealer, const Packet *request, int type, int64_t value)
{
    Packet result = {
        .type = type, .pid = request->pid,
        .request = request->request, .value = value,
    };
    if (send_up(dealer, &result) == -1 && errno != EAGAIN)
        perror("send result");
}

static void enqueue(Queue *queue, void *dealer, zmq_msg_t *message, const Packet *packet)
{
    char *data = zmq_msg_data(message);
    size_t start = sizeof *packet + packet->route_size * sizeof(pid_t);
    char *text = data + start;
    size_t text_size = zmq_msg_size(message) - start;
    int count;
    if (text_size == 0 || text[text_size - 1] != '\0' ||
        parse_int(&text, &count) == -1 || count < 1 || count > 100000000) {
        reply(dealer, packet, BAD_INPUT, 0);
        return;
    }

    Job *job = calloc(1, sizeof *job);
    if (job == NULL) {
        perror("calloc");
        reply(dealer, packet, UNAVAILABLE, 0);
        return;
    }
    if (zmq_msg_init(&job->message) == -1) {
        perror("zmq_msg_init");
        free(job);
        reply(dealer, packet, UNAVAILABLE, 0);
        return;
    }
    size_t offset = (size_t)(text - data);
    if (zmq_msg_move(&job->message, message) == -1) {
        perror("zmq_msg_move");
        zmq_msg_close(&job->message);
        free(job);
        reply(dealer, packet, UNAVAILABLE, 0);
        return;
    }

    job->cursor = (char *)zmq_msg_data(&job->message) + offset;
    job->packet = *packet;
    job->remaining = count;
    if (queue->last != NULL)
        queue->last->next = job;
    else
        queue->first = job;
    queue->last = job;
}

static void pop(Queue *queue)
{
    Job *job = queue->first;
    queue->first = job->next;
    if (queue->first == NULL)
        queue->last = NULL;
    zmq_msg_close(&job->message);
    free(job);
}

static void work_on_sum(Queue *queue, void *dealer)
{
    Job *job = queue->first;
    if (job == NULL)
        return;

    /* Yield to the message loop between chunks. */
    int count = job->remaining < 4096 ? job->remaining : 4096;
    for (int i = 0; i < count; ++i) {
        int value;
        if (parse_int(&job->cursor, &value) == -1) {
            reply(dealer, &job->packet, BAD_INPUT, 0);
            pop(queue);
            return;
        }
        job->sum += value;
    }
    job->remaining -= count;
    if (job->remaining == 0) {
        int type = at_end(job->cursor) ? ANSWER : BAD_INPUT;
        reply(dealer, &job->packet, type, job->sum);
        pop(queue);
    }
}

typedef struct {
    int interval;
    int64_t next;
} Heartbeat;

static void beat(void *dealer, Heartbeat *heartbeat)
{
    int64_t now = now_ms();
    if (heartbeat->interval > 0 && now >= heartbeat->next) {
        Packet packet = {.type = BEAT, .pid = getpid(), .value = heartbeat->interval};
        if (send_up(dealer, &packet) == -1 && errno != EAGAIN)
            perror("send heartbeat");
        heartbeat->next = now_ms() + heartbeat->interval;
    }
}

static void relay_up(void *router, void *dealer)
{
    zmq_msg_t message;
    if (receive_packet(router, 1, &message) == -1) {
        perror("receive from child node");
        return;
    }
    Packet packet;
    if (read_header(&message, &packet) == 0 && zmq_msg_send(&message, dealer, 0) == -1 && errno != EAGAIN)
        perror("relay up");
    zmq_msg_close(&message);
}

static void handle_command(void *router, void *dealer,
                           Heartbeat *heartbeat,
                           Queue *queue)
{
    zmq_msg_t message;
    if (receive_packet(dealer, 0, &message) == -1) {
        perror("receive from parent node");
        return;
    }

    Packet packet;
    if (read_header(&message, &packet) == 0) {
        if (packet.hop < packet.route_size) {
            char *data = zmq_msg_data(&message);
            pid_t next;
            memcpy(&next, data + sizeof packet + packet.hop * sizeof next, sizeof next);
            ++packet.hop;
            memcpy(data, &packet, sizeof packet);
            if (send_down(router, next, &message) == -1)
                reply(dealer, &packet, UNAVAILABLE, 0);
        } else if (packet.pid == getpid()) {
            if (packet.type == EXECUTE)
                enqueue(queue, dealer, &message, &packet);
            else if (packet.type == HEARTBIT && packet.value > 0 && packet.value <= INT_MAX) {
                heartbeat->interval = (int)packet.value;
                heartbeat->next = now_ms();
            }
        }
    }
    zmq_msg_close(&message);
}

static int announce(void *dealer)
{
    Packet ready = {.type = READY, .pid = getpid()};
    int64_t deadline = now_ms() + 1800;
    do {
        if (send_up(dealer, &ready) == 0)
            return 0;
        if (errno != EAGAIN && errno != EINTR)
            break;
    } while (now_ms() < deadline);
    perror("announce worker");
    return -1;
}

static int run(void *dealer, void *router)
{
    zmq_pollitem_t items[] = {
        {.socket = router, .events = ZMQ_POLLIN},
        {.socket = dealer, .events = ZMQ_POLLIN},
    };
    Queue queue = {0};
    Heartbeat heartbeat = {0};

    for (;;) {
        long timeout = -1;
        if (heartbeat.interval > 0) {
            int64_t left = heartbeat.next - now_ms();
            timeout = left > 0 ? (long)left : 0;
        }
        if (queue.first != NULL)
            timeout = 0;
        if (zmq_poll(items, sizeof items / sizeof items[0], timeout) == -1) {
            if (errno == EINTR)
                continue;
            perror("poll worker");
            break;
        }
        if (items[0].revents & ZMQ_POLLIN)
            relay_up(router, dealer);
        if (items[1].revents & ZMQ_POLLIN)
            handle_command(router, dealer,
                           &heartbeat,
                           &queue);
        beat(dealer, &heartbeat);
        work_on_sum(&queue, dealer);
    }
    while (queue.first != NULL)
        pop(&queue);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 4)
        return 1;
    char *parent_arg = argv[2], *owner_arg = argv[3];
    int parent, owner;
    if (parse_int(&parent_arg, &parent) == -1 || !at_end(parent_arg) || parent < 0 ||
        parse_int(&owner_arg, &owner) == -1 || !at_end(owner_arg) || owner <= 0)
        return 1;
    if (prctl(PR_SET_PDEATHSIG, SIGTERM) == -1) {
        perror("prctl");
        return 1;
    }
    if (getppid() != owner)
        return 1;

    void *context = zmq_ctx_new();
    if (context == NULL) {
        perror("zmq_ctx_new");
        return 1;
    }
    void *router = open_router(context, argv[1], getpid());
    void *dealer = router == NULL ? NULL : open_dealer(context, argv[1], (pid_t)parent);
    int status = dealer != NULL && announce(dealer) == 0 ? run(dealer, router) : 1;
    if (dealer != NULL && zmq_close(dealer) == -1)
        status = 1;
    if (router != NULL && zmq_close(router) == -1)
        status = 1;
    if (zmq_ctx_term(context) == -1)
        status = 1;
    return status;
}
