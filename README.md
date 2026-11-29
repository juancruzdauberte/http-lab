# Laboratorio HTTP/1.1

Este proyecto de tres personas construye un servidor HTTP/1.1 pequeño en C, sin frameworks, sobre TCP local con IPv4. El objetivo es mostrar cómo se combinan los sockets, HTTP y los procesos, y comparar la atención secuencial con un proceso hijo por conexión. Ejecutá y probá el servidor dentro de **WSL2 (Linux)**.

## Quién hace qué

| Persona | Rama | Archivos | Responsabilidad |
| --- | --- | --- | --- |
| 1 — TCP | `feat/tcp` | `tcp.c`, `tcp.h` | Abrir un socket de escucha en `127.0.0.1`, aceptar conexiones y manejar errores de socket. |
| 2 — HTTP | `feat/http` | `http.c`, `http.h` | Interpretar solicitudes, enrutar `GET` y `POST`, y leer y devolver el cuerpo acotado de `POST`. |
| 3 — Concurrencia | `feat/concurrencia` | `main.c` | Conectar los módulos TCP y HTTP, implementar los modos secuencial y de un proceso hijo por conexión, y gestionar los descriptores y los procesos hijos. |

## Qué hace el servidor

| Solicitud | Resultado esperado |
| --- | --- |
| `GET /` | `200 OK` |
| `GET /lento` | Espera cinco segundos y devuelve `200 OK`. |
| `GET /items/42` | `200 OK` con `Item 42`. |
| `GET /items/42?detalle=1` | `200 OK` con `Item 42 — vista detallada`. |
| `POST /echo` | `200 OK` con el cuerpo exacto de la solicitud (hasta 4 KiB, con `Content-Length`). |
| Ruta desconocida | `404 Not Found` |
| Método no admitido en una ruta conocida | `405 Method Not Allowed`, con `Allow` indicando el método admitido para esa ruta. |

Cada conexión atiende una sola solicitud. El servidor dispone de un **plazo único de 3 segundos de recepción** para los encabezados y el cuerpo, si lo hay. El plazo empieza cuando comienza a atender la conexión. Si se agota, envía `408 Request Timeout` si todavía puede escribir, y luego cierra la conexión. Si el cliente termina de enviar antes del plazo y faltan bytes, el servidor devuelve `400 Bad Request` si todavía puede escribir. La demora de cinco segundos de `/lento` empieza después de la recepción y no cuenta para ese plazo. Las respuestas incluyen `Content-Length` y `Connection: close`. TLS, HTTP/2, el servicio de archivos y un frontend quedan fuera de alcance.

## Compilación y demostración

Los módulos TCP, HTTP y concurrencia ya están integrados. Desde la raíz del proyecto, en WSL2, compilá y arrancá el servidor:

```sh
make
./servidor 8080 secuencial
```

Para repetir las pruebas en modo concurrente, detenelo con Ctrl+C y ejecutá `./servidor 8080 fork`. En los ejemplos usá `PORT=8080` si no cambiaste el puerto. Consultá el [índice de documentación](docs/README.md) para ver la compilación, las pruebas completas y la arquitectura.

Con el servidor en ejecución, asigná a `PORT` el puerto que elegiste al iniciarlo. Desde otra terminal WSL2:

```sh
curl --http1.1 -v "http://127.0.0.1:${PORT}/"
curl --http1.1 -i --data-binary 'hello from WSL2' "http://127.0.0.1:${PORT}/echo"
```

El segundo comando envía un `POST` y debería devolver `200 OK` con `hello from WSL2` como cuerpo de la respuesta. El servidor no almacena ni interpreta ese cuerpo.

### Parámetros de ruta y de consulta

```sh
curl --http1.1 -i "http://127.0.0.1:${PORT}/items/42?detalle=1"
```

En `/items/:id`, `42` es el parámetro de ruta y solo puede contener dígitos ASCII. `detalle` es un parámetro de consulta opcional cuyo único valor permitido es `1`. Por ejemplo, `/items/abc?detalle=1` y `/items/42?detalle=abc` devuelven `400 Bad Request`, mientras que `/items/42/extra?detalle=1` devuelve `404 Not Found`. Las dos vistas se generan sin base de datos.

### Demo 1: concurrencia con solicitudes completas

En la terminal A, ejecutá el primer comando. Mientras espera, ejecutá el segundo en la terminal B. Definí `PORT` en ambas terminales y repetí la prueba en ambos modos.

```sh
# Terminal A
curl -sS -o /dev/null -w '/lento: %{time_total}s\n' "http://127.0.0.1:${PORT}/lento"
# Terminal B
curl -sS -o /dev/null -w '/: %{time_total}s\n' "http://127.0.0.1:${PORT}/"
```

En modo secuencial, `/` espera a que termine `/lento`; en el modo con procesos hijos, `/` puede terminar primero. Compará el orden en que terminan las solicitudes, no los tiempos exactos.

### Demo 2: solicitud incompleta

En la terminal A, anunciá 10 bytes, enviá solo 3 y mantené abierta la entrada hasta después del plazo:

```sh
{ printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 10\r\n\r\nabc'; sleep 6; } |
  nc 127.0.0.1 "$PORT"
```

Repetí el `GET /` de la terminal B antes de que venza el plazo. En la terminal A deberías recibir `408` y ver que se cierra la conexión. En modo secuencial, B queda esperando a que venza el plazo de A; en el modo con procesos hijos, B puede terminar mientras A sigue esperando.

Consultá [AGENTS.md](AGENTS.md) para ver los contratos de los módulos y el flujo de colaboración.
