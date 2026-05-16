#include "../include/server.h"

void handle_client(int connfd, int num_connexion)
{
    char buf[BUF_SIZE];
    char response[BUF_SIZE + 64];
    ssize_t n;

    memset(buf, 0, sizeof(buf));

    n = read(connfd, buf, sizeof(buf) - 1);
    if (n < 0) {
        perror("read");
        syslog(LOG_WARNING, "Erreur read() connexion #%d : %m", num_connexion);
        close(connfd);
        return;
    }
    if (n == 0) {
        syslog(LOG_INFO, "Client deconnecte proprement (connexion #%d)", num_connexion);
        close(connfd);
        return;
    }

    if (buf[n - 1] == '\n') buf[--n] = '\0';
    else buf[n] = '\0';

    syslog(LOG_INFO, "Connexion #%d : message recu = \"%s\"", num_connexion, buf);

    snprintf(response, sizeof(response),
             "[Connexion #%d] Echo : %s\n", num_connexion, buf);

    if (write(connfd, response, strlen(response)) < 0) {
        perror("write");
        syslog(LOG_WARNING, "Erreur write() connexion #%d : %m", num_connexion);
    }

    close(connfd);
}

void *handle_client_thread(void *arg)
{
    int connfd = *(int *)arg;
    free(arg);

    static int num_connexion_thread = 0;
    int num;

    pthread_mutex_lock(&mutex_connexions);
    connexions_actives++;
    num = ++num_connexion_thread;
    pthread_mutex_unlock(&mutex_connexions);

    handle_client(connfd, num);

    pthread_mutex_lock(&mutex_connexions);
    connexions_actives--;
    threads_actifs--;
    pthread_mutex_unlock(&mutex_connexions);

    return NULL;
}
