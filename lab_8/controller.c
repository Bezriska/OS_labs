#include "network.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

typedef struct Node {
    int id;
    pid_t pid;
    int ready;
    int alive;
    int removed;
    struct Node *parent;
    struct Node *next;
    int64_t last_beat;
    int missed_beat;
} Node;

typedef struct Request {
    uint64_t number;
    Node *node;
    struct Request *next;
} Request;

typedef struct {
    void *router;
    char directory[32];
    Node *nodes;
    Request *pending;
    uint64_t request_number;
    int interval;
} Controller;

typedef struct {
    char *text;
    size_t length;
    size_t capacity;
} Input;

static volatile sig_atomic_t interrupted;

static void on_signal(int number)
{
    (void)number;
    interrupted = 1;
}

static Node *find_node(const Controller *controller, int id)
{
    for (Node *node = controller->nodes; node != NULL; node = node->next) {
        if (node->id == id && !node->removed)
            return node;
    }
    return NULL;
}

static Node *find_pid(const Controller *controller, pid_t pid)
{
    for (Node *node = controller->nodes; node != NULL; node = node->next) {
        if (node->alive && node->pid == pid)
            return node;
    }
    return NULL;
}

static int available(const Node *node)
{
    for (; node != NULL; node = node->parent) {
        if (!node->alive || !node->ready || node->removed)
            return 0;
        if (node->missed_beat)
            return 0;
    }
    return 1;
}

static void mark_exited(const Controller *controller, Node *node)
{
    node->alive = 0;
    char path[80];
    snprintf(path, sizeof path, "%s/%ld", controller->directory, (long)node->pid);
    if (unlink(path) == -1 && errno != ENOENT)
        perror("unlink worker endpoint");
}

static void reap_workers(Controller *controller)
{
    pid_t pid;
    while ((pid = waitpid(-1, NULL, WNOHANG)) > 0) {
        Node *node = find_pid(controller, pid);
        if (node != NULL)
            mark_exited(controller, node);
    }
    if (pid == -1 && errno != ECHILD && errno != EINTR)
        perror("waitpid");
}

static void terminate_worker(const Controller *controller, Node *node)
{
    if (!node->alive)
        return;

    if (kill(node->pid, SIGTERM) == -1 && errno != ESRCH)
        perror("kill SIGTERM");
    int64_t deadline = now_ms() + 200;
    pid_t result;
    do {
        result = waitpid(node->pid, NULL, WNOHANG);
        if (result != 0 && !(result == -1 && errno == EINTR))
            break;
        struct timespec delay = {.tv_nsec = 5000000L};
        nanosleep(&delay, NULL);
    } while (now_ms() < deadline);

    if (result == 0 || (result == -1 && errno == EINTR)) {
        if (kill(node->pid, SIGKILL) == -1 && errno != ESRCH)
            perror("kill SIGKILL");
        do {
            result = waitpid(node->pid, NULL, 0);
        } while (result == -1 && errno == EINTR);
    }
    if (result == -1 && errno != ECHILD) {
        perror("waitpid");
        return;
    }
    mark_exited(controller, node);
}

static int send_to(const Controller *controller, const Node *node, Packet packet,
                   const char *text)
{
    size_t hops = 0;
    for (const Node *current = node; current != NULL; current = current->parent)
        ++hops;

    size_t length = text == NULL ? 0 : strlen(text) + 1;
    if (length > INT_MAX - sizeof packet ||
        hops > (INT_MAX - sizeof packet - length) / sizeof(pid_t)) {
        errno = E2BIG;
        return -1;
    }

    zmq_msg_t message;
    size_t size = sizeof packet + hops * sizeof(pid_t) + length;
    if (zmq_msg_init_size(&message, size) == -1)
        return -1;
    char *data = zmq_msg_data(&message);
    packet.pid = node->pid;
    packet.route_size = hops;
    packet.hop = 1;
    memcpy(data, &packet, sizeof packet);
    char *route = data + sizeof packet;
    pid_t first = 0;
    for (size_t i = hops; i > 0; --i) {
        first = node->pid;
        memcpy(route + (i - 1) * sizeof first, &first, sizeof first);
        node = node->parent;
    }
    if (length != 0)
        memcpy(route + hops * sizeof first, text, length);

    int result = send_down(controller->router, first, &message);
    zmq_msg_close(&message);
    return result;
}

static void report_result(Controller *controller, const Packet *packet)
{
    Request **link = &controller->pending;
    while (*link != NULL && (*link)->number != packet->request)
        link = &(*link)->next;
    Request *request = *link;
    if (request == NULL || request->node->pid != packet->pid)
        return;

    int id = request->node->id;
    if (packet->type == ANSWER)
        printf("Ok:%d: %" PRId64 "\n", id, packet->value);
    else if (packet->type == BAD_INPUT)
        printf("Error:%d: Expected n integers, 1 <= n <= 100000000\n", id);
    else
        printf("Error:%d: Node is unavailable\n", id);

    *link = request->next;
    free(request);
}

static void report_lost_requests(Controller *controller)
{
    Request **link = &controller->pending;
    while (*link != NULL) {
        Request *request = *link;
        if (available(request->node)) {
            link = &request->next;
        } else {
            printf("Error:%d: Node is unavailable\n", request->node->id);
            *link = request->next;
            free(request);
        }
    }
}

static void check_heartbeats(Controller *controller)
{
    if (controller->interval == 0)
        return;
    int64_t now = now_ms();
    for (Node *node = controller->nodes; node != NULL; node = node->next) {
        if (node->ready && !node->removed && !node->missed_beat &&
            now - node->last_beat >= 4 * (int64_t)controller->interval) {
            node->missed_beat = 1;
            printf("Heartbit: node %d is unavailable now\n", node->id);
        }
    }
}

static void configure_beat(Controller *controller, Node *node)
{
    Packet packet = {.type = HEARTBIT, .value = controller->interval};
    if (send_to(controller, node, packet, NULL) == -1)
        perror("send heartbit");
}

static void receive_reply(Controller *controller)
{
    zmq_msg_t message;
    if (receive_packet(controller->router, 1, &message) == -1) {
        if (errno != EAGAIN && errno != EINTR)
            perror("receive worker message");
        return;
    }
    Packet packet;
    if (read_header(&message, &packet) == 0) {
        if (packet.type == READY) {
            Node *node = find_pid(controller, packet.pid);
            if (node != NULL)
                node->ready = 1;
        }
        else if (packet.type == ANSWER || packet.type == BAD_INPUT ||
                 packet.type == UNAVAILABLE) {
            report_result(controller, &packet);
        }
        else if (packet.type == BEAT && packet.value == controller->interval) {
            Node *node = find_pid(controller, packet.pid);
            if (node != NULL && !node->removed) {
                node->last_beat = now_ms();
                node->missed_beat = 0;
            }
        }
    }
    zmq_msg_close(&message);
}

static int service(Controller *controller, int input, long timeout)
{
    zmq_pollitem_t items[] = {
        {.socket = controller->router, .events = ZMQ_POLLIN},
        {.fd = STDIN_FILENO, .events = ZMQ_POLLIN},
    };
    if (controller->interval > 0 && timeout > controller->interval)
        timeout = controller->interval;

    int result = zmq_poll(items, input ? 2 : 1, timeout);
    if (result == -1 && errno != EINTR) {
        perror("poll controller");
        return -1;
    }
    if (result > 0 && (items[0].revents & ZMQ_POLLIN)) {
        for (int i = 0; i < 128; ++i) {
            receive_reply(controller);
            if (zmq_poll(items, 1, 0) <= 0)
                break;
        }
        /* The polls above examine only the router. Recheck stdin below. */
        if (input)
            zmq_poll(&items[1], 1, 0);
    }
    reap_workers(controller);
    check_heartbeats(controller);
    report_lost_requests(controller);
    return input && (items[1].revents & (ZMQ_POLLIN | ZMQ_POLLERR));
}

static int wait_for_ready(Controller *controller, Node *node)
{
    int64_t deadline = now_ms() + 2200;
    while (!interrupted && node->alive && !node->ready && now_ms() < deadline) {
        if (service(controller, 0, 40) == -1)
            break;
    }
    return available(node);
}

static void create_node(Controller *controller, int id, int parent_id)
{
    if (id == -1) {
        puts("Error: -1 is reserved for the controller");
        return;
    }
    if (find_node(controller, id) != NULL) {
        puts("Error: Already exists");
        return;
    }

    Node *parent = NULL;
    if (parent_id != -1) {
        parent = find_node(controller, parent_id);
        if (parent == NULL) {
            puts("Error: Parent not found");
            return;
        }
        if (!available(parent)) {
            puts("Error: Parent is unavailable");
            return;
        }
    }

    Node *node = calloc(1, sizeof *node);
    if (node == NULL) {
        perror("calloc");
        puts("Error: cannot allocate a node");
        return;
    }
    char target[32], owner[32];
    snprintf(target, sizeof target, "%ld", (long)(parent == NULL ? 0 : parent->pid));
    snprintf(owner, sizeof owner, "%ld", (long)getpid());
    char *args[] = {"./worker", controller->directory, target, owner, NULL};

    int error = posix_spawn(&node->pid, args[0], NULL, NULL, args, environ);
    if (error != 0) {
        printf("Error: posix_spawn: %s\n", strerror(error));
        free(node);
        return;
    }

    node->id = id;
    node->parent = parent;
    node->alive = 1;
    node->next = controller->nodes;
    controller->nodes = node;
    node->last_beat = now_ms();

    if (!wait_for_ready(controller, node)) {
        terminate_worker(controller, node);
        node->removed = 1;
        puts("Error: Worker did not start");
        return;
    }
    node->last_beat = now_ms();
    if (controller->interval > 0)
        configure_beat(controller, node);
    printf("Ok: %ld\n", (long)node->pid);
}

static int in_subtree(const Node *node, const Node *root)
{
    for (; node != NULL; node = node->parent) {
        if (node == root)
            return 1;
    }
    return 0;
}

static void remove_node(Controller *controller, int id)
{
    Node *root = find_node(controller, id);
    if (root == NULL) {
        puts("Error: Not found");
        return;
    }
    if (!available(root)) {
        puts("Error: Node is unavailable");
        return;
    }

    /* Newer entries come first, so descendants exit before their parents. */
    for (Node *node = controller->nodes; node != NULL; node = node->next) {
        if (!node->removed && in_subtree(node, root)) {
            terminate_worker(controller, node);
            node->removed = 1;
        }
    }
    puts("Ok");
}

static void execute(Controller *controller, int id, const char *args)
{
    Node *node = find_node(controller, id);
    if (node == NULL) {
        printf("Error:%d: Not found\n", id);
        return;
    }
    if (!available(node)) {
        printf("Error:%d: Node is unavailable\n", id);
        return;
    }

    Request *request = malloc(sizeof *request);
    if (request == NULL) {
        perror("malloc");
        printf("Error:%d: cannot allocate a request\n", id);
        return;
    }
    request->number = ++controller->request_number;
    request->node = node;
    Packet packet = {.type = EXECUTE, .request = request->number};
    if (send_to(controller, node, packet, args) == -1) {
        if (errno == EHOSTUNREACH || errno == EAGAIN)
            printf("Error:%d: Node is unavailable\n", id);
        else
            printf("Error:%d: %s\n", id, strerror(errno));
        free(request);
        return;
    }

    request->next = controller->pending;
    controller->pending = request;
}

static void start_heartbeats(Controller *controller, int interval)
{
    controller->interval = interval;
    int64_t now = now_ms();
    for (Node *node = controller->nodes; node != NULL; node = node->next) {
        node->last_beat = now;
        node->missed_beat = 0;
        if (available(node))
            configure_beat(controller, node);
    }
    puts("Ok");
}

static int command(Controller *controller, char *line)
{
    if (at_end(line))
        return 0;
    while (isspace((unsigned char)*line))
        ++line;
    char *args = line;
    while (*args && !isspace((unsigned char)*args))
        ++args;
    if (*args)
        *args++ = '\0';

    int id, parent = -1;
    if (strcmp(line, "exit") == 0 && at_end(args)) {
        return 1;
    } else if (strcmp(line, "create") == 0 && parse_int(&args, &id) == 0 &&
               (at_end(args) || (parse_int(&args, &parent) == 0 && at_end(args)))) {
        create_node(controller, id, parent);
    } else if (strcmp(line, "remove") == 0 && parse_int(&args, &id) == 0 && at_end(args)) {
        remove_node(controller, id);
    } else if (strcmp(line, "exec") == 0 && parse_int(&args, &id) == 0) {
        execute(controller, id, args);
    } else if (strcmp(line, "heartbit") == 0 && parse_int(&args, &id) == 0 &&
               id > 0 && at_end(args)) {
        start_heartbeats(controller, id);
    } else {
        puts("Error: invalid command");
    }
    return 0;
}

static int append(Input *input, const char *text, size_t length)
{
    if (length > SIZE_MAX - input->length - 1) {
        errno = ENOMEM;
        return -1;
    }
    size_t needed = input->length + length + 1;
    if (needed > input->capacity) {
        size_t capacity = input->capacity > SIZE_MAX / 2 ? needed : 2 * input->capacity;
        if (capacity < needed)
            capacity = needed;
        char *larger = realloc(input->text, capacity);
        if (larger == NULL)
            return -1;
        input->text = larger;
        input->capacity = capacity;
    }
    memcpy(input->text + input->length, text, length);
    input->length += length;
    input->text[input->length] = '\0';
    return 0;
}

static int read_commands(Controller *controller, Input *input)
{
    char buffer[8192];
    ssize_t bytes = read(STDIN_FILENO, buffer, sizeof buffer);
    if (bytes == -1)
        return errno == EINTR ? 0 : -1;
    if (bytes == 0) {
        if (input->length != 0)
            command(controller, input->text);
        return 1;
    }

    char *cursor = buffer;
    char *end = buffer + bytes;
    while (cursor < end) {
        const char *newline = memchr(cursor, '\n', (size_t)(end - cursor));
        size_t length = (size_t)((newline == NULL ? end : newline) - cursor);
        if (append(input, cursor, length) == -1)
            return -1;
        if (newline == NULL)
            break;
        if (service(controller, 0, 0) == -1)
            return -1;
        if (command(controller, input->text) || interrupted)
            return 1;
        input->length = 0;
        cursor += length + 1;
    }
    return 0;
}

static int run(Controller *controller)
{
    Input input = {0};
    int result = 0;
    int closed = 0;
    while (!interrupted) {
        if (closed) {
            if (controller->pending == NULL)
                break;
        }
        int ready = service(controller, !closed, 100);
        if (ready == -1) {
            result = 1;
            break;
        }
        if (ready) {
            int read_status = read_commands(controller, &input);
            if (read_status == -1) {
                perror("read commands");
                result = 1;
                break;
            }
            closed = read_status;
        }
    }
    free(input.text);
    return result;
}

static void cleanup(Controller *controller)
{
    while (controller->pending != NULL) {
        Request *request = controller->pending;
        controller->pending = request->next;
        free(request);
    }
    while (controller->nodes != NULL) {
        Node *node = controller->nodes;
        controller->nodes = node->next;
        terminate_worker(controller, node);
        free(node);
    }
    if (controller->router != NULL && zmq_close(controller->router) == -1)
        perror("zmq_close");

    char path[64];
    snprintf(path, sizeof path, "%s/0", controller->directory);
    if (unlink(path) == -1 && errno != ENOENT)
        perror("unlink controller endpoint");
    if (rmdir(controller->directory) == -1)
        perror("rmdir");
}

int main(void)
{
    struct sigaction action = {.sa_handler = on_signal};
    if (sigemptyset(&action.sa_mask) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }
    if (setvbuf(stdout, NULL, _IOLBF, 0) != 0) {
        fputs("Cannot set stdout buffering\n", stderr);
        return 1;
    }

    Controller controller = {.directory = "/tmp/oslab-nodes-XXXXXX"};
    if (mkdtemp(controller.directory) == NULL) {
        perror("mkdtemp");
        return 1;
    }
    void *context = zmq_ctx_new();
    if (context == NULL) {
        perror("zmq_ctx_new");
        cleanup(&controller);
        return 1;
    }
    controller.router = open_router(context, controller.directory, 0);
    int result = 1;
    if (controller.router != NULL) {
        fprintf(stderr, "controller PID=%ld\n", (long)getpid());
        result = run(&controller);
    }
    cleanup(&controller);
    if (zmq_ctx_term(context) == -1) {
        perror("zmq_ctx_term");
        result = 1;
    }
    return result;
}
