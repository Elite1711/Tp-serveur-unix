#include "../include/server.h"

/* ================================================================
 * PARTIE 1 — Serveur TCP iteratif
 * ================================================================ */
#if defined(MODE_ITERATIF)

int main(void)
{
    int listenfd, connfd;
    int num_connexion = 0;
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    openlog("myserverd-iteratif", LOG_PID | LOG_CONS, LOG_DAEMON);
    setup_sigterm();

    listenfd = create_listening_socket(PORT);
    if (listenfd < 0) {
        fprintf(stderr, "[ERREUR] Impossible de creer la socket.\n");
        return EXIT_FAILURE;
    }

    printf("[DEMARRAGE] Serveur iteratif sur le port %d\n", PORT);
    syslog(LOG_INFO, "Serveur iteratif demarre sur le port %d", PORT);

    while (1) {
        connfd = accept(listenfd, (struct sockaddr *)&client, &client_len);
        if (connfd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            continue;
        }
        num_connexion++;
        printf("[CONNEXION #%d] %s:%d\n",
               num_connexion,
               inet_ntoa(client.sin_addr),
               ntohs(client.sin_port));
        handle_client(connfd, num_connexion);
    }

    close(listenfd);
    closelog();
    return EXIT_SUCCESS;
}

/* ================================================================
 * PARTIE 2 — Serveur concurrent avec fork()
 * ================================================================ */
#elif defined(MODE_FORK)

#define COUNTER_FILE "/tmp/myserverd_connections.tmp"

static void counter_increment(void) {
    int val = 0;
    FILE *f = fopen(COUNTER_FILE, "r");
    if (f) { fscanf(f, "%d", &val); fclose(f); }
    f = fopen(COUNTER_FILE, "w");
    if (f) { fprintf(f, "%d\n", val + 1); fclose(f); }
}

static void counter_decrement(void) {
    int val = 0;
    FILE *f = fopen(COUNTER_FILE, "r");
    if (f) { fscanf(f, "%d", &val); fclose(f); }
    f = fopen(COUNTER_FILE, "w");
    if (f) { fprintf(f, "%d\n", (val > 0) ? val - 1 : 0); fclose(f); }
}

static int counter_read(void) {
    int val = 0;
    FILE *f = fopen(COUNTER_FILE, "r");
    if (f) { fscanf(f, "%d", &val); fclose(f); }
    return val;
}

int main(void)
{
    int listenfd, connfd;
    int num_connexion = 0;
    pid_t pid;
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    openlog("myserverd-fork", LOG_PID | LOG_CONS, LOG_DAEMON);
    setup_sigchld();
    setup_sigterm();

    listenfd = create_listening_socket(PORT);
    if (listenfd < 0) {
        fprintf(stderr, "[ERREUR] Impossible de creer la socket.\n");
        return EXIT_FAILURE;
    }

    FILE *f = fopen(COUNTER_FILE, "w");
    if (f) { fprintf(f, "0\n"); fclose(f); }

    printf("[DEMARRAGE] Serveur fork sur le port %d (PID=%d)\n", PORT, getpid());
    syslog(LOG_INFO, "Serveur fork demarre sur le port %d", PORT);

    while (1) {
        connfd = accept(listenfd, (struct sockaddr *)&client, &client_len);
        if (connfd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            continue;
        }

        num_connexion++;
        pid = fork();
        if (pid < 0) {
            perror("fork");
            syslog(LOG_ERR, "fork() echoue : %m");
            close(connfd);
            continue;
        }

        if (pid == 0) {
            close(listenfd);
            counter_increment();
            handle_client(connfd, num_connexion);
            counter_decrement();
            syslog(LOG_INFO, "Fils PID=%d termine (connexion #%d)",
                   getpid(), num_connexion);
            closelog();
            exit(EXIT_SUCCESS);
        }

        close(connfd);
        printf("[PERE] Fils PID=%d pour connexion #%d | Actives : %d\n",
               pid, num_connexion, counter_read());
    }

    close(listenfd);
    unlink(COUNTER_FILE);
    closelog();
    return EXIT_SUCCESS;
}

/* ================================================================
 * PARTIE 3 — Serveur multi-threade avec pthreads
 * ================================================================ */
#elif defined(MODE_THREAD)

int main(void)
{
    int listenfd, connfd;
    pthread_t tid;
    int *fd_copy;
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    openlog("myserverd-thread", LOG_PID | LOG_CONS, LOG_DAEMON);
    setup_sigterm();

    listenfd = create_listening_socket(PORT);
    if (listenfd < 0) {
        fprintf(stderr, "[ERREUR] Impossible de creer la socket.\n");
        return EXIT_FAILURE;
    }

    printf("[DEMARRAGE] Serveur threade sur le port %d\n", PORT);
    printf("[INFO] Pool max : %d threads\n", MAX_THREADS);
    syslog(LOG_INFO, "Serveur threade demarre sur le port %d", PORT);

    while (1) {
        connfd = accept(listenfd, (struct sockaddr *)&client, &client_len);
        if (connfd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            continue;
        }

        pthread_mutex_lock(&mutex_connexions);
        if (threads_actifs >= MAX_THREADS) {
            pthread_mutex_unlock(&mutex_connexions);
            const char *msg = "[ERREUR] Serveur surcharge - reessayez.\n";
            write(connfd, msg, strlen(msg));
            close(connfd);
            syslog(LOG_WARNING, "Pool sature - connexion refusee");
            continue;
        }
        threads_actifs++;
        pthread_mutex_unlock(&mutex_connexions);

        fd_copy = malloc(sizeof(int));
        if (!fd_copy) {
            perror("malloc");
            pthread_mutex_lock(&mutex_connexions);
            threads_actifs--;
            pthread_mutex_unlock(&mutex_connexions);
            close(connfd);
            continue;
        }
        *fd_copy = connfd;

        if (pthread_create(&tid, NULL, handle_client_thread, fd_copy) != 0) {
            perror("pthread_create");
            free(fd_copy);
            pthread_mutex_lock(&mutex_connexions);
            threads_actifs--;
            pthread_mutex_unlock(&mutex_connexions);
            close(connfd);
            continue;
        }

        pthread_detach(tid);
        afficher_statut();
    }

    close(listenfd);
    closelog();
    return EXIT_SUCCESS;
}

/* ================================================================
 * PARTIE 4 — Multiplexage I/O avec select()
 * ================================================================ */
#elif defined(MODE_SELECT)

int main(void)
{
    int listenfd;
    int clients[FD_SETSIZE];
    int maxfd, i, nready, connfd, sockfd;
    fd_set rset, allset;
    char buf[BUF_SIZE];
    ssize_t n;
    struct timeval timeout;
    struct sockaddr_in client;
    socklen_t client_len;
    int nb_surveilles;
    static int num_connexion = 0;

    openlog("myserverd-select", LOG_PID | LOG_CONS, LOG_DAEMON);
    setup_sigterm();

    for (i = 0; i < FD_SETSIZE; i++)
        clients[i] = -1;

    listenfd = create_listening_socket(PORT);
    if (listenfd < 0) {
        fprintf(stderr, "[ERREUR] Impossible de creer la socket.\n");
        return EXIT_FAILURE;
    }

    FD_ZERO(&allset);
    FD_SET(listenfd, &allset);
    maxfd = listenfd;

    printf("[DEMARRAGE] Serveur select() sur le port %d\n", PORT);
    syslog(LOG_INFO, "Serveur select() demarre sur le port %d", PORT);

    while (1) {
        rset = allset;
        timeout.tv_sec  = 5;
        timeout.tv_usec = 0;

        nready = select(maxfd + 1, &rset, NULL, NULL, &timeout);
        if (nready < 0) {
            if (errno == EINTR) continue;
            perror("select");
            break;
        }

        if (nready == 0) {
            nb_surveilles = 1;
            for (i = 0; i < FD_SETSIZE; i++)
                if (clients[i] >= 0) nb_surveilles++;
            printf("[TIMEOUT] Fds surveilles : %d\n", nb_surveilles);
            continue;
        }

        if (FD_ISSET(listenfd, &rset)) {
            client_len = sizeof(client);
            connfd = accept(listenfd, (struct sockaddr *)&client, &client_len);
            if (connfd >= 0) {
                num_connexion++;
                for (i = 0; i < FD_SETSIZE; i++) {
                    if (clients[i] < 0) { clients[i] = connfd; break; }
                }
                if (i == FD_SETSIZE) {
                    fprintf(stderr, "[ERREUR] FD_SETSIZE atteint\n");
                    close(connfd);
                } else {
                    FD_SET(connfd, &allset);
                    if (connfd > maxfd) maxfd = connfd;
                    printf("[CONNEXION #%d] %s:%d (fd=%d)\n",
                           num_connexion,
                           inet_ntoa(client.sin_addr),
                           ntohs(client.sin_port),
                           connfd);
                    syslog(LOG_INFO, "Connexion #%d de %s:%d (fd=%d)",
                           num_connexion,
                           inet_ntoa(client.sin_addr),
                           ntohs(client.sin_port),
                           connfd);
                }
            }
            if (--nready <= 0) goto fin_iter;
        }

        for (i = 0; i < FD_SETSIZE; i++) {
            sockfd = clients[i];
            if (sockfd < 0) continue;
            if (FD_ISSET(sockfd, &rset)) {
                memset(buf, 0, sizeof(buf));
                n = read(sockfd, buf, sizeof(buf) - 1);
                if (n == 0) {
                    printf("[DECONNEXION] fd=%d\n", sockfd);
                    close(sockfd);
                    FD_CLR(sockfd, &allset);
                    clients[i] = -1;
                } else if (n < 0) {
                    perror("read");
                    close(sockfd);
                    FD_CLR(sockfd, &allset);
                    clients[i] = -1;
                } else {
                    if (buf[n-1] == '\n') buf[--n] = '\0';
                    char response[BUF_SIZE + 32];
                    snprintf(response, sizeof(response),
                             "Echo (select) : %s\n", buf);
                    write(sockfd, response, strlen(response));
                }
                if (--nready <= 0) break;
            }
        }

    fin_iter:
        nb_surveilles = 1;
        for (i = 0; i < FD_SETSIZE; i++)
            if (clients[i] >= 0) nb_surveilles++;
        printf("[SELECT] Fds surveilles : %d\n", nb_surveilles);
    }

    close(listenfd);
    closelog();
    return EXIT_SUCCESS;
}

/* ================================================================
 * PARTIE 5 — Daemon complet + syslog
 * ================================================================ */
#elif defined(MODE_DAEMON)

#define COUNTER_FILE "/tmp/myserverd_connections.tmp"

static void counter_inc(void) {
    int v = 0; FILE *f = fopen(COUNTER_FILE,"r");
    if (f) { fscanf(f,"%d",&v); fclose(f); }
    f = fopen(COUNTER_FILE,"w");
    if (f) { fprintf(f,"%d\n",v+1); fclose(f); }
}

static void counter_dec(void) {
    int v = 0; FILE *f = fopen(COUNTER_FILE,"r");
    if (f) { fscanf(f,"%d",&v); fclose(f); }
    f = fopen(COUNTER_FILE,"w");
    if (f) { fprintf(f,"%d\n",(v>0)?v-1:0); fclose(f); }
}

int main(void)
{
    int listenfd, connfd;
    int num_connexion = 0;
    pid_t pid;
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    openlog("myserverd", LOG_PID | LOG_CONS, LOG_DAEMON);
    daemonize(PID_FILE);

    syslog(LOG_INFO, "Daemon myserverd demarre (PID=%d)", getpid());
    setup_sigchld();
    setup_sigterm();

    listenfd = create_listening_socket(PORT);
    if (listenfd < 0) {
        syslog(LOG_ERR, "Impossible de creer la socket : %m");
        exit(EXIT_FAILURE);
    }

    syslog(LOG_INFO, "Ecoute sur le port %d", PORT);

    FILE *f = fopen(COUNTER_FILE, "w");
    if (f) { fprintf(f, "0\n"); fclose(f); }

    while (1) {
        connfd = accept(listenfd, (struct sockaddr *)&client, &client_len);
        if (connfd < 0) {
            if (errno == EINTR) continue;
            syslog(LOG_WARNING, "Erreur accept() : %m");
            continue;
        }

        num_connexion++;
        syslog(LOG_INFO, "Connexion #%d de %s:%d",
               num_connexion,
               inet_ntoa(client.sin_addr),
               ntohs(client.sin_port));

        pid = fork();
        if (pid < 0) {
            syslog(LOG_ERR, "fork() echoue : %m");
            close(connfd);
            continue;
        }
        if (pid == 0) {
            close(listenfd);
            counter_inc();
            handle_client(connfd, num_connexion);
            counter_dec();
            syslog(LOG_INFO, "Fils PID=%d termine (connexion #%d)",
                   getpid(), num_connexion);
            closelog();
            exit(EXIT_SUCCESS);
        }
        close(connfd);
    }

    close(listenfd);
    unlink(COUNTER_FILE);
    closelog();
    return EXIT_SUCCESS;
}

#endif
