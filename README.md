# HTTP/1.1 Systems lab

This three-person project builds a small HTTP/1.1 server in C, without frameworks, on local IPv4 TCP. The goal is to show how sockets, HTTP, and processes work together, and to compare sequential handling with one child process per connection. Run and test the server inside **WSL2 (Linux)**.

## Who builds what

| Person | Branch | Files | Responsibility |
| --- | --- | --- | --- |
| 1 — TCP | `feat/tcp` | `tcp.c`, `tcp.h` | Open a listening socket on `127.0.0.1`, accept connections, and handle socket errors. |
| 2 — HTTP | `feat/http` | `http.c`, `http.h` | Parse requests, route `GET` and `POST`, and read and echo the bounded POST body. |
| 3 — Concurrency | `feat/concurrencia` | `main.c` | Connect the TCP and HTTP modules, implement sequential and fork-per-connection modes, and manage descriptors and child processes. |

## What the server does

| Request | Expected result |
| --- | --- |
| `GET /` | `200 OK` |
| `GET /lento` | Waits five seconds, then returns `200 OK`. |
| `GET /items/42` | `200 OK` with `Item 42`. |
| `GET /items/42?detalle=1` | `200 OK` with `Item 42 — vista detallada`. |
| `POST /echo` | `200 OK` with the exact request body (up to 4 KiB, with `Content-Length`). |
| Unknown path | `404 Not Found` |
| Unsupported method on a known path | `405 Method Not Allowed`, with `Allow` listing the method supported by that path. |

Each connection serves one request. The server has a single **3-second receive deadline** for the headers and any expected body, starting when it begins handling the connection. If the deadline expires, it sends `408 Request Timeout` if it can still write, then closes the connection. If the client ends its request stream before the deadline with bytes still missing, the server returns `400 Bad Request` if it can still write. The five-second `/lento` delay starts after reception and does not count toward the deadline. Responses include `Content-Length` and `Connection: close`. TLS, HTTP/2, file serving, and a frontend are out of scope.

## Build and demo

The integration plan starts from a shared `main` with a `Makefile`, headers, and compilable stubs. Integrate **TCP → HTTP → concurrency**. Once the scaffold is available, build with `make` from a WSL2 shell and use the invocation documented by the integrated code.

With the server running, set `PORT` to the port you started it on. From another WSL2 shell:

```sh
curl --http1.1 -v "http://127.0.0.1:${PORT}/"
curl --http1.1 -i --data-binary 'hello from WSL2' "http://127.0.0.1:${PORT}/echo"
```

The second command sends a `POST` and should return `200 OK` with `hello from WSL2` as the response body. The server does not store or interpret that body.

### Path and query parameters

```sh
curl --http1.1 -i "http://127.0.0.1:${PORT}/items/42?detalle=1"
```

In `/items/:id`, `42` is the path parameter and must contain only ASCII digits. `detalle` is an optional query parameter; its only supported value is `1`. For example, `/items/abc?detalle=1` and `/items/42?detalle=abc` return `400 Bad Request`, while `/items/42/extra?detalle=1` returns `404 Not Found`. Both views are generated without a database.

### Demo 1: concurrency with complete requests

In terminal A, run the first command. While it waits, run the second in terminal B. Set `PORT` in both terminals and repeat in both modes.

```sh
# Terminal A
curl -sS -o /dev/null -w '/lento: %{time_total}s\n' "http://127.0.0.1:${PORT}/lento"
# Terminal B
curl -sS -o /dev/null -w '/: %{time_total}s\n' "http://127.0.0.1:${PORT}/"
```

In sequential mode, `/` waits for `/lento`; in fork mode, `/` can finish first. Compare completion order, not exact timings.

### Demo 2: incomplete request

In terminal A, announce 10 bytes, send only 3, and keep the input open past the deadline:

```sh
{ printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 10\r\n\r\nabc'; sleep 6; } |
  nc 127.0.0.1 "$PORT"
```

Repeat the terminal B `GET /` before the deadline expires. Expect `408` and connection closure for A. In sequential mode, B waits for A to time out; in fork mode, B can finish while A is still waiting.

See [AGENTS.md](AGENTS.md) for module contracts and the collaboration workflow.
