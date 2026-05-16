#ifndef SERVER_H
#define SERVER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <syslog.h>

#define PORT        9999
#define BACKLOG     10
#define BUF_SIZE    1024
#define MAX_THREADS 16
#define PID_FILE    "/tmp/myserverd.pid"

extern int               connexions_actives;
extern pthread_mutex_t   mutex_connexions;
extern int               threads_actifs;

void  handle_client(int connfd, int num_connexion);
void *handle_client_thread(void *arg);
void  daemonize(const char *pidfile);
void  afficher_statut(void);
void  setup_sigchld(void);
void  setup_sigterm(void);
int   create_listening_socket(int port);

#endif
