#include "../include/server.h"
#include <sys/stat.h>

static void check_existing_instance(const char *pidfile)
{
    FILE *f;
    pid_t pid;

    f = fopen(pidfile, "r");
    if (!f) return;

    if (fscanf(f, "%d", &pid) == 1) {
        fclose(f);
        if (kill(pid, 0) == 0) {
            fprintf(stderr,
                    "[ERREUR] Daemon deja en cours PID=%d\n"
                    "Supprimez %s si ce n'est pas le cas.\n",
                    pid, pidfile);
            exit(EXIT_FAILURE);
        }
    } else {
        fclose(f);
    }
}

static void write_pidfile(const char *pidfile)
{
    FILE *f = fopen(pidfile, "w");
    if (!f) {
        syslog(LOG_ERR, "Impossible d'ecrire le fichier PID %s : %m", pidfile);
        exit(EXIT_FAILURE);
    }
    fprintf(f, "%d\n", getpid());
    fclose(f);
    syslog(LOG_INFO, "Daemon demarre PID=%d (fichier : %s)", getpid(), pidfile);
}

void daemonize(const char *pidfile)
{
    pid_t pid;
    int   devnull;

    check_existing_instance(pidfile);

    pid = fork();
    if (pid < 0) { perror("fork (1er)"); exit(EXIT_FAILURE); }
    if (pid > 0) exit(EXIT_SUCCESS);

    if (setsid() < 0) { perror("setsid"); exit(EXIT_FAILURE); }

    pid = fork();
    if (pid < 0) { perror("fork (2eme)"); exit(EXIT_FAILURE); }
    if (pid > 0) exit(EXIT_SUCCESS);

    if (chdir("/") < 0) { perror("chdir"); exit(EXIT_FAILURE); }
    umask(0);

    devnull = open("/dev/null", O_RDWR);
    if (devnull < 0) { perror("open /dev/null"); exit(EXIT_FAILURE); }
    dup2(devnull, STDIN_FILENO);
    dup2(devnull, STDOUT_FILENO);
    dup2(devnull, STDERR_FILENO);
    if (devnull > STDERR_FILENO) close(devnull);

    write_pidfile(pidfile);
}
