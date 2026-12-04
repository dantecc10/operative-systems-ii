# Programa 10 — Docker: empaquetar un programa y su toolchain

Práctica de Docker para el curso de Sistemas Operativos II. La idea central es
**Docker empaqueta todo lo que una aplicación necesita para funcionar**, y la
demostración que se entregó compila y ejecuta un programa C **dentro** del
contenedor, con el compilador que trae la propia imagen.

## Qué se entregó (práctica final)

Se construyó una imagen a partir de `gcc` con un programa que monitorea `/proc`:

```text
programs/program-10/contenedor-gcc/
├── Dockerfile   FROM gcc · WORKDIR /app · COPY main.c . · RUN gcc main.c -o main · CMD ["./main"]
└── main.c       Monitor de /proc con lista enlazada de PIDs (259 líneas)
```

La construcción y la ejecución se hicieron en el servidor de desarrollo
(`root@castelancarpinteyro.com`, Ubuntu 24.04.5, 4 vCPU). Después, dentro del
contenedor ya en marcha, se descargó con `curl` el código del **programa 8** y
se compiló y ejecutó con el `gcc` de la imagen:

```bash
# en el servidor
mkdir -p /opt/prueba-contenedor && cd /opt/prueba-contenedor
cp Dockerfile main.c .

docker build -t contenedorcito .
docker run contenedorcito            # imprime la lista de PIDs en bucle
```

```bash
# dentro del contenedor (ID o nombre generado por Docker)
docker container exec --interactive --tty <id> /bin/bash
cd /app
curl -O https://castelancarpinteyro.com/code.c   # el código del programa 8
cp code.c program-8.c
gcc program-8.c -o program-8
./program-8
```

El detalle completo está en `reports/programa-10/REPORT.md`, y el código con
números de línea en `reports/programa-10/CODE.md`.

## Variante CUEP (segunda posibilidad, ya implementada)

También quedó implementada y verificada una variante más ambiciosa: empaquetar la
aplicación real de CUEP (backend FastAPI + frontend Next.js + PostgreSQL) con
Compose.

```text
programs/program-10/
├── backend.Dockerfile    imagen de la API (pip + migraciones + semillas)
├── frontend.Dockerfile   imagen de la web (npm ci + next build)
├── docker-compose.yml    orquesta db + backend + frontend con healthchecks
└── scripts/
    ├── importar-dev.sh   trae la base y el .env reales del servidor
    ├── stack.sh          up / stop / start / status / reset del stack
    └── backend-host.sh   vía de escape: solo la API, en el host
```

Los Scripts son opcionales: la práctica se puede demostrar **sin** ellos, como
se hizo en la entrega final.

## Lo que se aprendió (resumen)

- La imagen `gcc` trae compilador, `bash`, `git` y `curl`, pero **no** trae
  `nano`, `vim` ni `vi`: saber qué hay dentro del contenedor es parte de
  empaquetar bien.
- `docker run` sin `--name` genera un nombre automático (`objective_khorana`);
  para entrar con `docker exec` hay que usar ese nombre o el ID.
- `COPY` solo ve los archivos que están en el **contexto de build**: si falta
  `main.c`, el build falla con `"/main.c": not found`.
- El nombre del archivo debe ser exactamente `Dockerfile` (con `Dockfile` falla).
- Un contenedor en primer plano sin manejo de señales termina con
  `got 3 SIGTERM/SIGINTs, forcefully exiting` al pulsar Ctrl+C.
- Dentro del contenedor el proceso es PID 1 y ve su propio `/proc`.
