# Working on the HTTP/1.1 lab

Read [README.md](README.md) first. Check the current branch and working tree before editing. Work on your assigned module; if the branch or assignment is unclear, confirm with your teammate instead of guessing or touching someone else's files. Preserve existing changes.

## Module contracts

### `feat/tcp` — `tcp.c`, `tcp.h`

- `tcp_listen(uint16_t port)` listens on IPv4 loopback (`127.0.0.1`), converting the port with `htons`. Return a listener fd on success or `-1` with `errno` on failure. Close any partially initialized socket without losing the original `errno`.
- `tcp_accept(int listener_fd)` returns a new client fd or `-1` with `errno`. Retry on `EINTR`; do not close the listener.

### `feat/http` — `http.c`, `http.h`

- `http_handle(int client_fd)` reads one bounded request through `\r\n\r\n`. A header can span several `recv` calls.
- Implement the routes in the README. Keep the five-second delay in the HTTP module. Include `Content-Length` and `Connection: close` in responses.
- Return `0` after sending a complete response, including handled `400`, `404`, or `405` responses, or `-1` on failure. Do not close `client_fd`.

### `feat/concurrencia` — `main.c`

- In sequential mode, accept, handle, and close each client before serving the next one.
- In fork-per-connection mode, the parent closes its copy of the client fd promptly and keeps listening. The child closes its copy of the listener, handles the client, closes the client fd, and exits. Reap children with `waitpid`.
- The caller owns client fd cleanup, including when handling or forking fails.

## Collaboration and verification

1. Start from the shared scaffold when it is available. Use its headers and stubs to work independently. If a contract or a shared file such as the `Makefile` needs to change, agree on it with the team first.
2. Keep the diff within your assigned module. Do not rewrite another branch or merge or push without team authorization.
3. Build in WSL2 with `make` once the scaffold is available. For TCP, check local connections with `nc`; for HTTP, use `curl --http1.1 -v` to check status codes and headers; for concurrency, run the two-client comparison in the README. Use `ss` or `strace` if you need to inspect sockets or processes.
4. In your handoff, record the files changed, commands actually run, their results, and anything you could not verify. Integrate in order: TCP → HTTP → concurrency, then repeat the two-client comparison on the integrated server.
