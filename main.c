#define _POSIX_C_SOURCE 200809L

#include "http.h"
#include "tcp.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

enum server_mode {
    MODE_SEQUENTIAL,
    MODE_FORK
};

static void reap_children(int signal_number)
{
    int saved_errno = errno;
    (void)signal_number;
    while (waitpid(-1, NULL, WNOHANG) > 0) {
        /* Reap every child that has already finished. */
    }
    errno = saved_errno;
}

static int parse_port(const char *text, uint16_t *port)
{
    char *end = NULL;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);

    if (errno != 0 || text[0] == '\0' || *end != '\0' ||
        value == 0 || value > 65535) {
        return -1;
    }

    *port = (uint16_t)value;
    return 0;
}

static int parse_mode(const char *text, enum server_mode *mode)
{
    if (strcmp(text, "secuencial") == 0) {
        *mode = MODE_SEQUENTIAL;
        return 0;
    }
    if (strcmp(text, "fork") == 0) {
        *mode = MODE_FORK;
        return 0;
    }
    return -1;
}

int main(int argc, char **argv)
{
    uint16_t port = 8080;
    enum server_mode mode = MODE_SEQUENTIAL;

    if (argc > 3 || (argc >= 2 && parse_port(argv[1], &port) == -1) ||
        (argc == 3 && parse_mode(argv[2], &mode) == -1)) {
        fprintf(stderr, "Uso: %s [puerto 1-65535] [secuencial|fork]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (mode == MODE_FORK) {
        struct sigaction action;
        memset(&action, 0, sizeof action);
        action.sa_handler = reap_children;
        sigemptyset(&action.sa_mask);
        action.sa_flags = SA_RESTART;

        if (sigaction(SIGCHLD, &action, NULL) == -1) {
            perror("sigaction");
            return EXIT_FAILURE;
        }
    }

    int listener_fd = tcp_listen(port);
    if (listener_fd == -1) {
        perror("tcp_listen");
        return EXIT_FAILURE;
    }

    printf("Servidor escuchando en http://127.0.0.1:%u (%s)\n",
           (unsigned int)port,
           mode == MODE_FORK ? "fork" : "secuencial");
    fflush(stdout);

    for (;;) {
        int client_fd = tcp_accept(listener_fd);
        if (client_fd == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("tcp_accept");
            close(listener_fd);
            return EXIT_FAILURE;
        }

        if (mode == MODE_SEQUENTIAL) {
            if (http_handle(client_fd) == -1) {
                perror("http_handle");
            }
            close(client_fd);
            continue;
        }

        pid_t child_pid = fork();
        if (child_pid == -1) {
            perror("fork");
            close(client_fd);
            continue;
        }

        if (child_pid == 0) {
            /* The child serves this client, not new connections. */
            close(listener_fd);
            int result = http_handle(client_fd);
            if (result == -1) {
                perror("http_handle");
            }
            close(client_fd);
            _exit(result == -1 ? EXIT_FAILURE : EXIT_SUCCESS);
        }

        /* The parent keeps listening; the child owns its client copy. */
        close(client_fd);
    }
}
