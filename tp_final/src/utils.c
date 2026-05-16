#include "../include/server.h"

int             connexions_actives = 0;
pthread_mutex_t mutex_connexions   = PTHREAD_MUTEX_INITIALIZER;
int             threads_actifs     = 0;

int create_listening_socket(int port)
{
    int listenfd;
    int opt = 1;
    struct sockaddr_in srv;

    listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenfd < 0) { perror("socket"); return -1; }

    if (setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt"); close(listenfd); return -1;
    }

    memset(&srv, 0, sizeof(srv));
    srv.sin_family      = AF_INET;
    srv.sin_addr.s_addr = INADDR_ANY;
    srv.sin_port        = htons(port);

    if (bind(listenfd, (struct sockaddr *)&srv, sizeof(srv)) < 0) {
        perror("bind"); close(listenfd); return -1;
    }

    if (listen(listenfd, BACKLOG) < 0) {
        perror("listen"); close(listenfd); return -1;
    }

    return listenfd;
}

static void sigchld_handler(int sig)
{
    (void)sig;
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
}

void setup_sigchld(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    if (sigaction(SIGCHLD, &sa, NULL) < 0) {
        perror("sigaction SIGCHLD");
        exit(EXIT_FAILURE);
    }
}

static void sigterm_handler(int sig)
{
    (void)sig;
    syslog(LOG_INFO, "Signal %d recu - arret du serveur", sig);
    unlink(PID_FILE);
    closelog();
    _exit(0);
}

void setup_sigterm(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigterm_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

void afficher_statut(void)
{
    pthread_mutex_lock(&mutex_connexions);
    printf("[STATUT] Connexions actives : %d / threads : %d\n",
           connexions_actives, threads_actifs);
    fflush(stdout);
    pthread_mutex_unlock(&mutex_connexions);
}
