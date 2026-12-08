CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -D_POSIX_C_SOURCE=200809L $(shell pkg-config --cflags libzmq)
LDLIBS += $(shell pkg-config --libs libzmq)

all: controller worker array_demo

controller: controller.c network.c network.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ controller.c network.c $(LDLIBS)

worker: worker.c network.c network.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ worker.c network.c $(LDLIBS)

array_demo: array_demo.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ array_demo.c

clean:
	rm -f controller worker array_demo

.PHONY: all clean
