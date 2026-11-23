CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -D_POSIX_C_SOURCE=200809L

all: libfirst.so libsecond.so linked dynamic

libfirst.so: first.c contract.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared $(LDFLAGS) -o $@ first.c -lm

libsecond.so: second.c contract.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared $(LDFLAGS) -o $@ second.c -lm

linked: program.c linked.c program.h contract.h libfirst.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ program.c linked.c -L. -lfirst -Wl,-rpath,'$$ORIGIN' -lm

dynamic: program.c dynamic.c program.h contract.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ program.c dynamic.c -ldl -lm

clean:
	rm -f linked dynamic libfirst.so libsecond.so

.PHONY: all clean
