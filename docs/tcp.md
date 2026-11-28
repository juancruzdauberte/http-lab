# TCP: open a socket before listening

The first step is to create and close an IPv4 TCP socket. This example is standalone: it does not use the shared scaffold or open a listening port.

## Step 1: create and close a socket

Save this example as `socket-demo.c` in a scratch directory:

```c
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return 1;
    }

    printf("Socket fd: %d\n", fd);
    if (close(fd) == -1) {
        perror("close");
        return 1;
    }
    return 0;
}
```

- `AF_INET` selects IPv4.
- `SOCK_STREAM` asks for a byte stream. With protocol `0`, the OS selects the default for this combination: TCP.
- On success, `socket()` returns a nonnegative file descriptor. On failure it returns `-1` and sets `errno`, which `perror()` uses to print the reason.
- `close(fd)` releases the descriptor. The demo owns it; in the real module, a successful `tcp_listen()` will return the open descriptor to its caller.

## Verify

```sh
cc -std=c11 -Wall -Wextra -Werror socket-demo.c -o socket-demo
./socket-demo
```

The example compiled and printed `Socket fd: 3`. The exact number can vary. This verifies creation and cleanup, not listening or accepting connections.

## Step 2: bind to a local address

`bind()` assigns a local IP address and port to the socket, but does not make it listen. Save this standalone example as `bind-demo.c` in a scratch directory:

```c
#include <arpa/inet.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return 1;
    }

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
        .sin_port = htons(0),
    };
    if (bind(fd, (const struct sockaddr *)&addr, sizeof addr) == -1) {
        perror("bind");
        close(fd);
        return 1;
    }

    socklen_t len = sizeof addr;
    if (getsockname(fd, (struct sockaddr *)&addr, &len) == -1) {
        perror("getsockname");
        close(fd);
        return 1;
    }

    char ip[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof ip)) {
        perror("inet_ntop");
        close(fd);
        return 1;
    }
    printf("Bound to %s:%u\n", ip, (unsigned)ntohs(addr.sin_port));
    if (close(fd) == -1) {
        perror("close");
        return 1;
    }
    return 0;
}
```

- `INADDR_LOOPBACK` represents `127.0.0.1`. `htonl()` puts the address and `htons()` puts the port in network byte order.
- Port `0` asks the OS to choose a free port for the demo. `getsockname()` reads back the assigned address; `ntohs()` converts the port back for display. In `tcp_listen(port)`, use `htons(port)` instead.
- `bind()` takes a generic socket address pointer, so we pass the IPv4 address with a cast and its size.

```sh
cc -std=c11 -Wall -Wextra -Werror bind-demo.c -o bind-demo
./bind-demo
```

Expect `Bound to 127.0.0.1:<port>` with a nonzero port chosen by the OS. The demo closes the socket without calling `listen()`.

## Step 3: listen for connections

Copy `bind-demo.c` to `listen-demo.c`. After the successful `bind()` and before `getsockname()`, add:

```c
    if (listen(fd, 8) == -1) {
        perror("listen");
        close(fd);
        return 1;
    }
```

Replace the `printf()` line with these lines, leaving `close(fd)` after them:

```c
    printf("Listening on %s:%u\n", ip, (unsigned)ntohs(addr.sin_port));
    fflush(stdout);
    (void)getchar();
```

`listen()` turns the socket into a listener. The `8` is the requested queue limit for connections waiting to be accepted, not a count of clients the program can serve. `getchar()` keeps the demo alive until you press Enter; it does not read from the socket.

```sh
cc -std=c11 -Wall -Wextra -Werror listen-demo.c -o listen-demo
./listen-demo
```

In another terminal, run `nc -vz 127.0.0.1 PORT`, replacing `PORT` with the printed port. A successful connection shows the kernel is listening, even though the program has not called `accept()` yet. Press Enter in the first terminal to close the listener.

## Step 4: implement the TCP module

[`tcp.h`](../tcp.h) exposes two functions; [`tcp.c`](../tcp.c) implements them:

1. `tcp_listen(port)` runs `socket()` → `bind()` → `listen()` and returns the listening descriptor. If `bind()` or `listen()` fails, it saves `errno` before closing the socket, then restores it so the caller sees the original failure.
2. `tcp_accept(listener_fd)` calls `accept()` and returns a separate client descriptor. If a signal interrupts the call (`EINTR`), it retries; other errors go back to the caller. Passing `NULL` for the address arguments means the module does not request the peer's address.

The caller owns both returned descriptors: close each client after serving it, and keep the listener open until shutdown. See the [module contract](../AGENTS.md).

### Verification

A standalone C smoke test checked the loopback address and assigned port, confirmed an occupied port reports `EADDRINUSE`, connected two clients in succession and transferred one byte from each, and confirmed an invalid listener reports `EBADF`. The test compiled with `-std=c11 -Wall -Wextra -Werror`. It did not inject `EINTR`; the integrated build still needs the shared scaffold.

### Manual demo: accept two clients

In terminal A, from the repository root, create a temporary driver. Copy the entire block, including the final `EOF` on its own line with no leading spaces:

```sh
tmp=$(mktemp -d)
cat > "$tmp/tcp-demo.c" <<'EOF'
#include "tcp.h"
#include <stdio.h>
#include <unistd.h>

int main(void)
{
    int listener = tcp_listen(8080);
    if (listener == -1) {
        perror("tcp_listen");
        return 1;
    }

    puts("Ready");
    fflush(stdout);
    for (;;) {
        int client = tcp_accept(listener);
        if (client == -1) {
            perror("tcp_accept");
            close(listener);
            return 1;
        }
        if (write(client, "TCP OK\n", 7) == -1) {
            perror("write");
        }
        close(client);
    }
}
EOF
```

Compile the driver with the actual TCP module and leave it running after it prints `Ready`:

```sh
cc -std=c11 -Wall -Wextra -Werror -I. "$tmp/tcp-demo.c" tcp.c -o "$tmp/demo" &&
  "$tmp/demo"
```

If you see `tcp_listen: Address already in use`, leave the existing process alone or stop it if it is your previous demo. To use a different port, change `8080` in both the driver and the `nc` command, then recompile.

In terminal B, open two successive connections. Redirecting standard input keeps `nc` from reading the keyboard:

```sh
for i in 1 2; do
  printf 'Connection %s: ' "$i"
  nc 127.0.0.1 8080 </dev/null
done
```

Expected output:

```text
Connection 1: TCP OK
Connection 2: TCP OK
```

The second reply shows that closing the first client did not close the listener. Stop the demo with Ctrl+C in terminal A. This checks TCP only; it does not send an HTTP request.
