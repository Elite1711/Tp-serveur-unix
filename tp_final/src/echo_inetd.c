#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define BUF_SIZE 1024

int main(void)
{
    char buf[BUF_SIZE];
    char response[BUF_SIZE + 32];
    ssize_t n;

    while ((n = read(STDIN_FILENO, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        if (n > 0 && buf[n-1] == '\n') buf[--n] = '\0';
        snprintf(response, sizeof(response), "Echo (inetd) : %s\n", buf);
        write(STDOUT_FILENO, response, strlen(response));
    }
    return 0;
}
