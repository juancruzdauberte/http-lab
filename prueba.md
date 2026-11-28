crea un .cmd donde tengas estas instrucciones&#x20;

# Instructivo de pruebas – Servidor TCP, HTTP y concurrencia

## 1. Requisitos

- Tener instalado WSL2 con Ubuntu.
- Tener GCC instalado.
- Tener cURL instalado.
- Tener los archivos del proyecto: `tcp.c`, `tcp.h`, `http.c`, `http.h` y `main.c`.

Si necesitan instalar las herramientas:
```
sudo apt update
sudo apt install build-essential curl
```

## 2. Acceder a la carpeta del proyecto

Abrir Ubuntu o el sistema operativo variante de linux que tengas instalados por wsl
 y ubicarse en la carpeta donde se encuentra el proyecto.



Por ejemplo:
```
cd /mnt/c/Users/USUARIO/Documents/tp_http/http-lab
```

Reemplazar `USUARIO` por el nombre de usuario de Windows y adaptar la ruta si corresponde.



Comprobar que estén los archivos:
```
ls
```

## 3. Compilar el servidor

Ejecutar:
```
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror tcp.c http.c main.c -o servidor
```

Si no aparecen errores, la compilación fue exitosa.

## 4. Probar el modo secuencial

Iniciar el servidor:
```
./servidor
```

Debería aparecer:
```
Servidor escuchando en http://127.0.0.1:8080 (secuencial)
```

Dejar esta terminal abierta.



Abrir una segunda terminal de Ubuntu y ejecutar las siguientes pruebas:



**Página principal:**
```
curl -i http://127.0.0.1:8080/
```

Resultado esperado: `200 OK`.



**Obtener un elemento:**
```
curl -i http://127.0.0.1:8080/items/42
```

Resultado esperado: `200 OK`.



**Obtener el detalle de un elemento:**
```
curl -i "http://127.0.0.1:8080/items/42?detalle=1"
```

Resultado esperado: `200 OK`.



**Enviar información mediante POST:**
```
curl -i --data-binary "Hola desde Ubuntu" http://127.0.0.1:8080/echo
```

Resultado esperado: `200 OK` y devolución del mismo contenido enviado.



**Ruta inexistente:**
```
curl -i http://127.0.0.1:8080/inexistente
```

Resultado esperado: `404 Not Found`.



Para detener el servidor, volver a la primera terminal y presionar `Ctrl + C`.

## 5. Probar el modo concurrente (fork)

Iniciar el servidor utilizando:
```
./servidor 8080 fork
```

Debería aparecer:
```
Servidor escuchando en http://127.0.0.1:8080 (fork)
```

Dejar esta terminal abierta.

### Prueba de dos clientes simultáneos

Se necesitan tres terminales de Ubuntu:

- Terminal 1: servidor.
- Terminal 2: primer cliente.
- Terminal 3: segundo cliente.

**Terminal 2:**



Ejecutar:
```
curl -i http://127.0.0.1:8080/lento
```

Esta ruta tiene una demora de cinco segundos.



**Inmediatamente después, en la Terminal 3:**



Ejecutar:
```
curl -i http://127.0.0.1:8080/
```

### Resultado esperado

- El primer cliente espera aproximadamente cinco segundos.
- El segundo cliente recibe inmediatamente la respuesta `200 OK`.
- El primer cliente termina su solicitud sin afectar al segundo.
- El servidor continúa aceptando nuevas conexiones.

Esto permite comprobar que el servidor puede atender varias conexiones simultáneamente mediante procesos hijos creados con `fork()`.

## 6. Pruebas adicionales de HTTP

También se pueden probar los siguientes casos:

| Solicitud                          | Resultado esperado     |
| ---------------------------------- | ---------------------- |
| `/items/abc`                       | 400 Bad Request        |
| `/items/42/extra`                  | 404 Not Found          |
| `/items/42?detalle=abc`            | 400 Bad Request        |
| POST `/echo` sin Content-Length    | 400 Bad Request        |
| POST `/echo` con más de 4096 bytes | 413 Content Too Large  |
| Método incorrecto en `/`           | 405 Method Not Allowed |

Para probar el límite de 4096 bytes:
```
head -c 4097 /dev/zero | curl -i --data-binary @- http://127.0.0.1:8080/echo
```

## 7. Finalizar las pruebas

Para detener el servidor, volver a la terminal donde está ejecutándose y presionar:
```
Ctrl + C
```

**Importante:** las pruebas de concurrencia deben realizarse con el servidor iniciado en modo `fork`. Si se inicia sin argumentos, funciona en modo secuencial.



**Objetivo de las pruebas:** verificar el funcionamiento de TCP, el procesamiento de solicitudes HTTP y la atención concurrente de múltiples clientes.