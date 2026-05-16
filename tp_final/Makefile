CC     = gcc
CFLAGS = -Wall -Wextra -pthread -I./include
SRCS   = src/utils.c src/handler.c src/daemon.c src/server.c

.PHONY: all iteratif fork thread select daemon inetd clean

all: iteratif fork thread select daemon

iteratif:
	$(CC) $(CFLAGS) -DMODE_ITERATIF -o server_iteratif $(SRCS)

fork:
	$(CC) $(CFLAGS) -DMODE_FORK -o server_fork $(SRCS)

thread:
	$(CC) $(CFLAGS) -DMODE_THREAD -o server_thread $(SRCS)

select:
	$(CC) $(CFLAGS) -DMODE_SELECT -o server_select $(SRCS)

daemon:
	$(CC) $(CFLAGS) -DMODE_DAEMON -o server_daemon $(SRCS)

inetd:
	$(CC) $(CFLAGS) -o echo_inetd src/echo_inetd.c

clean:
	rm -f server_iteratif server_fork server_thread server_select server_daemon echo_inetd
	rm -f /tmp/myserverd.pid /tmp/myserverd_connections.tmp
