#ifndef LAB_HTTP_TCP_H
#define LAB_HTTP_TCP_H

#include <stdint.h>

/* Return a loopback listener, or -1 with errno set. */
int tcp_listen(uint16_t port);
/* Return a client descriptor, or -1 with errno set. Keep the listener open. */
int tcp_accept(int listener_fd);

#endif
