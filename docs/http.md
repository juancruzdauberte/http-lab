# Contrato HTTP del laboratorio

El servidor atiende una solicitud HTTP/1.1 por conexión. Todas las respuestas incluyen `Content-Length` y `Connection: close`.

| Solicitud | Respuesta |
| --- | --- |
| `GET /` | `200 OK`. |
| `GET /lento` | `200 OK` después de cinco segundos. |
| `GET /items/42` | `200 OK` con `Item 42`. |
| `GET /items/42?detalle=1` | `200 OK` con `Item 42 — vista detallada`. |
| `POST /echo` | `200 OK` con los mismos bytes recibidos, hasta 4096 bytes inclusive. |
| Ruta desconocida | `404 Not Found`. |
| Método no admitido en una ruta conocida | `405 Method Not Allowed`, con `Allow: POST` para `/echo` y `Allow: GET` para las demás. |

## Ítems

El primer `?` separa la ruta de la consulta. La ruta debe tener exactamente un segmento después de `/items/`; si falta o sobra un segmento, devuelve `404`. Si el segmento existe pero no contiene solo dígitos ASCII, devuelve `400`. El ID se trata como texto: conserva los ceros iniciales. Una consulta vacía equivale a omitirla; cualquier consulta no vacía distinta de `detalle=1` devuelve `400`. No hay decodificación de URL ni almacenamiento.

## Eco y plazo de recepción

- `POST /echo` requiere un único `Content-Length` decimal, incluso para un cuerpo vacío. Si falta, se repite o es inválido, responde `400`. Un valor decimal válido mayor a 4096 responde `413`, aunque no entre en un entero de la máquina.
- `Transfer-Encoding` se rechaza con `400`. No hay soporte para chunked.
- El plazo único de tres segundos empieza al entrar en el manejador y usa un reloj monotónico. Compartir encabezados y cuerpo en una lectura, o repartirlos en varias, no cambia el resultado ni reinicia el plazo.
- Si el plazo vence con la solicitud incompleta, el servidor intenta responder `408` y cierra. Si llega EOF antes de tiempo, intenta responder `400`. La demora de `/lento` y la escritura de la respuesta no forman parte de ese plazo.
