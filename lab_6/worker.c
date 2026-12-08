#include "network.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/prctl.h>
#include <signal.h>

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
    };

    for (;;) {
        long timeout = -1;
        if (zmq_poll(items, sizeof items / sizeof items[0], timeout) == -1) {
            if (errno == EINTR)
                continue;
            perror("poll worker");
            break;
        }
        if (items[0].revents & ZMQ_POLLIN)
            relay_up(router, dealer);
    }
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
