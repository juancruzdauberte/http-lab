# HTTP/1.1 Systems lab

This three-person project builds a small HTTP/1.1 server in C, without frameworks, on local IPv4 TCP. The goal is to show how sockets, HTTP, and processes work together, and to compare sequential handling with one child process per connection. Run and test the server inside **WSL2 (Linux)**.

## Who builds what

| Person | Branch | Files | Responsibility |
| --- | --- | --- | --- |
| 1 — TCP | `feat/tcp` | `tcp.c`, `tcp.h` | Open a listening socket on `127.0.0.1`, accept connections, and handle socket errors. |
| 2 — HTTP | `feat/http` | `http.c`, `http.h` | Read one request per connection, select the route, and send an HTTP/1.1 response. |
| 3 — Concurrency | `feat/concurrencia` | `main.c` | Connect the TCP and HTTP modules, implement sequential and fork-per-connection modes, and manage descriptors and child processes. |

## What the server does

| Request | Expected result |
| --- | --- |
| `GET /` | `200 OK` |
| `GET /lento` | Waits five seconds, then returns `200 OK`. |
| `GET` on an unknown path | `404 Not Found` |

Each connection serves one request. Responses include `Content-Length` and `Connection: close`. TLS, HTTP/2, file serving, and a frontend are out of scope.

## Build and demo

The integration plan starts from a shared `main` with a `Makefile`, headers, and compilable stubs. Integrate **TCP → HTTP → concurrency**. Once the scaffold is available, build with `make` from a WSL2 shell and use the invocation documented by the integrated code.

With the server running, set `PORT` to the port you started it on. From another WSL2 shell:

```sh
curl --http1.1 -v "http://127.0.0.1:${PORT}/"
```

In each mode, start `/lento` in one client, then request `/` from a second client while the first is waiting. In sequential mode, the second response waits; in fork mode it can arrive before `/lento` finishes. Use the same port and requests when comparing the modes.

See [AGENTS.md](AGENTS.md) for module contracts and the collaboration workflow.
