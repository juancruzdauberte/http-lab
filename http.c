#define _POSIX_C_SOURCE 200809L

#include "http.h"

#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define HEADER_LIMIT 8192U
#define READ_CHUNK 4096U
#define BODY_LIMIT 4096U
#define RECEIVE_TIMEOUT_MS 3000

struct receive_deadline {
    struct timespec at;
};

struct request {
    char *method;
    char *target;
    char *path;
    char *query;
    size_t content_length;
    unsigned int content_length_count;
    int content_length_valid;
    int transfer_encoding;
    size_t header_length;
    size_t buffered_body_length;
    unsigned char *buffered_body;
};

enum receive_result {
    RECEIVE_OK,
    RECEIVE_TIMEOUT,
    RECEIVE_EOF,
    RECEIVE_ERROR
};

static int deadline_start(struct receive_deadline *deadline)
{
    if (clock_gettime(CLOCK_MONOTONIC, &deadline->at) == -1) {
        return -1;
    }
    deadline->at.tv_sec += RECEIVE_TIMEOUT_MS / 1000;
    deadline->at.tv_nsec += (long)(RECEIVE_TIMEOUT_MS % 1000) * 1000000L;
    if (deadline->at.tv_nsec >= 1000000000L) {
        deadline->at.tv_sec++;
        deadline->at.tv_nsec -= 1000000000L;
    }
    return 0;
}

/* Wait only for the time left on the original, monotonic deadline. */
static enum receive_result wait_for_readable(int fd,
                                              const struct receive_deadline *deadline)
{
    for (;;) {
        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
            return RECEIVE_ERROR;
        }

        int64_t remaining_ns =
            ((int64_t)deadline->at.tv_sec - (int64_t)now.tv_sec) * 1000000000LL +
            ((int64_t)deadline->at.tv_nsec - (int64_t)now.tv_nsec);
        if (remaining_ns <= 0) {
            return RECEIVE_TIMEOUT;
        }

        int timeout_ms = (int)((remaining_ns + 999999LL) / 1000000LL);
        struct pollfd pfd = {.fd = fd, .events = POLLIN};
        int result = poll(&pfd, 1, timeout_ms);
        if (result > 0) {
            if (pfd.revents & (POLLIN | POLLHUP)) {
                return RECEIVE_OK;
            }
            if (pfd.revents & (POLLERR | POLLNVAL)) {
                return RECEIVE_ERROR;
            }
            continue;
        }
        if (result == 0) {
            return RECEIVE_TIMEOUT;
        }
        if (errno != EINTR) {
            return RECEIVE_ERROR;
        }
    }
}

static enum receive_result receive_bytes(int fd, void *buffer, size_t capacity,
                                          size_t *received,
                                          const struct receive_deadline *deadline)
{
    *received = 0;
    for (;;) {
        enum receive_result ready = wait_for_readable(fd, deadline);
        if (ready != RECEIVE_OK) {
            return ready;
        }

        ssize_t n = recv(fd, buffer, capacity, 0);
        if (n > 0) {
            *received = (size_t)n;
            return RECEIVE_OK;
        }
        if (n == 0) {
            return RECEIVE_EOF;
        }
        if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
            return RECEIVE_ERROR;
        }
    }
}

static int send_all(int fd, const void *data, size_t length)
{
    const unsigned char *bytes = data;
    size_t sent = 0;

    while (sent < length) {
        ssize_t n = send(fd, bytes + sent, length - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += (size_t)n;
        } else if (n == -1 && errno == EINTR) {
            continue;
        } else {
            return -1;
        }
    }
    return 0;
}

static int send_response(int fd, int status, const char *reason,
                         const char *extra_headers,
                         const void *body, size_t body_length)
{
    char header[512];
    int n = snprintf(header, sizeof header,
                     "HTTP/1.1 %d %s\r\n"
                     "%s"
                     "Content-Type: text/plain; charset=utf-8\r\n"
                     "Content-Length: %zu\r\n"
                     "Connection: close\r\n"
                     "\r\n",
                     status, reason, extra_headers ? extra_headers : "",
                     body_length);
    if (n < 0 || (size_t)n >= sizeof header) {
        errno = EOVERFLOW;
        return -1;
    }
    if (send_all(fd, header, (size_t)n) == -1) {
        return -1;
    }
    return body_length == 0 ? 0 : send_all(fd, body, body_length);
}

static int send_error(int fd, int status, const char *reason,
                      const char *extra_headers)
{
    char body[96];
    int n = snprintf(body, sizeof body, "%s\n", reason);
    if (n < 0 || (size_t)n >= sizeof body) {
        errno = EOVERFLOW;
        return -1;
    }
    return send_response(fd, status, reason, extra_headers, body, (size_t)n);
}

static int ascii_digits_only(const char *text)
{
    if (*text == '\0') {
        return 0;
    }
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        if (*p < '0' || *p > '9') {
            return 0;
        }
    }
    return 1;
}

static int parse_decimal_size(const char *value, size_t *result)
{
    if (*value == '\0') {
        return 0;
    }
    size_t number = 0;
    for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
        if (*p < '0' || *p > '9') {
            return 0;
        }
        unsigned int digit = (unsigned int)(*p - '0');
        if (number <= BODY_LIMIT) {
            number = number * 10U + digit;
            if (number > BODY_LIMIT) {
                // Keep validating digits without accumulating an oversized value.
                number = BODY_LIMIT + 1U;
            }
        }
    }
    *result = number;
    return 1;
}

static char *trim_ows(char *value)
{
    while (*value == ' ' || *value == '\t') {
        ++value;
    }
    size_t length = strlen(value);
    while (length > 0 && (value[length - 1] == ' ' || value[length - 1] == '\t')) {
        value[--length] = '\0';
    }
    return value;
}

static int parse_request(unsigned char *buffer, size_t header_length,
                         size_t total_length, struct request *request)
{
    buffer[header_length - 2] = '\0';
    char *text = (char *)buffer;
    char *line_end = strstr(text, "\r\n");
    if (line_end == NULL) {
        return -1;
    }
    *line_end = '\0';

    char *first_space = strchr(text, ' ');
    if (first_space == NULL || first_space == text) {
        return -1;
    }
    *first_space++ = '\0';
    while (*first_space == ' ') {
        ++first_space;
    }
    char *second_space = strchr(first_space, ' ');
    if (second_space == NULL || second_space == first_space) {
        return -1;
    }
    *second_space++ = '\0';
    while (*second_space == ' ') {
        ++second_space;
    }
    if (strcmp(second_space, "HTTP/1.1") != 0 || strchr(second_space, ' ') != NULL) {
        return -1;
    }

    request->method = text;
    request->target = first_space;
    request->content_length = 0;
    request->content_length_count = 0;
    request->content_length_valid = 1;
    request->transfer_encoding = 0;
    request->header_length = header_length;
    request->buffered_body = buffer + header_length;
    request->buffered_body_length = total_length - header_length;

    char *line = line_end + 2;
    while (*line != '\0') {
        char *end = strstr(line, "\r\n");
        if (end == NULL) {
            return -1;
        }
        *end = '\0';
        if (*line == '\0') {
            break;
        }
        char *colon = strchr(line, ':');
        if (colon == NULL || colon == line) {
            return -1;
        }
        *colon++ = '\0';
        for (char *p = line; *p; ++p) {
            unsigned char c = (unsigned char)*p;
            if (!(isalnum(c) || c == '-')) {
                return -1;
            }
        }
        char *value = trim_ows(colon);
        if (strcasecmp(line, "Content-Length") == 0) {
            size_t parsed = 0;
            request->content_length_count++;
            if (!parse_decimal_size(value, &parsed)) {
                request->content_length_valid = 0;
            } else if (request->content_length_count == 1) {
                request->content_length = parsed;
            }
        } else if (strcasecmp(line, "Transfer-Encoding") == 0) {
            request->transfer_encoding = 1;
        }
        line = end + 2;
    }

    char *question = strchr(request->target, '?');
    if (question != NULL) {
        *question++ = '\0';
        request->query = question;
    } else {
        request->query = NULL;
    }
    request->path = request->target;
    return 0;
}

static int is_items_path(const char *path, const char **id, size_t *id_length)
{
    static const char prefix[] = "/items/";
    if (strncmp(path, prefix, sizeof prefix - 1) != 0) {
        return 0;
    }
    const char *segment = path + sizeof prefix - 1;
    if (*segment == '\0' || strchr(segment, '/') != NULL) {
        return 0;
    }
    *id = segment;
    *id_length = strlen(segment);
    return 1;
}

static int sleep_five_seconds(void)
{
    struct timespec remaining = {.tv_sec = 5, .tv_nsec = 0};
    while (nanosleep(&remaining, &remaining) == -1) {
        if (errno != EINTR) {
            return -1;
        }
    }
    return 0;
}

int http_handle(int client_fd)
{
    struct receive_deadline deadline;
    if (deadline_start(&deadline) == -1) {
        return -1;
    }

    /* One bounded buffer preserves body bytes that arrived with the headers. */
    unsigned char input[HEADER_LIMIT + READ_CHUNK + 1U];
    size_t used = 0;
    size_t header_length = 0;

    while (header_length == 0) {
        if (used >= HEADER_LIMIT) {
            return send_error(client_fd, 400, "Bad Request", NULL);
        }
        size_t received = 0;
        size_t capacity = sizeof input - 1U - used;
        if (capacity > READ_CHUNK) {
            capacity = READ_CHUNK;
        }
        enum receive_result result = receive_bytes(client_fd, input + used,
                                                   capacity, &received, &deadline);
        if (result == RECEIVE_TIMEOUT) {
            return send_error(client_fd, 408, "Request Timeout", NULL);
        }
        if (result == RECEIVE_EOF) {
            return send_error(client_fd, 400, "Bad Request", NULL);
        }
        if (result == RECEIVE_ERROR) {
            return -1;
        }
        used += received;

        for (size_t i = 3; i < used; ++i) {
            if (input[i - 3] == '\r' && input[i - 2] == '\n' &&
                input[i - 1] == '\r' && input[i] == '\n') {
                header_length = i + 1U;
                break;
            }
        }
        if (header_length == 0 && used >= HEADER_LIMIT) {
            return send_error(client_fd, 400, "Bad Request", NULL);
        }
        if (header_length > HEADER_LIMIT) {
            return send_error(client_fd, 400, "Bad Request", NULL);
        }
    }

    struct request request;
    if (parse_request(input, header_length, used, &request) == -1) {
        return send_error(client_fd, 400, "Bad Request", NULL);
    }

    const char *item_id = NULL;
    size_t item_id_length = 0;
    int items_path = is_items_path(request.path, &item_id, &item_id_length);
    int root_path = strcmp(request.path, "/") == 0;
    int slow_path = strcmp(request.path, "/lento") == 0;
    int echo_path = strcmp(request.path, "/echo") == 0;

    if (request.transfer_encoding) {
        return send_error(client_fd, 400, "Bad Request", NULL);
    }

    if (echo_path) {
        if (strcmp(request.method, "POST") != 0) {
            return send_error(client_fd, 405, "Method Not Allowed", "Allow: POST\r\n");
        }
        if (request.content_length_count != 1 || !request.content_length_valid) {
            return send_error(client_fd, 400, "Bad Request", NULL);
        }
        if (request.content_length > BODY_LIMIT) {
            return send_error(client_fd, 413, "Payload Too Large", NULL);
        }

        unsigned char body[BODY_LIMIT];
        size_t body_received = request.buffered_body_length;
        if (body_received > request.content_length) {
            body_received = request.content_length;
        }
        if (body_received > 0) {
            memcpy(body, request.buffered_body, body_received);
        }
        while (body_received < request.content_length) {
            size_t n = 0;
            enum receive_result result = receive_bytes(client_fd, body + body_received,
                                                       request.content_length - body_received,
                                                       &n, &deadline);
            if (result == RECEIVE_TIMEOUT) {
                return send_error(client_fd, 408, "Request Timeout", NULL);
            }
            if (result == RECEIVE_EOF) {
                return send_error(client_fd, 400, "Bad Request", NULL);
            }
            if (result == RECEIVE_ERROR) {
                return -1;
            }
            body_received += n;
        }
        return send_response(client_fd, 200, "OK", NULL, body, body_received);
    }

    if (root_path || slow_path || items_path) {
        if (strcmp(request.method, "GET") != 0) {
            return send_error(client_fd, 405, "Method Not Allowed", "Allow: GET\r\n");
        }
        if (root_path) {
            static const char body[] = "OK\n";
            return send_response(client_fd, 200, "OK", NULL, body, sizeof body - 1U);
        }
        if (slow_path) {
            if (sleep_five_seconds() == -1) {
                return -1;
            }
            static const char body[] = "OK\n";
            return send_response(client_fd, 200, "OK", NULL, body, sizeof body - 1U);
        }

        if (!ascii_digits_only(item_id)) {
            return send_error(client_fd, 400, "Bad Request", NULL);
        }
        if (request.query != NULL && request.query[0] != '\0' &&
            strcmp(request.query, "detalle=1") != 0) {
            return send_error(client_fd, 400, "Bad Request", NULL);
        }

        char body[HEADER_LIMIT + 64U];
        int n;
        if (request.query != NULL && strcmp(request.query, "detalle=1") == 0) {
            n = snprintf(body, sizeof body, "Item %.*s — vista detallada",
                         (int)item_id_length, item_id);
        } else {
            n = snprintf(body, sizeof body, "Item %.*s", (int)item_id_length, item_id);
        }
        if (n < 0 || (size_t)n >= sizeof body) {
            errno = EOVERFLOW;
            return -1;
        }
        return send_response(client_fd, 200, "OK", NULL, body, (size_t)n);
    }

    return send_error(client_fd, 404, "Not Found", NULL);
}
