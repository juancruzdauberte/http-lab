# TCP: abrir un socket antes de ponerlo a escuchar

El primer paso es crear y cerrar un socket TCP sobre IPv4. Este ejemplo es independiente: no necesita la estructura compartida del proyecto ni pone un puerto a escuchar.

## Paso 1: crear y cerrar un socket

Guardá este ejemplo como `socket-demo.c` en una carpeta temporal:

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

- `AF_INET` selecciona IPv4.
- `SOCK_STREAM` pide un flujo de bytes. Con el protocolo `0`, el sistema operativo elige el predeterminado para esta combinación: TCP.
- Si funciona, `socket()` devuelve un descriptor de archivo no negativo. Si falla, devuelve `-1` y establece `errno`, que `perror()` usa para mostrar el motivo.
- `close(fd)` libera el descriptor. En esta demo, el programa se encarga de cerrarlo; en el módulo real, si `tcp_listen()` tiene éxito, devuelve el descriptor abierto a quien lo llamó.

## Cómo verificarlo

```sh
cc -std=c11 -Wall -Wextra -Werror socket-demo.c -o socket-demo
./socket-demo
```

El ejemplo compiló e imprimió `Socket fd: 3`. El número exacto puede variar. Esto verifica la creación y el cierre del socket, no la escucha ni la aceptación de conexiones.

## Paso 2: asociar el socket a una dirección local

`bind()` le asigna al socket una dirección IP local y un puerto, pero no lo pone a escuchar. Guardá este ejemplo independiente como `bind-demo.c` en una carpeta temporal:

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

- `INADDR_LOOPBACK` representa `127.0.0.1`. `htonl()` convierte la dirección al orden de bytes de red y `htons()` hace lo mismo con el puerto.
- El puerto `0` le pide al sistema operativo que elija un puerto libre para la demo. `getsockname()` consulta la dirección y el puerto asignados; `ntohs()` convierte el puerto de vuelta para mostrarlo. En `tcp_listen(port)`, usá `htons(port)`.
- `bind()` recibe un puntero genérico a una dirección de socket. Por eso le pasamos la dirección IPv4 con una conversión de tipo, junto con su tamaño.

```sh
cc -std=c11 -Wall -Wextra -Werror bind-demo.c -o bind-demo
./bind-demo
```

La salida esperada es `Bound to 127.0.0.1:<port>`, con un puerto distinto de cero elegido por el sistema. La demo cierra el socket sin llamar a `listen()`.

## Paso 3: escuchar conexiones

Copiá `bind-demo.c` a `listen-demo.c`. Después de que `bind()` tenga éxito y antes de `getsockname()`, agregá:

```c
    if (listen(fd, 8) == -1) {
        perror("listen");
        close(fd);
        return 1;
    }
```

Reemplazá la línea de `printf()` por estas líneas y dejá `close(fd)` después:

```c
    printf("Listening on %s:%u\n", ip, (unsigned)ntohs(addr.sin_port));
    fflush(stdout);
    (void)getchar();
```

`listen()` pone el socket a escuchar. El `8` es el límite solicitado para la cola de conexiones pendientes de aceptación, no la cantidad total de clientes que el programa puede atender. `getchar()` mantiene la demo abierta hasta que presiones Enter; no lee del socket.

```sh
cc -std=c11 -Wall -Wextra -Werror listen-demo.c -o listen-demo
./listen-demo
```

Desde otra terminal, ejecutá `nc -vz 127.0.0.1 PORT` y reemplazá `PORT` por el puerto que mostró la demo. Si la conexión se establece, el núcleo está escuchando aunque el programa todavía no haya llamado a `accept()`. Presioná Enter en la primera terminal para cerrar el socket de escucha.

## Paso 4: implementar el módulo TCP

[`tcp.h`](../tcp.h) declara dos funciones; [`tcp.c`](../tcp.c) las implementa:

1. `tcp_listen(port)` ejecuta `socket()` → `bind()` → `listen()` y devuelve el descriptor de escucha. Si falla `bind()` o `listen()`, guarda `errno` antes de cerrar el socket y lo restaura para devolver el error original.
2. `tcp_accept(listener_fd)` llama a `accept()` y devuelve un descriptor distinto para cada cliente. Si una señal interrumpe la llamada (`EINTR`), reintenta; si ocurre otro error, se lo devuelve a quien llamó. Al pasar `NULL` en los argumentos de dirección, el módulo no solicita la dirección del cliente.

Quien llama a estas funciones es responsable de cerrar ambos descriptores: el de cada cliente al terminar de atenderlo y el de escucha cuando se detiene el servidor. Consultá el [contrato del módulo](../AGENTS.md).

### Verificación

Una prueba aislada en C verificó la dirección de loopback y el puerto asignado, confirmó que un puerto ocupado devuelve `EADDRINUSE`, conectó dos clientes consecutivos y transfirió un byte desde cada uno, y confirmó que un descriptor de escucha inválido devuelve `EBADF`. La prueba se compiló con `-std=c11 -Wall -Wextra -Werror`. No se provocó un `EINTR`. Para compilar y probar el servidor integrado, seguí la [guía de pruebas](pruebas.md).

### Demo manual: aceptar dos clientes

En la terminal A, desde la raíz del repositorio, creá un programa temporal de prueba. Copiá el bloque entero, incluido el `EOF` final, que debe quedar solo en su línea y sin espacios adelante:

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

Compilá el programa de prueba con el módulo TCP y dejalo en ejecución cuando imprima `Ready`:

```sh
cc -std=c11 -Wall -Wextra -Werror -I. "$tmp/tcp-demo.c" tcp.c -o "$tmp/demo" &&
  "$tmp/demo"
```

Si ves `tcp_listen: Address already in use`, no detengas el proceso que ya está usando el puerto salvo que sea tu demo anterior. Para usar otro puerto, cambiá `8080` tanto en el programa de prueba como en el comando `nc` y volvé a compilar.

En la terminal B, abrí dos conexiones consecutivas. La redirección de la entrada estándar evita que `nc` lea del teclado:

```sh
for i in 1 2; do
  printf 'Connection %s: ' "$i"
  nc 127.0.0.1 8080 </dev/null
done
```

Salida esperada:

```text
Connection 1: TCP OK
Connection 2: TCP OK
```

La segunda respuesta muestra que cerrar la primera conexión no cerró el socket de escucha. Detené la demo con Ctrl+C en la terminal A. Esta prueba solo verifica TCP; no envía ninguna solicitud HTTP.
