CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic

.PHONY: all clean
all: servidor

servidor: tcp.o http.o main.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

tcp.o: tcp.c tcp.h
http.o: http.c http.h
main.o: main.c tcp.h http.h

clean:
	$(RM) servidor tcp.o http.o main.o
