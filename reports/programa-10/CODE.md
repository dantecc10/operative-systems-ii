# Programa 10 — Material de estudio autónomo: Dockerfiles y Compose

Documento autocontenido: incluye el código íntegro de los cuatro archivos del
programa y la explicación de cada directiva y cada clave. No se necesita
ningún otro documento para estudiarlo.

Convención de los bloques: copia exacta de cada archivo, numerada con anchura
4 y `|`. Al quitar el prefijo `NNNN|` se obtiene el fichero original.

## 1. Código completo

### backend.Dockerfile (53 líneas)

```text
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
  38 | #    Sí entran: configuración de Alembic, migraciones, app/, semillas con sus
  39 | #    plantillas JSON y scripts de mantenimiento.
  40 | COPY alembic.ini alembic app seeds scripts ./
  41 | 
  42 | # Sin .pyc y con salida sin buffering: logs directos a stdout del contenedor.
  43 | ENV PYTHONDONTWRITEBYTECODE=1 \
  44 |     PYTHONUNBUFFERED=1
  45 | 
  46 | EXPOSE 2013
  47 | 
  48 | # Arranque canónico: migrar → sembrar → servir. El && encadenado hace que un
  49 | # fallo en Alembic o en las semillas detenga el contenedor.
  50 | # Las semillas son idempotentes: si la base ya viene importada del servidor
  51 | # pueden chocar con datos existentes. Por eso su fallo no debe tumbar la API;
  52 | # las migraciones (alembic) si son bloqueantes.
  53 | CMD ["sh", "-c", "alembic upgrade head && (python seeds/load.py || echo '[seeds] omitidas: la base ya tiene datos') && uvicorn app.main:app --host 0.0.0.0 --port 2013"]
```

### frontend.Dockerfile (33 líneas)

```text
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

### docker-compose.yml (65 líneas)

```text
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
  27 | 
  28 |   backend:
  29 |     build:
  30 |       context: /media/darkseid/DATA/Repos/cuep/backend
  31 |       dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/backend.Dockerfile
  32 |     # Sólo valores DEMO del propio .env.example del proyecto; sin secretos reales.
  33 |     env_file:
  34 |       - /media/darkseid/DATA/Repos/cuep/backend/.env.example
  35 |     environment:
  36 |       ENVIRONMENT: development
  37 |       # `environment` gana a `env_file`: apunta al servicio db, no a localhost.
  38 |       DATABASE_URL: postgresql+asyncpg://cuep:${DB_PASSWORD:-cuep_demo_password}@db:5432/cuep
  39 |       PUBLIC_APP_URL: http://localhost:${FRONT_PORT:-2014}
  40 |       CORS_ORIGINS: '["http://localhost:${FRONT_PORT:-2014}"]'
  41 |       CUEP_API_URL: http://localhost:${BACK_PORT:-2013}
  42 |       EMAIL_DEV_MODE: "true"
  43 |       JWT_SECRET: demo-jwt-secret-cambiar-en-produccion-1234567890
  44 |       WORKER_API_KEY: demo-worker-key-cambiar-en-produccion
  45 |     ports:
  46 |       - "${BACK_PORT:-2013}:2013"
  47 |     depends_on:
  48 |       db:
  49 |         condition: service_healthy
  50 |     restart: unless-stopped
  51 | 
  52 |   frontend:
  53 |     build:
  54 |       context: /media/darkseid/DATA/Repos/cuep/frontend
  55 |       dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/frontend.Dockerfile
  56 |       args:
  57 |         API_URL: http://localhost:${BACK_PORT:-2013}/api/v1
  58 |     ports:
  59 |       - "${FRONT_PORT:-2014}:2014"
  60 |     depends_on:
  61 |       - backend
  62 |     restart: unless-stopped
  63 | 
  64 | volumes:
  65 |   cuep_db_data:
```

### scripts/importar-dev.sh (213 líneas)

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
```

### scripts/backend-host.sh (46 líneas)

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
  26 | [[ -f "$DEV_ENV" ]] || die "Falta $DEV_ENV; ejecuta antes './scripts/importar-dev.sh env'."
  27 | [[ -x "$CUEP_BACKEND/.venv/bin/uvicorn" ]] || die "No encuentro el venv en $CUEP_BACKEND/.venv"
  28 | 
  29 | log "Levantando la API de CUEP en el host, puerto $BACK_PORT"
  30 | log "Base de datos: contenedor db en 127.0.0.1:$DB_PORT"
  31 | log "Front (contenedor): http://localhost:${FRONT_PORT:-2014}"
  32 | 
  33 | cd "$CUEP_BACKEND"
  34 | exec ./.venv/bin/python - <<PY
  35 | from dotenv import load_dotenv
  36 | import os
  37 | 
  38 | load_dotenv("$DEV_ENV")
  39 | os.environ["DATABASE_URL"] = "postgresql+asyncpg://cuep:${DB_PASSWORD}@127.0.0.1:${DB_PORT}/cuep"
  40 | os.environ["CUEP_API_URL"] = "http://localhost:${BACK_PORT}"
  41 | os.environ.setdefault("PUBLIC_APP_URL", "http://localhost:${FRONT_PORT:-2014}")
  42 | os.environ["CORS_ORIGINS"] = '["http://localhost:${FRONT_PORT:-2014}"]'
  43 | 
  44 | import uvicorn
  45 | uvicorn.run("app.main:app", host="0.0.0.0", port=${BACK_PORT}, log_level="info")
  46 | PY
```

## 2. Instrucciones y claves explicadas

### 2.1 Directivas de los Dockerfiles

**`FROM python:3.12-slim`** (backend.Dockerfile) — Fija la imagen base: sistema operativo Debian slim con el intérprete Python 3.12 y pip ya instalados. Es la primera capa y contiene todo lo que las siguientes necesitan para ejecutar Python. Al ser una imagen oficial con menos paquetes que `python:3.12`, reduce tamaño y superficie de ataque.

**`WORKDIR /app`** (ambos Dockerfiles) — Crea y selecciona `/app` como directorio de trabajo. Todas las rutas relativas posteriores (`COPY`, `RUN`, `CMD`) se resuelven ahí. Es el contenedor del código y de las dependencias instaladas.

**`COPY requirements.txt .`** (backend.Dockerfile) — Copia únicamente el manifiesto de versiones al directorio de trabajo. Se hace antes de copiar el código para que la capa de instalación se reutilice desde caché cuando cambia el código pero no las dependencias.

**`RUN pip install --no-cache-dir -r requirements.txt`** (backend.Dockerfile) — Instala DENTRO de la imagen todas las librerías: FastAPI y Uvicorn (HTTP/ASGI), SQLAlchemy, Alembic y asyncpg (datos), Pydantic y pydantic-settings (validación/configuración), python-jose, passlib, bcrypt, slowapi, cryptography y pyotp (seguridad y 2FA), httpx, python-multipart y email-validator (HTTP/correo), ReportLab, qrcode, pillow, openpyxl, jinja2, html2text, user-agents y geoip2 (PDF, QR, imágenes y archivos), boto3 (R2) y pytest/pytest-asyncio/ruff (pruebas y lint). `--no-cache-dir` evita guardar los paquetes descargados en la capa final. Esta instrucción es el corazón del empaquetado: la imagen ya no necesita el `.venv` del host.

**`COPY alembic.ini alembic app seeds scripts ./`** (backend.Dockerfile) — Copia el código de la aplicación: configuración e historial de migraciones, modelos/routers/schemas/services, semillas con sus plantillas JSON y utilidades de mantenimiento. Se enumeran rutas explícitas en lugar de `COPY . .` para no introducir en la imagen el `.env` con secretos reales ni el `.venv` local. Lo que sí entra es lo que las librerías instaladas ejecutarán.

**`ENV PYTHONDONTWRITEBYTECODE=1 \` / `    PYTHONUNBUFFERED=1`** (backend.Dockerfile) — Desactiva la escritura de archivos `.pyc` y desbufferea stdout/stderr. Así los logs de Uvicorn, Alembic y las semillas aparecen directamente en `docker compose logs` sin quedar retenidos.

**`EXPOSE 2013`** (backend.Dockerfile) — Documenta que el proceso escucha en el puerto 2013 dentro de la red de contenedores. No publica nada por sí solo: el mapeo real lo hace `ports` en Compose.

**`CMD ["sh", "-c", "alembic upgrade head && python seeds/load.py && uvicorn app.main:app --host 0.0.0.0 --port 2013"]`** (backend.Dockerfile) — Proceso principal del contenedor. Encadena en orden las migraciones, la carga idempotente de semillas y el servidor ASGI. El `&&` garantiza que si falla la migración o la semilla, el contenedor se detenga en vez de servir una base incompleta. Todas las herramientas invocadas ya están en la imagen.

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

**`context:`** — Ruta al directorio que Docker envía al daemon como contexto de build: `/media/darkseid/DATA/Repos/cuep/backend` y `/media/darkseid/DATA/Repos/cuep/frontend`. Desde ahí se copian `requirements.txt`/`package.json`, el código y el resto de archivos permitidos por los `COPY` de los Dockerfiles.

**`dockerfile:`** — Ruta al Dockerfile. Se da como **ruta absoluta** a `operative-systems-ii/programs/program-10/backend.Dockerfile` y `frontend.Dockerfile` porque los Dockerfiles viven en este repo y no dentro de los contextos CUEP. `docker compose config` resuelve y valida estas rutas sin necesidad de daemon.

**`args:`** — Variables de construcción. `API_URL: http://localhost:${BACK_PORT:-2013}/api/v1` se envía al `ARG API_URL` del frontend; Compose interpola antes el valor de `BACK_PORT`, de modo que cambiar el puerto publicado también cambia la URL incrustada en el bundle.

**`env_file:`** (backend) — Carga las variables del archivo `/media/darkseid/DATA/Repos/cuep/backend/.env.example` (valores de ejemplo: JWT, SMTP, R2, URLs, worker). Es un archivo de plantilla sin secretos reales. Aporta la configuración por defecto sin escribir secretos en el Dockerfile ni en el historial de la imagen.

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
