# Working on the HTTP/1.1 lab

Read [README.md](README.md) first. Check the current branch and working tree before editing. Work on your assigned module; if the branch or assignment is unclear, confirm with your teammate instead of guessing or touching someone else's files. Preserve existing changes.

## Module contracts

### `feat/tcp` — `tcp.c`, `tcp.h`

- `tcp_listen(uint16_t port)` listens on IPv4 loopback (`127.0.0.1`), converting the port with `htons`. Return a listener fd on success or `-1` with `errno` on failure. Close any partially initialized socket without losing the original `errno`.
- `tcp_accept(int listener_fd)` returns a new client fd or `-1` with `errno`. Retry on `EINTR`; do not close the listener.

### `feat/http` — `http.c`, `http.h`

- `http_handle(int client_fd)` reads bounded request headers through `\r\n\r\n`. Headers can span several `recv` calls. Preserve any body bytes received in the same read as the end of the headers.
- Start a single 3-second receive deadline when `http_handle` begins. Use a monotonic clock and wait only for the remaining time before each receive; partial reads and retries must not reset the deadline. Apply it to headers and any expected body, not to `/lento` processing or response writes.
- If the deadline expires before reception completes, attempt `408 Request Timeout` and return so the caller closes the connection, even if the response cannot be sent. If EOF arrives before the deadline with the request incomplete, attempt `400 Bad Request` instead.
- Implement the routes in the README. Keep the five-second delay in the HTTP module. Include `Content-Length` and `Connection: close` in responses.
- For `POST /echo`, require a single valid decimal `Content-Length` from 0 through 4096 bytes. Return `400` for a missing, duplicate, or malformed length, or a body that ends early; return `413` for a valid length above the limit. Reject requests with `Transfer-Encoding` with `400`; chunked bodies are out of scope.
- Read exactly the declared number of body bytes, including any already buffered, using additional `recv` calls if needed. Return `200` with those exact bytes and the matching response `Content-Length`. Treat the body as bytes, not a C string, and do not parse or store it.
- Split the request target at the first `?` before routing. Match `/items/:id` only when `/items/` is followed by exactly one nonempty segment. Missing or extra segments do not match (`404`). For `GET` on a matching path, validate the ID as ASCII digits and preserve the segment as text; do not convert it to an integer.
- On that route, no query or an empty query selects the plain view. The only supported nonempty query is exactly `detalle=1`, which selects the detailed view. Return `400` for an invalid ID or unsupported nonempty query. Do not add a generic router, URL decoding, or a database for this route.
- On `405`, send `Allow: POST` for `/echo` or `Allow: GET` for `/`, `/lento`, and matching `/items/:id` paths. Return `0` after sending a complete response (including error responses), or `-1` on I/O failure. Do not close `client_fd`.

### `feat/concurrencia` — `main.c`

- In sequential mode, accept, handle, and close each client before serving the next one.
- In fork-per-connection mode, the parent closes its copy of the client fd promptly and keeps listening. The child closes its copy of the listener, handles the client, closes the client fd, and exits. Reap children with `waitpid`.
- The caller owns client fd cleanup, including when handling or forking fails.

## Collaboration and verification

1. Start from the shared scaffold when it is available. Use its headers and stubs to work independently. If a contract or a shared file such as the `Makefile` needs to change, agree on it with the team first.
2. Keep the diff within your assigned module. Do not rewrite another branch or merge or push without team authorization.
3. Build in WSL2 with `make` once the scaffold is available. For TCP, check local connections with `nc`; for HTTP, use `curl --http1.1 -v` to check status codes and headers; for concurrency, run the two-client comparison in the README. Use `ss` or `strace` if you need to inspect sockets or processes.
4. For POST, check that the echoed bytes and response length match, including an empty body, a body split across reads, and the 4096-byte limit. Check that invalid framing and oversized bodies are rejected and that the existing GET routes still behave as documented. Run both README demos in both modes. Check `408` for incomplete headers and for a partial body with the connection still open, including when bytes trickle in; check `400` for early EOF. Confirm `/lento` can finish after five seconds and a subsequent complete request is still served.
5. Verify both item views and their exact response bodies, plus the invalid ID, invalid query, and extra-segment examples in the README.
6. In your handoff, record the files changed, commands actually run, their results, and anything you could not verify. Integrate in order: TCP → HTTP → concurrency, then repeat the two-client comparison on the integrated server.
