#include "tcp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>

int tcp_listen(uint16_t port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        return -1;
    }

    const struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
        .sin_port = htons(port),
    };
    if (bind(fd, (const struct sockaddr *)&addr, sizeof addr) == -1 ||
        listen(fd, 8) == -1) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }

    return fd;
}

int tcp_accept(int listener_fd)
{
    int client_fd;
    do {
        client_fd = accept(listener_fd, NULL, NULL);
    } while (client_fd == -1 && errno == EINTR);

    return client_fd;
}
