# Guía Docker: crear y arrancar un contenedor para los programas en C

Esta guía explica, paso a paso y solo con línea de comandos, cómo construir una
imagen de Docker con el compilador y las dependencias necesarias para compilar y
ejecutar los programas en C de la materia (`program-1` … `program-9` y
`program-11`), sin instalar nada en tu máquina anfitriona.

> `program-12` (red de nodos) no forma parte de esta guía: ya tiene su propio
> `Dockerfile` y `docker-compose.yml`. La práctica de contenedor del
> `program-10` está documentada aparte, en `reports/programa-10/REPORT.md`.

---

## 1. Conceptos básicos

| Concepto | Qué es |
|----------|--------|
| **Imagen** | Plantilla de solo lectura con el sistema base, `gcc`, `make` y las dependencias. Se construye una vez con `docker build`. |
| **Contenedor** | Instancia en ejecución de una imagen. Se arranca con `docker run` y se puede borrar con `docker rm`. |
| **Volumen (`-v`)** | Carpeta de tu equipo que se monta dentro del contenedor. Los `.c` y los binarios viven en tu disco, no dentro del contenedor. |
| **Dockerfile** | Receta que describe cómo se construye la imagen. |

Flujo que vamos a seguir:

```text
programs/Dockerfile.dev  --docker build-->  imagen so2-c-dev  --docker run-->  contenedor
                                     ^                                   |
                                     |                                   v
                              tu carpeta programs/  <------------  montada con -v
```

---

## 2. Archivos de esta guía

| Archivo | Para qué sirve |
|---------|----------------|
| `programs/Dockerfile.dev` | Receta de la imagen de desarrollo (`gcc`, `make`, `libext2fs-dev`, `rpcgen`, TIRPC, `rpcbind`, `e2fsprogs`). |
| `docker/build-programs.sh` | Atajo que compila los programas 1-9 y 11 dentro del contenedor. |
| `programs/GUIA-DOCKER.md` | Esta guía. |

No hace falta `docker-compose` para seguir la guía: usamos `docker` directamente.

---

## 3. Requisitos previos

1. **Docker Engine instalado.** Compruébalo:

   ```bash
   docker --version
   ```

   En este equipo la versión es `29.1.3`.

2. **Acceso al socket de Docker.** El socket está en `/var/run/docker.sock` y
   solo lo pueden usar `root` y los miembros del grupo `docker`. En este equipo
   tu usuario **no** está en ese grupo, así que todos los comandos de esta guía
   llevan `sudo` delante.

   > Si más adelante quieres quitar el `sudo`, ejecuta
   > `sudo usermod -aG docker "$USER"` y cierra la sesión (o reinicia). Después
   > tu usuario podrá usar `docker` directamente. El script
   > `docker/build-programs.sh` detecta solo cuál de las dos formas debe usar.

Trabajaremos siempre desde la raíz del repositorio:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii
```

---

## 4. Paso 1 — Construir la imagen

```bash
sudo docker build -f programs/Dockerfile.dev -t so2-c-dev .
```

Qué significa cada parte:

| Parte | Significado |
|-------|-------------|
| `docker build` | Construye una imagen a partir de un `Dockerfile`. |
| `-f programs/Dockerfile.dev` | Indica qué receta usar (por si no se llama `Dockerfile`). |
| `-t so2-c-dev` | Le pone el nombre (`tag`) `so2-c-dev` a la imagen resultante. |
| `.` | El **contexto** de construcción: la carpeta cuya ruta se envía al daemon. Como nuestro `Dockerfile` no copia archivos, el contenido no se usa, pero el `.` es obligatorio. |

La primera vez tarda unos minutos porque descarga la imagen base `gcc:13-bookworm`
y ejecuta el `apt-get install`. Verás una salida parecida a:

```text
[+] Building 12.3s (7/7) FINISHED
 => [1/3] FROM docker.io/library/gcc:13-bookworm
 => [2/3] RUN apt-get update && apt-get install -y ...
 => [3/3] WORKDIR /workspace
```

Comprueba que la imagen existe:

```bash
sudo docker images
```

Deberías ver una línea como:

```text
REPOSITORY   TAG         IMAGE ID       CREATED         SIZE
so2-c-dev    latest      4f3a...         2 minutes ago   1.2GB
```

---

## 5. Paso 2 — Arrancar el contenedor de desarrollo

```bash
sudo docker run --rm -it \
  --name so2-dev \
  -v "$PWD/programs:/workspace" \
  -w /workspace \
  so2-c-dev bash
```

Qué significa cada parte:

| Parte | Significado |
|-------|-------------|
| `docker run` | Crea y arranca un contenedor nuevo desde la imagen. |
| `--rm` | Borra el contenedor al salir. Los archivos de `programs/` no se borran porque viven en el volumen. |
| `-it` | `-i` mantiene la entrada estándar abierta y `-t` asigna una terminal. Juntos permiten escribir comandos dentro del contenedor. |
| `--name so2-dev` | Le da un nombre fijo al contenedor, útil para `docker exec` y `docker ps`. |
| `-v "$PWD/programs:/workspace"` | Monta tu carpeta `programs/` en `/workspace` del contenedor. Lo que escribas allí se escribe en tu disco. |
| `-w /workspace` | Fija el directorio de trabajo al entrar. |
| `so2-c-dev` | La imagen que se va a ejecutar. |
| `bash` | El comando con el que arranca el contenedor (en lugar del `CMD ["bash"]` del `Dockerfile`). |

Al ejecutarlo verás que el prompt cambia a algo como `root@abc123:/#`. Eso
significa que estás **dentro del contenedor**, como usuario `root`. Comprueba
que los fuentes están ahí:

```bash
pwd          # /workspace
ls           # program-1.c  program-2.c ... program-11 ...
gcc --version
```

Para salir: `exit` o `Ctrl+D`. Con `--rm` el contenedor desaparece, pero los
binarios que hayas compilado siguen en `programs/`.

---

## 6. Paso 3 — Compilar los programas dentro del contenedor

### 6.1 Compilar a mano (uno a uno)

Estos comandos son los que ejecutarías dentro del contenedor (`/workspace`):

```bash
# Programas 1 a 9: gcc con avisos y optimizacion
gcc -O2 -Wall -Wextra -pthread program-1.c -o program-1
gcc -O2 -Wall -Wextra -pthread program-2.c -o program-2
gcc -O2 -Wall -Wextra -pthread program-3.c -o program-3
gcc -O2 -Wall -Wextra -pthread program-4.c -o program-4
gcc -O2 -Wall -Wextra -pthread program-5.c -o program-5
gcc -O2 -Wall -Wextra -pthread program-6.c -o program-6
gcc -O2 -Wall -Wextra -pthread program-7.c -o program-7
gcc -O2 -Wall -Wextra -pthread program-8.c -o program-8
gcc -O2 -Wall -Wextra -pthread program-9.c -o program-9

# Programa 11: usa rpcgen y su propio Makefile
cd program-11
make CFLAGS='-O2 -Wall -Wextra'
cd ..
```

| Flag | Por qué está |
|------|--------------|
| `-O2` | Optimización nivel 2, igual que en las entregas. |
| `-Wall -Wextra` | Todos los avisos (`warnings`) activados. |
| `-pthread` | Habilita hilos POSIX. Lo necesitan los programas 8 y 9; en el resto no molesta. |
| `-o nombre` | Nombre del binario de salida. |

El programa 11 genera con `rpcgen` los archivos `estadisticos.h`,
`estadisticos_clnt.c`, `estadisticos_svc.c` y `estadisticos_xdr.c`, y compila
`cliente` más los cuatro servicios (`servicio_promedio`, `servicio_moda`,
`servicio_varianza`, `servicio_mediana`). Su `Makefile` enlaza con `-ltirpc`.

### 6.2 Compilar todo con el script (recomendado)

Si no quieres copiar comandos uno a uno, usa el atajo:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii
bash docker/build-programs.sh
```

El script:

1. Detecta si `docker` necesita `sudo`.
2. Construye la imagen `so2-c-dev` si todavía no existe.
3. Arranca un contenedor desechable con `programs/` montado.
4. Compila los programas 1-9 con `gcc` y el 11 con `make`.

---

## 7. Paso 4 — Ejecutar los programas

Los ejemplos de esta tabla se ejecutan **dentro del contenedor**, en
`/workspace`, después de compilar.

| Programa | Comando de ejemplo | Notas |
|----------|--------------------|-------|
| 1 | `./program-1` | Recorre `/proc`. Dentro del contenedor ve los procesos del contenedor, no los del anfitrión. |
| 2 | `./program-2 1` | Modo 1 = RAM física. Modos 2 y 3 en el mensaje de uso. |
| 3 | `./program-3 5 ls` | El modo 5 carga y ejecuta ELF reales; resuelve `ls` desde `$PATH`. |
| 4 | `./program-4 1 1` | Analiza `/proc/1/maps` y `statm` (el PID 1 del contenedor es `bash`). |
| 5 | `./program-5 /dev/loop0` | Necesita un dispositivo de bloque; más abajo se explica cómo crearlo. |
| 6 | `./program-6` | Sin argumento analiza el proceso actual. `./program-6 1` analiza el PID 1. |
| 7 | `./program-7 10000000` | Reserva un arreglo de edades; usa 10 000 000 para una prueba rápida. |
| 8 | `./program-8 10000000 4` | El segundo argumento es el número de hilos. |
| 9 | `./program-9 10000000` | Un hilo por métrica, fijado a cores distintos. |
| 11 | Ver la sección 7.2 | Requiere `rpcbind` y cuatro servicios en marcha. |

### 7.1 Casos especiales

#### `program-1`, `program-4` y `program-6` leen `/proc`

Dentro de un contenedor, `/proc` es el del contenedor. Para ver los procesos del
equipo anfitrión hay que ejecutar estos programas **fuera** del contenedor, o
montar el `/proc` del anfitrión (no recomendado por seguridad). Dentro del
contenedor funcionan, pero analizan el `bash` del contenedor y sus PIDs.

#### `program-5` y los dispositivos de bloque

`program-5` exige una unidad de bloque real (`S_ISBLK`). Dentro de un contenedor
normal no hay ningún `/dev/sda` ni `/dev/nvme0n1`. Tienes dos opciones:

**Opción A — ejecutarlo en la máquina anfitriona** (la más sencilla):

```bash
cd programs
sudo ./program-5 /dev/tu_disco
```

**Opción B — crearlo dentro de un contenedor con `--privileged`** (para estudio;
`--privileged` da acceso completo a los dispositivos del anfitrión, úsalo solo en
entornos de aprendizaje):

```bash
sudo docker run --rm -it --privileged \
  -v "$PWD/programs:/workspace" \
  -w /workspace \
  so2-c-dev bash
```

Dentro del contenedor:

```bash
# Imagen de 64 MiB con sistema ext4
dd if=/dev/zero of=/tmp/ext4.img bs=1M count=64
mkfs.ext4 /tmp/ext4.img

# Asociarla a un dispositivo loop y mostrar cuál tocó
losetup -f --show /tmp/ext4.img      # imprime /dev/loopX

# Analizarla
./program-5 /dev/loop0               # usa el loop que haya aparecido
```

La imagen `so2-c-dev` ya incluye `e2fsprogs` (`mkfs.ext4`) y `util-linux`
(`losetup`) para este ejercicio.

#### `program-11` y RPC

El cliente y los cuatro servicios se registran en `rpcbind` de
`127.0.0.1:111`. Dentro del contenedor eres `root`, así que no necesitas `sudo`.
Puedes levantarlo todo en una sola terminal:

```bash
cd program-11

# 1. rpcbind en segundo plano
rpcbind -w -f -h 127.0.0.1 &
sleep 1

# 2. Los cuatro servicios en segundo plano
./servicio_promedio &
./servicio_moda &
./servicio_varianza &
./servicio_mediana &
sleep 1

# 3. El cliente
./cliente 100000 42

# 4. Comprobar el registro (opcional)
rpcinfo -p 127.0.0.1 | grep 5368709
```

Para detener los procesos: `Ctrl+C` no los para porque están en segundo plano;
usa `kill %1 %2 %3 %4 %5` o `pkill servicio_`.

> En el anfitrión, el `README` del programa 11 usa `sudo` delante de cada
> servicio. Dentro del contenedor no hace falta, porque ya eres `root`.

---

## 8. Ejecutar sin sesión interactiva

No siempre necesitas abrir un `bash`. Puedes compilar y ejecutar en una sola
orden, por ejemplo:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii

sudo docker run --rm \
  -v "$PWD/programs:/workspace" \
  -w /workspace \
  so2-c-dev \
  ./program-7 10000000
```

El contenedor arranca, ejecuta `./program-7 10000000` y se borra al terminar.
Esto es útil para probar un programa sin entrar al intérprete del contenedor.

También puedes compilar dentro de una ejecución no interactiva:

```bash
sudo docker run --rm \
  -v "$PWD/programs:/workspace" \
  -w /workspace \
  so2-c-dev \
  bash -c 'gcc -O2 -Wall -Wextra -pthread program-9.c -o program-9 && ./program-9 10000000'
```

---

## 9. Gestionar imágenes y contenedores

| Acción | Comando |
|--------|---------|
| Ver imágenes | `sudo docker images` |
| Ver contenedores en ejecución | `sudo docker ps` |
| Ver todos (incluidos los parados) | `sudo docker ps -a` |
| Entrar a un contenedor que ya está corriendo | `sudo docker exec -it so2-dev bash` |
| Ver la salida de un contenedor | `sudo docker logs <nombre_o_id>` |
| Borrar un contenedor parado | `sudo docker rm <nombre_o_id>` |
| Borrar la imagen | `sudo docker rmi so2-c-dev` |
| Ver espacio usado por Docker | `sudo docker system df` |
| Limpiar contenedores, imágenes y caché sin usar | `sudo docker system prune -a` (cuidado: borra todo lo no usado) |

Como el `docker run` de esta guía usa `--rm`, normalmente no quedan contenedores
que limpiar.

Para limitar los recursos del contenedor, añade flags a `docker run`:

```bash
sudo docker run --rm -it --cpus=4 --memory=2g \
  -v "$PWD/programs:/workspace" -w /workspace so2-c-dev bash
```

Con `--cpus=4`, los programas 8 y 9 verán 4 CPU lógicas en lugar de las del
anfitrión.

---

## 10. Propietario de los binarios generados

El contenedor de desarrollo corre como `root`, así que los binarios y archivos
`.o` que se generan dentro de `programs/` quedan propiedad de `root` en tu
disco. No impiden que los uses, pero si quieres recuperarlos para tu usuario:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii
sudo chown -R "$USER":"$USER" programs
```

No borra nada: solo cambia el propietario de los archivos.

---

## 11. Solución de problemas

| Problema | Causa probable | Solución |
|----------|----------------|----------|
| `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock` | Tu usuario no está en el grupo `docker` | Usa `sudo` en cada comando o ejecuta `sudo usermod -aG docker "$USER"` y reinicia sesión. |
| `Cannot connect to the Docker daemon` | El servicio Docker no está activo | `sudo systemctl start docker` |
| `gcc: command not found` dentro del contenedor | Estás fuera del contenedor o la imagen es otra | Comprueba que el prompt es `root@…:/#` y que la imagen es `so2-c-dev`. |
| `program-5` dice que el argumento no es un bloque | Le pasaste un archivo regular o no hay dispositivo | Usa un loop device (sección 7.1) o el disco del anfitrión. |
| Los programas 1, 4 y 6 no ven los procesos del anfitrión | `/proc` del contenedor es distinto | Ejecútalos fuera del contenedor para datos del anfitrión. |
| `program-11`: `cliente` no conecta | `rpcbind` no está arrancado | Ejecuta `rpcbind -w -f -h 127.0.0.1 &` antes que los servicios. |
| Los binarios nuevos no los puedes borrar/editar | Son de `root` | `sudo chown -R "$USER":"$USER" programs` |
| `docker build` no cambia tras editar el `Dockerfile` | La capa está en caché | Usa `sudo docker build --no-cache -f programs/Dockerfile.dev -t so2-c-dev .` |
| No hay espacio en disco | Imágenes y capas acumuladas | `sudo docker system prune -a` |

---

## 12. Resumen de comandos (chuleta)

```bash
# 0. Ir a la raíz del repositorio
cd /media/darkseid/DATA/Repos/operative-systems-ii

# 1. Construir la imagen
sudo docker build -f programs/Dockerfile.dev -t so2-c-dev .

# 2. Ver la imagen
sudo docker images

# 3. Abrir el contenedor de desarrollo
sudo docker run --rm -it --name so2-dev \
  -v "$PWD/programs:/workspace" -w /workspace so2-c-dev bash

# 4. Dentro del contenedor: compilar y ejecutar
gcc -O2 -Wall -Wextra -pthread program-7.c -o program-7
./program-7 10000000
cd program-11 && make CFLAGS='-O2 -Wall -Wextra'
exit

# 5. Atajo para compilarlo todo sin entrar al contenedor
bash docker/build-programs.sh

# 6. Ejecutar un programa sin sesión interactiva
sudo docker run --rm -v "$PWD/programs:/workspace" -w /workspace \
  so2-c-dev ./program-7 10000000

# 7. Recuperar la propiedad de los binarios
sudo chown -R "$USER":"$USER" programs

# 8. Limpiar
sudo docker rmi so2-c-dev
sudo docker system prune -a
```

---

## 13. Siguientes pasos opcionales

- **`docker compose`**: definir el contenedor en un `docker-compose.dev.yml` y
  arrancarlo con `sudo docker compose up -d`.
- **Imagen multi-etapa**: una primera etapa con `gcc` compila los binarios y una
  segunda etapa más pequeña solo los ejecuta, sin llevar el compilador en la
  imagen final.
- **Quitar el `sudo`**: añadir tu usuario al grupo `docker` (sección 3) y usar
  `docker` directamente; el script de compilación ya lo detecta.
