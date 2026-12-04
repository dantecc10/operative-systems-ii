# Reporte — Programa 10 · Práctica Docker

## 1. Portada

| Dato | Valor |
|---|---|
| Materia | Sistemas Operativos II |
| Actividad | Programa 10 — Docker: ejecutar un programa en C dentro de un contenedor |
| Alumno | Dante Castelán Carpinteyro |
| Fecha | 4 de diciembre de 2026 |
| Archivos | `programs/program-10/contenedor-gcc/` (Dockerfile y `main.c`) y `programs/Dockerfile.dev` |

## 2. Objetivo

Demostrar que **Docker permite ejecutar una aplicación por sí sola**, sin
depender de lo que haya instalado en la máquina: la imagen se lleva el
compilador, el código se compila **dentro** del contenedor y el programa se
ejecuta allí mismo.

La pregunta que responde la práctica es: *¿qué hace falta para que un
programa en C funcione en un entorno limpio?* La respuesta: una imagen que
incluya el toolchain.

## 3. La consigna

> Realizar un programa o contenedor que permita ejecutar alguno de tus
> programas, de modo que funcione por sí mismo gracias a Docker, con todas sus
> dependencias incluidas.

## 4. Qué hicimos: el Dockerfile

El archivo tiene siete líneas y cuatro instrucciones que hacen todo el trabajo:

```dockerfile
FROM gcc
WORKDIR /app
COPY main.c .
RUN gcc main.c -o main

CMD ["./main"]
```

| Instrucción | Qué aporta |
|---|---|
| `FROM gcc` | imagen oficial con el compilador GCC ya instalado; es la "dependencia" que hace posible compilar dentro |
| `WORKDIR /app` | fija el directorio de trabajo; el binario queda en `/app/main` |
| `COPY main.c .` | mete el código fuente en la imagen (solo lo que está en el contexto de build) |
| `RUN gcc main.c -o main` | **compila durante la construcción**: la imagen ya lleva el ejecutable, no solo el código |
| `CMD ["./main"]` | el proceso que arranca por defecto: nuestro programa compilado |

El programa (`main.c`, 259 líneas) recorre `/proc` y mantiene una **lista
enlazada de PIDs**: en cada vuelta marca los que ya vio, agrega los nuevos,
elimina los que desaparecieron e imprime la lista. Como el bucle es
infinito, sirve para dejar el contenedor vivo y ver su salida en vivo.

## 5. El segundo contenedor: la imagen con todos los requisitos

Además del contenedor mínimo del apartado 4, construimos una imagen que
instala **todas las dependencias que necesitan nuestros programas**
(`programs/Dockerfile.dev`), para poder compilar y probar cualquiera de ellos
dentro del contenedor:

| Dependencia instalada en la imagen | Para qué sirve |
|---|---|
| `libext2fs-dev` | el programa 5 (cabeceras `<ext2fs/ext2_fs.h>`) |
| `rpcsvc-proto` | el programa 11 (genera `rpcgen`) |
| `libtirpc-dev` | el programa 11 (enlaza con `-ltirpc`) |
| `rpcbind` | el programa 11 (registro de servicios RPC en `127.0.0.1:111`) |
| `e2fsprogs` | poder crear una imagen ext4 para probar el programa 5 |
| `util-linux` | exponer esa imagen como `/dev/loopX` |

Los fuentes no se copian a la imagen: se montan con `-v`, de modo que el código
sigue en el disco del equipo y se compila dentro del contenedor con el `gcc`
de la imagen. Esta es la otra forma de cumplir la consigna: no hace falta un
programa propio, basta con que la imagen traiga el entorno completo.

## 6. Qué hice frente al profesor

```mermaid
flowchart TD
    A["directorio con Dockerfile y main.c"] --> B["docker build -t contenedorcito ."]
    B --> C1["capa 1 · FROM gcc: el compilador dentro de la imagen"]
    C1 --> C2["capa 2 · WORKDIR /app"]
    C2 --> C3["capa 3 · COPY main.c ."]
    C3 --> C4["capa 4 · RUN gcc main.c -o main: ya compilado"]
    C4 --> D["docker run contenedorcito"]
    D --> E["el programa lista los PIDs de /proc en bucle"]
    E --> F["docker container exec -it ID /bin/bash"]
    F --> G["curl -O del codigo del programa 8"]
    G --> H["gcc program-8.c -o program-8: se compila DENTRO"]
    H --> I["./program-8: 4 vCPU, 1.40x, resultados coinciden"]
```

1. **Construir la imagen**: `docker build -t contenedorcito .` — el historial de
   capas muestra el orden real: `FROM gcc` → `WORKDIR /app` → `COPY main.c .` →
   `RUN gcc main.c -o main` → `CMD ["./main"]`.
2. **Ejecutarla**: `docker run contenedorcito`. El programa imprime la lista de
   PIDs cada 5 segundos, sin terminar.
3. **Entrar al contenedor en marcha**: `docker container exec --interactive
   --tty <id> /bin/bash`. Dentro: `ls /app` muestra `main` y `main.c`; el
   contenedor trae `bash`, `git` y `curl`, pero **no** trae `nano`, `vim` ni
   `vi`: saber qué hay y qué no hay dentro también es parte de empaquetar.
4. **Descargar el código del programa 8 y compilarlo dentro**, con el
   compilador de la propia imagen:

   ```bash
   curl -O https://castelancarpinteyro.com/code.c
   cp code.c program-8.c
   gcc program-8.c -o program-8
   ./program-8
   ```

5. **El programa 8 corriendo dentro del contenedor**, sobre 4 vCPU del servidor:

   ```text
   Cantidad de edades : 130000000
   Hilos              : 4
   CPU logicas        : 4
   Nucleos fisicos    : 1 (SMT x4)
   Generacion         : 1.2802 s
   Tiempo secuencial  : 2.1197 s
   Tiempo paralelo    : 1.5115 s
   Aceleracion        : 1.40x (mas rapido)
   Resultados         : coinciden
   ```

   La aceleración es de solo 1.40x porque el contenedor tiene **4 CPU lógicas
   sobre un único núcleo físico** (SMT x4): los cuatro hilos comparten el mismo
   núcleo. En el equipo local, con 8 núcleos físicos, el mismo programa da
   ~8x. El resultado es la misma demonstration en un entorno limitado, que es
   justo lo que se quería mostrar.

## 7. Errores que pasaron y por qué

| Lo que pasó | Causa | Solución |
|---|---|---|
| `failed to read dockerfile: open Dockerfile: no such file or directory` | el archivo se llamaba `Dockfile` | renombrarlo a `Dockerfile` |
| `failed to calculate cache key … "/main.c": not found` | el `COPY` no encuentra el archivo si no está en el contexto de build | crear `main.c` antes de construir |
| `unknown flag: --build` | se escribió `docker composer` | el subcomando es `docker compose` |
| `permission denied … /var/run/docker.sock` | el daemon exige privilegios | `sudo docker compose …` |
| `No such container: contenedorcito` | `docker run` sin `--name` genera un nombre automático | usar el nombre generado o el ID del contenedor |
| `exec: "shdocker": executable file not found` | dos comandos pegados sin espacio | separarlos |
| `got 3 SIGTERM/SIGINTs, forcefully exiting` | el programa no maneja señales y el Ctrl+C mata el contenedor | añadir manejo de `SIGINT`/`SIGTERM` si se quiere salida limpia |

## 8. Conclusiones

- **La imagen es el entorno**: con `FROM gcc` el contenedor compila y ejecuta
  programas en C sin que el equipo tenga nada instalado.
- **Lo que se compila dentro también cuenta**: `RUN gcc …` deja el binario en
  la imagen; `COPY` solo trae el código.
- **El contenedor es un sistema propio**: dentro, `/proc` muestra los procesos
  del contenedor, no los del anfitrión.
- **Las dependencias de la materia se pueden empaquetar**: `libext2fs-dev`,
  `rpcgen`, TIRPC, `rpcbind` y `e2fsprogs` permiten compilar y probar los
  programas 5 y 11 dentro del contenedor.
- **Un ejecutable de dentro puede ser de otro**: el programa 8 se compiló y se
  ejecutó con las herramientas de la imagen, sin tocar el equipo.

## 9. Anexo — comandos

```bash
# Construir la imagen de la demostración
docker build -t contenedorcito .

# Ejecutarla
docker run contenedorcito

# Entrar en el contenedor ya en marcha
docker ps                                   # ver el nombre automático o el ID
docker container exec --interactive --tty <id> /bin/bash

# Dentro: obtener y compilar el programa 8
curl -O https://castelancarpinteyro.com/code.c
cp code.c program-8.c
gcc program-8.c -o program-8
./program-8

# Imagen con todos los requisitos de la materia
docker build -f programs/Dockerfile.dev -t so2-c-dev .
```

## 10. Bitácora de prompts

| # | Prompt textual | ¿Sirve? | LLM / Agente |
|:-:|---|:-:|---|
| 1 | Cómo hacer que un programa en C se compile dentro de un contenedor sin instalar nada en el equipo. Conduce al `Dockerfile` con `FROM gcc` y `RUN gcc main.c -o main`. | Sí | OpenCode |
| 2 | Qué diferencia hay entre copiar el código con `COPY` y compilarlo con `RUN`. Conduce a que la imagen lleva el binario ya compilado, no solo el fuente. | Sí | OpenCode |
| 3 | Por qué `docker build` fallaba con `"/main.c": not found`. Conduce a que `COPY` solo ve los archivos del contexto de build. | Sí | OpenCode |
| 4 | Por qué el build buscaba un `Dockerfile` que no encontraba. Conduce a que el archivo debe llamarse exactamente `Dockerfile`. | Sí | OpenCode |
| 5 | Cómo entrar a un contenedor que ya está corriendo. Conduce a `docker container exec --interactive --tty <id> /bin/bash` y a que `docker run` sin `--name` genera un nombre automático. | Sí | OpenCode |
| 6 | Qué herramientas trae una imagen `gcc` y cuáles no. Conduce a comprobar que dentro hay `bash`, `git` y `curl`, pero no `nano`, `vim` ni `vi`. | Sí | OpenCode |
| 7 | Cómo obtener el código de otro programa dentro del contenedor y compilarlo allí. Conduce a `curl -O` del fuente y a `gcc program-8.c -o program-8` con el compilador de la imagen. | Sí | OpenCode |
| 8 | Por qué el programa paralelo acelera solo 1.40x dentro del contenedor. Conduce a leer `CPU logicas` y `Nucleos fisicos` del `/proc` y a notar que el contenedor tiene 4 vCPU sobre un único núcleo físico (SMT x4). | Sí | OpenCode |
| 9 | Qué dependencias hacen falta para poder compilar y probar los programas 5 y 11 dentro de un contenedor. Conduce a la imagen con `libext2fs-dev`, `rpcsvc-proto`, `libtirpc-dev`, `rpcbind`, `e2fsprogs` y `util-linux`. | Sí | OpenCode |
| 10 | Por qué un `Ctrl+C` sobre un contenedor en primer plano termina con `got 3 SIGTERM/SIGINTs, forcefully exiting`. Conduce a que el programa no maneja señales y hay que capturarlas para cerrar limpio. | Sí | OpenCode |
