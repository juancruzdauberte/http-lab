# Compilar y probar en WSL2

Desde la raíz del repo, en una terminal de WSL2:

```sh
make
./servidor 8080 secuencial
```

Si faltan herramientas en Ubuntu, instalá `build-essential`, `curl` y `netcat-openbsd` con `apt`. Sin argumentos, el servidor usa el puerto 8080 y el modo `secuencial`. Para cambiar de modo, detenelo con Ctrl+C y ejecutá `./servidor 8080 fork`. Si al reiniciar aparece `Address already in use`, usá otro puerto libre (por ejemplo, 8081) y reemplazalo también en los comandos de los clientes. `make clean` elimina los archivos generados.

## HTTP básico

En otra terminal:

```sh
base=http://127.0.0.1:8080
curl --http1.1 -i "$base/"
curl --http1.1 -i "$base/items/42"
curl --http1.1 -i "$base/items/42?detalle=1"
curl --http1.1 -i --data-binary 'Hola desde WSL2' "$base/echo"
curl --http1.1 -i "$base/echo"
curl --http1.1 -i "$base/inexistente"
```

Los primeros cuatro pedidos devuelven `200`; compará los cuerpos de ítems y eco con el [contrato HTTP](http.md). Los dos últimos devuelven `405` con `Allow: POST` y `404`, respectivamente. Revisá `Content-Length` y `Connection: close`.

## Comparar los dos modos

Repetí cada demo primero en `secuencial` y luego en `fork`. Además de la terminal del servidor, usá una por cliente.

### Demo 1: procesamiento lento

1. Cliente A: `curl -i http://127.0.0.1:8080/lento`.
2. Antes de que termine A, cliente B: `curl -i http://127.0.0.1:8080/`.

Ambos reciben `200`. B espera a A en modo secuencial y termina primero en modo fork. Compará el orden, no los tiempos exactos.

### Demo 2: recepción incompleta

Cliente A anuncia 10 bytes, manda 3 y deja abierto el envío:

```sh
{ printf 'POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 10\r\n\r\nabc'; sleep 6; } |
  nc 127.0.0.1 8080
```

Cliente B ejecuta el mismo `GET /` antes de los tres segundos. A recibe `408` en ambos modos; B espera en secuencial y termina primero en fork.

## Casos de borde

| Caso | Qué verificar |
| --- | --- |
| Eco vacío, fragmentado o binario de 4096 bytes | `200`, cuerpo idéntico y longitud exacta. |
| Longitud de 4097 bytes o decimal válido enorme | `413`, sin esperar el cuerpo. |
| Longitud faltante, duplicada o no decimal; `Transfer-Encoding` presente | `400`. |
| EOF antes de completar encabezados o cuerpo | `400` si todavía se puede escribir. |
| Encabezados o cuerpo incompletos, incluso si llegan bytes de a poco | `408` al vencer el plazo original. |
| `/items/abc`, `/items/42?detalle=abc` | `400`. |
| `/items/42/extra` | `404`. |

Por ejemplo, para verificar el límite y comparar los bytes sin imprimirlos en la terminal:

```sh
tmp=$(mktemp -d)
head -c 4096 /dev/zero > "$tmp/entrada"
curl --http1.1 -fsS --data-binary @"$tmp/entrada" -o "$tmp/salida" http://127.0.0.1:8080/echo
cmp "$tmp/entrada" "$tmp/salida"
curl --http1.1 -i -X POST -H 'Content-Length: 4097' http://127.0.0.1:8080/echo
```

El último comando anuncia 4097 bytes sin enviarlos: alcanza para probar el `413`. Si enviás el cuerpo completo, el cierre con bytes sin leer puede hacer que `curl` informe un reinicio de conexión aunque haya recibido los encabezados del `413`.
