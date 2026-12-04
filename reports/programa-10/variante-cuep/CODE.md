# Programa 10 — Material de estudio autónomo: Dockerfiles y Compose

Documento autocontenido: incluye el código íntegro de los cuatro archivos del
programa y la explicación de cada directiva y cada clave. No se necesita
ningún otro documento para estudiarlo.

Convención de los bloques: copia exacta de cada archivo, numerada con anchura
4 y `|`. Al quitar el prefijo `NNNN|` se obtiene el fichero original.

## 1. Código completo

### programs/program-10/variante-cuep/backend.Dockerfile (63 líneas)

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

### programs/program-10/variante-cuep/frontend.Dockerfile (33 líneas)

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
```

### programs/program-10/variante-cuep/docker-compose.yml (94 líneas)

```yaml
   1 | # ---------------------------------------------------------------------------
   2 | # Programa 10 (variante CUEP) · CUEP en contenedores
   3 | # VARIANTE de una practica anterior: la entrega final del programa 10 es el
   4 | # contenedor minimo con gcc que esta en ../contenedor-gcc/.
   5 | # Los Dockerfiles viven en ESTE repo (operative-systems-ii), por eso se pasan
   6 | # por ruta ABSOLUTA. Los contextos de build son los repos hermanos cuep/backend
   7 | # y cuep/frontend. `docker compose config` valida este archivo sin daemon.
   8 | # ---------------------------------------------------------------------------
   9 | name: cuep-programa-10
  10 | 
  11 | services:
  12 |   db:
  13 |     image: postgres:16
  14 |     restart: unless-stopped
  15 |     environment:
  16 |       POSTGRES_USER: cuep
  17 |       POSTGRES_PASSWORD: ${DB_PASSWORD:-cuep_demo_password}
  18 |       POSTGRES_DB: cuep
  19 |     ports:
  20 |       - "${DB_PORT:-5434}:5432"
  21 |     volumes:
  22 |       - cuep_db_data:/var/lib/postgresql/data
  23 |     healthcheck:
  24 |       test: ["CMD-SHELL", "pg_isready -U cuep -d cuep"]
  25 |       interval: 5s
  26 |       timeout: 5s
  27 |       retries: 12
  28 |       start_period: 10s
  29 |     stop_grace_period: 30s
  30 | 
  31 |   backend:
  32 |     build:
  33 |       context: ${CUEP_BACKEND_DIR:-/media/darkseid/DATA/Repos/cuep/backend}
  34 |       dockerfile: ${CUEP_PROGRAM_DIR:-/media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/variante-cuep}/backend.Dockerfile
  35 |     # Sólo valores DEMO del propio .env.example del proyecto; sin secretos reales.
  36 |     env_file:
  37 |       - ${CUEP_BACKEND_DIR:-/media/darkseid/DATA/Repos/cuep/backend}/.env.example
  38 |     environment:
  39 |       ENVIRONMENT: development
  40 |       # `environment` gana a `env_file`: apunta al servicio db, no a localhost.
  41 |       DATABASE_URL: postgresql+asyncpg://cuep:${DB_PASSWORD:-cuep_demo_password}@db:5432/cuep
  42 |       PUBLIC_APP_URL: http://localhost:${FRONT_PORT:-2014}
  43 |       CORS_ORIGINS: '["http://localhost:${FRONT_PORT:-2014}"]'
  44 |       CUEP_API_URL: http://localhost:${BACK_PORT:-2013}
  45 |       EMAIL_DEV_MODE: "true"
  46 |       JWT_SECRET: demo-jwt-secret-cambiar-en-produccion-1234567890
  47 |       WORKER_API_KEY: demo-worker-key-cambiar-en-produccion
  48 |     ports:
  49 |       - "${BACK_PORT:-2013}:2013"
  50 |     depends_on:
  51 |       db:
  52 |         condition: service_healthy
  53 |     # tini como PID 1: Uvicorn recibe el SIGTERM y cierra limpio.
  54 |     init: true
  55 |     stop_grace_period: 20s
  56 |     healthcheck:
  57 |       test:
  58 |         - CMD-SHELL
  59 |         - >-
  60 |           python -c "import urllib.request,sys;
  61 |           sys.exit(0 if urllib.request.urlopen('http://127.0.0.1:2013/openapi.json',timeout=4).status==200 else 1)"
  62 |       interval: 10s
  63 |       timeout: 6s
  64 |       retries: 12
  65 |       start_period: 30s
  66 |     restart: unless-stopped
  67 | 
  68 |   frontend:
  69 |     build:
  70 |       context: ${CUEP_FRONTEND_DIR:-/media/darkseid/DATA/Repos/cuep/frontend}
  71 |       dockerfile: ${CUEP_PROGRAM_DIR:-/media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/variante-cuep}/frontend.Dockerfile
  72 |       args:
  73 |         API_URL: http://localhost:${BACK_PORT:-2013}/api/v1
  74 |     ports:
  75 |       - "${FRONT_PORT:-2014}:2014"
  76 |     # El front solo arranca cuando la API responde: arranque determinista.
  77 |     depends_on:
  78 |       backend:
  79 |         condition: service_healthy
  80 |     init: true
  81 |     stop_grace_period: 20s
  82 |     healthcheck:
  83 |       test:
  84 |         - CMD-SHELL
  85 |         - >-
  86 |           node -e "fetch('http://127.0.0.1:2014/').then(r=>process.exit(r.ok?0:1)).catch(()=>process.exit(1))"
  87 |       interval: 15s
  88 |       timeout: 8s
  89 |       retries: 6
  90 |       start_period: 20s
  91 |     restart: unless-stopped
  92 | 
  93 | volumes:
  94 |   cuep_db_data:
```

### programs/program-10/variante-cuep/scripts/importar-dev.sh (213 líneas)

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
  26 | APP_DIR="$ROOT_DIR/programs/program-10/variante-cuep"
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
```

### programs/program-10/variante-cuep/scripts/stack.sh (173 líneas)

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
  17 | APP_DIR="$ROOT_DIR/programs/program-10/variante-cuep"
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
```

### programs/program-10/variante-cuep/scripts/backend-host.sh (69 líneas)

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
  16 | APP_DIR="$ROOT_DIR/programs/program-10/variante-cuep"
  17 | DEV_ENV="$APP_DIR/.env.dev-import"
  18 | CUEP_BACKEND="${CUEP_BACKEND:-../../../cuep/backend}"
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
```

## 2. Instrucciones y claves explicadas

### 2.1 Directivas de los Dockerfiles

**`FROM python:3.12-slim`** (backend.Dockerfile) — Fija la imagen base: sistema operativo Debian slim con el intérprete Python 3.12 y pip ya instalados. Es la primera capa y contiene todo lo que las siguientes necesitan para ejecutar Python. Al ser una imagen oficial con menos paquetes que `python:3.12`, reduce tamaño y superficie de ataque.

**`WORKDIR /app`** (ambos Dockerfiles) — Crea y selecciona `/app` como directorio de trabajo. Todas las rutas relativas posteriores (`COPY`, `RUN`, `CMD`) se resuelven ahí. Es el contenedor del código y de las dependencias instaladas.

**`COPY requirements.txt .`** (backend.Dockerfile) — Copia únicamente el manifiesto de versiones al directorio de trabajo. Se hace antes de copiar el código para que la capa de instalación se reutilice desde caché cuando cambia el código pero no las dependencias.

**`RUN pip install --no-cache-dir -r requirements.txt`** (backend.Dockerfile) — Instala DENTRO de la imagen todas las librerías: FastAPI y Uvicorn (HTTP/ASGI), SQLAlchemy, Alembic y asyncpg (datos), Pydantic y pydantic-settings (validación/configuración), python-jose, passlib, bcrypt, slowapi, cryptography y pyotp (seguridad y 2FA), httpx, python-multipart y email-validator (HTTP/correo), ReportLab, qrcode, pillow, openpyxl, jinja2, html2text, user-agents y geoip2 (PDF, QR, imágenes y archivos), boto3 (R2) y pytest/pytest-asyncio/ruff (pruebas y lint). `--no-cache-dir` evita guardar los paquetes descargados en la capa final. Esta instrucción es el corazón del empaquetado: la imagen ya no necesita el `.venv` del host.

**`COPY alembic.ini ./` + `COPY alembic ./alembic` + `COPY app ./app` + `COPY seeds ./seeds` + `COPY scripts ./scripts`** (backend.Dockerfile) — Copian el código de la aplicación: configuración de Alembic, migraciones, el paquete `app/`, las semillas con sus plantillas JSON y los scripts de mantenimiento. Se enumeran rutas explícitas en lugar de `COPY . .` para no meter en la imagen el `.env` con secretos reales ni el `.venv` local. **Cada carpeta se copia a su propio destino** porque, al copiar un directorio como origen, Docker copia su *contenido* y no la carpeta: con un único `COPY alembic.ini alembic app seeds scripts ./` todo quedaría aplanado en `/app` (sin `/app/app`) y el import del paquete fallaría.

**`ENV PYTHONDONTWRITEBYTECODE=1` / `PYTHONUNBUFFERED=1` / `PYTHONPATH=/app`** (backend.Dockerfile) — Desactiva la escritura de archivos `.pyc` y desbufferea stdout/stderr, para que los logs de Uvicorn, Alembic y las semillas aparezcan directamente en `docker compose logs` sin quedar retenidos. **`PYTHONPATH=/app` es imprescindible**: los scripts de consola (`uvicorn`, `alembic`) no añaden el directorio de trabajo al `sys.path`, así que sin esta variable el paquete `app` quedaría como `ModuleNotFoundError: No module named 'app'`.

**`EXPOSE 2013`** (backend.Dockerfile) — Documenta que el proceso escucha en el puerto 2013 dentro de la red de contenedores. No publica nada por sí solo: el mapeo real lo hace `ports` en Compose.

**`CMD`** (backend.Dockerfile) — Proceso principal del contenedor. Encadena migraciones, semillas y servidor con `;` (no con `&&`) y con marcas `[boot]`: el log dice en qué paso va y **un fallo en Alembic o en las semillas ya no tumba la API**, porque solo el servidor debe seguir vivo. Arranca con `python -m alembic` y `python -m uvicorn`: la forma `python -m` **sí añade el directorio de trabajo al `sys.path`**, mientras que el script de consola `/usr/local/bin/uvicorn` no lo hace y el paquete `app` quedaría como `ModuleNotFoundError`. `PYTHONPATH=/app` lo refuerza. El `exec` final deja al servidor como proceso principal, que es quien recibe las señales.

**`FROM node:20-alpine`** (frontend.Dockerfile) — imagen base con Node.js 20, npm y la distribución Alpine. Aporta el entorno de ejecución JavaScript y las herramientas de compilación de Next.js.

**`ARG API_URL=http://localhost:2013/api/v1`** (frontend.Dockerfile) — Declara un argumento de construcción con valor por defecto. Compose lo envía desde `build.args`. Se usa porque las variables `NEXT_PUBLIC_*` se sustituyen al compilar, no al arrancar: hay que conocer la URL de la API antes de `next build`.

**`ENV NEXT_PUBLIC_API_URL=$API_URL`** (frontend.Dockerfile) — Exporta el build-arg como variable pública de Next.js durante el build. El valor queda incrustado en el bundle JavaScript de producción; por eso cambiar la URL exige reconstruir la imagen con otro `--build-arg`/`args`.

**`COPY package.json package-lock.json ./`** (frontend.Dockerfile) — Copia los manifiestos antes que el código. `package.json` declara dependencias (Next 14, React 18, Tailwind, shadcn, axios, etc.) y `package-lock.json` fija versiones exactas y árbol de transición. Esta capa se cachea mientras los manifiestos no cambien.

**`RUN npm ci`** (frontend.Dockerfile) — Instala node_modules DENTRO de la imagen respetando el lockfile al pie de la letra. `ci` borra cualquier instalación previa y falla si manifiesto y lock no coinciden: es la forma reproducible de empaquetar dependencias JS. La imagen resultante contiene npm y todas las librerías sin depender del `node_modules` del host.

**`COPY src ./src`**, **`COPY public ./public`**, **`COPY components.json next-env.d.ts next.config.mjs postcss.config.mjs tailwind.config.ts tsconfig.json ./`** (frontend.Dockerfile) — Copian el código fuente, los recursos estáticos y la configuración de TypeScript/Tailwind/PostCSS/Next. Se enumeran explícitamente para dejar fuera el `node_modules` local, el `.next` anterior y los archivos `.env` del repo hermano.

**`RUN npm run build`** (frontend.Dockerfile) — Ejecuta `next build` dentro de la imagen y genera el bundle optimizado en `/app/.next`. La imagen contiene la aplicación ya compilada: arrancar no requiere Node modules del host ni repetir la compilación.

**`EXPOSE 2014`** (frontend.Dockerfile) — Documenta el puerto interno del servidor `next start`. El puerto visible en el host se decide en Compose.

**`CMD ["npm", "run", "start", "--", "-p", "2014"]`** (frontend.Dockerfile) — Inicia el servidor de producción en 2014. El `--` reenvía `-p 2014` al script `next start` a través de `npm run`.

### 2.2 Claves de docker-compose.yml

**`name: cuep-programa-10`** — Nombre del proyecto Compose. Prefija la red y el volumen (`cuep-programa-10_default`, `cuep-programa-10_cuep_db_data`) para no colisionar con otros proyectos del mismo host.

**`services:`** — Declara los tres contenedores que forman la aplicación: `db` (PostgreSQL), `backend` (API FastAPI) y `frontend` (Next.js). Cada servicio se construye o se obtiene de una imagen distinta y todos comparten la red por defecto, donde se resuelven por nombre (`db`, `backend`, `frontend`).

**`image: postgres:16`** (db) — En vez de construir, el servicio usa la imagen oficial de PostgreSQL 16. Esa imagen empaqueta el servidor de base de datos, sus utilidades (`pg_isready`, `psql`) y los archivos de inicialización.

**`environment:` (db)** — Fija `POSTGRES_USER`, `POSTGRES_PASSWORD` y `POSTGRES_DB` con valores de demostración. PostgreSQL crea la base `cuep` al arrancar. La misma contraseña aparece en el `DATABASE_URL` del backend para que coincidan.

**`build:`** (backend y frontend) — Indica que la imagen se construye desde un Dockerfile y un contexto. Acepta tres sub-claves: `context`, `dockerfile` y `args`. Es la sección que conecta este programa con los repositorios CUEP.

**`context:`** — Ruta al directorio que Docker envía al daemon como contexto de build: `<cuep>/backend` y `<cuep>/frontend`. Desde ahí se copian `requirements.txt`/`package.json`, el código y el resto de archivos permitidos por los `COPY` de los Dockerfiles.

**`dockerfile:`** — Ruta al Dockerfile. Se da como **ruta absoluta** a `operative-systems-ii/programs/program-10/backend.Dockerfile` y `frontend.Dockerfile` porque los Dockerfiles viven en este repo y no dentro de los contextos CUEP. `docker compose config` resuelve y valida estas rutas sin necesidad de daemon.

**`args:`** — Variables de construcción. `API_URL: http://localhost:${BACK_PORT:-2013}/api/v1` se envía al `ARG API_URL` del frontend; Compose interpola antes el valor de `BACK_PORT`, de modo que cambiar el puerto publicado también cambia la URL incrustada en el bundle.

**`env_file:`** (backend) — Carga las variables del archivo `<cuep>/backend/.env.example` (valores de ejemplo: JWT, SMTP, R2, URLs, worker). Es un archivo de plantilla sin secretos reales. Aporta la configuración por defecto sin escribir secretos en el Dockerfile ni en el historial de la imagen.

**`environment:`** (backend) — Variables explícitas del contenedor. Tienen prioridad sobre `env_file`, por lo que `DATABASE_URL` apunta a `db:5432` y no al `localhost:5432` de la plantilla. Además ajusta `PUBLIC_APP_URL` y `CORS_ORIGINS` al puerto front configurado, `CUEP_API_URL` al puerto back, activa `EMAIL_DEV_MODE` y sustituye `JWT_SECRET`/`WORKER_API_KEY` por valores de demostración.

**`ports:`** — Mapeos host↔contenedor: `${DB_PORT:-5434}:5432`, `${BACK_PORT:-2013}:2013` y `${FRONT_PORT:-2014}:2014`. La sintaxis `${VAR:-valor}` usa el valor de la variable de entorno si existe y el default si no. Permite evitar conflictos con puertos ya ocupados sin editar el archivo.

**`depends_on:`** — Orden de arranque. En `backend` usa la forma larga `db: condition: service_healthy`, así que la API no inicia hasta que PostgreSQL pasa el healthcheck y se puede migrar semilla sin errores de conexión. En `frontend` usa la forma corta (`- backend`), que espera a que el contenedor backend esté iniciado antes de levantar la web.

**`healthcheck:`** (db) — Define la prueba de salud. `test: ["CMD-SHELL", "pg_isready -U cuep -d cuep"]` ejecuta la utilidad incluida en la imagen oficial de Postgres; `interval: 5s` marca la frecuencia, `timeout: 5s` el tiempo máximo de cada prueba, `retries: 12` los intentos antes de marcar el contenedor como unhealthy y `start_period: 10s` el margen inicial de arranque. Es la condición que consume `depends_on` del backend.

**`volumes:` (db)** — Monta el volumen named `cuep_db_data` en `/var/lib/postgresql/data`. Los datos sobreviven a `docker compose down` (se borran solo con `down --volumes`). El volumen se declara al final del archivo, en la sección global `volumes:`, y Compose le asigna el nombre `cuep-programa-10_cuep_db_data`.

**`restart: unless-stopped`** — Reinicia automáticamente los contenedores tras un fallo o un reinicio del host, salvo que se hayan detenido explícitamente.

### 2.3 Mapa rápido: qué se empaqueta en cada imagen

| Imagen | Herramienta que instala | Contenido resultante |
|---|---|---|
| `db` | (imagen oficial) | PostgreSQL 16 + utilidades + datos en volumen |
| `backend` | `pip install --no-cache-dir -r requirements.txt` | Python 3.12, todas las librerías Python fijadas, migraciones, semillas y código de la API |
| `frontend` | `npm ci` + `npm run build` | Node 20, node_modules exacto del lockfile y bundle `.next` de Next.js 14 |

La consecuencia es la tesis de la práctica: si se apartan el `.venv` y el `node_modules` del host, los contenedores siguen funcionando porque sus dependencias ya están dentro de las imágenes.

### 2.4 Script `scripts/importar-dev.sh`

**`SSH_TARGET`, `REMOTE_REPO`, `REMOTE_DB`** — Parámetros del servidor de desarrollo: `root@castelancarpinteyro.com`, `/opt/cuep` y la base `cuep`. Se pueden sobrescribir por variable de entorno sin editar el script.

**`do_dump()`** — Ejecuta por SSH `sudo -u postgres pg_dump -Fp --clean --if-exists -d cuep`. El formato SQL plano es portable: el servidor remoto usa PostgreSQL 17 y el contenedor local PostgreSQL 16, por lo que un volcado binario (`-Fc`) no se podría restaurar. El resultado se guarda en `backups/cuep-dev.sql`, ignorado por Git.

**`do_env()`** — Descarga `/opt/cuep/backend/.env` a `.env.dev-import` con permisos `600`. Sustituye solo el host de `DATABASE_URL` (de `localhost:5432` a `db:5432`) y ajusta `CUEP_API_URL` y `PUBLIC_APP_URL` a los puertos locales. `SMTP_*`, `TEXTBEE_*`, `R2_*`, `JWT_SECRET` y `TOTP_ENCRYPTION_KEY` se conservan tal cual: por eso la práctica puede enviar correos y SMS reales.

**`do_override()`** — Genera `docker-compose.dev-data.override.yml` con `env_file` para el backend y el build-arg `API_URL` para el frontend. No modifica el `docker-compose.yml` versionado, así que el modo demo sigue intacto.

**`exportar_url()`** — Lee la `DATABASE_URL` del archivo importado y la exporta como `CUEP_IMPORT_DATABASE_URL` para que Compose interpolate el valor en el override; la contraseña nunca aparece en el archivo YAML ni en la salida.

**`do_restore()`** — Levanta solo `db`, espera `pg_isready` y aplica el SQL con `psql -U cuep -d cuep < backups/cuep-dev.sql`. `--clean` reemplaza los objetos existentes, por lo que la base local queda convertida en una réplica de la de desarrollo. Verifica contando las tablas del esquema `public`.

**`do_up()`** — Levanta el stack completo con `-f docker-compose.yml -f docker-compose.dev-data.override.yml`. Imprime una advertencia: SMTP y TextBee reales están activos.

**`set -euo pipefail`** — Cualquier fallo SSH, de descarga o de restauración detiene el script antes de continuar con el siguiente paso.
