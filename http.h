#ifndef LAB_HTTP_HTTP_H
#define LAB_HTTP_HTTP_H

/*
 * Handle exactly one HTTP/1.1 request on an already accepted TCP socket.
 * Returns 0 after a complete response, or -1 on an I/O failure.
 * The caller retains ownership of client_fd and must close it.
 */
int http_handle(int client_fd);

#endif
