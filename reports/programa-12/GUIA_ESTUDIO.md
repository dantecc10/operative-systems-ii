# Guía de estudio — Programa 12 (red de 4 nodos con tolerancia a fallos)

Preguntas y respuestas concretas para defender el programa ante preguntas técnicas del profesor. Basada en `programs/program-12/nodo.c`, `Dockerfile`, `docker-compose.yml`, `README.md` y `REPORT.md`.

---

### ¿Qué requisito del profesor cumple el programa?

Cumple el enunciado de la actividad: comunicación en red entre **4 máquinas simuladas con 4 contenedores Docker: un servidor y tres clientes, con tolerancia a fallos**. Si se detiene el servidor principal, cualquier cliente puede asumir el rol y continuar. En concreto: escuchar en `PUERTO_BASE + ID`, hilos separados, tabla de nodos vivos, reenvío con ACK, y autopromoción del menor ID vivo al expirar el servidor. Evidencia: servicios `n1`..`n4` en Compose, servidor inicial N#1, failover automático.

---

### ¿Cómo se simulan las 4 máquinas con contenedores Docker y cómo se identifica cada nodo?

`docker-compose.yml` define cuatro servicios `n1`, `n2`, `n3`, `n4` sobre la red bridge `red_programa12`; cada uno corre el mismo binario `./nodo --auto` con su propio `NODE_ID` (1 a 4) y publica su puerto `7101`..`7104`. La identificación la hace `leer_config()` leyendo tres variables:

- `NODE_ID`: entero 1..4; define `id_local` y el puerto `PUERTO_BASE + ID`.
- `NODO_HOST`: plantilla del peer; por defecto `127.0.0.1` en local y `n%d` en Docker, que `preparar_direcciones()` expande a `n1`, `n2`, `n3`, `n4` y resuelve con `getaddrinfo()`.
- `PUERTO_BASE`: por defecto `7100`; el nodo usa `7100 + ID`. TCP y UDP comparten el número de puerto pero son protocolos distintos.

El ID también puede pasarse como argumento posicional (`./nodo 2 --auto`).

---

### ¿Qué hilos tiene `nodo.c` y qué hace cada uno?

Cuatro hilos, lanzados desde `main()`:

- **`hilo_aceptar`**: hace `accept()` sobre el socket TCP de escucha y, por cada conexión, crea un trabajador desasociado (`pthread_detach`) con `atender_conexion()` que lee una línea, la procesa y cierra el fd.
- **`hilo_heartbeat`**: crea un socket UDP enlazado a `PUERTO_BASE + ID`, envía `HB <id>` a los otros tres cada 2 s, escucha respuestas con `select()` en ventanas de 0.25 s, actualiza la tabla y ejecuta `reeleccion()`.
- **`hilo_auto`** (con `--auto`): envía `HOLA desde N#<id>` al servidor activo cada 5 s; si el nodo es el servidor, solo imprime que espera mensajes.
- **`hilo_usuario`** (modo interactivo, sin `--auto`): lee `stdin`; `estado` muestra la tabla, `salir`/`quit` apaga el nodo y cualquier otro texto se envía como mensaje.

`hilo_auto` y `hilo_usuario` son alternativas: solo se crea uno según el modo. La tabla `nodos[1..4]` (`activo`, `ultimo`) y la variable `servidor` están protegidas por el mutex `tabla_mtx`.

---

### ¿Cómo se elige el servidor y por qué ese criterio?

La regla es **el menor ID vivo**. `reeleccion()` recorre la tabla y calcula `mejor` como el menor `i` con `nodos[i].activo == 1`; si `mejor != servidor` actualiza y devuelve 1 (cambio). Al arrancar, `inicializar_tabla()` marca los cuatro como vivos y fija `servidor = 1`, así que el inicial es N#1.

¿Por qué el menor ID? Es un criterio **determinista**: todos los nodos aplican la misma regla sobre la misma tabla y llegan al mismo servidor, evitando que existan dos servidores simultáneos (split-brain). No hace falta coordinación ni votación adicional.

---

### ¿Cómo funciona el heartbeat?

Cada nodo envía `HB <id>` por UDP a los otros tres cada `INTERVALO_HB = 2.0` s (`hilo_heartbeat`). Al recibir un HB, `procesar_linea()` (o el `recvfrom()` del propio hilo) actualiza `nodos[quien].ultimo = ahora()` y marca `activo = 1` bajo mutex. El tiempo se mide con `CLOCK_MONOTONIC`, inmune a cambios de hora.

`reeleccion()` expulsa a cualquier nodo cuyo `ultimo` tenga más de `TIMEOUT_HB = 6.0` s sin heartbeat: lo marca `CAIDO`, imprime el aviso `N#x: N#y sin heartbeat por 6 s, marcado como caido` y recalcula el menor vivo. Las escuchas usan `select()` de 0.25 s para poder revisar `fin` y correr la reelección sin bloquearse.

---

### ¿Qué son los mensajes MSG, FWD y ACK?

Protocolo de texto, una línea por mensaje, sobre TCP:

- **`MSG <origen> <texto>`**: lo envía un cliente (`enviar_mensaje()`) al servidor. Si el receptor es el servidor, imprime `[SERVIDOR N#x] recibido de N#y: ...`, responde `ACK` y reenvía `FWD`; si no lo es, imprime un mensaje directo.
- **`FWD <origen> <texto>`**: lo genera `reenviar_mensaje()` en el servidor. Se envía a los demás nodos vivos, excluyendo al servidor y al origen, para que cada cliente vea el mensaje ajeno (`N#x: reenvio de N#y: ...`).
- **`ACK <servidor> <texto>`**: confirmación que el servidor devuelve al remitente (`N#x: ACK de servidor N#y: ...`) para probar que su mensaje llegó.

Además está `HB <id>` por UDP para la vigilancia. `enviar_texto()` garantiza que se envíen todos los bytes de la línea.

---

### ¿Qué ocurre exactamente al detener el servidor principal?

Con `docker compose stop n1` (o `SIGTERM` local), `n1` fija `fin = 1` y aplica `shutdown()` al socket de escucha, termina limpiamente con `pthread_join()` y deja de emitir heartbeats. Entonces, en los nodos restantes:

1. `hilo_auto` intenta hablar con N#1 y falla: imprime `N#x: N#1 no esta disponible`.
2. Al superar 6 s sin HB de N#1, `reeleccion()` lo marca caído e imprime `N#1 sin heartbeat por 6 s, marcado como caido`.
3. Se recalcula el menor vivo: N#2. Si el nodo local es N#2, imprime **`ASUMIENDO ROL DE SERVIDOR`**; si no, imprime `servidor activo N#2`.
4. N#2 empieza a recibir `MSG`, a responder `ACK` y a reenviar `FWD`. N#3 y N#4 envían sus `HOLA` a N#2 y reciben `ACK de servidor N#2`, sin reiniciarse.

La comunicación continúa: queda demostrada la tolerancia a fallos.

---

### ¿Cómo se compila y cómo se prueba sin Docker?

Compilación (desde `programs/program-12`, sin errores ni advertencias con gcc 13.3.0):

```bash
cd programs/program-12
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
```

Prueba local con cuatro procesos en `127.0.0.1`, puertos `7101`..`7104`:

```bash
NODE_ID=1 ./nodo --auto > /tmp/n1.log 2>&1 & echo $! > /tmp/n1.pid
NODE_ID=2 ./nodo --auto > /tmp/n2.log 2>&1 & echo $! > /tmp/n2.pid
NODE_ID=3 ./nodo --auto > /tmp/n3.log 2>&1 & echo $! > /tmp/n3.pid
NODE_ID=4 ./nodo --auto > /tmp/n4.log 2>&1 & echo $! > /tmp/n4.pid
```

Ver el failover:

```bash
kill -TERM "$(cat /tmp/n1.pid)"
tail -f /tmp/n2.log
```

Si los puertos 7101..7104 están ocupados, usar otro base, por ejemplo `PUERTO_BASE=7000`, en los cuatro procesos.

---

### ¿Cómo se prueba con Docker Compose? Comandos exactos en orden.

Desde `programs/program-12`:

```bash
cd programs/program-12
docker compose config
docker compose up --build -d
docker compose logs -f n2
docker compose stop n1
docker compose logs n3 n4
docker compose down
```

Orden y propósito: `config` valida la sintaxis sin daemon; `up --build -d` construye y levanta los cuatro contenedores; `logs -f n2` muestra el servidor inicial y los ACK de N#1; `stop n1` provoca la caída; `logs n3 n4` confirma `servidor activo N#2` y los ACK al nuevo servidor; `down` detiene todo y elimina la red. Hay que esperar **más de 6 s** tras `stop n1` para ver la promoción.

---

### ¿Qué empaqueta el Dockerfile y por qué importa para el profesor?

El `Dockerfile` usa `FROM gcc:13-bookworm` (trae gcc, libc6-dev, make y cabeceras POSIX), define `WORKDIR /app`, copia `nodo.c`, y compila dentro del build con:

```dockerfile
RUN gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
```

Fija `ENV NODE_ID=1`, `PUERTO_BASE=7100`, `NODO_HOST=n%d`, expone `7101 7102 7103 7104` y el `CMD exec ./nodo --auto`.

Importa porque el profesor puede construir y ejecutar con `docker compose up --build -d` **sin instalar compilador en el host** y sin volúmenes: la imagen es autocontenida y reproducible; Compose solo sobreescribe `NODE_ID` por servicio.

---

### ¿Qué se validó en este entorno y cuál es la limitación real del daemon Docker?

Validado: compilación con `gcc -O2 -Wall -Wextra -pthread` sin errores ni advertencias; `docker compose config` devuelve código 0 y muestra los cuatro servicios, puertos `7101`..`7104`, `restart: unless-stopped`, healthcheck y red `red_programa12` con driver `bridge`. La lógica de red y el failover se comprobaron con cuatro procesos locales (mismo código y puertos): caída de N#1 con `SIGTERM`, `ASUMIENDO ROL DE SERVIDOR` en N#2 y ACK al nuevo servidor en N#3 y N#4.

Limitación: `docker version` falla con `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock`. El daemon Docker no es accesible por falta de permisos, así que **no se levantaron contenedores en esta máquina**; eso se documentó explícitamente en el reporte.

---

### Fallos típicos y cómo evitarlos

- **Puertos ocupados**: si `7101`..`7104` están en uso, el `bind` falla (`bind/listen TCP`). Usar `PUERTO_BASE=7000` (o cualquier base válida) en los cuatro nodos; recordar que `PUERTO_BASE` acepta de 1024 a `60000 - 4`.
- **Olvidar `--auto`**: sin esa opción se lanza `hilo_usuario` y el nodo espera texto en `stdin`; no se envían `HOLA` cada 5 s y en Docker el contenedor parece "callado". Usar siempre `./nodo --auto`.
- **Confundir ID con puerto**: el ID es 1..4 (`NODE_ID`), el puerto es `7100 + ID`. El argumento posicional `2` es el ID, no el puerto; el puerto se controla con `PUERTO_BASE`.
- **Esperar menos de 6 s el failover**: el timeout es de 6 s, no inmediato. Si se detiene N#1 y se miran los logs al instante, aún no aparece la promoción; hay que esperar >6 s.
- **No ver ACK**: el ACK lo emite solo el servidor. Si los clientes siguen apuntando al servidor caído o se detecta antes del cambio de servidor, no aparece; verificar que ya se imprimió `ASUMIENDO ROL DE SERVIDOR` o `servidor activo N#2` y que `NODO_HOST=n%d` resuelve correctamente los peers.

### ¿Por qué un nodo no debe morir si no puede resolver a otro?

Porque la tolerancia a fallos significa exactamente eso: **que la caída de un par no pare el sistema**. La primera versión resolvía N#1..N#4 al arrancar y salía con código 1 si fallaba una; en Docker, al detener el contenedor del servidor su nombre desaparece del DNS interno y los otros tres morían también, sin failover. Ahora la resolución es por par (`resolver_uno`), el fallo no es fatal, se avisa una sola vez y se reintenta en cada ronda de heartbeat (lo que además detecta que un contenedor recreado cambió de IP); la conexión TCP reintenta con el nombre re-resuelto.

### ¿Qué significa `no se pudo resolver n1:7101` en los logs?

Que el contenedor `n1` está detenido: su nombre ya no existe en el DNS interno de Docker. No es un error del programa, es la señal de que ese par está caído. Los demás nodos lo marcan como `caido` tras 6 s sin heartbeat y eligen servidor nuevo.
