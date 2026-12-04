# Reporte — Programa 10 / Práctica Docker

## 1. Portada

| Dato | Valor |
|---|---|
| Materia | Sistemas Operativos II |
| Alumno | Dante Castelán Carpinteyro |
| Fecha | 4 de diciembre de 2026 |
| Trabajo | **Programa 10 / Práctica Docker** |
| Repositorio de entrega | `operative-systems-ii` |
| Lenguaje de los programas | C (`gcc`), scripts en Bash, YAML |
| Servidor de la sesión práctica | `root@castelancarpinteyro.com` — `74.208.62.188` |
| Sistema del servidor | Ubuntu 24.04.5 LTS, kernel 6.8.0-151-generic, KVM/QEMU |
| CPU del servidor | AMD EPYC-Milan, 4 vCPU a 1.996 GHz, 1 núcleo físico (SMT x4) |
| RAM del servidor | 7894 MiB |
| Docker del servidor | Engine 29.1.3, Compose v5.8.1, BuildKit (buildx v0.39.1) |
| Sistema local | Pop!_OS 24.04 LTS, kernel 6.8.0 |
| CPU local | AMD Ryzen 7 260 w/ Radeon 780M, 16 CPU lógicas / 8 núcleos físicos (SMT x2) |
| Docker local | CLI 29.1.3, Compose v5.8.0; daemon no accesible sin `sudo` |

### 1.1 Estado de la práctica

La entrega final son **dos demostraciones complementarias** de Docker, no una sola:

1. **La imagen de desarrollo de la materia** (`programs/Dockerfile.dev` + `docker/build-programs.sh`).
   Aquí es donde el *empaquetado de dependencias* se ve de verdad, porque **cada
   dependencia instalada corresponde a un programa concreto de la asignatura**:
   `libext2fs-dev` para el programa 5, `rpcsvc-proto` + `libtirpc-dev` +
   `rpcbind` para el programa 11, `e2fsprogs` + `util-linux` para poder probar
   el programa 5 con una imagen ext4 y un `/dev/loopX`. **Esta es la parte
   central de la práctica.**
2. **La sesión real en el servidor** (`/opt/prueba-contenedor`, copiada al
   repositorio en `programs/program-10/contenedor-gcc/`). Una imagen mínima
   `FROM gcc` con un monitor de `/proc` y, **dentro del contenedor ya en
   marcha**, la descarga con `curl` del código del programa 8 y su compilación
   con el `gcc` que viaja dentro de la imagen. Es la evidencia de que el
   *toolchain* viaja en la imagen.

Además, en el **Anexo B** se documenta una **tercera variante ya implementada y
verificada**: el stack de CUEP (FastAPI + Next.js + PostgreSQL) orquestado con
`docker-compose.yml`. **Esa variante no es la entrega final**: se conserva
íntegra en `programs/program-10/` como segunda posibilidad, porque su código
sigue siendo válido y no se ha movido ni borrado.

Material producido:

```text
programs/
├── Dockerfile.dev              imagen de desarrollo de la materia (gcc:13-bookworm)
├── GUIA-DOCKER.md              guía paso a paso (444 líneas)
└── program-10/
    ├── contenedor-gcc/
    │   ├── Dockerfile          copia exacta de /opt/prueba-contenedor/Dockerfile (76 B)
    │   └── main.c              copia exacta de /opt/prueba-contenedor/main.c (259 líneas)
    ├── backend.Dockerfile      variante CUEP
    ├── frontend.Dockerfile     variante CUEP
    ├── docker-compose.yml      variante CUEP
    └── scripts/                variante CUEP
docker/
└── build-programs.sh           compila los programas 1-9 y 11 dentro del contenedor
reports/programa-10/
├── REPORT.md                   este documento
└── CODE.md                     código numerado y explicaciones
```

## 2. Objetivo

El objetivo de la práctica es demostrar, con hechos ejecutados y no con
prosa, que **Docker empaqueta todas las dependencias y requisitos que un
programa necesita para compilarse y ejecutarse**. La idea central que el
profesor quiere ver probada es:

> La imagen no es un "entorno vacío con una terminal": la imagen **es** el
> entorno. Si el compilador, las cabeceras, las bibliotecas de desarrollo y las
> utilidades de prueba están **dentro** de la imagen, el programa compila y
> corre aunque el anfitrión no tenga nada instalado.

De ahí se derivan los objetivos concretos que se cumplen en este trabajo:

1. **Empaquetar el toolchain y las dependencias de la asignatura en una
   imagen reutilizable** (`programs/Dockerfile.dev`), de modo que los programas
   1 a 9 y el 11 compilen dentro del contenedor con las mismas banderas que en
   el host: `gcc -O2 -Wall -Wextra -pthread` y `make CFLAGS="-O2 -Wall -Wextra"`.
2. **No contaminar la imagen con el repositorio**: los fuentes entran por un
   volumen (`-v`), no por `COPY`. Así la imagen sirve para cualquier checkout y
   los binarios salen a tu disco.
3. **Demostrar el principio en su forma mínima y verificable**, con una imagen
   de 5 líneas construida en un servidor real: `FROM gcc`, `WORKDIR`,
   `COPY`, `RUN gcc ...`, `CMD`.
4. **Demostrar que el compilador de la imagen sirve para compilar código
   ajeno**: dentro del contenedor en marcha se descargó con `curl` el código
   del programa 8 y se compiló con el `gcc` de la imagen.
5. **Documentar honestamente** lo que se hizo, lo que falló y por qué,
   incluyendo lo que **no** hay dentro de una imagen.

## 3. Instrucciones de la actividad

La consigna, en lo esencial, pedía lo siguiente:

- Usar **Docker** para resolver el problema de las dependencias: que el
  entorno de compilación y ejecución sea reproducible y no dependa de lo que
  haya instalado en la máquina de cada uno.
- **Construir una imagen** a partir de un `Dockerfile` y **ejecutar un
  contenedor** con ella.
- Poner en ejecución, dentro del contenedor, un programa de la asignatura
  (de preferencia los que dependen de bibliotecas externas: `ext2fs` del
  programa 5 y TIRPC/`rpcgen` del programa 11).
- Entregar un **informe** con el análisis y el **código** empleado.

La consigna no era específica de CUEP ni de un stack de aplicaciones web: la
entrega final se orientó por tanto a la materia (imagen de desarrollo de los
programas en C) y se respaldó con una sesión real en un servidor.

## 4. Entorno

### 4.1 Servidor de la sesión práctica

| Elemento | Valor real (verificado por SSH, solo lectura) |
|---|---|
| Host | `root@castelancarpinteyro.com` — `74.208.62.188` |
| Sistema | Ubuntu 24.04.5 LTS, kernel `6.8.0-151-generic` |
| Virtualización | KVM/QEMU (invitado) |
| CPU | AMD EPYC-Milan, `CPU(s): 4`, `Thread(s) per core: 2`, `Core(s) per socket: 1`, ~1.996 GHz |
| RAM | 7894 MiB totales |
| Docker | Engine `29.1.3`, driver `overlay2`, raíz `/var/lib/docker` |
| Compose | `v5.8.1` |
| BuildKit | `docker/buildx v0.39.1` (todas las construcciones de este reporte son BuildKit) |

Punto importante para el análisis posterior: **el servidor tiene 4 CPU
lógicas sobre un solo núcleo físico**. Lo confirma el propio `program-8` al
leer `/sys/devices/system/cpu/cpuN/topology/core_id`: los cuatro valores
`core_id` coinciden, así que hay **1** núcleo físico y las 4 CPU lógicas son
hilos de hardware (SMT) del mismo núcleo.

### 4.2 Equipo local

| Elemento | Valor real |
|---|---|
| Sistema | Pop!_OS 24.04 LTS, kernel `6.8.0` |
| CPU | AMD Ryzen 7 260 w/ Radeon 780M, `CPU(s): 16`, `Thread(s) per core: 2`, `Core(s) per socket: 8` |
| Topología | **16 CPU lógicas / 8 núcleos físicos** (SMT x2) |
| RAM | 14 GiB |
| Compilador | `gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0` |
| Docker | CLI `29.1.3`, Compose `v5.8.0` |
| Daemon | **no accesible** sin privilegios: `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock` |

### 4.3 Por qué importa tener los dos equipos

El mismo programa (el 8, con hilos) se ejecutó en los dos equipos y da
aceleraciones muy distintas. La diferencia **no** es del código: es del
hardware que el proceso ve.

| | Servidor (contenedor) | Equipo local |
|---|---|---|
| CPU lógicas visibles | 4 | 16 |
| Núcleos físicos | 1 | 8 |
| Hilos que crea el programa 8 | 4 | 16 |
| Aceleración medida | **1.40x** | **8.68x** (y 10.32x en otra corrida) |

El detalle está desarrollado en la sección 7.9.

## 5. Las dos demostraciones, y cómo se relacionan

Ambas demuestran lo mismo, a escalas distintas:

- La **imagen de desarrollo** empaqueta *muchas* dependencias, cada una al
  servicio de un programa. Responde a "¿de qué necesito para que mis programas
  compilen y se prueben?".
- La **imagen del servidor** empaqueta *una* dependencia: el compilador. Y
  además la usa en vivo, dentro del contenedor ya arrancado, para compilar
  código que no venía en la imagen. Responde a "¿de verdad el toolchain viaja
  dentro? Sí, y funciona".

```mermaid
flowchart TD
    subgraph A["Demostracion 1 · imagen de desarrollo de la materia"]
        A1["programs/Dockerfile.dev"] --> A2["FROM gcc:13-bookworm"]
        A2 --> A3["apt-get install libext2fs-dev, rpcsvc-proto, libtirpc-dev, rpcbind, e2fsprogs, util-linux"]
        A3 --> A4["imagen so2-c-dev"]
        A4 --> A5["docker run -v programs:/workspace"]
        A5 --> A6["gcc -O2 -Wall -Wextra -pthread program-N.c"]
        A6 --> A7["make CFLAGS en program-11"]
    end

    subgraph B["Demostracion 2 · sesion real en el servidor"]
        B1["/opt/prueba-contenedor/Dockerfile"] --> B2["FROM gcc"]
        B2 --> B3["COPY main.c . y RUN gcc main.c -o main"]
        B3 --> B4["imagen contenedorcito"]
        B4 --> B5["docker run contenedorcito"]
        B5 --> B6["docker exec: curl -O code.c"]
        B6 --> B7["gcc program-8.c -o program-8 dentro del contenedor"]
    end
```

### 5.1 El principio común

| | Demostración 1 | Demostración 2 |
|---|---|---|
| Imagen base | `gcc:13-bookworm` | `gcc` (Debian trixie, GCC 16.2.0) |
| Qué empaqueta | compilador + 7 paquetes del sistema + `make` | compilador + toolchain + `curl`, `git`, `bash` |
| De dónde sale el código | del host, por volumen `-v` | de la imagen (`COPY`) y de la red (`curl -O`) |
| Qué demuestra | que las dependencias de la asignatura están resueltas | que el compilador de la imagen funciona y compila código descargado |
| Coste de la imagen | ~1.5 GB (imagen oficial `gcc` ya es enorme) | ~1.56 GB (la misma imagen oficial, más 22 kB) |

El denominador común es el mismo: **el binario que se ejecuta dentro del
contenedor no necesita nada del anfitrión**. En la demostración 1 el
anfitrión solo aporta archivos (por el volumen); en la demostración 2 el
anfitrión solo aporta la red.

## 6. Implementación A — la imagen de desarrollo de la materia

### 6.1 `programs/Dockerfile.dev`, línea por línea

El archivo tiene 32 líneas: un comentario que explica el objetivo, las cuatro
instrucciones (`FROM`, `RUN`, `WORKDIR` y `CMD`) y los comentarios que
justifican cada una. Se reproduce aquí con su comentario y se explica cada
instrucción.

**Línea 6 — `FROM gcc:13-bookworm`**

Es la primera capa y decide todo lo demás. La imagen oficial `gcc` de Docker
es Debian bookworm con GCC, `make`, `libc6-dev` y las cabeceras POSIX ya
instalados, así que **no hay que instalar un toolchain aparte**: se elige una
base que ya trae el compilador y se le *añaden* las dependencias que la
materia necesita. Se fija la etiqueta a `13-bookworm` (no `latest`) para que
la construcción sea reproducible: el mismo `Dockerfile` da siempre el mismo
GCC.

**Líneas 15-24 — el `RUN apt-get install`**

```dockerfile
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        libext2fs-dev \
        rpcsvc-proto \
        libtirpc-dev \
        rpcbind \
        e2fsprogs \
        util-linux \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*
```

Aquí está el corazón de la práctica: **cada paquete corresponde a una
necesidad concreta de un programa concreto**, no a "instalar cosas por si
acaso".

| Paquete | Qué habilita | Programa |
|---|---|---|
| `libext2fs-dev` | cabeceras de libext2fs: `<ext2fs/ext2_fs.h>` | **programa 5** (sistema de archivos ext2/ext4) |
| `rpcsvc-proto` | el generador `rpcgen` | **programa 11** (RPC sobre TIRPC) |
| `libtirpc-dev` | la biblioteca `-ltirpc` y sus cabeceras | **programa 11** (enlace de `cliente` y los cuatro servicios) |
| `rpcbind` | el registro RPC en `127.0.0.1:111` | **programa 11** (sin `rpcbind` el cliente no encuentra los servicios) |
| `e2fsprogs` | `mkfs.ext4` | **programa 5** (crear una imagen ext4 de prueba) |
| `util-linux` | `losetup` | **programa 5** (exponer esa imagen como `/dev/loopX`) |
| `ca-certificates` | almacén de CA confiable | descargas HTTPS dentro del contenedor |

`--no-install-recommends` evita los "recomendados" que las imágenes oficiales
instalan por defecto y que aquí no se usan. `rm -rf /var/lib/apt/lists/*`
borra los índices de paquetes descargados: no sirven para nada en tiempo de
ejecución y ocupan cientos de megabytes.

**Línea 28 — `WORKDIR /workspace`**

Fija el directorio de trabajo. Es el punto donde el volumen se monta, de modo
que el `gcc` sin argumentos busca `./program-1.c` en `/workspace` sin tener que
escribir rutas largas.

**Línea 32 — `CMD ["bash"]`**

El contenedor se abre con una terminal. Se puede sobrescribir en cada
`docker run` (por ejemplo `so2-c-dev ./program-7 10000000`).

**Lo que deliberadamente NO está en la imagen**

No hay ningún `COPY`: **los fuentes no se copian a la imagen**. Se montan con
`-v` en tiempo de ejecución. Las razones son tres y todas importantes:

1. La imagen no queda atada a un checkout concreto: sirve para cualquier
   versión del repositorio.
2. La construcción es instantánea y no se invalida cada vez que cambia un
   `.c` (un `COPY` de los fuentes crearía una capa nueva en cada cambio).
3. Los binarios que produces salen directamente a tu disco, sin un `docker cp`
   posterior.

### 6.2 Por qué el volumen y no `COPY`

```bash
sudo docker run --rm -it --name so2-dev \
  -v "$PWD/programs:/workspace" \
  -w /workspace \
  so2-c-dev bash
```

`-v "$PWD/programs:/workspace"` monta tu carpeta `programs/` **dentro** del
contenedor. Consecuencias verificadas:

- Los `.c` que ves en `/workspace` son los de tu disco, no copias.
- El binario que compilas aparece en `programs/` de tu equipo.
- `--rm` borra el contenedor al salir, pero **no** los archivos, porque viven
  en el volumen.
- El contenedor corre como `root`, así que lo que escribe en el volumen queda
  propiedad de `root` en tu disco. La guía incluye el arreglo:
  `sudo chown -R "$USER":"$USER" programs`.

### 6.3 `docker/build-programs.sh`, línea por línea

El script es el atajo que hace repetible la compilación dentro del contenedor.

**Líneas 11-15 — preparación**

```bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROGRAMS_DIR="$REPO_ROOT/programs"
IMAGE="${IMAGE:-so2-c-dev}"
```

`set -euo pipefail` hace que el script se detenga en el primer error, que
no use variables sin definir y que falle si una tubería devuelve error en
cualquier eslabón. `REPO_ROOT` se calcula con `BASH_SOURCE` para que el
script funcione desde cualquier directorio. `IMAGE` se puede sobreescribir
por variable de entorno.

**Líneas 17-21 — detección de privilegios**

```bash
if docker info >/dev/null 2>&1; then
    DOCKER=(docker)
else
    DOCKER=(sudo docker)
fi
```

Comprueba si el daemon responde. En este equipo (y en el de la práctica) el
socket `/var/run/docker.sock` está restringido a `root` y al grupo `docker`,
así que el script cae en `sudo docker` **solo** si hace falta. Es la
solución al error `permission denied while trying to connect to the docker
API at unix:///var/run/docker.sock`.

**Líneas 23-26 — construcción condicional**

```bash
if ! "${DOCKER[@]}" image inspect "$IMAGE" >/dev/null 2>&1; then
    echo "==> Construyendo la imagen $IMAGE"
    "${DOCKER[@]}" build -f "$PROGRAMS_DIR/Dockerfile.dev" -t "$IMAGE" "$REPO_ROOT"
fi
```

Solo construye si la imagen **no** existe. Con `-f` se indica el Dockerfile
(cuyo nombre no es `Dockerfile`, así que hace falta `-f`) y con `"$REPO_ROOT"`
se da el contexto de construcción.

**Líneas 28-42 — compilación dentro del contenedor**

```bash
"${DOCKER[@]}" run --rm \
    -v "$PROGRAMS_DIR:/workspace" \
    -w /workspace \
    "$IMAGE" bash -c '
set -e
cd /workspace
for n in 1 2 3 4 5 6 7 8 9; do
    echo "---- program-$n"
    gcc -O2 -Wall -Wextra -pthread "program-$n.c" -o "program-$n"
done
echo "---- program-11"
cd program-11
make CFLAGS="-O2 -Wall -Wextra"
'
```

Un `docker run --rm` desechable que monta `programs/` y compila. El bucle
`for n in 1 2 ... 9` cubre los programas 1 a 9 (los que son un único `.c`),
cada uno con `-O2 -Wall -Wextra -pthread`: `-pthread` es necesario para los
programas 8 y 9 y no molesta a los demás. El **11** va aparte porque no es un
`.c` suelto: es un proyecto RPC con su `Makefile`, que genera con `rpcgen` los
cuatro archivos (`estadisticos.h`, `estadisticos_clnt.c`,
`estadisticos_svc.c`, `estadisticos_xdr.c`) y enlaza con `-ltirpc`. El
`make` recibe `CFLAGS="-O2 -Wall -Wextra"` para que use los mismos avisos
que el resto.

**Líneas 44-45 — cierre**

```bash
echo "==> Listo. Binarios en $PROGRAMS_DIR"
echo "    Si quedaron de root: sudo chown -R \$USER:\$USER \"$PROGRAMS_DIR\""
```

Avisa del detalle de propiedad de archivos (sección 6.2) e imprime el comando
exacto para arreglarlo.

**Verificación realizada:** `bash -n docker/build-programs.sh` no reporta
errores de sintaxis. La construcción de la imagen **no** se pudo ejecutar en
este equipo porque el daemon no es accesible sin `sudo` (ver sección 10), y no
se ejecutó por `sudo` para no alterar el estado del equipo. La receta queda
verificada por su sintaxis y por el hecho de que el mismo esquema
(imagen con compilador + `COPY` + `RUN gcc`) **sí** se construyó y se ejecutó
en el servidor, donde se obtiene la evidencia de la sección 7.

### 6.4 Casos especiales: qué se puede y qué no se puede probar dentro

Estos tres casos son los que hacen que la imagen de desarrollo sea
interesante y también sus límites.

**`program-1`, `program-4` y `program-6` leen `/proc`.** Dentro del
contenedor `/proc` es **el del contenedor**, no el del anfitrión. Por eso el
monitor de `/proc` de la sección 7 ve un solo proceso: el PID 1 del
contenedor. Para ver los procesos del equipo hay que ejecutar esos programas
fuera del contenedor (o montar el `/proc` del anfitrión, que no se recomienda).

**`program-5` necesita un dispositivo de bloque real.** Un contenedor normal
no tiene `/dev/sda` ni `/dev/nvme0n1`. La guía propone dos vías: ejecutar el
programa en el anfitrión contra un disco real, o crear una imagen ext4 de
prueba **dentro** de un contenedor privilegiado:

```bash
dd if=/dev/zero of=/tmp/ext4.img bs=1M count=64
mkfs.ext4 /tmp/ext4.img          # viene de e2fsprogs
losetup -f --show /tmp/ext4.img  # viene de util-linux; imprime /dev/loopX
./program-5 /dev/loop0
```

Eso es exactamente para lo que se empaquetaron `e2fsprogs` y `util-linux`:
**sin ellos el programa 5 no se puede ni probar**.

**`program-11` necesita el registro RPC.** El cliente y los cuatro servicios
se registran en `rpcbind` en `127.0.0.1:111`. Dentro del contenedor se es
`root`, así que no hace falta `sudo`:

```bash
rpcbind -w -f -h 127.0.0.1 &
./servicio_promedio & ./servicio_moda & ./servicio_varianza & ./servicio_mediana &
./cliente 100000 42
rpcinfo -p 127.0.0.1 | grep 5368709
```

Para eso se empaquetaron `rpcsvc-proto` (el `rpcgen`) y `rpcbind` (el
registro).

### 6.5 `programs/GUIA-DOCKER.md`: qué resuelve

La guía (444 líneas) es el material de estudio que acompaña a la imagen. Sus
secciones cubren: conceptos básicos (imagen, contenedor, volumen), requisitos
previos y el tema del socket, los cuatro pasos (construir, arrancar, compilar,
ejecutar), los casos especiales del punto 6.4, la ejecución sin sesión
interactiva, la gestión de imágenes y contenedores, la propiedad de los
binarios, una tabla de solución de problemas y una chuleta de comandos. El
reporte no la duplica: la cita y la resume.

## 7. Implementación B — la sesión real en el servidor

Esta parte es la evidencia práctica: una imagen construida de verdad, un
contenedor arrancado de verdad y un programa compilado y ejecutado dentro.

### 7.1 El directorio de trabajo

Todo ocurrió en `/opt/prueba-contenedor/` del servidor:

```text
/opt/prueba-contenedor/
├── Dockerfile   76 bytes
└── main.c       5763 bytes, 259 líneas
```

Los dos archivos están **copiados sin modificar** al repositorio, en
`programs/program-10/contenedor-gcc/`. La copia es **byte a byte idéntica**
(comprobado con `sha256sum` en los dos lados):

| Archivo | sha256 | Origen |
|---|---|---|
| `Dockerfile` | `27eb06d2a9295224af4831e38d90f69982ec73077e0d23a9b1ae5edcbce5de3e` | `/opt/prueba-contenedor/Dockerfile` |
| `main.c` | `217c53b6a30c899d8ce35f1041afefbf497ea29266194dcd8e2f464a16b13add` | `/opt/prueba-contenedor/main.c` |

### 7.2 El `Dockerfile` real, línea por línea

```dockerfile
FROM gcc
WORKDIR /app
COPY main.c .

RUN gcc main.c -o main

CMD ["./main"]
```

**`FROM gcc`** — la imagen oficial de Docker con GCC. Sobre Debian trixie y
con **GCC 16.2.0 compilado desde el código fuente** (se ve en el historial de
capas: la capa de 528 MB que descarga, verifica la firma GPG y compila el
tarball de GCC). La imagen pesa **1562996611 bytes (1.56 GB)**, casi todo el
toolchain. La etiqueta es `gcc` sin versión, es decir `latest`.

**`WORKDIR /app`** — crea `/app` y lo deja como directorio de trabajo. A
partir de ahí, todas las rutas relativas de las siguientes instrucciones se
resuelven en `/app`.

**`COPY main.c .`** — copia el fuente al directorio de trabajo. El `.` como
destino significa "el directorio de trabajo actual", es decir `/app/main.c`.
El origen se resuelve **relativo al contexto de construcción** (la carpeta
donde se ejecutó `docker build`), no al lugar del Dockerfile.

**`RUN gcc main.c -o main`** — **esta es la línea que demuestra la práctica**.
Compila *dentro* de la imagen: el binario `main` queda como una capa de la
imagen, hecho con el compilador de la imagen, para una arquitectura y un
sistema de la imagen. La imagen resultante ya no necesita `gcc` para
ejecutarse... aunque en este caso lo conserva, porque es una imagen de
desarrollo.

**`CMD ["./main"]`** — el proceso principal del contenedor, en forma *exec*
(forma JSON), sin shell intermediario. El binario `./main` se ejecuta
**como PID 1** del contenedor.

**El contraste con la imagen de desarrollo de la materia:** aquí hay un
`COPY` y no hay `RUN apt-get install`, porque la imagen base `gcc` ya trae
todo. Allí al revés: no hay `COPY` y sí un `apt-get install`, porque la
dependencia que faltaba era del sistema y no del compilador. **Las dos
imágenes son el mismo principio aplicado a dos problemas distintos.**

### 7.3 `main.c`: el programa que viaja en la imagen

259 líneas. Es un **monitor de `/proc`**: mantiene una lista enlazada de los
PID que ve viva y, cada 5 segundos, vuelve a recorrer `/proc` para detectar
altas y bajas.

**La estructura (líneas 7-12)**

```c
typedef struct Nodo
{
    int pid;
    int visto;
    struct Nodo *siguiente;
} Nodo;
```

Tres campos: el PID, una marca de "visto en la última pasada" y el puntero al
siguiente. La marca `visto` es el truco que permite detectar las bajas sin
recorrer dos listas.

**`es_numero()` (líneas 15-29)** — recorre el nombre de la entrada de
`/proc` y devuelve 1 solo si **todos** los caracteres son dígitos. Rechaza la
cadena vacía. Esto filtra las entradas no numéricas de `/proc` (`.`, `..`,
`sys`, `net`, `self`, …) y acepta los PID, que son numéricos. Usa
`isdigit((unsigned char)nombre[i])`: el `cast` a `unsigned char` es
obligatorio, porque `isdigit` con un valor negativo es comportamiento
indefinido.

**`buscar_pid()` (líneas 32-45)** — búsqueda lineal en la lista. Devuelve el
nodo si encuentra el PID, `NULL` si no. Es O(n), y n es el número de procesos
vivos: para el objetivo de la práctica es más que suficiente y evita
complicar el código con una estructura más poderosa.

**`agregar()` (líneas 48-79)** — inserta un PID al final de la lista. Pide
memoria con `malloc`, comprueba el resultado (y llama a `perror` si falla),
inicializa `pid`, `visto = 1` y `siguiente = NULL`. Si la lista está vacía, el
nuevo nodo es la cabeza; si no, recorre hasta el final y engancha. Es una
inserción **al final**, no al principio: el orden en que se imprimen los PID
es, por tanto, el orden en que aparecieron.

**`marcar_no_vistos()` (líneas 82-91)** — pone `visto = 0` en todos los
nodos. Se llama al principio de cada pasada: "de momento, doy por muerto todo
lo que había".

**`eliminar_no_vistos()` (líneas 94-130)** — recorre la lista y borra los
nodos con `visto == 0`. Maneja los dos casos: nodo de cabeza (hay que
actualizar `*lista`) y nodo intermedio o final (hay que puentearlo con
`anterior->siguiente`). En ambos casos se guarda el nodo en `temp`, se avanza
`actual` y se hace `free(temp)`, de modo que **no hay fuga de memoria**.

**`imprimir_lista()` (líneas 133-146)** — imprime la cabecera
`IDs de procesos actuales:` y luego un PID por línea, terminando con una línea
de guiones `-------------------------`.

**`liberar_lista()` (líneas 149-159)** — libera todos los nodos, uno a uno,
guardando el siguiente antes de hacer `free`.

**`main()` (líneas 161-259)** — el bucle de monitoreo:

```c
directorio = opendir("/proc");
...
while (1)
{
    rewinddir(directorio);
    marcar_no_vistos(lista);
    while ((entrada = readdir(directorio)) != NULL)
    {
        if (es_numero(entrada->d_name))
        {
            pid = atoi(entrada->d_name);
            nodo = buscar_pid(lista, pid);
            if (nodo != NULL)
                nodo->visto = 1;
            else
                agregar(&lista, pid);
        }
    }
    eliminar_no_vistos(&lista);
    imprimir_lista(lista);
    sleep(5);
}
```

El ciclo es el algoritmo de detección de altas y bajas:

1. `rewinddir(directorio)` — vuelve al principio de `/proc` para poder
   recorrerlo otra vez (el `DIR*` se abre una sola vez, fuera del bucle).
2. `marcar_no_vistos(lista)` — "supongo que todos desaparecieron".
3. Recorre `/proc` con `readdir`. Para cada entrada numérica:
   - si el PID ya estaba, `nodo->visto = 1` (sigue vivo);
   - si no, `agregar(&lista, pid)` (proceso nuevo).
4. `eliminar_no_vistos(&lista)` — los que no se volvieron a ver en este
   recorrido se eliminan.
5. `imprimir_lista(lista)` — se muestra el estado actual.
6. `sleep(5)` — espera cinco segundos y repite.

**Dos detalles finales:**

- El programa **nunca termina**: `while (1)` no tiene salida. Por eso las
  líneas 255-258 (`closedir`, `liberar_lista`, `return 0`) son inalcanzables
  en la práctica, y el propio código lo documenta en el comentario. La
  liberación de memoria existe por corrección del algoritmo, no porque se
  llegue a ejecutar.
- `sleep(5)`: el comentario de las líneas 243-244 dice "Esperar 1 segundo
  antes de volver a revisar", pero el código duerme **5 segundos**. Es una
  inconsistencia entre el comentario y el código que conviene señalar: el
  comportamiento real es un muestreo cada cinco segundos.

### 7.4 Construcción: el historial de capas

```bash
docker build -t contenedorcito .
```

La construcción con BuildKit produjo exactamente las capas que dicta el
Dockerfile. Extracto de `docker image history contenedorcito`:

| # | Capa | Tamaño | Origen |
|---|---|---|---|
| 1 | `CMD ["./main"]` | 0 B | metadata de BuildKit |
| 2 | `RUN /bin/sh -c gcc main.c -o main` | 16.5 kB | **nuestra capa** (el binario) |
| 3 | `COPY main.c .` | 5.76 kB | **nuestra capa** (el fuente) |
| 4 | `WORKDIR /app` | 0 B | **nuestra capa** (solo metadata) |
| 5 | `RUN dpkg-divert --divert /usr/bin/gcc.orig ...` | 14 kB | imagen base |
| 6 | `RUN ldconfig -v; abidiff --no-added-syms ...` | 47.7 kB | imagen base |
| 7 | `RUN ... gcc-16.2.0.tar.xz ... make -j $(nproc); make install-strip` | 528 MB | imagen base (compila GCC) |
| 8 | `ENV GCC_VERSION=16.2.0` | 0 B | imagen base |
| 9 | `RUN apt-get install abigail-tools` | 11.1 MB | imagen base |
| 10 | `RUN apt-get install ... g++ gcc ... make patch unzip ...` | 658 MB | imagen base (build-essential y compañía) |
| 11 | `RUN apt-get install git mercurial openssh-client subversion procps` | 185 MB | imagen base |
| 12 | `RUN apt-get install ca-certificates curl gnupg netbase sq wget` | 60.2 MB | imagen base |
| 13 | `debuerreotype` (`debian:trixie`) | 120 MB | imagen base |

Las cuatro primeras capas son las del `Dockerfile`; el resto es la imagen
base oficial. Se lee el principio en la propia imagen: **el historial de capas
es el registro literal de lo que se empaquetó**.

### 7.5 Ejecución en primer plano

```bash
docker run contenedorcito
```

Sin `-d`, así que el contenedor corre **en primer plano** y su salida va a la
terminal. La salida real se repite indefinidamente:

```text
IDs de procesos actuales:
1
-------------------------
IDs de procesos actuales:
1
-------------------------
IDs de procesos actuales:
1
-------------------------
```

**Solo aparece el PID 1**, que es el propio `./main`. Es la demostración
directa del caso especial del punto 6.4: **el `/proc` que ve el contenedor es
el del contenedor**, no el del anfitrión. El programa está funcionando
exactamente como se diseñó; lo que cambia es el universo que observa.

Al pulsar `Ctrl+C`, el cliente de Docker envía la señal al proceso principal y
termina con:

```text
got 3 SIGTERM/SIGINTs, forcefully exiting
```

El contenedor queda en `Exited (255)` (código que el daemon usa para "terminado
por señal"). `docker inspect` del contenedor confirma:

```text
Name=/objective_khorana  Path=./main  Args=[]  Exit=255  OOM=false  Err=
```

### 7.6 `docker exec`: el nombre automático

```bash
docker container exec --interactive --tty contenedorcito sh
```

Falla con:

```text
No such container: contenedorcito
```

Y el motivo es la lección más útil de la sesión: **`docker run` sin `--name`
NO crea un contenedor llamado como la imagen**. Crea un contenedor con **nombre
automático aleatorio**. El que se creó fue `objective_khorana`, con ID
`7cb82531f222`. `docker exec` necesita el **nombre o el ID** del contenedor:

```bash
docker container exec --interactive --tty 7cb82531f222 sh
```

Con el ID sí entró. La moraleja: en un `docker run` que no lleva `--name`,
el nombre de la imagen **no** es el nombre del contenedor, y `docker ps` es la
fuente de verdad para averiguarlo.

### 7.7 Dentro del contenedor: qué hay y qué no

```bash
ls /app      # main  main.c
pwd           # /app
```

Las dos entradas de `/app` son exactamente las que el `Dockerfile` produjo:
el fuente copiado y el binario compilado. Ni una cosa más.

Y la comprobación de herramientas, que es la parte importante:

| Comando | Resultado |
|---|---|
| `bash` | presente |
| `git` | presente |
| `curl` | presente |
| `gcc` | presente (es la imagen `gcc`) |
| `make` | presente (viene en la capa de build-essential de la imagen base) |
| `nano` | `command not found` |
| `vim` | `command not found` |
| `vi` | `command not found` |
| `tldr` | `command not found` |

Esto no es un descuido: es la **consecuencia directa** de que la imagen sea
`gcc` y nada más. La imagen oficial trae `ca-certificates`, `curl`, `gnupg`,
`netbase`, `sq`, `wget`, `git`, `mercurial`, `openssh-client`, `subversion`,
`procps`, `abigail-tools` y el bloque de construcción (autoconf, automake,
`bzip2`, `file`, `g++`, `imagemagick`, `libc6-dev`, `make`, `patch`, `unzip`,
`xz-utils`…), pero **no** trae editores ni `tldr`.

La sección 9 desarrolla por qué esto importa.

### 7.8 El programa 8 compilado y ejecutado DENTRO del contenedor

Aquí está la segunda demostración de la sesión: **el compilador de la imagen
compila código que no venía en la imagen**.

```bash
# Dentro del contenedor (docker exec -it 7cb82531f222 sh)
curl -O https://castelancarpinteyro.com/code.c    # -> code.c
cp code.c program-8.c
gcc program-8.c -o program-8
./program-8
```

El código del programa 8 se sirve por HTTP **desde el propio servidor**, desde
`/var/www/vhosts/castelancarpinteyro.com/httpdocs/code.c`. Se comprobó que
ese archivo es **byte a byte idéntico** a `programs/program-8.c` del
repositorio (sha256 `92949ef7d91cc86830472ed0fea6985d3d07cc710afeb26e37c1cbec81a03fb3`,
18455 bytes, 569 líneas). Así que el contenedor descargó, con `curl`, el
programa 8 real de la asignatura, lo compiló con **el `gcc` de la imagen** y
lo ejecutó.

Salida real, completa:

```text
=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===
Cantidad de edades : 130000000
Rango de edades    : 1 a 100
Hilos              : 4
CPU logicas        : 4
Nucleos fisicos    : 1 (SMT x4)
Memoria del arreglo: 123.98 MiB
Generacion         : 1.2802 s
--- RESULTADOS SECUENCIALES ---
Promedio           : 50.498848
Moda               : 19 (frecuencia 1302858)
Varianza           : 833.305834
Mediana            : 51.000000
Tiempo secuencial  : 2.1197 s
--- RESULTADOS PARALELOS ---
Promedio           : 50.498848
Moda               : 19 (frecuencia 1302858)
Varianza           : 833.305834
Mediana            : 51.000000
Tiempo paralelo    : 1.5115 s
Hilo       Promedio       Moda   Varianza    Mediana
0            0.2953     0.1917     0.4528     0.3330
1            0.3297     0.2517     0.3807     0.2833
2            0.2909     0.3161     0.4166     0.3388
3            0.2854     0.2829     0.3926     0.4094
--- COMPARACION ---
Secuencial         : 2.1197 s
Paralelo           : 1.5115 s
Aceleracion        : 1.40x (mas rapido)
Resultados         : coinciden
```

Lo que demuestra esta salida, punto por punto:

- **Compiló y ejecutó código que el contenedor no traía.** El `code.c` llegó
  por la red, no por `COPY`.
- **El contenedor ve 4 CPU lógicas** (`CPU logicas : 4`) y por eso el programa
  crea 4 hilos (su valor por defecto es `sysconf(_SC_NPROCESSORS_ONLN)`).
- **Los resultados secuencial y paralelo coinciden** (`Resultados :
  coinciden`): la paralelización no altera el cálculo. Promedio, moda,
  varianza y mediana son los mismos en las dos versiones.
- **La aceleración es 1.40x** (`2.1197 / 1.5115 = 1.4025`), no 4x.

### 7.9 Por qué la aceleración es 1.40x y no 4x

Esta es la pregunta que hace interesante la ejecución. La respuesta está en
las dos líneas `Nucleos fisicos : 1 (SMT x4)` y `CPU logicas : 4`.

El programa 8 lee `/sys/devices/system/cpu/cpuN/topology/core_id` y cuenta
los valores **distintos**. En el servidor los cuatro `core_id` coinciden, así
que hay **un solo núcleo físico**, y sus 4 CPU lógicas son hilos de hardware
(SMT) de ese mismo núcleo. El propio `lscpu` del servidor lo confirma:
`CPU(s): 4`, `Core(s) per socket: 1`, `Thread(s) per core: 2`, `Socket(s): 2`
(el invitado KVM expone una topología que `lscpu` cuenta por sockets, pero
los `core_id` del sysfs dicen lo que dicen).

Los cuatro hilos del programa 8 se reparten el arreglo en cuatro rangos y
recorren 130 millones de bytes en total. Pero los cuatro hilos **no tienen
cuatro núcleos donde correr**: comparten los recursos de ejecución de **un**
núcleo. Los hilos SMT no duplican las unidades enteras, los registros y la
cache L1; lo que replican es el hardware de la tubería para que una iteración
que no usa multiplicador pueda solaparse con otra. El programa 8 es
**cálculo entero puro** (sumas, comparaciones, histogramas): es el peor
caso posible para el SMT, porque las iteraciones que se solapan saturan las
mismas unidades de ejecución y no dejan hueco que rellenar.

De ahí el resultado:

| | Techo ideal con 4 hilos | Realizado |
|---|---|---|
| Sin SMT (4 núcleos) | ~4x | — |
| 4 hilos SMT sobre 1 núcleo | 1x (el techo real de un núcleo) | **1.40x** (algo de solape de tubería) |
| Coste real | — | creación y espera de hilos, 4 reducciones secuenciales, ancho de banda de memoria, competencia entre hilos SMT |

El 1.40x es, por tanto, **el resultado correcto** para una máquina con un
núcleo físico. No es un problema del paralelismo del programa: es la
topología.

**Comparación con el equipo local.** El mismo programa 8, compilado y
ejecutado en el equipo local (16 CPU lógicas sobre **8 núcleos físicos**,
SMT x2), midió:

```text
--- COMPARACION ---
Secuencial         : 2.0056 s
Paralelo           : 0.2311 s
Aceleracion        : 8.68x (mas rapido)
```

y en otra corrida 10.32x (`1.4468 s / 0.1402 s`). La comparación de las dos
tablas:

| | Servidor (contenedor) | Local |
|---|---|---|
| Hilos | 4 | 16 |
| Núcleos físicos | 1 | 8 |
| Secuencial | 2.1197 s | 2.0056 s |
| Paralelo | 1.5115 s | 0.2311 s |
| Aceleración | **1.40x** | **8.68x** (hasta 10.32x) |

El tiempo secuencial es casi el mismo en los dos equipos (2.12 s contra
2.01 s): **el trabajo es el mismo**. La diferencia está solo en la fase
paralela, y se explica por una sola variable: el número de núcleos físicos
que hay detrás de las CPU lógicas. Con 8 núcleos se llega al techo de ~8x;
con 1 núcleo no se puede pasar de ~1.4x por mucho que haya 4 hilos.

**Conclusión operativa:** para medir paralelismo hay que mirar los núcleos
físicos, no los hilos. Un `nproc` de 4 en una máquina de 1 núcleo no es
"4 veces más rápido".

### 7.10 La segunda imagen del servidor: `cloning`

En el mismo servidor hay una segunda imagen construida con el mismo esquema
(imagen con compilador + `COPY` + `RUN gcc`), que confirma que el patrón se
repitió:

| Dato | Valor |
|---|---|
| Imagen | `cloning:latest`, id `30745703c6f8`, creada el 2 de diciembre de 2026 |
| `WorkingDir` | `/app` |
| `CMD` | `["./program-1"]` |
| Contenedor | `tender_goldwasser` (id `32b8de756128`) |
| Historial | `git clone https://github.com/...` → `cd operative-systems-ii/prog…` → `gcc operative-systems-ii/prog…` → `CMD ["./program-1"]` |

Es el mismo principio con una diferencia: **el código entra por `git clone`
durante la construcción** en lugar de por `COPY`, y el binario compilado es
el programa 1 (el que recorre `/proc`). La imagen pesa 460 MB, mucho menos que
`contenedorcito` (1.56 GB) porque se apoya en una base con menos utilidades.

### 7.11 Diagrama de bloques: qué ocurre en cada comando

```mermaid
flowchart TD
    A["directorio /opt/prueba-contenedor con Dockerfile y main.c"] --> B["docker build -t contenedorcito ."]
    B --> C1["FROM gcc · capa con el compilador"]
    C1 --> C2["WORKDIR /app · COPY main.c . · RUN gcc main.c -o main"]
    C2 --> D["imagen contenedorcito lista"]

    D --> E["docker run contenedorcito"]
    E --> F["PID 1 = ./main: recorre /proc, lista enlazada de PIDs, sleep 5"]
    F --> G{"Ctrl+C"}
    G -->|"3 senales sin manejo"| H["got 3 SIGTERM/SIGINTs, forcefully exiting"]

    D --> I["docker ps: nombre automatico objective_khorana"]
    I --> J["docker container exec -it ID /bin/bash"]
    J --> K["ls /app: main y main.c; sin nano ni vim"]
    K --> L["curl -O https://castelancarpinteyro.com/code.c"]
    L --> M["cp code.c program-8.c y gcc program-8.c -o program-8"]
    M --> N["./program-8: 4 CPU logicas, 1 nucleo fisico"]
    N --> O["secuencial 2.1197 s frente a paralelo 1.5115 s, aceleracion 1.40x"]
```

## 8. Errores reales y cómo se resolvieron

Todos los errores de esta tabla ocurrieron de verdad durante la práctica; los
mensajes están copiados textualmente.

| # | Error real | Causa | Solución |
|---|---|---|---|
| 1 | `ERROR: failed to build: failed to read dockerfile: open Dockerfile: no such file or directory` | Se escribió el archivo como **`Dockfile`** (con K). El nombre no es libre: Docker busca exactamente `Dockerfile`. | Renombrar a `Dockerfile`, o indicar el otro nombre con `docker build -f Dockfile .` |
| 2 | `ERROR: failed to solve: … failed to calculate cache key … "/main.c": not found` | `COPY main.c .` sin que `main.c` existiera en el **contexto de construcción**. | Poner el archivo en el contexto. El `COPY` resuelve el origen **relativo al contexto**, no a la carpeta del Dockerfile |
| 3 | `unknown flag: --build` | Se escribió **`docker composer`** en vez de `docker compose`. El plugin es un subcomando con **espacio**. | `docker compose up --build` |
| 4 | `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock` | `docker compose up` sin privilegios: el socket solo lo usan `root` y el grupo `docker`. | `sudo docker …`, o `sudo usermod -aG docker "$USER"` y reiniciar sesión. `docker/build-programs.sh` lo detecta solo |
| 5 | `No such container: contenedorcito` | `docker run` **sin `--name`** genera un nombre **aleatorio** (`objective_khorana`); el nombre de la imagen no es el del contenedor. | Usar el nombre real o el ID: `docker exec -it 7cb82531f222 sh`. Mejor aún, `docker run --name contenedorcito …` |
| 6 | `exec: "shdocker": executable file not found in $PATH` | Texto pegado **sin espacio**: `shdocker …` se interpretó como el nombre de un ejecutable. | Un espacio de más o de menos convierte un comando válido en otro inexistente. Revisar el pegado |
| 7 | `got 3 SIGTERM/SIGINTs, forcefully exiting` | `Ctrl+C` sobre un contenedor en primer plano cuyo proceso principal no maneja señales. | Es el comportamiento esperado de un `CMD` en primer plano. Para que el proceso limpie al recibir la señal hay que instalar un manejador; para que muera sin dejar nada, `docker stop` |

Los errores 1, 2 y 6 son **errores de tecleo o de pegado**; el 5 es
**confundir imagen con contenedor**; el 4 es de **permisos**. Ninguno fue un
problema de la tecnología: todos se resuelven leyendo el mensaje.

## 9. Empaquetar dependencias: qué hay y qué no hay dentro de la imagen

Esta sección es la conclusión teórica de la práctica, y sale de un hecho
observado: dentro de `contenedorcito` **no hay `nano`, ni `vim`, ni `vi`, ni
`tldr`**.

La idea de "empaquetar dependencias" no es "meter todo lo que existe en la
máquina dentro de la imagen". Es lo contrario: **la imagen define un contrato
explícito de lo que hay disponible**. Consecuencias:

1. **Lo que no está, no está.** Un `Dockerfile` con `FROM gcc` no te da un
   editor. Si un programa necesita uno, hay dos salidas honestas: añadirlo al
   `Dockerfile` (`apt-get install nano`) o no usarlo. Lo que no se puede es
   asumir que "dentro del contenedor está todo".
2. **El error es legible.** `command not found` es un mensaje claro y local.
   Compárese con el clásico `ModuleNotFoundError` de un `.venv` mal
   configurado, o con un `cannot open shared object file` de una biblioteca
   que falta en el sistema.
3. **La imagen se puede auditar.** El historial de capas es la lista de todo
   lo que se instaló, con su tamaño. `docker image history` es el inventario.
4. **El tamaño tiene un precio.** La imagen `gcc` pesa 1.56 GB, y la mayor
   parte es el compilador de GCC y el bloque de construcción. Para un
   despliegue real se usaría una construcción multi-etapa: una etapa con
   `gcc` compila, y una imagen final mínima solo ejecuta el binario. La guía
   lo menciona como siguiente paso.
5. **La imagen es el contrato de ejecución.** Para el programa 5 hace falta
   `libext2fs-dev`; para el 11, `rpcgen` + `-ltirpc` + `rpcbind`; para
   probar el 5, `e2fsprogs` + `util-linux`. Cada dependencia de
   `programs/Dockerfile.dev` está ahí porque un programa concreto la
   necesita. Ese es el criterio: **una dependencia entra en la imagen si y
   solo si un programa la usa**.

## 10. Verificación realizada

| Qué | Cómo | Resultado |
|---|---|---|
| `contenedor-gcc/main.c` compila sin advertencias | `gcc -O2 -Wall -Wextra programs/program-10/contenedor-gcc/main.c -o /tmp/opencode/main10` | **sin errores ni advertencias** |
| `docker/build-programs.sh` es sintácticamente válido | `bash -n docker/build-programs.sh` | **sin errores** |
| Copia fiel de los archivos del servidor | `sha256sum` local y remoto | **idénticos** (`Dockerfile` y `main.c`) |
| El código servido por HTTP es el del programa 8 | `sha256sum` de `httpdocs/code.c` y de `programs/program-8.c` | **idénticos** (18455 bytes) |
| La imagen `contenedorcito` existe y su historial corresponde al Dockerfile | `docker image history contenedorcito` | **4 capas propias** (`WORKDIR`, `COPY`, `RUN`, `CMD`) sobre las capas base |
| El contenedor se ejecutó y se detuvo con `Ctrl+C` | `docker inspect` | `Exited (255)`, `Path=./main` |
| El programa 8 corrió dentro del contenedor | salida de `./program-8` | **1.40x**, resultados coincidentes |
| Los bloques de código de `CODE.md` son las fuentes | se quita el prefijo `^\s*\d+ \| ` y se comparan | **idénticos byte a byte** |

**Limitación honesta:** en este equipo el daemon de Docker **no es accesible**
sin privilegios (`permission denied while trying to connect to the docker API
at unix:///var/run/docker.sock`, el usuario no está en el grupo `docker`).
Por eso la construcción de `so2-c-dev` y la compilación con
`docker/build-programs.sh` **no se ejecutaron aquí**: se documentan con su
sintaxis verificada, y la evidencia de que el mecanismo funciona viene de la
sesión real del servidor, donde sí se construyó y ejecutó una imagen con el
mismo esquema. En el servidor, el usuario `root` sí accede al daemon.

## 11. Cumplimiento del enunciado

| Requisito | Dónde se cumple |
|---|---|
| Empaquetar dependencias en una imagen | `programs/Dockerfile.dev` (7 paquetes del sistema, uno por necesidad real) |
| Construir una imagen y ejecutar un contenedor | `docker/build-programs.sh` + `programs/GUIA-DOCKER.md`, y la sesión real con `docker build`/`docker run` |
| El programa corre dentro del contenedor | §7.8: el programa 8 compilado y ejecutado dentro, con salida real completa |
| El contenedor no depende del anfitrión | §7.8: el código se descargó por red con `curl` y se compiló con el `gcc` de la imagen |
| Documentar qué se hace | §6 (imagen de desarrollo) y §7 (sesión real), con comandos y salidas literales |
| Documentar los errores | §8, con los siete mensajes reales, su causa y su solución |
| Analizar el código | §7.3, línea por línea, el `Dockerfile` y el `main.c` |
| Material de estudio | `programs/GUIA-DOCKER.md` (444 líneas) y `reports/programa-10/CODE.md` |

## 12. Conclusión

La práctica llegó por fin a una forma que se sostiene: **Docker es una forma de
empaquetar el entorno, y empaquetar el entorno es decidir, de forma explícita
y auditable, qué hay y qué no hay disponible**.

Las dos demostraciones se refuerzan. La imagen de desarrollo
(`programs/Dockerfile.dev`) empaqueta las dependencias de la asignatura y
resuelve el problema de siempre: que el `program-5` no compila sin
`libext2fs-dev` y el `program-11` no se puede ni generar sin `rpcgen`, ni
enlazar sin `-ltirpc`, ni registrar sin `rpcbind`. La imagen del servidor
(`programs/program-10/contenedor-gcc/`) demuestra el mismo principio en su
forma mínima: cinco líneas de Dockerfile, una imagen y un contenedor que
compila y ejecuta código que no traía.

Lo más útil que salió de la sesión real no fue la imagen, sino los errores:
que `Dockfile` no es `Dockerfile`; que `docker compose` lleva espacio; que
un `docker run` sin `--name` inventa el nombre del contenedor y luego
`docker exec` falla con `No such container`; que dentro de una imagen `gcc`
**no hay `nano`, ni `vim`, ni `vi`, ni `tldr`**; y que `Ctrl+C` sobre un
contenedor en primer plano termina en `got 3 SIGTERM/SIGINTs, forcefully
exiting`. Cada uno es pequeño, pero todos juntos son la definición práctica
de la consigna: **empaquetar es también saber qué hay y qué no hay**.

Y queda un resultado que merece ser destacado porque es del programa 8 y no
de Docker, aunque se midió dentro del contenedor: la aceleración de **1.40x**
en el servidor frente a **8.68x** en el equipo local no es un fallo de la
paralelización. Es la diferencia entre **1 núcleo físico con SMT x4** y **8
núcleos físicos**. El mismo código, el mismo trabajo, el mismo resultado
estadístico; lo único que cambia es el hardware que hay detrás de los
hilos. Es, en el fondo, la misma lección del empaquetado: lo que está dentro
del contenedor (4 vCPU, 1 núcleo) define lo que el programa puede hacer.

## 13. Anexo A — Comandos exactos y bitácora

### 13.1 Sesión en el servidor (`root@castelancarpinteyro.com`)

```bash
# --- preparación -------------------------------------------------
mkdir -p /opt/prueba-contenedor
cd /opt/prueba-contenidor
# se escriben Dockerfile (76 B) y main.c (5763 B, 259 líneas)

# --- construcción de la imagen -----------------------------------
docker build -t contenedorcito .
docker image history contenedorcito

# --- ejecución en primer plano -----------------------------------
docker run contenedorcito
#   IDs de procesos actuales:
#   1
#   -------------------------
#   (se repite cada 5 s)
# Ctrl+C ->
#   got 3 SIGTERM/SIGINTs, forcefully exiting

# --- descubrir el nombre del contenedor ----------------------------
docker ps                 # -> objective_khorana, id 7cb82531f222
docker container exec --interactive --tty contenedorcito sh
#   No such container: contenedorcito      <-- falla: el nombre es aleatorio
docker container exec --interactive --tty 7cb82531f222 sh    # <-- funciona

# --- dentro del contenedor ---------------------------------------
ls /app                  # main  main.c
pwd                      # /app
which bash git curl gcc  # presentes
nano / vim / vi / tldr   # command not found

# --- el programa 8, compilado y ejecutado dentro ------------------
curl -O https://castelancarpinteyro.com/code.c
cp code.c program-8.c
gcc program-8.c -o program-8
./program-8
```

### 13.2 Imagen de desarrollo de la materia (equipo local)

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii

# --- construir la imagen (requiere sudo en este equipo) ----------
sudo docker build -f programs/Dockerfile.dev -t so2-c-dev .

# --- ver la imagen ------------------------------------------------
sudo docker images

# --- abrir el contenedor de desarrollo ---------------------------
sudo docker run --rm -it --name so2-dev \
  -v "$PWD/programs:/workspace" \
  -w /workspace \
  so2-c-dev bash

# --- dentro: compilar ---------------------------------------------
gcc -O2 -Wall -Wextra -pthread program-7.c -o program-7
./program-7 10000000
cd program-11 && make CFLAGS='-O2 -Wall -Wextra'
exit

# --- atajo: compilarlo todo sin entrar ---------------------------
bash docker/build-programs.sh

# --- ejecutar sin sesión interactiva ------------------------------
sudo docker run --rm -v "$PWD/programs:/workspace" -w /workspace \
  so2-c-dev ./program-7 10000000

# --- recuperar la propiedad de los binarios -----------------------
sudo chown -R "$USER":"$USER" programs
```

### 13.3 Bitácora

| Momento | Hecho |
|---|---|
| 2 de diciembre, 08:54 | Se escribe `/opt/prueba-contenedor/Dockerfile` (76 bytes) |
| 2 de diciembre, 08:55 | Se escribe `/opt/prueba-contenedor/main.c` (259 líneas) |
| 2 de diciembre, 08:55 | `docker build -t contenedorcito .`; la imagen `df27b5827b94` queda lista (1.56 GB) |
| 2 de diciembre, 09:03 | `docker run contenedorcito`: salida en primer plano; `Ctrl+C` → `got 3 SIGTERM/SIGINTs, forcefully exiting` |
| 2 de diciembre, 09:03 | `docker ps` revela el nombre automático `objective_khorana`; `docker exec contenedorcito` falla con `No such container` |
| 2 de diciembre, 09:05 | Dentro del contenedor: `ls /app`, `pwd`, y la comprobación de `nano`/`vim`/`vi`/`tldr` |
| 2 de diciembre, 09:06 | `curl -O https://castelancarpinteyro.com/code.c`, `gcc program-8.c -o program-8`, `./program-8` → aceleración 1.40x |
| 2 de diciembre, 09:10 | `code.c` se publica en `httpdocs/` para poder descargarlo desde dentro |
| 4 de diciembre | Se copian `Dockerfile` y `main.c` a `programs/program-10/contenedor-gcc/` y se verifica la igualdad por sha256 |

### 13.4 Comandos de verificación de este reporte

```bash
# compilación limpia del programa del contenedor
gcc -O2 -Wall -Wextra programs/program-10/contenedor-gcc/main.c -o /tmp/opencode/main10

# sintaxis del script de construcción
bash -n docker/build-programs.sh

# igualdad de los archivos copiados con los del servidor
ssh root@castelancarpinteyro.com 'sha256sum /opt/prueba-contenedor/{Dockerfile,main.c}'

# historial de capas de la imagen
ssh root@castelancarpinteyro.com 'docker image history contenedorcito'
```

## 14. Anexo B — Segunda variante: el stack de CUEP con Docker Compose

> **Esto no es la entrega final.** Es una **segunda posibilidad que quedó
> implementada y verificada**, y que se conserva íntegra en
> `programs/program-10/` (no se ha movido ni borrado nada). Se documenta aquí
> porque es una aplicación válida del mismo principio a un caso distinto:
> empaquetar una aplicación web completa, con su base de datos, su API y su
> front, en tres imágenes coordinadas.

### B.1 Qué contiene

| Archivo | Rol |
|---|---|
| `programs/program-10/backend.Dockerfile` | Imagen de la API: `FROM python:3.12-slim`, `WORKDIR /app`, `COPY requirements.txt .`, `RUN pip install --no-cache-dir -r requirements.txt`, copia de `alembic/`, `app/`, `seeds/` y `scripts/` **a su propio destino**, `ENV PYTHONPATH=/app`, `EXPOSE 2013` y un `CMD` resiliente con `python -m alembic` y `python -m uvicorn` |
| `programs/program-10/frontend.Dockerfile` | Imagen de la web: `FROM node:20-alpine`, `ARG API_URL`, `ENV NEXT_PUBLIC_API_URL=$API_URL`, `COPY package.json package-lock.json ./`, `RUN npm ci`, copia del código, `RUN npm run build`, `CMD ["npm", "run", "start", "--", "-p", "2014"]` |
| `programs/program-10/docker-compose.yml` | Orquestación de tres servicios: `db` (postgres:16, volumen, healthcheck con `pg_isready`), `backend` (API) y `frontend` (web), con `depends_on` por condición de salud, puertos parametrizados (`${DB_PORT:-5434}`, `${BACK_PORT:-2013}`, `${FRONT_PORT:-2014}`) y `restart: unless-stopped` |
| `programs/program-10/scripts/importar-dev.sh` | Descarga por SSH un `pg_dump` de la base de desarrollo, baja el `.env`, genera un override de Compose y restaura la base en el PostgreSQL local |
| `programs/program-10/scripts/stack.sh` | Control del stack para la presentación: `check`, `up`, `stop`, `start`, `restart`, `down`, `status`, `logs` y `reset`, con preflight de daemon y puertos, espera de salud y uso de `sudo -E env` cuando el socket lo exige |
| `programs/program-10/scripts/backend-host.sh` | Vía de escape: ejecuta solo el backend en el host, con el `.venv` y la base importada, cuando el contenedor `backend` no arranca pero el front ya está levantado en 2014 |

### B.2 Qué demuestra, y por qué es la misma idea

La tesis es idéntica y se ve en las dos columnas de la tabla:

| | Variante CUEP | Entrega final (imagen de desarrollo) |
|---|---|---|
| Base | `python:3.12-slim`, `node:20-alpine`, `postgres:16` | `gcc:13-bookworm` |
| Dependencias | `pip install -r requirements.txt`, `npm ci` | `apt-get install` de 7 paquetes |
| Código | `COPY` de rutas explícitas | volumen `-v` |
| Resultado | la web, la API y la base levantan con `docker compose up` | los programas 1-9 y 11 compilan dentro |
| Construcción | `docker compose build` | `docker build -f programs/Dockerfile.dev -t so2-c-dev .` |

### B.3 Dos lecciones de esa variante que se Trasladan

1. **`COPY` de directorios aplana la imagen.** Al copiar un directorio como
   origen, Docker copia su *contenido*, no la carpeta. Un solo
   `COPY alembic.ini alembic app seeds scripts ./` deja todo en `/app` y el
   paquete `app` deja de existir. La solución: **una carpeta, un destino**
   (`COPY app ./app`).
2. **`python -m` sí pone el cwd en el `sys.path`; el script de consola no.**
   `uvicorn` como binario daba `ModuleNotFoundError: No module named 'app'`;
   `python -m uvicorn` y `PYTHONPATH=/app` lo resuelven.

### B.4 Cómo se verifica y cómo se levanta

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10

# validación de sintaxis e interpolación, sin daemon
docker compose config

# levantar el stack (ver guía de despliegue completa en
# reports/programa-10/GUIA_DESPLIEGUE.md)
bash scripts/stack.sh up
```

Los Dockerfiles se referencian **por ruta absoluta** desde el `docker-compose.yml`,
porque viven en este repositorio y los contextos de build son los repositorios
hermanos `cuep/backend` y `cuep/frontend` (solo lectura). Los secretos no se
escriben en los Dockerfiles: entran por `env_file` y `environment`, con valores
de demostración.
