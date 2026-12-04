# Programa 10 — Material de estudio autónomo: Docker y el empaquetado de dependencias

Documento autocontenido: incluye el código íntegro de los archivos empleados en
la práctica y la explicación de cada función propia y de cada llamada al
sistema. No se necesita ningún otro documento para estudiarlo.

**Convención de los bloques:** cada bloque es una copia exacta de su archivo,
numerada con anchura 4 y el separador `|`. Al quitar el prefijo `NNNN | ` se
obtiene el fichero original byte a byte, incluido el salto de línea final
(por eso el último número de cada bloque corresponde a una línea vacía).

**Qué hay dentro:**

| Parte | Contenido | Para qué |
|---|---|---|
| 1.1 | `contenedor-gcc/Dockerfile` y `contenedor-gcc/main.c` | La sesión real en el servidor: imagen mínima `FROM gcc` con un monitor de `/proc` |
| 1.2 | `Dockerfile.dev` y `build-programs.sh` | La imagen de desarrollo de la materia, con las dependencias reales de los programas en C |
| 1.3 | Los dos Dockerfiles, el Compose y los tres scripts de CUEP | Segunda variante ya implementada, que queda documentada pero no es la entrega final |

Las secciones 2 y 3 analizan el programa de la parte 1.1: sus funciones
propias y las funciones del sistema que usa.

## 1. Código completo

### Parte 1.1 — La sesión real en el servidor: el contenedor mínimo

#### `programs/program-10/contenedor-gcc/Dockerfile` (7 líneas)

```dockerfile
   1 | FROM gcc
   2 | WORKDIR /app
   3 | COPY main.c .
   4 | RUN gcc main.c -o main
   5 | 
   6 | CMD ["./main"]
   7 | 
   8 | 
```

#### `programs/program-10/contenedor-gcc/main.c` (259 líneas)

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <dirent.h>
   4 | #include <ctype.h>
   5 | #include <unistd.h>
   6 | 
   7 | typedef struct Nodo
   8 | {
   9 |     int pid;
  10 |     int visto;
  11 |     struct Nodo *siguiente;
  12 | } Nodo;
  13 | 
  14 | /* Verifica si una cadena contiene solamente números */
  15 | int es_numero(const char *nombre)
  16 | {
  17 |     int i;
  18 | 
  19 |     if (nombre[0] == '\0')
  20 |         return 0;
  21 | 
  22 |     for (i = 0; nombre[i] != '\0'; i++)
  23 |     {
  24 |         if (!isdigit((unsigned char)nombre[i]))
  25 |             return 0;
  26 |     }
  27 | 
  28 |     return 1;
  29 | }
  30 | 
  31 | /* Busca si un PID ya está en la lista */
  32 | Nodo *buscar_pid(Nodo *lista, int pid)
  33 | {
  34 |     Nodo *actual = lista;
  35 | 
  36 |     while (actual != NULL)
  37 |     {
  38 |         if (actual->pid == pid)
  39 |             return actual;
  40 | 
  41 |         actual = actual->siguiente;
  42 |     }
  43 | 
  44 |     return NULL;
  45 | }
  46 | 
  47 | /* Agrega un PID a la lista */
  48 | void agregar(Nodo **lista, int pid)
  49 | {
  50 |     Nodo *nuevo;
  51 |     Nodo *actual;
  52 | 
  53 |     nuevo = malloc(sizeof(Nodo));
  54 | 
  55 |     if (nuevo == NULL)
  56 |     {
  57 |         perror("Error al reservar memoria");
  58 |         return;
  59 |     }
  60 | 
  61 |     nuevo->pid = pid;
  62 |     nuevo->visto = 1;
  63 |     nuevo->siguiente = NULL;
  64 | 
  65 |     if (*lista == NULL)
  66 |     {
  67 |         *lista = nuevo;
  68 |         return;
  69 |     }
  70 | 
  71 |     actual = *lista;
  72 | 
  73 |     while (actual->siguiente != NULL)
  74 |     {
  75 |         actual = actual->siguiente;
  76 |     }
  77 | 
  78 |     actual->siguiente = nuevo;
  79 | }
  80 | 
  81 | /* Marca todos los nodos como NO vistos */
  82 | void marcar_no_vistos(Nodo *lista)
  83 | {
  84 |     Nodo *actual = lista;
  85 | 
  86 |     while (actual != NULL)
  87 |     {
  88 |         actual->visto = 0;
  89 |         actual = actual->siguiente;
  90 |     }
  91 | }
  92 | 
  93 | /* Elimina los procesos que ya no existen */
  94 | void eliminar_no_vistos(Nodo **lista)
  95 | {
  96 |     Nodo *actual = *lista;
  97 |     Nodo *anterior = NULL;
  98 |     Nodo *temp;
  99 | 
 100 |     while (actual != NULL)
 101 |     { // Es decir, que existe un nodo actual, y que existe la lista, y que aún no se termina de recorrerla
 102 | 
 103 |         if (actual->visto == 0)
 104 |         { // Si el nodo no fue visto, se elimina
 105 | 
 106 |             /* El nodo es el primero */
 107 |             if (anterior == NULL)
 108 |             {
 109 |                 *lista = actual->siguiente; // Simplemente colocamos actual al siguiente nodo para recorrer el inicio de la lista, y así el actual queda fuera de la lista
 110 |                 temp = actual;              // almacenamos provisionalmente el nodo actual
 111 |                 actual = actual->siguiente; // se actualiza el nodo actual al siguiente
 112 |                 free(temp);                 // se libera la memoria del nodo retirado de la lista (era el primero), se deja limpia la memoria
 113 |             }
 114 | 
 115 |             /* El nodo está en medio o al final */
 116 |             else
 117 |             {
 118 |                 anterior->siguiente = actual->siguiente; // se recorre la lista para saltar el nodo actual
 119 |                 temp = actual;                           // almacenamos provisionalmente el nodo actual
 120 |                 actual = actual->siguiente;              // se actualiza el nodo actual al siguiente
 121 |                 free(temp);                              // se libera la memoria del nodo retirado de la lista
 122 |             }
 123 |         }
 124 |         else
 125 |         {
 126 |             anterior = actual;          // este nodo fue visto (por lo tanto existe), así que recorremos
 127 |             actual = actual->siguiente; // se actualiza el nodo actual al siguiente
 128 |         }
 129 |     }
 130 | }
 131 | 
 132 | /* Imprime la lista */
 133 | void imprimir_lista(Nodo *lista)
 134 | {
 135 |     Nodo *actual = lista;
 136 | 
 137 |     printf("IDs de procesos actuales:\n");
 138 | 
 139 |     while (actual != NULL)
 140 |     {
 141 |         printf("%d\n", actual->pid);
 142 |         actual = actual->siguiente;
 143 |     }
 144 | 
 145 |     printf("-------------------------\n");
 146 | }
 147 | 
 148 | /* Libera toda la lista */
 149 | void liberar_lista(Nodo *lista)
 150 | {
 151 |     Nodo *temp;
 152 | 
 153 |     while (lista != NULL)
 154 |     {
 155 |         temp = lista;
 156 |         lista = lista->siguiente;
 157 |         free(temp);
 158 |     }
 159 | }
 160 | 
 161 | int main()
 162 | {
 163 |     DIR *directorio;
 164 |     struct dirent *entrada;
 165 |     Nodo *lista = NULL;
 166 |     Nodo *nodo;
 167 |     int pid;
 168 | 
 169 |     directorio = opendir("/proc");
 170 | 
 171 |     if (directorio == NULL)
 172 |     {
 173 |         perror("No se pudo abrir /proc");
 174 |         return 1;
 175 |     }
 176 | 
 177 |     /* Monitorear continuamente */
 178 |     while (1)
 179 |     {
 180 | 
 181 |         /*
 182 |          * Volver al principio de /proc
 183 |          * antes de realizar otro recorrido.
 184 |          */
 185 |         rewinddir(directorio);
 186 | 
 187 |         /*
 188 |          * Suponemos inicialmente que
 189 |          * todos los procesos desaparecieron.
 190 |          */
 191 |         marcar_no_vistos(lista);
 192 | 
 193 |         /*
 194 |          * Recorrer nuevamente /proc.
 195 |          */
 196 |         while ((entrada = readdir(directorio)) != NULL)
 197 |         {
 198 | 
 199 |             if (es_numero(entrada->d_name))
 200 |             {
 201 | 
 202 |                 pid = atoi(entrada->d_name);
 203 | 
 204 |                 /*
 205 |                  * Buscar si el PID ya estaba
 206 |                  * en nuestra lista.
 207 |                  */
 208 |                 nodo = buscar_pid(lista, pid);
 209 | 
 210 |                 if (nodo != NULL)
 211 |                 {
 212 | 
 213 |                     /*
 214 |                      * Ya existía.
 215 |                      * Lo marcamos como encontrado.
 216 |                      */
 217 |                     nodo->visto = 1;
 218 |                 }
 219 |                 else
 220 |                 {
 221 | 
 222 |                     /*
 223 |                      * No existía.
 224 |                      * Es un proceso nuevo.
 225 |                      */
 226 |                     agregar(&lista, pid);
 227 |                 }
 228 |             }
 229 |         }
 230 | 
 231 |         /*
 232 |          * Eliminar los procesos que
 233 |          * ya no aparecieron en /proc.
 234 |          */
 235 |         eliminar_no_vistos(&lista);
 236 | 
 237 |         /*
 238 |          * Mostrar la lista actualizada.
 239 |          */
 240 |         imprimir_lista(lista);
 241 | 
 242 |         /*
 243 |          * Esperar 1 segundo antes
 244 |          * de volver a revisar.
 245 |          */
 246 |         sleep(5);
 247 |     }
 248 | 
 249 |     /*
 250 |      * Estas líneas nunca se alcanzan
 251 |      * con while(1), pero conceptualmente
 252 |      * serían necesarias para una salida
 253 |      * controlada.
 254 |      */
 255 |     closedir(directorio);
 256 |     liberar_lista(lista);
 257 | 
 258 |     return 0;
 259 | }
 260 | 
```

### Parte 1.2 — La imagen de desarrollo de la materia

#### `programs/Dockerfile.dev` (32 líneas)

```dockerfile
   1 | # Imagen de desarrollo para los programas en C de Sistemas Operativos II.
   2 | #
   3 | # Base: gcc 13 sobre Debian bookworm. La imagen oficial gcc ya incluye gcc,
   4 | # make, libc6-dev y las cabeceras POSIX, asi que no hay que instalar un
   5 | # toolchain por separado.
   6 | FROM gcc:13-bookworm
   7 | 
   8 | # Dependencias concretas de nuestros programas:
   9 | #   libext2fs-dev  -> program-5 (<ext2fs/ext2_fs.h>)
  10 | #   rpcsvc-proto   -> program-11 (rpcgen)
  11 | #   libtirpc-dev   -> program-11 (-ltirpc)
  12 | #   rpcbind        -> program-11 (registro RPC en 127.0.0.1:111)
  13 | #   e2fsprogs      -> mkfs.ext4 para probar program-5 con una imagen ext4
  14 | #   util-linux     -> losetup para exponer la imagen como /dev/loopX
  15 | RUN apt-get update \
  16 |     && apt-get install -y --no-install-recommends \
  17 |         libext2fs-dev \
  18 |         rpcsvc-proto \
  19 |         libtirpc-dev \
  20 |         rpcbind \
  21 |         e2fsprogs \
  22 |         util-linux \
  23 |         ca-certificates \
  24 |     && rm -rf /var/lib/apt/lists/*
  25 | 
  26 | # Directorio de trabajo. Los fuentes se montan con -v en tiempo de ejecucion,
  27 | # asi que la imagen no copia ningun archivo del repositorio.
  28 | WORKDIR /workspace
  29 | 
  30 | # Por defecto se abre un bash interactivo; el comando se puede sobrescribir
  31 | # en cada `docker run`.
  32 | CMD ["bash"]
  33 | 
```

#### `docker/build-programs.sh` (45 líneas)

```bash
   1 | #!/usr/bin/env bash
   2 | #
   3 | # Compila los programas en C de la materia dentro del contenedor `so2-c-dev`.
   4 | #
   5 | # Uso:
   6 | #   bash docker/build-programs.sh
   7 | #
   8 | # El script detecta si `docker` funciona sin sudo; si no es asi, usa `sudo
   9 | # docker` internamente. Construye la imagen si aun no existe.
  10 | #
  11 | set -euo pipefail
  12 | 
  13 | REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
  14 | PROGRAMS_DIR="$REPO_ROOT/programs"
  15 | IMAGE="${IMAGE:-so2-c-dev}"
  16 | 
  17 | if docker info >/dev/null 2>&1; then
  18 |     DOCKER=(docker)
  19 | else
  20 |     DOCKER=(sudo docker)
  21 | fi
  22 | 
  23 | if ! "${DOCKER[@]}" image inspect "$IMAGE" >/dev/null 2>&1; then
  24 |     echo "==> Construyendo la imagen $IMAGE"
  25 |     "${DOCKER[@]}" build -f "$PROGRAMS_DIR/Dockerfile.dev" -t "$IMAGE" "$REPO_ROOT"
  26 | fi
  27 | 
  28 | echo "==> Compilando dentro del contenedor (los binarios quedan en programs/)"
  29 | "${DOCKER[@]}" run --rm \
  30 |     -v "$PROGRAMS_DIR:/workspace" \
  31 |     -w /workspace \
  32 |     "$IMAGE" bash -c '
  33 | set -e
  34 | cd /workspace
  35 | for n in 1 2 3 4 5 6 7 8 9; do
  36 |     echo "---- program-$n"
  37 |     gcc -O2 -Wall -Wextra -pthread "program-$n.c" -o "program-$n"
  38 | done
  39 | echo "---- program-11"
  40 | cd program-11
  41 | make CFLAGS="-O2 -Wall -Wextra"
  42 | '
  43 | 
  44 | echo "==> Listo. Binarios en $PROGRAMS_DIR"
  45 | echo "    Si quedaron de root: sudo chown -R \$USER:\$USER \"$PROGRAMS_DIR\""
  46 | 
```

### Parte 1.3 — Segunda variante ya implementada: el stack de CUEP con Docker Compose

#### `programs/program-10/backend.Dockerfile` (63 líneas)

```dockerfile
   1 | # ---------------------------------------------------------------------------
   2 | # CUEP · API (FastAPI) — Programa 10
   3 | # La imagen contiene Python 3.12 + pip + TODAS las librerías fijadas en
   4 | # requirements.txt. NO se copia el .venv del host: las dependencias se
   5 | # instalan DENTRO de la imagen. Los secretos se inyectan como variables de
   6 | # entorno (Compose), nunca se escriben en el Dockerfile.
   7 | # ---------------------------------------------------------------------------
   8 | FROM python:3.12-slim
   9 | 
  10 | WORKDIR /app
  11 | 
  12 | # 1) Primero SÓLO el manifiesto de dependencias: esta capa se reutiliza desde
  13 | #    la caché mientras requirements.txt no cambie.
  14 | COPY requirements.txt .
  15 | 
  16 | # 2) pip instala cada dependencia dentro de la imagen. --no-cache-dir evita
  17 | #    arrastrar los .whl descargados a la capa final.
  18 | #    Grupos empaquetados (todos con versión fija == en requirements.txt):
  19 | #      · Servidor HTTP / ASGI ............ fastapi, uvicorn[standard]
  20 | #      · ORM, migraciones y driver ....... sqlalchemy, alembic, asyncpg
  21 | #      · Validación y configuración ...... pydantic, pydantic-settings,
  22 | #                                          python-dotenv
  23 | #      · Seguridad, tokens y 2FA ......... python-jose[cryptography],
  24 | #                                          passlib[bcrypt], bcrypt, slowapi,
  25 | #                                          cryptography, pyotp
  26 | #      · HTTP, formularios y correo ...... httpx, python-multipart,
  27 | #                                          email-validator
  28 | #      · PDF, QR, imágenes y archivos .... reportlab, qrcode, pillow,
  29 | #                                          openpyxl, jinja2, html2text,
  30 | #                                          user-agents, geoip2
  31 | #      · Almacenamiento de objetos (R2) .. boto3
  32 | #      · Pruebas y lint .................. pytest, pytest-asyncio, ruff
  33 | RUN pip install --no-cache-dir -r requirements.txt
  34 | 
  35 | # 3) Código de la aplicación. Se copian rutas EXPLÍCITAS en vez de `COPY . .`:
  36 | #    el contexto del repo hermano contiene .env (secretos reales) y .venv
  37 | #    (dependencias locales); ninguno de los dos debe entrar en la imagen.
  38 | #    OJO: al copiar DIRECTORIOS como origen, Docker copia su CONTENIDO, no la
  39 | #    carpeta; por eso cada carpeta se copia a su propio destino (./app, ./alembic,
  40 | #    ./seeds, ./scripts). Con un solo `COPY ... ./` todo quedaria aplanado en
  41 | #    /app y el paquete `app` no existiria.
  42 | COPY alembic.ini ./
  43 | COPY alembic ./alembic
  44 | COPY app ./app
  45 | COPY seeds ./seeds
  46 | COPY scripts ./scripts
  47 | 
  48 | # Sin .pyc y con salida sin buffering: logs directos a stdout del contenedor.
  49 | ENV PYTHONDONTWRITEBYTECODE=1 \
  50 |     PYTHONUNBUFFERED=1 \
  51 |     PYTHONPATH=/app
  52 | 
  53 | EXPOSE 2013
  54 | 
  55 | # Arranque resiliente y con traza:
  56 | #  - el log dice en que paso se va (asi se diagnostica sin herramientas);
  57 | #  - un fallo en migraciones o semillas NO tumba la API: los pasos van con ';'
  58 | #    y solo uvicorn debe seguir vivo.
  59 | # Se usa "python -m ..." y no el script de consola porque "python -m" SI anade el
  60 | # directorio de trabajo al sys.path (el script de consola /usr/local/bin/uvicorn
  61 | # no lo hace, y el paquete 'app' quedaba como ModuleNotFoundError).
  62 | # PYTHONPATH=/app lo refuerza por si el cwd cambiara.
  63 | CMD ["sh", "-c", "echo [boot] cwd=$(pwd); echo [boot] app=$(ls -d /app/app 2>/dev/null || echo FALTA); echo [boot] python=$(command -v python); echo [boot] db=$(echo $DATABASE_URL | cut -d@ -f2); python -m alembic upgrade head; echo [boot] alembic=$?; python seeds/load.py; echo [boot] seeds=$?; exec python -m uvicorn app.main:app --host 0.0.0.0 --port 2013"]
```

#### `programs/program-10/frontend.Dockerfile` (33 líneas)

```dockerfile
   1 | # ---------------------------------------------------------------------------
   2 | # CUEP · Web (Next.js 14) — Programa 10
   3 | # La imagen contiene Node 20 + npm + node_modules instalados desde
   4 | # package-lock.json y el bundle de producción compilado por next build.
   5 | # NO se copia el node_modules del host.
   6 | # ---------------------------------------------------------------------------
   7 | FROM node:20-alpine
   8 | 
   9 | WORKDIR /app
  10 | 
  11 | # Next.js sustituye NEXT_PUBLIC_* en tiempo de COMPILACIÓN: por eso la URL de
  12 | # la API se pasa como ARG (build-arg de Compose) y se exporta antes del build.
  13 | ARG API_URL=http://localhost:2013/api/v1
  14 | ENV NEXT_PUBLIC_API_URL=$API_URL
  15 | 
  16 | # 1) Manifiestos primero: npm ci instala EXACTAMENTE lo que fija el lockfile.
  17 | #    Esta capa se reutiliza mientras package.json / package-lock.json no cambien.
  18 | COPY package.json package-lock.json ./
  19 | RUN npm ci
  20 | 
  21 | # 2) Sólo código fuente y configuración. Quedan fuera el node_modules local,
  22 | #    el .next anterior y los .env del host (p. ej. .env.e2e).
  23 | COPY src ./src
  24 | COPY public ./public
  25 | COPY components.json next-env.d.ts next.config.mjs postcss.config.mjs tailwind.config.ts tsconfig.json ./
  26 | 
  27 | # 3) Compilación de producción DENTRO de la imagen → /app/.next
  28 | RUN npm run build
  29 | 
  30 | EXPOSE 2014
  31 | 
  32 | # `npm run start -- -p 2014` reenvía el puerto a `next start`.
  33 | CMD ["npm", "run", "start", "--", "-p", "2014"]
  34 | 
```

#### `programs/program-10/docker-compose.yml` (92 líneas)

```yaml
   1 | # ---------------------------------------------------------------------------
   2 | # Programa 10 · CUEP en contenedores
   3 | # Los Dockerfiles viven en ESTE repo (operative-systems-ii), por eso se pasan
   4 | # por ruta ABSOLUTA. Los contextos de build son los repos hermanos cuep/backend
   5 | # y cuep/frontend. `docker compose config` valida este archivo sin daemon.
   6 | # ---------------------------------------------------------------------------
   7 | name: cuep-programa-10
   8 | 
   9 | services:
  10 |   db:
  11 |     image: postgres:16
  12 |     restart: unless-stopped
  13 |     environment:
  14 |       POSTGRES_USER: cuep
  15 |       POSTGRES_PASSWORD: ${DB_PASSWORD:-cuep_demo_password}
  16 |       POSTGRES_DB: cuep
  17 |     ports:
  18 |       - "${DB_PORT:-5434}:5432"
  19 |     volumes:
  20 |       - cuep_db_data:/var/lib/postgresql/data
  21 |     healthcheck:
  22 |       test: ["CMD-SHELL", "pg_isready -U cuep -d cuep"]
  23 |       interval: 5s
  24 |       timeout: 5s
  25 |       retries: 12
  26 |       start_period: 10s
  27 |     stop_grace_period: 30s
  28 | 
  29 |   backend:
  30 |     build:
  31 |       context: /media/darkseid/DATA/Repos/cuep/backend
  32 |       dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/backend.Dockerfile
  33 |     # Sólo valores DEMO del propio .env.example del proyecto; sin secretos reales.
  34 |     env_file:
  35 |       - /media/darkseid/DATA/Repos/cuep/backend/.env.example
  36 |     environment:
  37 |       ENVIRONMENT: development
  38 |       # `environment` gana a `env_file`: apunta al servicio db, no a localhost.
  39 |       DATABASE_URL: postgresql+asyncpg://cuep:${DB_PASSWORD:-cuep_demo_password}@db:5432/cuep
  40 |       PUBLIC_APP_URL: http://localhost:${FRONT_PORT:-2014}
  41 |       CORS_ORIGINS: '["http://localhost:${FRONT_PORT:-2014}"]'
  42 |       CUEP_API_URL: http://localhost:${BACK_PORT:-2013}
  43 |       EMAIL_DEV_MODE: "true"
  44 |       JWT_SECRET: demo-jwt-secret-cambiar-en-produccion-1234567890
  45 |       WORKER_API_KEY: demo-worker-key-cambiar-en-produccion
  46 |     ports:
  47 |       - "${BACK_PORT:-2013}:2013"
  48 |     depends_on:
  49 |       db:
  50 |         condition: service_healthy
  51 |     # tini como PID 1: Uvicorn recibe el SIGTERM y cierra limpio.
  52 |     init: true
  53 |     stop_grace_period: 20s
  54 |     healthcheck:
  55 |       test:
  56 |         - CMD-SHELL
  57 |         - >-
  58 |           python -c "import urllib.request,sys;
  59 |           sys.exit(0 if urllib.request.urlopen('http://127.0.0.1:2013/openapi.json',timeout=4).status==200 else 1)"
  60 |       interval: 10s
  61 |       timeout: 6s
  62 |       retries: 12
  63 |       start_period: 30s
  64 |     restart: unless-stopped
  65 | 
  66 |   frontend:
  67 |     build:
  68 |       context: /media/darkseid/DATA/Repos/cuep/frontend
  69 |       dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/frontend.Dockerfile
  70 |       args:
  71 |         API_URL: http://localhost:${BACK_PORT:-2013}/api/v1
  72 |     ports:
  73 |       - "${FRONT_PORT:-2014}:2014"
  74 |     # El front solo arranca cuando la API responde: arranque determinista.
  75 |     depends_on:
  76 |       backend:
  77 |         condition: service_healthy
  78 |     init: true
  79 |     stop_grace_period: 20s
  80 |     healthcheck:
  81 |       test:
  82 |         - CMD-SHELL
  83 |         - >-
  84 |           node -e "fetch('http://127.0.0.1:2014/').then(r=>process.exit(r.ok?0:1)).catch(()=>process.exit(1))"
  85 |       interval: 15s
  86 |       timeout: 8s
  87 |       retries: 6
  88 |       start_period: 20s
  89 |     restart: unless-stopped
  90 | 
  91 | volumes:
  92 |   cuep_db_data:
  93 | 
```

#### `programs/program-10/scripts/importar-dev.sh` (213 líneas)

```bash
   1 | #!/usr/bin/env bash
   2 | # Programa 10 - importar a Docker la base y el entorno reales del servidor de desarrollo.
   3 | #
   4 | # Uso:
   5 | #   ./importar-dev.sh [dump|env|restore|up|status|all]
   6 | #
   7 | # Por defecto ejecuta "all": descarga el dump, descarga el .env, restaura la
   8 | # base local y levanta el stack con el entorno importado.
   9 | #
  10 | # ADVERTENCIA: el .env importado contiene credenciales reales de SMTP y
  11 | # TextBee. Al levantar el backend, los correos y SMS que dispare la app seran
  12 | # REALES y llegaran a personas reales. Este script no pide confirmacion.
  13 | 
  14 | set -euo pipefail
  15 | 
  16 | SSH_TARGET="${SSH_TARGET:-root@castelancarpinteyro.com}"
  17 | REMOTE_REPO="${REMOTE_REPO:-/opt/cuep}"
  18 | REMOTE_DB="${REMOTE_DB:-cuep}"
  19 | # Contrasena del rol local 'cuep' en el contenedor. Debe coincidir con la que
  20 | # usa docker-compose (variable DB_PASSWORD). NO es la del servidor: la base
  21 | # local se recrea desde el volcado, asi que su contrasena es la del contenedor.
  22 | DB_PASSWORD="${DB_PASSWORD:-cuep_demo_password}"
  23 | export DB_PASSWORD
  24 | 
  25 | ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
  26 | APP_DIR="$ROOT_DIR/programs/program-10"
  27 | DUMP="$APP_DIR/backups/${REMOTE_DB}-dev.sql"
  28 | DEV_ENV="$APP_DIR/.env.dev-import"
  29 | OVERRIDE="$APP_DIR/docker-compose.dev-data.override.yml"
  30 | BASE_COMPOSE="$APP_DIR/docker-compose.yml"
  31 | 
  32 | log() { printf '[importar-dev] %s\n' "$*"; }
  33 | die() { printf '[importar-dev] ERROR: %s\n' "$*" >&2; exit 1; }
  34 | 
  35 | # En algunos equipos el daemon solo es accesible con sudo. Se detecta una vez
  36 | # y se reutiliza en todas las llamadas a Compose. sudo -E conserva variables
  37 | # como FRONT_PORT o DB_PASSWORD.
  38 | DOCKER_SUDO=()
  39 | if ! docker info >/dev/null 2>&1; then
  40 |     DOCKER_SUDO=(sudo -E env "DB_PASSWORD=$DB_PASSWORD")
  41 |     log "El daemon no es accesible sin sudo; se usara 'sudo -E env' para Docker."
  42 | fi
  43 | 
  44 | compose_base() {
  45 |     "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" "$@"
  46 | }
  47 | 
  48 | compose_import() {
  49 |     [[ -f "$OVERRIDE" ]] || die "No existe $OVERRIDE; ejecuta primero 'env'."
  50 |     "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" -f "$OVERRIDE" "$@"
  51 | }
  52 | 
  53 | do_dump() {
  54 |     mkdir -p "$(dirname "$DUMP")"
  55 |     log "Descargando dump SQL de '$REMOTE_DB' desde $SSH_TARGET ..."
  56 |     # Formato SQL plano: el servidor remoto es PostgreSQL 17 y el contenedor
  57 |     # local usa PostgreSQL 16, por lo que un dump -Fc no seria portable.
  58 |     ssh -o BatchMode=yes "$SSH_TARGET" \
  59 |         "sudo -u postgres pg_dump -Fp --clean --if-exists -d '$REMOTE_DB'" > "$DUMP.tmp"
  60 |     mv "$DUMP.tmp" "$DUMP"
  61 |     log "Dump guardado en $DUMP ($(du -h "$DUMP" | cut -f1))"
  62 | }
  63 | 
  64 | do_env() {
  65 |     log "Descargando $REMOTE_REPO/backend/.env desde $SSH_TARGET ..."
  66 |     ssh -o BatchMode=yes "$SSH_TARGET" \
  67 |         "cat '$REMOTE_REPO/backend/.env'" > "$DEV_ENV.tmp"
  68 |     chmod 600 "$DEV_ENV.tmp"
  69 | 
  70 |     python3 - "$DEV_ENV.tmp" "$DEV_ENV" "${BACK_PORT:-2013}" "${FRONT_PORT:-2014}" "$DB_PASSWORD" <<'PY'
  71 | import re
  72 | import sys
  73 | 
  74 | entrada, salida = sys.argv[1], sys.argv[2]
  75 | back_port, front_port = sys.argv[3], sys.argv[4]
  76 | db_password = sys.argv[5]
  77 | lineas = open(entrada, encoding="utf-8").read().splitlines()
  78 | 
  79 | def poner(clave, valor):
  80 |     patron = re.compile(r"^" + re.escape(clave) + r"=")
  81 |     for i, linea in enumerate(lineas):
  82 |         if patron.match(linea):
  83 |             lineas[i] = f"{clave}={valor}"
  84 |             return
  85 |     lineas.append(f"{clave}={valor}")
  86 | 
  87 | for i, linea in enumerate(lineas):
  88 |     if linea.startswith("DATABASE_URL="):
  89 |         # Host -> servicio db del compose y contrasena -> la del contenedor.
  90 |         # La contrasena del servidor no sirve aqui: la base local se recrea
  91 |         # desde el volcado y su rol 'cuep' tiene la contrasena local.
  92 |         m = re.match(r"^DATABASE_URL=postgresql\+asyncpg://([^:]+):[^@]*@([^/]+)/(.+)$", linea)
  93 |         if m:
  94 |             usuario, _host, base = m.group(1), m.group(2), m.group(3)
  95 |             lineas[i] = f"DATABASE_URL=postgresql+asyncpg://{usuario}:{db_password}@db:5432/{base}"
  96 | 
  97 | poner("CUEP_API_URL", f"http://localhost:{back_port}")
  98 | poner("PUBLIC_APP_URL", f"http://localhost:{front_port}")
  99 | 
 100 | with open(salida, "w", encoding="utf-8") as f:
 101 |     f.write("\n".join(lineas) + "\n")
 102 | PY
 103 | 
 104 |     rm -f "$DEV_ENV.tmp"
 105 |     chmod 600 "$DEV_ENV"
 106 |     log "Entorno importado en $DEV_ENV (chmod 600; no se muestra su contenido)"
 107 | 
 108 |     cat > "$OVERRIDE" <<YAML
 109 | # Generado por scripts/importar-dev.sh. NO versionar.
 110 | services:
 111 |   backend:
 112 |     env_file:
 113 |       - ./.env.dev-import
 114 |   frontend:
 115 |     build:
 116 |       args:
 117 |         API_URL: http://localhost:${BACK_PORT:-2013}/api/v1
 118 | YAML
 119 |     log "Override generado en $OVERRIDE"
 120 | }
 121 | 
 122 | exportar_password() {
 123 |     export DB_PASSWORD
 124 |     if [[ ${#DOCKER_SUDO[@]} -gt 0 ]]; then
 125 |         DOCKER_SUDO=(sudo -E env "DB_PASSWORD=$DB_PASSWORD")
 126 |     fi
 127 | }
 128 | 
 129 | do_restore() {
 130 |     [[ -s "$DUMP" ]] || die "Falta el dump; ejecuta primero 'dump'."
 131 |     exportar_password
 132 |     log "Levantando solo el servicio db ..."
 133 |     compose_base up -d db
 134 | 
 135 |     log "Esperando a pg_isready ..."
 136 |     for _ in $(seq 1 30); do
 137 |         if compose_base exec -T db pg_isready -U cuep -d cuep >/dev/null 2>&1; then
 138 |             break
 139 |         fi
 140 |         sleep 1
 141 |     done
 142 | 
 143 |     log "Restaurando SQL con --clean (esto REEMPLAZA la base local) ..."
 144 |     compose_base exec -T db psql -U cuep -d cuep < "$DUMP"
 145 | 
 146 |     # El rol 'cuep' del contenedor conserva la contrasena con la que se creo el
 147 |     # volumen. Se fija a la misma DB_PASSWORD que usa docker-compose para que
 148 |     # el backend pueda autenticarse por TCP contra 'db'.
 149 |     log "Alineando la contrasena del rol local con DB_PASSWORD ..."
 150 |     compose_base exec -T db psql -U cuep -d postgres <<SQL
 151 | ALTER ROLE cuep WITH PASSWORD '$DB_PASSWORD';
 152 | SQL
 153 | 
 154 |     local tablas
 155 |     tablas="$(compose_base exec -T db psql -U cuep -d cuep -Atc \
 156 |         "select count(*) from information_schema.tables where table_schema='public'")"
 157 |     log "Tablas publicas tras la restauracion: $tablas"
 158 | }
 159 | 
 160 | do_up() {
 161 |     exportar_password
 162 |     log "ADVERTENCIA: SMTP y TextBee reales activos; puede enviar correos y SMS reales."
 163 |     log "Levantando el stack con el entorno importado ..."
 164 |     compose_import up --build -d
 165 |     log "Backend: http://localhost:${BACK_PORT:-2013}/docs | Frontend: http://localhost:${FRONT_PORT:-2014}"
 166 |     verificar_api
 167 | }
 168 | 
 169 | # Comprueba que la API responda y, si no, muestra el estado y los logs del
 170 | # contenedor para no tener que revisar la consola a mano.
 171 | verificar_api() {
 172 |     local url="http://localhost:${BACK_PORT:-2013}/openapi.json"
 173 |     local i codigo
 174 | 
 175 |     log "Comprobando la API en $url ..."
 176 |     for i in $(seq 1 20); do
 177 |         codigo="$(curl -s -o /dev/null -w '%{http_code}' --max-time 3 "$url" 2>/dev/null || echo 000)"
 178 |         if [[ "$codigo" == "200" ]]; then
 179 |             log "API lista (HTTP $codigo)"
 180 |             return 0
 181 |         fi
 182 |         sleep 1
 183 |     done
 184 | 
 185 |     log "La API no responde (ultimo codigo: $codigo). Estado de los servicios:"
 186 |     compose_import ps -a || true
 187 |     log "Ultimas lineas del log del backend:"
 188 |     compose_import logs --tail 30 backend || true
 189 |     return 1
 190 | }
 191 | 
 192 | do_status() {
 193 |     exportar_password
 194 |     log "Servicios del stack importado:"
 195 |     compose_import ps || true
 196 | }
 197 | 
 198 | do_all() {
 199 |     do_dump
 200 |     do_env
 201 |     do_restore
 202 |     do_up
 203 | }
 204 | 
 205 | case "${1:-all}" in
 206 |     dump)    do_dump ;;
 207 |     env)     do_env ;;
 208 |     restore) do_restore ;;
 209 |     up)      do_up ;;
 210 |     status)  do_status ;;
 211 |     all)     do_all ;;
 212 |     *)       die "Uso: $0 [dump|env|restore|up|status|all]" ;;
 213 | esac
 214 | 
```

#### `programs/program-10/scripts/stack.sh` (173 líneas)

```bash
   1 | #!/usr/bin/env bash
   2 | # Programa 10 - control del stack de CUEP en Docker para la presentacion.
   3 | #
   4 | #   ./scripts/stack.sh check     # preflight: daemon y puertos
   5 | #   ./scripts/stack.sh up        # construir, levantar y esperar a que esté sano
   6 | #   ./scripts/stack.sh stop      # detener (conserva contenedores y datos)
   7 | #   ./scripts/stack.sh start     # volver a encender sin reconstruir
   8 | #   ./scripts/stack.sh restart   # stop + start
   9 | #   ./scripts/stack.sh down      # eliminar contenedores y red (conserva la base)
  10 | #   ./scripts/stack.sh status    # tabla de estado y salud
  11 | #   ./scripts/stack.sh logs [servicio]
  12 | #   ./scripts/stack.sh reset     # down --volumes + rebuild + restaurar datos reales
  13 | 
  14 | set -euo pipefail
  15 | 
  16 | ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
  17 | APP_DIR="$ROOT_DIR/programs/program-10"
  18 | BASE_COMPOSE="$APP_DIR/docker-compose.yml"
  19 | OVERRIDE="$APP_DIR/docker-compose.dev-data.override.yml"
  20 | 
  21 | BACK_PORT="${BACK_PORT:-2013}"
  22 | FRONT_PORT="${FRONT_PORT:-2014}"
  23 | DB_PORT="${DB_PORT:-5434}"
  24 | DB_PASSWORD="${DB_PASSWORD:-cuep_demo_password}"
  25 | export BACK_PORT FRONT_PORT DB_PORT DB_PASSWORD
  26 | 
  27 | log() { printf '[stack] %s\n' "$*"; }
  28 | die() { printf '[stack] ERROR: %s\n' "$*" >&2; exit 1; }
  29 | 
  30 | # ---------------------------------------------------------------- Docker/sudo
  31 | DOCKER_SUDO=()
  32 | if ! docker info >/dev/null 2>&1; then
  33 |     if command -v sudo >/dev/null 2>&1; then
  34 |         DOCKER_SUDO=(sudo -E env "BACK_PORT=$BACK_PORT" "FRONT_PORT=$FRONT_PORT" \
  35 |             "DB_PORT=$DB_PORT" "DB_PASSWORD=$DB_PASSWORD")
  36 |         log "El daemon necesita sudo; se usara 'sudo -E env'."
  37 |     else
  38 |         die "El daemon de Docker no es accesible y no hay sudo."
  39 |     fi
  40 | fi
  41 | 
  42 | compose() {
  43 |     if [[ -f "$OVERRIDE" ]]; then
  44 |         "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" -f "$OVERRIDE" "$@"
  45 |     else
  46 |         "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" "$@"
  47 |     fi
  48 | }
  49 | 
  50 | # ------------------------------------------------------------------ preflight
  51 | puerto_ocupado() {
  52 |     python3 - "$1" <<'PY'
  53 | import socket, sys
  54 | puerto = int(sys.argv[1])
  55 | s = socket.socket()
  56 | s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
  57 | try:
  58 |     s.bind(("0.0.0.0", puerto))
  59 | except OSError:
  60 |     sys.exit(0)   # ocupado
  61 | finally:
  62 |     s.close()
  63 | sys.exit(1)       # libre
  64 | PY
  65 | }
  66 | 
  67 | do_check() {
  68 |     log "Daemon: ${DOCKER_SUDO[*]:-docker} (compose v$(docker compose version --short 2>/dev/null || echo '?'))"
  69 |     local p estado_servicios
  70 |     estado_servicios="$(compose ps --format '{{.Service}} {{.Status}}' 2>/dev/null || true)"
  71 |     for p in "$BACK_PORT" "$FRONT_PORT" "$DB_PORT"; do
  72 |         if puerto_ocupado "$p"; then
  73 |             log "AVISO: el puerto $p esta ocupado (puede ser el propio stack o './scripts/backend-host.sh')."
  74 |             log "       Si es el backend en el host, detenlo antes de levantar el contenedor."
  75 |         else
  76 |             log "Puerto $p libre"
  77 |         fi
  78 |     done
  79 |     [[ -n "$estado_servicios" ]] && log "Servicios: ${estado_servicios//$'\n'/, }"
  80 |     if [[ -f "$OVERRIDE" ]]; then
  81 |         log "Override de datos reales: activo (.env.dev-import)"
  82 |     else
  83 |         log "Override de datos reales: NO activo (modo demo)"
  84 |     fi
  85 | }
  86 | 
  87 | # --------------------------------------------------------------------- up/down
  88 | esperar_sano() {
  89 |     local servicio="$1" limite="$2" i estado
  90 |     log "Esperando a que '$servicio' esté sano ..."
  91 |     for i in $(seq 1 "$limite"); do
  92 |         estado="$(compose ps --format '{{.Service}} {{.Status}}' 2>/dev/null | grep "^$servicio " | awk '{print $2}' | head -1)"
  93 |         if [[ "$estado" == *healthy* ]]; then
  94 |             log "'$servicio' healthy"
  95 |             return 0
  96 |         fi
  97 |         sleep 2
  98 |     done
  99 |     log "'$servicio' NO quedo healthy (estado: ${estado:-desconocido})"
 100 |     return 1
 101 | }
 102 | 
 103 | do_up() {
 104 |     do_check
 105 |     log "Construyendo y levantando el stack ..."
 106 |     compose up --build -d
 107 |     if esperar_sano backend 45; then
 108 |         esperar_sano frontend 20 || true
 109 |         log "API:  http://localhost:${BACK_PORT}/docs"
 110 |         log "Web:  http://localhost:${FRONT_PORT}"
 111 |     else
 112 |         log "El backend no llego a estado healthy. Logs:"
 113 |         compose logs --tail 30 backend || true
 114 |         return 1
 115 |     fi
 116 | }
 117 | 
 118 | do_stop() {
 119 |     log "Deteniendo el stack (los contenedores y la base se conservan) ..."
 120 |     compose stop
 121 |     log "Detenido. Para volver a encender: ./scripts/stack.sh start"
 122 | }
 123 | 
 124 | do_start() {
 125 |     log "Encendiendo el stack ..."
 126 |     compose start
 127 |     esperar_sano backend 30 || true
 128 |     log "API:  http://localhost:${BACK_PORT}/docs | Web: http://localhost:${FRONT_PORT}"
 129 | }
 130 | 
 131 | do_restart() {
 132 |     do_stop
 133 |     sleep 2
 134 |     do_start
 135 | }
 136 | 
 137 | do_down() {
 138 |     log "Eliminando contenedores y red (la base cuep_db_data se conserva) ..."
 139 |     compose down
 140 |     log "Apagado. Para volver: ./scripts/stack.sh up"
 141 | }
 142 | 
 143 | do_status() {
 144 |     compose ps -a
 145 |     local api
 146 |     api="$(curl -s -o /dev/null -w '%{http_code}' --max-time 4 \
 147 |         "http://localhost:${BACK_PORT}/openapi.json" 2>/dev/null || echo 000)"
 148 |     log "API en localhost:${BACK_PORT} -> HTTP ${api}"
 149 | }
 150 | 
 151 | do_logs() {
 152 |     compose logs -f --tail 40 "${1:-backend}"
 153 | }
 154 | 
 155 | do_reset() {
 156 |     log "Reinicio total: se borra la base y se reconstruyen las imagenes ..."
 157 |     compose down --volumes
 158 |     compose up --build -d
 159 |     log "Para volver a traer los datos reales: ./scripts/importar-dev.sh"
 160 | }
 161 | 
 162 | case "${1:-status}" in
 163 |     check)   do_check ;;
 164 |     up)      do_up ;;
 165 |     stop)    do_stop ;;
 166 |     start)   do_start ;;
 167 |     restart) do_restart ;;
 168 |     down)    do_down ;;
 169 |     status)  do_status ;;
 170 |     logs)    do_logs "${2:-backend}" ;;
 171 |     reset)   do_reset ;;
 172 |     *)       die "Uso: $0 [check|up|stop|start|restart|down|status|logs|reset]" ;;
 173 | esac
 174 | 
```

#### `programs/program-10/scripts/backend-host.sh` (69 líneas)

```bash
   1 | #!/usr/bin/env bash
   2 | # Programa 10 - levantar SOLO el backend en el host, usando el entorno y la
   3 | # base de datos reales importados del servidor de desarrollo.
   4 | #
   5 | # Util cuando el contenedor 'backend' no arranca pero el front (contenedor en
   6 | # 2014) ya estaLevantado: el navegador pide la API a http://localhost:2013 y
   7 | # este proceso la responde en el host.
   8 | #
   9 | #   ./scripts/backend-host.sh          # arranque en primer plano (Ctrl+C para salir)
  10 | #
  11 | # Requisitos: venv del backend de CUEP y la base importada en el contenedor db.
  12 | 
  13 | set -euo pipefail
  14 | 
  15 | ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
  16 | APP_DIR="$ROOT_DIR/programs/program-10"
  17 | DEV_ENV="$APP_DIR/.env.dev-import"
  18 | CUEP_BACKEND="${CUEP_BACKEND:-/media/darkseid/DATA/Repos/cuep/backend}"
  19 | BACK_PORT="${BACK_PORT:-2013}"
  20 | DB_PORT="${DB_PORT:-5434}"
  21 | DB_PASSWORD="${DB_PASSWORD:-cuep_demo_password}"
  22 | 
  23 | log() { printf '[backend-host] %s\n' "$*"; }
  24 | die() { printf '[backend-host] ERROR: %s\n' "$*" >&2; exit 1; }
  25 | 
  26 | # Evita pelearse con el contenedor del backend por el mismo puerto.
  27 | if python3 - "$BACK_PORT" <<'PY'
  28 | import socket, sys
  29 | puerto = int(sys.argv[1])
  30 | s = socket.socket()
  31 | s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
  32 | try:
  33 |     s.bind(("0.0.0.0", puerto))
  34 | except OSError:
  35 |     sys.exit(0)
  36 | finally:
  37 |     s.close()
  38 | sys.exit(1)
  39 | PY
  40 | then
  41 |     log "AVISO: el puerto $BACK_PORT ya esta ocupado."
  42 |     log "       Quien lo ocupa:  sudo ss -ltnp | grep $BACK_PORT"
  43 |     log "       Si es el contenedor 'backend', deténlo con:"
  44 |     log "         docker compose stop backend"
  45 |     log "       Si es esta misma API en el host, no la vuelvas a levantar."
  46 |     exit 1
  47 | fi
  48 | 
  49 | [[ -f "$DEV_ENV" ]] || die "Falta $DEV_ENV; ejecuta antes './scripts/importar-dev.sh env'."
  50 | [[ -x "$CUEP_BACKEND/.venv/bin/uvicorn" ]] || die "No encuentro el venv en $CUEP_BACKEND/.venv"
  51 | 
  52 | log "Levantando la API de CUEP en el host, puerto $BACK_PORT"
  53 | log "Base de datos: contenedor db en 127.0.0.1:$DB_PORT"
  54 | log "Front (contenedor): http://localhost:${FRONT_PORT:-2014}"
  55 | 
  56 | cd "$CUEP_BACKEND"
  57 | exec ./.venv/bin/python - <<PY
  58 | from dotenv import load_dotenv
  59 | import os
  60 | 
  61 | load_dotenv("$DEV_ENV")
  62 | os.environ["DATABASE_URL"] = "postgresql+asyncpg://cuep:${DB_PASSWORD}@127.0.0.1:${DB_PORT}/cuep"
  63 | os.environ["CUEP_API_URL"] = "http://localhost:${BACK_PORT}"
  64 | os.environ.setdefault("PUBLIC_APP_URL", "http://localhost:${FRONT_PORT:-2014}")
  65 | os.environ["CORS_ORIGINS"] = '["http://localhost:${FRONT_PORT:-2014}"]'
  66 | 
  67 | import uvicorn
  68 | uvicorn.run("app.main:app", host="0.0.0.0", port=${BACK_PORT}, log_level="info")
  69 | PY
  70 | 
```

## 2. Funciones propias

Todas están en `programs/program-10/contenedor-gcc/main.c` (259 líneas). El
programa es un **monitor de `/proc`**: mantiene una lista enlazada de los PID
que ve vivos y, cada cinco segundos, vuelve a recorrer `/proc` para detectar
altas y bajas.

### 2.0 La estructura de datos (líneas 7-12)

```c
typedef struct Nodo
{
    int pid;
    int visto;
    struct Nodo *siguiente;
} Nodo;
```

`pid` es el identificador del proceso, `visto` es la marca de "lo vi en la
última pasada" y `siguiente` es el puntero al nodo siguiente. La marca `visto`
es lo que permite detectar las bajas recorrendo **una sola vez** la lista.

### 2.1 `es_numero()` — líneas 15-29

- **Propósito:** comprobar que el nombre de una entrada de `/proc` es
  puramente numérico, es decir, que es el nombre de un PID.
- **Parámetros:** `const char *nombre`, el nombre de la entrada.
- **Retorno:** `int`, `1` si todos los caracteres son dígitos, `0` en caso
  contrario (incluida la cadena vacía).
- **Papel concreto:** filtra las entradas no numéricas de `/proc` (`.`, `..`,
  `sys`, `net`, `self`, …). Usa `isdigit((unsigned char)nombre[i])`: el
  `cast` a `unsigned char` es obligatorio, porque `isdigit` con un valor
  negativo es comportamiento indefinido.

### 2.2 `buscar_pid()` — líneas 32-45

- **Propósito:** buscar un PID dentro de la lista.
- **Parámetros:** `Nodo *lista` (la cabeza) e `int pid`.
- **Retorno:** `Nodo *`, el nodo si el PID está en la lista, `NULL` si no.
- **Papel concreto:** en el bucle de `main`, decide si un PID del recorrido es
  un proceso ya conocido (se marca como visto) o uno nuevo (se agrega). Es
  una búsqueda lineal O(n) con n = número de procesos vivos: más que
  suficiente para el objetivo y sin complicar el código.

### 2.3 `agregar()` — líneas 48-79

- **Propósito:** insertar un PID nuevo al final de la lista.
- **Parámetros:** `Nodo **lista`, doble puntero para poder actualizar la
  cabeza, e `int pid`.
- **Retorno:** `void`.
- **Papel concreto:** reserva el nodo con `malloc`, comprueba el resultado (y
  llama a `perror` si falla), inicializa `pid`, `visto = 1` y
  `siguiente = NULL`. Si la lista está vacía el nodo nuevo es la cabeza; si
  no, recorre hasta el final y lo engancha. Como la inserción es **al final**,
  el orden en que se imprimen los PID es el orden en que aparecieron.

### 2.4 `marcar_no_vistos()` — líneas 82-91

- **Propósito:** poner `visto = 0` en todos los nodos de la lista.
- **Parámetros:** `Nodo *lista`.
- **Retorno:** `void`.
- **Papel concreto:** se llama al principio de cada pasada del `while (1)`:
  "de momento, doy por muerto todo lo que había". Es la mitad izquierda del
  algoritmo de detección de bajas.

### 2.5 `eliminar_no_vistos()` — líneas 94-130

- **Propósito:** borrar de la lista los nodos que no fueron vistos en el
  recorrido actual.
- **Parámetros:** `Nodo **lista`, doble puntero porque puede cambiar la
  cabeza.
- **Retorno:** `void`.
- **Papel concreto:** maneja los dos casos. Si el nodo a borrar es **el
  primero**, hay que avanzar la cabeza (`*lista = actual->siguiente`); si está
  **en medio o al final**, hay que puentearlo (`anterior->siguiente =
  actual->siguiente`). En ambos casos se guarda el nodo en `temp`, se avanza
  `actual` y se hace `free(temp)`, de modo que **no hay fuga de memoria**. Es
  la mitad derecha del algoritmo de detección de bajas.

### 2.6 `imprimir_lista()` — líneas 133-146

- **Propósito:** mostrar el estado actual de la lista.
- **Parámetros:** `Nodo *lista`.
- **Retorno:** `void`.
- **Papel concreto:** imprime la cabecera `IDs de procesos actuales:`, luego un
  PID por línea y termina con una línea de guiones. Es la salida que se ve
  repetida en la terminal mientras el contenedor está en primer plano.

### 2.7 `liberar_lista()` — líneas 149-159

- **Propósito:** liberar todos los nodos de la lista.
- **Parámetros:** `Nodo *lista`.
- **Retorno:** `void`.
- **Papel concreto:** recorre la lista guardando el puntero siguiente **antes**
  de hacer `free` del nodo actual. Con el `while (1)` de `main` esta función
  nunca llega a ejecutarse: existe por corrección del algoritmo, y el propio
  código lo admite en el comentario final.

### 2.8 `main()` — líneas 161-259

- **Propósito:** el bucle de monitoreo.
- **Parámetros:** ninguno (`int main()`).
- **Retorno:** `int`; devuelve `1` si no se pudo abrir `/proc` y `0` al final,
  aunque ese `return 0` es inalcanzable por el `while (1)`.
- **Papel concreto:** abre `/proc` **una sola vez** (línea 169) y, en cada
  vuelta del bucle:
  1. `rewinddir(directorio)` (línea 185) vuelve al principio del directorio
     para poder recorrerlo otra vez.
  2. `marcar_no_vistos(lista)` (línea 191) supone que todos los procesos
     desaparecieron.
  3. Recorre `/proc` con `readdir` (línea 196). Para cada entrada numérica
     comprueba con `buscar_pid` si el PID ya estaba: si estaba, lo marca
     como visto (línea 217); si no, lo agrega (línea 226).
  4. `eliminar_no_vistos(&lista)` (línea 235) borra los que no volvieron a
     aparecer.
  5. `imprimir_lista(lista)` (línea 240) muestra el estado.
  6. `sleep(5)` (línea 246) espera cinco segundos y repite.

  El programa **nunca termina**, y por eso el contenedor en primer plano se
  corta con `Ctrl+C`, que termina en
  `got 3 SIGTERM/SIGINTs, forcefully exiting`.

## 3. Funciones del sistema

Las que usa `main.c`, todas de biblioteca estándar o de POSIX. No hace falta
ninguna otra: el programa no usa `pthread`, ni `fork`, ni sockets, ni
`signal`.

### 3.1 De `<dirent.h>` — recorrido de directorios

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `opendir` | `DIR *opendir(const char *name)` | Abre `/proc` y devuelve el descriptor `DIR *`. Si falla, `main` imprime `No se pudo abrir /proc` con `perror` y termina con `return 1` (líneas 169-175). |
| `readdir` | `struct dirent *readdir(DIR *dirp)` | Devuelve la siguiente entrada de `/proc`. El nombre de la entrada está en `entrada->d_name` (línea 196). Al llegar al final devuelve `NULL`, y ese `NULL` es la condición de salida del bucle interno. |
| `rewinddir` | `void rewinddir(DIR *dirp)` | Rebobina el directorio para volver a recorrerlo desde el principio en la siguiente vuelta del `while (1)` (línea 185). Sin esta llamada, la segunda vuelta no leería nada. |
| `closedir` | `int closedir(DIR *dirp)` | Cierra el descriptor del directorio. Está en las líneas 255-258, **inalcanzables** por el `while (1)`. |

### 3.2 De `<ctype.h>` — clasificación de caracteres

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `isdigit` | `int isdigit(int c)` | Comprueba que cada carácter del nombre de la entrada es un dígito. La entrada solo se acepta si **todos** lo son (línea 24). Se llama con `(unsigned char)` porque el comportamiento es indefinido para valores negativos. |

### 3.3 De `<stdlib.h>` — conversiones y memoria

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `atoi` | `int atoi(const char *nptr)` | Convierte el nombre de la entrada (por ejemplo `"4211"`) en el PID numérico (línea 202). |
| `malloc` | `void *malloc(size_t size)` | Reserva memoria para cada nodo nuevo de la lista (línea 53). El resultado se comprueba: si es `NULL` se llama a `perror("Error al reservar memoria")` y se abandona la inserción. |
| `free` | `void free(void *ptr)` | Devuelve la memoria del nodo que se elimina de la lista (líneas 112, 121, 155). Es lo que evita la fuga de memoria en `eliminar_no_vistos` y `liberar_lista`. |

### 3.4 De `<stdio.h>` — salida

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `printf` | `int printf(const char *format, ...)` | Imprime la cabecera `IDs de procesos actuales:` (línea 137), cada PID (línea 141) y la línea de guiones (línea 145). |
| `perror` | `void perror(const char *s)` | Imprime el mensaje y el motivo del último error del sistema (`errno`). Se usa en dos sitios: `Error al reservar memoria` (línea 57) y `No se pudo abrir /proc` (línea 173). |

### 3.5 De `<unistd.h>` — espera

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `sleep` | `unsigned int sleep(unsigned int seconds)` | Espera cinco segundos entre pasadas del bucle (línea 246). El comentario de las líneas 243-244 dice "Esperar 1 segundo", pero el código duerme **5 segundos**: el comportamiento real es un muestreo cada cinco segundos. |

### 3.6 Lo que el programa **no** usa, y por qué importa

El programa no abre ningún archivo de `/proc/PID/…`, no lee `stat`, no usa
`/proc/stat` ni `/proc/cpuinfo` y no necesita ninguna utilidad externa. Todo
lo que necesita viene del núcleo a través de `/proc` y de la biblioteca
estándar.

Eso es exactamente lo que hace visible la demostración del contenedor: **la
imagen no necesita llevar ninguna herramienta extra porque el programa no
invoca ninguna**. Y a la inversa, si el programa hubiera necesitado `ps` o
`top`, la imagen `gcc` los traería (`procps` está en sus capas) pero no un
editor de texto (`nano`, `vim`, `vi` no están: dan `command not found`).
