# Del socket a la respuesta

`main.c` abre el listener con `tcp_listen`, acepta cada conexión con `tcp_accept` y entrega el descriptor de cliente a `http_handle`. El servidor escucha solo en IPv4 local (`127.0.0.1`).

| Módulo | Responsabilidad |
| --- | --- |
| [TCP](../tcp.c) | Crear el socket, asociarlo al puerto, escuchar y aceptar conexiones. Si `accept` se interrumpe con `EINTR`, reintenta. |
| [HTTP](../http.c) | Recibir una solicitud acotada, elegir la ruta y escribir una respuesta. No cierra el descriptor del cliente. |
| [Proceso principal](../main.c) | Elegir el modo, pasar el descriptor a HTTP y cerrarlo aun si falla el manejo. |

## Cómo se reparten las conexiones

- **Secuencial:** el proceso principal acepta un cliente, lo atiende y cierra su conexión antes de volver a aceptar.
- **Fork:** el padre crea un hijo, cierra su copia del descriptor del cliente y vuelve a aceptar. El hijo cierra su copia del listener, atiende y cierra al cliente, y sale. El padre recoge hijos terminados con `waitpid` al recibir `SIGCHLD`. Si `fork` falla, el padre cierra al cliente y sigue escuchando.

Por eso un cliente lento bloquea al siguiente en modo secuencial, pero no en modo fork. Compará los dos escenarios en [las pruebas](pruebas.md).
