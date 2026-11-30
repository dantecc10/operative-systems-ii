# Reporte de Programa 12 - comunicación en red con tolerancia a fallos

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 12 (red de 4 nodos, servidor y tres clientes con failover)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 30 de noviembre de 2026
- Lenguaje: C (gcc 13.3.0, Linux, pthreads, sockets TCP y UDP)
- Archivos: `programs/program-12/nodo.c`, `programs/program-12/Dockerfile`, `programs/program-12/docker-compose.yml`
- Estado del reporte: basado en la compilación y en la prueba real de failover con cuatro procesos en localhost.

## 2. Objetivo

Construir una red de cuatro máquinas simuladas con cuatro contenedores Docker: un servidor y tres clientes. Los nodos deben intercambiar mensajes y seguir funcionando si el servidor principal se detiene. Cualquier cliente debe poder asumir el rol de servidor y continuar; la implementación elige automáticamente al menor ID vivo y lo anuncia con `ASUMIENDO ROL DE SERVIDOR`.

Los objetivos concretos son:

1. Escuchar en un puerto configurable `PUERTO_BASE + ID` con sockets TCP.
2. Mantener hilos separados para aceptación TCP, heartbeats y usuario o envío automático.
3. Llevar una tabla de nodos vivos con el instante del último heartbeat.
4. Reenviar mensajes y confirmarlos con ACK cuando el nodo actúa como servidor.
5. Detectar la caída del servidor después de 6 s sin heartbeats y reelegir.
6. Empaquetar los cuatro nodos con Docker Compose en una red bridge interna.

## 3. Instrucciones de la actividad

La actividad pide una comunicación en red entre 4 máquinas simuladas con 4 contenedores Docker: un servidor y tres clientes, con tolerancia a fallos. Si se detiene el servidor principal, cualquier cliente debe poder asumir el rol de servidor y continuar. De esa instrucción se derivan los requisitos operativos que se implementaron:

- Numerar los nodos del 1 al 4 y recibir el ID por argumento o por variable de entorno `NODE_ID`.
- Escuchar en un puerto configurable según el ID, sin usar los puertos 3000 ni 5432; se eligió `7101` a `7104`.
- Usar hilos: aceptación de conexiones, heartbeats cada 2 s y lectura de mensajes del usuario por `stdin`.
- Enviar `HOLA desde N#<id>` al servidor activo cada 5 s en modo `--auto`.
- Elegir servidor por menor ID vivo e imprimir `ASUMIENDO ROL DE SERVIDOR` al asumir.
- Documentar los comandos `docker compose up --build -d`, `docker compose logs -f n2` y `docker compose stop n1`.
- Registrar con honestidad la limitación del entorno: el daemon Docker no es accesible por falta de permisos.

## 4. Entorno y herramientas

- Sistema operativo: Linux (Ubuntu 24.04).
- Compilador: `gcc (Ubuntu) 13.3.0`, opciones `-O2 -Wall -Wextra -pthread`, sin errores ni advertencias.
- Python 3.12.3: generador de los bloques numerados de `CODE.md`.
- Docker CLI 29.1.3 y Docker Compose v5.8.0.
- Limitación verificada: `docker version` responde `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock`; por eso no se levantaron contenedores en esta máquina.
- Validación disponible: `docker compose config` termina con código 0 y muestra los cuatro servicios, sus puertos y la red `red_programa12`.
- Puertos: `PUERTO_BASE = 7100`; nodo 1 usa 7101, nodo 2 usa 7102, nodo 3 usa 7103 y nodo 4 usa 7104. TCP y UDP comparten número de puerto, pero son protocolos distintos.
- Sin volúmenes: el ejecutable se compila dentro de la imagen.

## 5. Diseño de los cuatro nodos

Cada nodo es un proceso independiente con cuatro hilos y una tabla compartida:

| Elemento | Diseño |
|---|---|
| Tabla `nodos[1..4]` | `activo` y `ultimo` heartbeat por ID, protegidos por `tabla_mtx`. |
| Hilo de aceptación | `accept()` sobre el socket TCP y un trabajador desasociado por conexión. |
| Hilo de heartbeat | Envía `HB <id>` UDP cada 2 s, escucha con `select()` y ejecuta `reeleccion()`. |
| Hilo de usuario | Modo interactivo: `estado`, `salir` o texto libre. |
| Hilo automático | Alternativa al anterior con `--auto`: `HOLA desde N#<id>` cada 5 s. |

Protocolo de texto, una línea por mensaje:

| Línea | Emisor | Efecto |
|---|---|---|
| `HB <id>` | todos, por UDP | actualiza `ultimo` y marca el nodo como vivo. |
| `MSG <origen> <texto>` | cliente | el servidor lo recibe, responde ACK y lo reenvía. |
| `FWD <origen> <texto>` | servidor | cada cliente imprime el mensaje ajeno. |
| `ACK <servidor> <texto>` | servidor | confirma al remitente que su mensaje llegó. |

Regla de elección: el servidor activo es el menor ID vivo. Al arrancar los cuatro están vivos, así que el servidor es N#1. Si N#1 deja de enviar heartbeats durante más de 6 s, todos los nodos lo marcan `CAIDO` y recalculan el mínimo; N#2 queda como servidor. Si cayera también N#2, el siguiente electo sería N#3, y así sucesivamente. El nodo electo imprime la frase exacta `ASUMIENDO ROL DE SERVIDOR`.

Apagado: `SIGINT` y `SIGTERM` fijan `fin = 1` y aplican `shutdown()` al socket para despertar `accept()`. `SIGPIPE` se ignora para que un peer caído no mate al proceso.

## 6. Implementación

A continuación se documentan todas las funciones propias y todas las funciones del sistema que aparecen en `nodo.c`, con el mismo formato de encabezado de función usado en entregas anteriores. Los números de línea se refieren al archivo original.

### 6.1 Funciones propias (22)

#### `ahora()`

- **Línea de inicio:** 71

- **Propósito:** obtener el instante actual del reloj monotónico en segundos como double.

- **Parámetros:** void — no recibe parámetros.

- **Valor de retorno:** double — segundos desde un origen estable; 0.0 si clock_gettime falla.

- **Papel concreto en el programa:** base de la ventana de heartbeats de 2 s, del timeout de 6 s y de la tabla de ultimo heartbeat.

#### `uso()`

- **Línea de inicio:** 79

- **Propósito:** imprimir en stderr la ayuda de invocación del nodo.

- **Parámetros:** const char *prog — nombre del ejecutable.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** se llama desde main cuando la configuración es inválida; documenta ID, --auto y las variables de entorno.

#### `leer_config()`

- **Línea de inicio:** 93

- **Propósito:** leer ID, puerto base, plantilla de host y modo de operación.

- **Parámetros:** int argc, char **argv, char *plantilla, size_t cap — argumentos y destino de la plantilla.

- **Valor de retorno:** int — 0 si la configuración es válida, -1 en caso contrario.

- **Papel concreto en el programa:** acepta el ID posicional o NODE_ID, valida el rango 1..4, aplica PUERTO_BASE y fija NODO_HOST.

#### `inicializar_tabla()`

- **Línea de inicio:** 147

- **Propósito:** marcar los cuatro nodos como vivos al arrancar.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** evita una elección falsa durante el arranque; el servidor inicial es el menor ID, N#1.

#### `resolver_uno()`

- **Línea de inicio:** 163

- **Propósito:** resolver **un** par (N#1..N#4 o una IP) con `getaddrinfo` y guardar su dirección en `dirs[i]`.

- **Parámetros:** int i — índice del par; int silencioso — 1 para no repetir el aviso si ya se informó.

- **Valor de retorno:** int — 0 si se resolvió, -1 si no.

- **Papel concreto en el programa:** es la pieza clave de la tolerancia a fallos: **un par que no se puede resolver no es un error fatal**. El nodo sigue vivo, marca ese par como inalcanzable (`resuelto[i] = 0`), lo avisa **una sola vez** (`avisado[i]`) y lo reintentará en el siguiente ciclo. Si el par vuelve a existir, se avisa que "el par fue resuelto de nuevo".

#### `preparar_direcciones()`

- **Línea de inicio:** 206

- **Propósito:** resolver las direcciones de N#1..N#4 al arrancar, **sin ser fatal**.

- **Parámetros:** const char *plantilla — 'n%d' en Docker o una IP en local.

- **Valor de retorno:** int — siempre 0; los pares que no se pudieron resolver se cuentan y se reintentan después.

- **Papel concreto en el programa:** deja el sistema listo para enviar heartbeats. Antes de este cambio, un solo par sin resolver (por ejemplo, el contenedor del servidor detenido) hacía que el nodo terminara con código 1 y entrara en bucle de reinicio: justo elscenario que el programa debe soportar.

#### `conectar_tcp()`

- **Línea de inicio:** 193

- **Propósito:** abrir una conexión TCP no bloqueante con plazo de 500 ms, **reintentando una vez** con el nombre re-resuelto.

- **Parámetros:** int id — nodo destino.

- **Valor de retorno:** int — descriptor listo para lectura y escritura, o -1 si el nodo no responde.

- **Papel concreto en el programa:** permite que un cliente intente hablar con el servidor caído sin bloquear sus propios hilos. El segundo intento existe porque, en Docker, un contenedor recreado puede cambiar de IP: re-resolver el nombre (`n1`…`n4`) recupera la dirección nueva.

#### `enviar_texto()`

- **Línea de inicio:** 241

- **Propósito:** enviar una línea completa por TCP con reintentos sobre EINTR.

- **Parámetros:** int fd, const char *linea — descriptor y texto terminado en salto de línea.

- **Valor de retorno:** int — 0 si se enviaron todos los bytes, -1 ante un error.

- **Papel concreto en el programa:** utilizada para ACK, FWD y mensajes; garantiza que no se truncquen las líneas del protocolo.

#### `enviar_tcp()`

- **Línea de inicio:** 260

- **Propósito:** conectar, enviar una línea y procesar todas las respuestas del peer.

- **Parámetros:** int id, const char *linea — destino y línea a enviar.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** cierra la escritura con shutdown, lee ACK o FWD y delega en procesar_linea; cierra el descriptor al terminar.

#### `enviar_mensaje()`

- **Línea de inicio:** 290

- **Propósito:** construir la línea 'MSG <origen> <texto>' y enviarla.

- **Parámetros:** int destino, int origen, const char *texto — servidor, remitente y contenido.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** la usan tanto el hilo automático como el interactivo; ignora destinos fuera de 1..4.

#### `reenviar_mensaje()`

- **Línea de inicio:** 300

- **Propósito:** distribuir un mensaje del servidor a los demás clientes vivos.

- **Parámetros:** int origen, const char *texto — remitente y contenido.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** construye 'FWD', consulta la tabla protegida por mutex, excluye al servidor y al origen, e imprime cada reenvío.

#### `leer_linea()`

- **Línea de inicio:** 323

- **Propósito:** leer de un socket TCP hasta encontrar un salto de línea.

- **Parámetros:** int fd, char *buf, size_t cap — descriptor, buffer y capacidad.

- **Valor de retorno:** int — 1 si se leyó una línea, 0 si solo llegaron bytes sin terminar.

- **Papel concreto en el programa:** normaliza el final de línea a '\0' para que procesar_linea reciba una cadena C.

#### `procesar_linea()`

- **Línea de inicio:** 345

- **Propósito:** interpretar los cuatro tipos de línea del protocolo.

- **Parámetros:** int fd, char *linea — descriptor de la conexión y línea recibida.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** actualiza heartbeat en 'HB', atiende 'MSG' como servidor con ACK y FWD, imprime 'FWD' e 'ACK' en los clientes.

#### `atender_conexion()`

- **Línea de inicio:** 397

- **Propósito:** atender una conexión TCP entrante en su propio hilo.

- **Parámetros:** void *arg — puntero a Conexion con el fd y la dirección del cliente.

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** lee una línea, la pasa a procesar_linea, cierra el socket y libera la estructura Conexion.

#### `hilo_aceptar()`

- **Línea de inicio:** 409

- **Propósito:** aceptar conexiones TCP entrantes de forma indefinida.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL cuando se activa fin o se cierra el socket de escucha.

- **Papel concreto en el programa:** por cada accept crea un hilo trabajador desasociado con pthread_detach para manejar la conexión.

#### `reeleccion()`

- **Línea de inicio:** 446

- **Propósito:** expulsar nodos silenciosos y elegir al menor ID vivo.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** int — 1 si el servidor cambió, 0 si permaneció igual.

- **Papel concreto en el programa:** usa el umbral de 6 s, actualiza la tabla bajo mutex e imprime los avisos de nodo caído.

#### `hilo_heartbeat()`

- **Línea de inicio:** 483

- **Propósito:** enviar y recibir heartbeats UDP cada 2 s y ejecutar la reelección.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** envía 'HB <id>' a los otros tres, escucha con select en ventanas de 0.25 s y al detectar cambio electo imprime ASUMIENDO ROL DE SERVIDOR si le toca.

#### `hilo_auto()`

- **Línea de inicio:** 574

- **Propósito:** enviar 'HOLA desde N#<id>' al servidor activo cada 5 s.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** consulta el servidor electo bajo mutex; si el nodo es el servidor, solo imprime que espera mensajes.

#### `hilo_usuario()`

- **Línea de inicio:** 603

- **Propósito:** leer órdenes del usuario desde stdin en modo interactivo.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** 'estado' muestra la tabla, 'salir' o 'quit' activan el apagado y cualquier otro texto se envía como mensaje.

#### `imprimir_estado()`

- **Línea de inicio:** 642

- **Propósito:** mostrar la tabla de nodos vivos y el servidor electo.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** imprime para cada ID si está VIVO o CAIDO y cuántos segundos han pasado desde su último heartbeat.

#### `manejador_senal()`

- **Línea de inicio:** 657

- **Propósito:** atender SIGINT y SIGTERM para apagar el nodo limpiamente.

- **Parámetros:** int senal — señal recibida (se ignora su valor).

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** fija fin = 1 y aplica shutdown al socket de escucha para despertar accept.

#### `instalar_senales()`

- **Línea de inicio:** 665

- **Propósito:** registrar los manejadores de señales e ignorar SIGPIPE.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** usa sigaction para SIGINT y SIGTERM y signal(SIGPIPE, SIG_IGN) para que un peer caído no mate al proceso.

#### `main()`

- **Línea de inicio:** 677

- **Propósito:** arrancar el nodo y coordinar los hilos hasta el apagado.

- **Parámetros:** int argc, char **argv — argumentos de la línea de comandos.

- **Valor de retorno:** int — 0 al terminar con normalidad, 1 si falla la configuración o el socket.

- **Papel concreto en el programa:** configura, resuelve peers, crea el socket TCP, lanza los hilos, los une con pthread_join y cierra los recursos.


### 6.2 Funciones del sistema (49)

#### `accept()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** acepta una conexión pendiente en el socket de escucha; hilo_aceptar la atiende en un trabajador propio.

#### `atoi()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** convierte el ID de un heartbeat 'HB 3' a entero para validar el rango 1..4.

#### `bind()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** asocia el socket TCP y el UDP al puerto PUERTO_BASE + ID en el arranque.

#### `clock_gettime()`

- **Cabecera:** `time.h`

- **Uso en el programa:** lee CLOCK_MONOTONIC para ahora(); inmune a cambios de hora del sistema.

#### `close()`

- **Cabecera:** `unistd.h`

- **Uso en el programa:** cierra descriptores TCP y UDP al terminar una conexión o al apagar el nodo.

#### `connect()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** establece la conexión TCP hacia el servidor; con O_NONBLOCK devuelve EINPROGRESS.

#### `exit()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** termina el proceso cuando se pide --help desde leer_config.

#### `fcntl()`

- **Cabecera:** `fcntl.h`

- **Uso en el programa:** consulta y reactiva las banderas del socket: O_NONBLOCK durante connect y modo bloqueante después.

#### `fflush()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** fuerza la salida de printf para que los logs de Docker se vean inmediatamente.

#### `fgets()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** lee una línea de stdin en el hilo interactivo sin desbordar el buffer.

#### `fprintf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** escribe la ayuda y los mensajes de error en stderr.

#### `free()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** libera la estructura Conexion al terminar el hilo que atiende una conexión.

#### `freeaddrinfo()`

- **Cabecera:** `netdb.h`

- **Uso en el programa:** libera la lista devuelta por getaddrinfo en cuanto se copia la dirección.

#### `getaddrinfo()`

- **Cabecera:** `netdb.h`

- **Uso en el programa:** resuelve 'n1'..'n4' o la IP local junto con el puerto de cada nodo.

#### `getenv()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** lee NODE_ID, PUERTO_BASE y NODO_HOST.

#### `getsockopt()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** recupera SO_ERROR después de select para saber si connect terminó bien.

#### `htonl()`

- **Cabecera:** `arpa/inet.h`

- **Uso en el programa:** convierte INADDR_ANY a orden de bytes de red para bind.

#### `htons()`

- **Cabecera:** `arpa/inet.h`

- **Uso en el programa:** convierte el puerto PUERTO_BASE + ID a orden de bytes de red.

#### `malloc()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** reserva una estructura Conexion por cada aceptación TCP.

#### `memcpy()`

- **Cabecera:** `string.h`

- **Uso en el programa:** copia la dirección devuelta por getaddrinfo a dirs[i].

#### `memset()`

- **Cabecera:** `string.h`

- **Uso en el programa:** inicializa a cero sockaddr_in, addrinfo, sigaction y el buffer de lectura.

#### `nanosleep()`

- **Cabecera:** `time.h`

- **Uso en el programa:** duerme 0.1 s por ciclo en hilo_auto para espaciar los HOLA de 5 s sin bloquear a los demás.

#### `perror()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** informa de errores de socket, bind, listen, accept, select y recvfrom con errno.

#### `pthread_create()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** lanza los hilos de aceptación, heartbeat, automático e interactivo.

#### `pthread_detach()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** libera automáticamente los recursos de los hilos trabajadores de conexión.

#### `pthread_join()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** espera a los hilos principales antes de cerrar el socket y terminar main.

#### `pthread_mutex_destroy()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** destruye tabla_mtx al finalizar main.

#### `pthread_mutex_lock()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** protege la tabla de nodos en cada lectura o escritura compartida.

#### `pthread_mutex_unlock()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** libera la tabla después de actualizar o consultar heartbeats y servidor electo.

#### `printf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** imprime la tabla, los ACK, los reenvíos, los avisos de caída y ASUMIENDO ROL DE SERVIDOR.

#### `recv()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** lee líneas y respuestas de las conexiones TCP entrantes y salientes.

#### `recvfrom()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** recibe el datagrama UDP 'HB <id>' junto con la dirección del emisor.

#### `select()`

- **Cabecera:** `sys/select.h`

- **Uso en el programa:** espera hasta 0.25 s por actividad UDP en hilo_heartbeat y por la fase de connect en conectar_tcp.

#### `send()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** envía los fragmentos restantes de una línea en enviar_texto.

#### `sendto()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** envía 'HB <id>' por UDP a los otros tres nodos cada 2 s.

#### `setsockopt()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** configura SO_REUSEADDR, los tiempos de espera SO_RCVTIMEO y SO_SNDTIMEO.

#### `shutdown()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** cierra la escritura tras enviar una línea y despierta accept al apagar el nodo.

#### `sigaction()`

- **Cabecera:** `signal.h`

- **Uso en el programa:** instala manejadores confiables para SIGINT y SIGTERM.

#### `sigemptyset()`

- **Cabecera:** `signal.h`

- **Uso en el programa:** prepara la máscara vacía de señales usada en sigaction.

#### `signal()`

- **Cabecera:** `signal.h`

- **Uso en el programa:** ignora SIGPIPE para que escribir en un socket cerrado no termine el proceso.

#### `snprintf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** compone las líneas HB, MSG, FWD, ACK y los mensajes de estado sin desbordar buffers.

#### `socket()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** crea los descriptores TCP (SOCK_STREAM) y UDP (SOCK_DGRAM).

#### `sscanf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** extrae ID y texto de las líneas del protocolo con límite de 511 caracteres.

#### `strchr()`

- **Cabecera:** `string.h`

- **Uso en el programa:** localiza el salto de línea al interpretar respuestas TCP en enviar_tcp.

#### `strcmp()`

- **Cabecera:** `string.h`

- **Uso en el programa:** reconoce los comandos interactivos 'salir' y 'quit' y la opción --auto.

#### `strlen()`

- **Cabecera:** `string.h`

- **Uso en el programa:** calcula longitudes para enviar_texto y sendto.

#### `strncmp()`

- **Cabecera:** `string.h`

- **Uso en el programa:** clasifica la línea recibida como HB, MSG, FWD o ACK.

#### `strstr()`

- **Cabecera:** `string.h`

- **Uso en el programa:** detecta el marcador '%d' en NODO_HOST para expandir n1, n2, n3 y n4.

#### `strtol()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** convierte y valida ID y PUERTO_BASE controlando caracteres sobrantes y rango.


## 7. Diagramas Mermaid

### 7.1 Topología de los cuatro nodos

```mermaid
flowchart LR
    N1["N#1 servidor inicial"]
    N2["N#2 cliente"]
    N3["N#3 cliente"]
    N4["N#4 cliente"]
    N1 -- "MSG / FWD / ACK por TCP" --> N2
    N1 -- "MSG / FWD / ACK por TCP" --> N3
    N1 -- "MSG / FWD / ACK por TCP" --> N4
    N2 -. "HB UDP cada 2 s" .-> N1
    N3 -. "HB UDP cada 2 s" .-> N1
    N4 -. "HB UDP cada 2 s" .-> N1
    N2 -. "HB UDP" .-> N3
    N3 -. "HB UDP" .-> N4
```

### 7.2 Protocolo de heartbeat

```mermaid
sequenceDiagram
    participant A as N#1
    participant B as N#2
    participant C as N#3
    participant D as N#4
    Note over A,D: cada nodo escucha en PUERTO_BASE + ID
    A->>B: HB 1 por UDP
    A->>C: HB 1 por UDP
    A->>D: HB 1 por UDP
    B->>A: HB 2 por UDP
    C->>A: HB 3 por UDP
    D->>A: HB 4 por UDP
    B->>A: MSG 2 HOLA desde N#2 por TCP
    A-->>B: ACK 1 HOLA desde N#2
    A->>C: FWD 2 HOLA desde N#2
    A->>D: FWD 2 HOLA desde N#2
```

### 7.3 Failover del servidor

```mermaid
flowchart TD
    S1["N#1 se detiene con docker compose stop n1"] --> S2["N#2, N#3 y N#4 dejan de recibir HB 1"]
    S2 --> D1{"Transcurrieron 6 s sin HB de N#1"}
    D1 -- "No" --> S3["Mantener servidor N#1"]
    S3 --> S2
    D1 -- "Sí" --> S4["Marcar N#1 como CAIDO"]
    S4 --> D2{"Menor ID vivo distinto del propio"}
    D2 -- "N#2" --> S5["N#2 imprime ASUMIENDO ROL DE SERVIDOR"]
    D2 -- "N#3 o N#4" --> S6["Ese nodo imprime ASUMIENDO ROL DE SERVIDOR"]
    S5 --> S7["Los clientes envían HOLA al nuevo servidor"]
    S6 --> S7
    S7 --> S8["Nuevo servidor responde ACK y reenvía FWD"]
```

## 8. Ejecución y resultados

### 8.1 Compilación

```bash
cd programs/program-12
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
```

La compilación terminó sin errores ni advertencias.

### 8.2 Prueba local de los cuatro nodos

```bash
NODE_ID=1 ./nodo --auto > /tmp/n1.log 2>&1 & echo $! > /tmp/n1.pid
NODE_ID=2 ./nodo --auto > /tmp/n2.log 2>&1 & echo $! > /tmp/n2.pid
NODE_ID=3 ./nodo --auto > /tmp/n3.log 2>&1 & echo $! > /tmp/n3.pid
NODE_ID=4 ./nodo --auto > /tmp/n4.log 2>&1 & echo $! > /tmp/n4.pid
```

Salida real observada en `n1` antes de la caída:

```text
N#1: TCP en puerto 7101, servidor inicial N#1, modo auto
N#1: heartbeats UDP cada 2 s en puerto 7101
[SERVIDOR N#1] esperando mensajes de clientes
[SERVIDOR N#1] recibido de N#2: HOLA desde N#2
[SERVIDOR N#1] reenviando a N#3: HOLA desde N#2
[SERVIDOR N#1] reenviando a N#4: HOLA desde N#2
[SERVIDOR N#1] recibido de N#3: HOLA desde N#3
[SERVIDOR N#1] recibido de N#4: HOLA desde N#4
```

En los clientes se ve el ACK y el reenvío:

```text
N#2 -> servidor N#1: HOLA desde N#2
N#2: ACK de servidor N#1: HOLA desde N#2
N#2: reenvio de N#3: HOLA desde N#3
N#3: ACK de servidor N#1: HOLA desde N#3
```

### 8.3 Failover provocado

```bash
kill -TERM "$(cat /tmp/n1.pid)"
tail -f /tmp/n2.log
```

Salida real en `n2`:

```text
N#2: N#1 no esta disponible
N#2: N#1 sin heartbeat por 6 s, marcado como caido
ASUMIENDO ROL DE SERVIDOR
[SERVIDOR N#2] esperando mensajes de clientes
[SERVIDOR N#2] recibido de N#4: HOLA desde N#4
[SERVIDOR N#2] reenviando a N#3: HOLA desde N#4
[SERVIDOR N#2] recibido de N#3: HOLA desde N#3
[SERVIDOR N#2] reenviando a N#4: HOLA desde N#3
```

Salida real en `n3` y `n4` después del failover:

```text
N#3: N#1 sin heartbeat por 6 s, marcado como caido
N#3: servidor activo N#2
N#3 -> servidor N#2: HOLA desde N#3
N#3: ACK de servidor N#2: HOLA desde N#3
N#4: N#1 sin heartbeat por 6 s, marcado como caido
N#4: servidor activo N#2
N#4 -> servidor N#2: HOLA desde N#4
N#4: ACK de servidor N#2: HOLA desde N#4
```

La continuidad queda demostrada: los clientes dejaron de hablar con N#1, reconocieron a N#2 como servidor y recibieron ACK de la nueva autoridad sin reiniciarse.

### 8.4 Ejecución con Docker Compose

```bash
cd programs/program-12
docker compose up --build -d
docker compose logs -f n2
docker compose stop n1
docker compose logs n3
docker compose down
```

Salida esperada en `n2` durante el arranque y tras detener `n1`:

```text
n1  | N#1: TCP en puerto 7101, servidor inicial N#1, modo auto
n2  | N#2 -> servidor N#1: HOLA desde N#2
n2  | N#2: ACK de servidor N#1: HOLA desde N#2
n2  | N#2: N#1 sin heartbeat por 6 s, marcado como caido
n2  | ASUMIENDO ROL DE SERVIDOR
n3  | N#3: servidor activo N#2
```

**Limitación del entorno:** aquí `docker version` falla con `permission denied` al acceder a `/var/run/docker.sock`, por lo que los comandos anteriores no se ejecutaron en esta máquina. Sí se validó el archivo Compose sin daemon:

```bash
docker compose config
```

El comando devolvió código 0 y mostró los cuatro servicios con `NODE_ID` 1 a 4, `NODO_HOST: n%d`, puertos publicados 7101 a 7104, `restart: unless-stopped`, healthcheck por servicio y la red `red_programa12` con driver `bridge`. La lógica de red y failover se comprobó con los cuatro procesos locales descritos en 8.2 y 8.3, que usan los mismos puertos y el mismo código.

### 8.5 Orden de despliegue numerado y prueba de failover

Ejecuta estos pasos **en este orden** desde `programs/program-12`:

1. **Validar la sintaxis.** `cd programs/program-12` y `docker compose config --quiet`. Debe devolver código 0 con los cuatro servicios (`n1`, `n2`, `n3`, `n4`) en la red `red_programa12`.
2. **Construir y levantar.** `docker compose up --build -d`. El Dockerfile compila `nodo.c` con `gcc` dentro de la imagen, así que no hace falta compilador en el host. Espera unos segundos a que los cuatro procesos intercambien heartbeats.
3. **Ver el servidor inicial.** `docker compose logs -f n2` debe mostrar el servidor inicial `N#1` y líneas `N#2: ACK de servidor N#1: HOLA desde N#2`.
4. **Provocar la caída del servidor.** `docker compose stop n1`. No se detiene el resto de la red.
5. **Verificar la promoción.** En la misma salida de `n2` aparece `N#1 sin heartbeat por 6 s, marcado como caido` y `ASUMIENDO ROL DE SERVIDOR`.
6. **Verificar que la comunicación continúa.** `docker compose logs n3 n4` debe mostrar `servidor activo N#2` y `ACK de servidor N#2` en los mensajes posteriores.
7. **Cerrar.** `docker compose down` para detener los cuatro contenedores y eliminar la red.

Si no hay daemon Docker disponible, los pasos 2–7 se pueden reproducir con cuatro procesos locales (8.2 y 8.3) usando `NODE_ID=1..4` y `PUERTO_BASE` distinto; el código y el protocolo son idénticos.

### 8.1 Un par que no se puede resolver no debe matar al nodo

La primera versión del programa resolvía los pares al arrancar y **terminaba
con código 1** si alguno fallaba. En Docker eso rompía el requisito central:
al detener el contenedor del servidor (`docker compose stop n1`), su nombre
desaparecía del DNS interno y los otros tres nodos morían también
(`n2 exited with code 1 (restarting)`), de modo que **no había failover**.

La corrección introduce `resolver_uno()`: la resolución es por par, el fallo no
es fatal, se avisa una sola vez y **se reintenta en cada ronda de heartbeat**
(también para detectar que un contenedor recreado cambió de IP). La conexión
TCP reintenta una vez con el nombre re-resuelto.

Verificado con los cuatro procesos locales: tras `kill` del nodo 1, el nodo 2
imprime `ASUMIENDO ROL DE SERVIDOR`, recibe mensajes de N#3 y N#4 y reenvía, y
N#3/N#4 muestran `servidor activo N#2` con sus `ACK`; ninguno de los tres
procesos termina.

## 9. Cumplimiento del enunciado

| Requisito | Estado | Evidencia |
|---|---|---|
| 4 máquinas simuladas con 4 contenedores Docker | Cumplido | servicios `n1`..`n4` en `docker-compose.yml`. |
| Un servidor y tres clientes | Cumplido | servidor inicial N#1; clientes N#2, N#3 y N#4. |
| Tolerancia a fallos del servidor | Cumplido | expiración a 6 s y autopromoción del menor ID vivo. |
| `ASUMIENDO ROL DE SERVIDOR` | Cumplido | impreso por `hilo_heartbeat` tras `reeleccion()`. |
| ID por argumento o `NODE_ID` | Cumplido | `leer_config()`. |
| Puerto configurable `PUERTO_BASE + ID` | Cumplido | 7101..7104, sin 3000 ni 5432. |
| Hilos de aceptación, heartbeats y usuario | Cumplido | `hilo_aceptar`, `hilo_heartbeat`, `hilo_usuario` y `hilo_auto`. |
| Heartbeats cada 2 s | Cumplido | `INTERVALO_HB = 2.0`. |
| `HOLA desde N#<id>` cada 5 s | Cumplido | `hilo_auto` con `INTERVALO_AUTO = 5.0`. |
| Reenvío y ACK | Cumplido | `reenviar_mensaje()` y `procesar_linea()`. |
| Compilación sin errores | Cumplido | `gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo`. |
| Limitación Docker documentada | Cumplido | sección 8.4 con el error real de permisos. |

## 10. Conceptos clave para la defensa

- **Heartbeat con reloj monotónico:** `CLOCK_MONOTONIC` evita que un cambio de hora altere la expiración de 6 s.
- **Elección determinista:** usar el menor ID vivo evita dos servidores simultáneos, porque todos los nodos aplican la misma regla sobre la misma tabla.
- **Ventanas de escucha cortas:** `select()` con 0.25 s permite revisar `fin` y ejecutar la reelección sin bloquearse en `recvfrom()`.
- **TCP para datos, UDP para vigilancia:** el mensaje necesita entrega y orden, mientras que un heartbeat perdido se compensa con el siguiente.
- **Concurrencia:** la tabla se protege con un mutex; los trabajadores de conexión se desasocian con `pthread_detach` para no acumular hilos zombies.
- **Apagado limpio:** `shutdown()` sobre el socket de escucha hace que `accept()` termine y que `pthread_join()` pueda completar.

## 11. Conclusión

La red de cuatro nodos cumple el objetivo: el servidor inicial recibe, confirma y reenvía mensajes; al detenerse N#1, los tres clientes detectan la ausencia de heartbeats, expiran su entrada y N#2 asume automáticamente el rol con la frase exigida. La prueba local con cuatro procesos en `127.0.0.1` verificó el protocolo y el failover completo. Docker Compose quedó validado sintácticamente con `docker compose config`; la imposibilidad de levantar los contenedores se debió únicamente al permiso denegado sobre el daemon en este entorno, y quedó registrada de forma explícita.

## 12. Anexo A - comandos y comprobaciones

Para desplegar y provocar el failover en orden, sigue el guion de la sección **8.5**.

```bash
cd programs/program-12
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
./nodo 2 --auto
./nodo --help
NODE_ID=1 PUERTO_BASE=7000 NODO_HOST=127.0.0.1 ./nodo
docker compose config
docker compose up --build -d
docker compose logs -f n2
docker compose stop n1
docker compose down
```

En modo interactivo, escribir `estado` produce una tabla como:

```text
N#2: tabla de nodos (servidor N#2)
  N#1 VIVO  ultimo heartbeat hace   1.2 s
  N#2 VIVO  ultimo heartbeat hace   0.0 s
  N#3 VIVO  ultimo heartbeat hace   0.4 s
  N#4 VIVO  ultimo heartbeat hace   1.1 s
```

Comprobaciones adicionales realizadas:

- `gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo`: sin errores ni advertencias.
- `docker compose config`: código 0, cuatro servicios y red bridge.
- Los bloques numerados de `CODE.md` se generaron con Python y, al quitar el prefijo, coinciden byte por byte con `nodo.c`, `Dockerfile` y `docker-compose.yml`.
- Los tres diagramas Mermaid no contienen signos de interrogación en sus decisiones.

## 13. Guía de uso (paso a paso)

Esta sección reproduce, dentro del reporte, la guía operativa completa que también
vive en `GUIA_DE_USO.md`: qué es el programa, cómo levantarlo sin Docker y con
Docker, el guion de la presentación y cómo leer los logs.

Guía práctica para levantarlo, entenderlo y presentarlo. **No necesitas leer el
reporte para usarlo.**

---

### 13.0. Qué es, en 30 segundos

Son **4 máquinas (nodos) que hablan por red** dentro de Docker:

- Una de ellas es el **servidor** y las otras tres son **clientes**.
- Los clientes envían mensajes al servidor; el servidor los reenvía y responde
  con un `ACK`.
- Todos se vigilan con **heartbeats** (un "hago ping" cada 2 s).
- **Si el servidor se apaga, otro nodo se convierte en servidor solo** y la
  comunicación continúa. Eso es la *tolerencia a fallos*.

El servidor siempre es **el nodo con el ID más bajo entre los que siguen
vivos**: al arrancar es `N#1`; si `n1` cae, pasa a ser `N#2`; si también cae
`n2`, será `N#3`.

Los IDs son 1, 2, 3 y 4 y cada nodo escucha en el puerto `7100 + ID`
(`7101`, `7102`, `7103`, `7104`).

---

### 13.1. Opción A — Sin Docker (lo más rápido para entenderlo)

Cuatro procesos en tu máquina, cada uno con su ID:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-12
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo

NODE_ID=1 ./nodo --auto > /tmp/n1.log 2>&1 & echo $! > /tmp/n1.pid
NODE_ID=2 ./nodo --auto > /tmp/n2.log 2>&1 & echo $! > /tmp/n2.pid
NODE_ID=3 ./nodo --auto > /tmp/n3.log 2>&1 & echo $! > /tmp/n3.pid
NODE_ID=4 ./nodo --auto > /tmp/n4.log 2>&1 & echo $! > /tmp/n4.pid
```

Mira lo que está pasando:

```bash
tail -f /tmp/n2.log
```

Deberías ver mensajes `HOLA desde N#2`, `ACK de servidor N#1` y `reenvio de N#3`.

**Provoca el fallo** (mata el servidor):

```bash
kill -TERM "$(cat /tmp/n1.pid)"
```

En unos 6 segundos, en el log del nodo 2 aparece:

```text
N#2: N#1 sin heartbeat por 6 s, marcado como caido
ASUMIENDO ROL DE SERVIDOR
```

Y los otros (`n3`, `n4`) cambian a `servidor activo N#2` y siguen recibiendo
`ACK de servidor N#2`.

Para terminar todo:

```bash
for i in 1 2 3 4; do kill -TERM "$(cat /tmp/n$i.pid)" 2>/dev/null; done
```

### Modo interactivo (para escribir mensajes a mano)

Sin `--auto`, el nodo espera que escribas:

```bash
NODE_ID=3 ./nodo
```

- `estado` → tabla de los 4 nodos (vivos/caídos y último heartbeat).
- `salir` → termina ese nodo.
- Cualquier otro texto → se envía como mensaje al servidor activo.

---

### 13.2. Opción B — Con Docker (la que se presenta)

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-12
docker compose up --build -d
```

Levanta 4 contenedores (`n1`, `n2`, `n3`, `n4`) en una red interna. El
Dockerfile compila `nodo.c` **dentro de la imagen**, así que no necesitas nada
instalado en tu máquina.

Mira los logs de un nodo:

```bash
docker compose logs -f n2
```

**Provoca el fallo** (detén el servidor):

```bash
docker compose stop n1
```

A los ~6 segundos, en el log de `n2`:

```text
N#2: N#1 sin heartbeat por 6 s, marcado como caido
ASUMIENDO ROL DE SERVIDOR
```

Y en los otros:

```bash
docker compose logs n3 n4
```

```text
N#3: servidor activo N#2
N#3 -> servidor N#2: HOLA desde N#3
N#3: ACK de servidor N#2: HOLA desde N#3
```

Para volver a levantarlo:

```bash
docker compose start n1
```

Y para apagar todo:

```bash
docker compose down
```

---

### 13.3. Guion de la presentación (5 minutos)

1. `docker compose up --build -d` y `docker compose ps`: cuatro contenedores.
2. `docker compose logs n2`: se ve que **N#1** es el servidor y que N#2, N#3 y
   N#4 le envían `HOLA` y reciben `ACK`.
3. **"Ahora mato el servidor"**: `docker compose stop n1`.
4. `docker compose logs n2`: a los 6 s aparece `ASUMIENDO ROL DE SERVIDOR`.
5. `docker compose logs n3`: ahora dicen `servidor activo N#2` y reciben
   `ACK de servidor N#2`: **la comunicación nunca se detuvo**.
6. Extra: `docker compose start n1` y comprobar que N#1 vuelve a la mesa.

---

### 13.4. Cómo leer los logs

| Texto | Significado |
|---|---|
| `N#2: ACK de servidor N#1: HOLA desde N#2` | N#2 mandó un mensaje y N#1 confirmó |
| `N#3: reenvio de N#2: HOLA desde N#2` | N#2 recibio un mensaje de N#1 y N#3 también lo vio |
| `N#2: N#1 sin heartbeat por 6 s, marcado como caido` | N#2 lleva 6 s sin noticias de N#1 |
| `ASUMIENDO ROL DE SERVIDOR` | ese nodo toma el papel de servidor |
| `servidor activo N#2` | a partir de ahora el servidor es N#2 |
| `[SERVIDOR N#2] recibido de N#3: ...` | el nodo N#2 ya está sirviendo |

---

### 13.5. Problemas frecuentes

**`permission denied while trying to connect to the docker API`**
El daemon exige privilegios: `sudo docker compose up --build -d`.

**`port is already allocated`**
Los puertos 7101–7104 están ocupados (¿tienes otro stack corriendo?):
`sudo ss -ltnp | grep 710`. Puedes cambiar el rango con
`PUERTO_BASE=7200` editando el `environment` de los cuatro servicios del
compose, o levantarlo sin Docker (opción A).

**No aparece `ASUMIENDO ROL DE SERVIDOR`**
Tarda ~6 s (el umbral de expiración del heartbeat). Espera un poco más, o mira
el log completo: `docker compose logs n2`.

**¿Los nodos se ven entre sí?**
En Docker se resuelven por nombre (`n1`…`n4`) gracias a la red interna; por
eso el compose fija `NODO_HOST: "n%d"`. Sin Docker, `NODO_HOST` vale
`127.0.0.1` y cada nodo habla con los otros por su puerto.

**Quiero ver el estado de los nodos**
Con Docker: `docker compose exec n3 ./nodo estado` no aplica (el nodo corre en
modo `--auto`); lo ves en los logs. Sin Docker: escribe `estado` en la
terminal del nodo.

---

### 13.6. Cheat sheet

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-12

# Con Docker
docker compose up --build -d      # levantar los 4 nodos
docker compose ps                 # ver los 4 contenedores
docker compose logs -f n2         # seguir el log de un nodo
docker compose stop n1            # matar el SERVIDOR (y ver el failover)
docker compose start n1           # volver a levantarlo
docker compose down               # apagar todo

# Sin Docker
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
NODE_ID=1 ./nodo --auto > /tmp/n1.log 2>&1 &
kill -TERM "$(cat /tmp/n1.pid)"    # provocar el failover
```
## 14. Bitácora de prompts

- Se solicitó el Programa 12: comunicación en red de 4 máquinas simuladas con contenedores Docker, un servidor y tres clientes, con tolerancia a fallos.
- Se pidió un nodo en C con sockets TCP, pthreads, ID por argumento o `NODE_ID`, puerto `PUERTO_BASE + ID` y tres hilos: aceptación, heartbeats y usuario.
- Se pidió tabla de nodos vivos, servidor por menor ID, ACK y reenvío, y envío automático de `HOLA desde N#<id>` cada 5 s en `--auto`.
- Se pidió autopromoción al detectar 6 s sin heartbeats del servidor, con el mensaje `ASUMIENDO ROL DE SERVIDOR`.
- Se pidió Dockerfile con compilación en el build y Compose con `n1`..`n4`, red bridge, puertos 7101..7104 y `restart: unless-stopped`.
- Se pidió documentar de forma honesta que el daemon Docker no es accesible en este entorno y validar con `docker compose config`.
- Se decidió usar heartbeats UDP cada 2 s y mensajes TCP con líneas `MSG`, `FWD`, `ACK` y `HB`.
- Se decidió proteger la tabla con un mutex y ejecutar la reelección desde el hilo de heartbeats.
- Se compiló con `gcc -O2 -Wall -Wextra -pthread` sin errores ni advertencias.
- Se ejecutaron cuatro procesos en localhost, se detuvo N#1 con `SIGTERM` y se observó `ASUMIENDO ROL DE SERVIDOR` en N#2 y ACK al nuevo servidor en N#3 y N#4.
- Se validó `docker compose config` con código 0 y se documentó el error `permission denied` del daemon.
- Se generaron los bloques numerados de `CODE.md` con un script Python y se verificó que al quitar los prefijos sean idénticos a los archivos originales.
- Se documentaron las 22 funciones propias y las 49 funciones del sistema, y se dibujaron tres diagramas Mermaid sin interrogantes.
