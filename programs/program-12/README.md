# Programa 12 — red de 4 nodos con servidor tolerante a fallos

> **¿No sabes por dónde empezar?** Tienes una guía paso a paso en
> `reports/programa-12/GUIA_DE_USO.md` (y como sección 13 del reporte): qué es
> el programa, cómo levantarlo sin Docker y con Docker, el guion de la
> presentación y cómo leer los logs.

Cuatro nodos (`N#1` … `N#4`) se comunican por TCP y se vigilan con heartbeats UDP. El servidor activo es siempre el **menor ID vivo**. Si el servidor se detiene, cualquier cliente puede asumir el rol; de hecho lo hace automáticamente el menor ID vivo distinto del caído. Un par que no se puede resolver (porque su contenedor está parado) **no mata al nodo**: se reintenta en cada ciclo, de modo que el failover siempre ocurre.

## Archivos

| Archivo | Contenido |
|---|---|
| `nodo.c` | Implementación en C con sockets TCP, heartbeats UDP y `pthreads`. |
| `Dockerfile` | Imagen `gcc:13-bookworm` que compila `nodo.c` durante el build. |
| `docker-compose.yml` | Servicios `n1`…`n4`, red bridge interna y puertos 7101…7104. |

## Arquitectura

Cada nodo mantiene:

- Una tabla de 4 entradas con `activo` y `ultimo` heartbeat (mutex `tabla_mtx`).
- Un socket TCP de escucha en `PUERTO_BASE + ID` (por defecto `7100 + ID`).
- Un socket UDP en el mismo puerto para enviar y recibir heartbeats.
- Cuatro hilos: aceptación TCP, heartbeats, envío automático (`--auto`) o lectura de `stdin`.

El protocolo es de texto, una línea por mensaje:

| Línea | Significado |
|---|---|
| `HB <id>` | Heartbeat UDP del nodo `<id>`, cada 2 segundos. |
| `MSG <origen> <texto>` | Mensaje enviado al servidor activo por TCP. |
| `FWD <origen> <texto>` | Reenvío del servidor a los demás clientes. |
| `ACK <servidor> <texto>` | Confirmación del servidor al remitente. |

El servidor activo imprime `[SERVIDOR N#<id>] recibido de N#<origen>: ...`, responde `ACK` y reenvía `FWD` a los clientes vivos. Un cliente imprime `N#<id>: ACK de servidor N#<s>: ...` y `N#<id>: reenvio de N#<origen>: ...`.

## Heartbeat y elección

1. Cada nodo envía `HB <id>` por UDP a los otros tres cada **2 s** y escucha los suyos con `select()` en ventanas de 0.25 s.
2. Si un nodo acumula **más de 6 s** sin heartbeat de otro, lo marca `CAIDO` e imprime el aviso.
3. Después, elige como servidor al menor ID entre los nodos vivos (incluyéndose a sí mismo).
4. Si el electo es el propio nodo, imprime exactamente:

   ```text
   ASUMIENDO ROL DE SERVIDOR
   ```

5. Los clientes en `--auto` envían `HOLA desde N#<id>` al servidor electo cada **5 s**; reintentan contra el nuevo servidor después del failover.

## Compilación

```bash
cd programs/program-12
gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
```

Sin errores ni advertencias. `ID` se toma del argumento posicional `1`…`4` o de la variable `NODE_ID`. Variables opcionales: `PUERTO_BASE` (por defecto `7100`) y `NODO_HOST` (por defecto `127.0.0.1`; en Docker, `n%d`).

## Prueba local sin Docker (4 procesos)

En cuatro terminales, o en segundo plano:

```bash
NODE_ID=1 ./nodo --auto > /tmp/n1.log 2>&1 & echo $! > /tmp/n1.pid
NODE_ID=2 ./nodo --auto > /tmp/n2.log 2>&1 & echo $! > /tmp/n2.pid
NODE_ID=3 ./nodo --auto > /tmp/n3.log 2>&1 & echo $! > /tmp/n3.pid
NODE_ID=4 ./nodo --auto > /tmp/n4.log 2>&1 & echo $! > /tmp/n4.pid
```

Sin `--auto`, el nodo entra en modo interactivo: escribir `estado` muestra la tabla, `salir` termina, y cualquier otro texto se envía como mensaje al servidor.

Para provocar el failover:

```bash
kill -TERM "$(cat /tmp/n1.pid)"
tail -f /tmp/n2.log
```

Salida esperada en `n2` (los tiempos varían):

```text
N#2: TCP en puerto 7102, servidor inicial N#1, modo auto
N#2 -> servidor N#1: HOLA desde N#2
N#2: ACK de servidor N#1: HOLA desde N#2
N#2: N#1 sin heartbeat por 6 s, marcado como caido
ASUMIENDO ROL DE SERVIDOR
[SERVIDOR N#2] recibido de N#3: HOLA desde N#3
[SERVIDOR N#2] reenviando a N#4: HOLA desde N#3
```

Y en `n3`/`n4`:

```text
N#3: N#1 sin heartbeat por 6 s, marcado como caido
N#3: servidor activo N#2
N#3 -> servidor N#2: HOLA desde N#3
N#3: ACK de servidor N#2: HOLA desde N#3
```

## Prueba con Docker Compose

```bash
cd programs/program-12
docker compose up --build -d
docker compose logs -f n2
docker compose stop n1
```

Después de unos 6 segundos, `docker compose logs n2` debe mostrar `ASUMIENDO ROL DE SERVIDOR`; `docker compose logs n3` debe mostrar `servidor activo N#2`. Para finalizar: `docker compose down`.

**Limitación del entorno:** en esta máquina el daemon de Docker no es accesible (`permission denied while trying to connect to the docker API at unix:///var/run/docker.sock`). Por eso no se pudieron levantar los contenedores aquí. Sí se validó la sintaxis del stack sin daemon:

```bash
docker compose config
```

y se validó la lógica completa ejecutando los cuatro procesos en `127.0.0.1` con los mismos puertos 7101…7104, tal como se muestra arriba. El healthcheck de cada servicio comprueba su propio puerto TCP con `/dev/tcp` y es opcional; no influye en la elección. No se montan volúmenes: el binario queda dentro de la imagen.

## Cumplimiento

- [x] C con sockets TCP + pthreads, 4 hilos por nodo.
- [x] ID por argumento o `NODE_ID`, puerto `PUERTO_BASE + ID`.
- [x] Heartbeats cada 2 s, expiración a los 6 s.
- [x] Servidor = menor ID vivo; autopromoción y mensaje `ASUMIENDO ROL DE SERVIDOR`.
- [x] Reenvío con `FWD` y confirmación `ACK`.
- [x] `--auto` envía `HOLA desde N#<id>` cada 5 s.
- [x] Dockerfile con compilación en el build, Compose con 4 servicios y red bridge.
- [x] Validación local del failover; Docker Compose validado con `config` (daemon no accesible).
