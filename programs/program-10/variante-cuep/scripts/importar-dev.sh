#!/usr/bin/env bash
# Programa 10 - importar a Docker la base y el entorno reales del servidor de desarrollo.
#
# Uso:
#   ./importar-dev.sh [dump|env|restore|up|status|all]
#
# Por defecto ejecuta "all": descarga el dump, descarga el .env, restaura la
# base local y levanta el stack con el entorno importado.
#
# ADVERTENCIA: el .env importado contiene credenciales reales de SMTP y
# TextBee. Al levantar el backend, los correos y SMS que dispare la app seran
# REALES y llegaran a personas reales. Este script no pide confirmacion.

set -euo pipefail

SSH_TARGET="${SSH_TARGET:-root@castelancarpinteyro.com}"
REMOTE_REPO="${REMOTE_REPO:-/opt/cuep}"
REMOTE_DB="${REMOTE_DB:-cuep}"
# Contrasena del rol local 'cuep' en el contenedor. Debe coincidir con la que
# usa docker-compose (variable DB_PASSWORD). NO es la del servidor: la base
# local se recrea desde el volcado, asi que su contrasena es la del contenedor.
DB_PASSWORD="${DB_PASSWORD:-cuep_demo_password}"
export DB_PASSWORD

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
APP_DIR="$ROOT_DIR/programs/program-10/variante-cuep"
DUMP="$APP_DIR/backups/${REMOTE_DB}-dev.sql"
DEV_ENV="$APP_DIR/.env.dev-import"
OVERRIDE="$APP_DIR/docker-compose.dev-data.override.yml"
BASE_COMPOSE="$APP_DIR/docker-compose.yml"

log() { printf '[importar-dev] %s\n' "$*"; }
die() { printf '[importar-dev] ERROR: %s\n' "$*" >&2; exit 1; }

# En algunos equipos el daemon solo es accesible con sudo. Se detecta una vez
# y se reutiliza en todas las llamadas a Compose. sudo -E conserva variables
# como FRONT_PORT o DB_PASSWORD.
DOCKER_SUDO=()
if ! docker info >/dev/null 2>&1; then
    DOCKER_SUDO=(sudo -E env "DB_PASSWORD=$DB_PASSWORD")
    log "El daemon no es accesible sin sudo; se usara 'sudo -E env' para Docker."
fi

compose_base() {
    "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" "$@"
}

compose_import() {
    [[ -f "$OVERRIDE" ]] || die "No existe $OVERRIDE; ejecuta primero 'env'."
    "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" -f "$OVERRIDE" "$@"
}

do_dump() {
    mkdir -p "$(dirname "$DUMP")"
    log "Descargando dump SQL de '$REMOTE_DB' desde $SSH_TARGET ..."
    # Formato SQL plano: el servidor remoto es PostgreSQL 17 y el contenedor
    # local usa PostgreSQL 16, por lo que un dump -Fc no seria portable.
    ssh -o BatchMode=yes "$SSH_TARGET" \
        "sudo -u postgres pg_dump -Fp --clean --if-exists -d '$REMOTE_DB'" > "$DUMP.tmp"
    mv "$DUMP.tmp" "$DUMP"
    log "Dump guardado en $DUMP ($(du -h "$DUMP" | cut -f1))"
}

do_env() {
    log "Descargando $REMOTE_REPO/backend/.env desde $SSH_TARGET ..."
    ssh -o BatchMode=yes "$SSH_TARGET" \
        "cat '$REMOTE_REPO/backend/.env'" > "$DEV_ENV.tmp"
    chmod 600 "$DEV_ENV.tmp"

    python3 - "$DEV_ENV.tmp" "$DEV_ENV" "${BACK_PORT:-2013}" "${FRONT_PORT:-2014}" "$DB_PASSWORD" <<'PY'
import re
import sys

entrada, salida = sys.argv[1], sys.argv[2]
back_port, front_port = sys.argv[3], sys.argv[4]
db_password = sys.argv[5]
lineas = open(entrada, encoding="utf-8").read().splitlines()

def poner(clave, valor):
    patron = re.compile(r"^" + re.escape(clave) + r"=")
    for i, linea in enumerate(lineas):
        if patron.match(linea):
            lineas[i] = f"{clave}={valor}"
            return
    lineas.append(f"{clave}={valor}")

for i, linea in enumerate(lineas):
    if linea.startswith("DATABASE_URL="):
        # Host -> servicio db del compose y contrasena -> la del contenedor.
        # La contrasena del servidor no sirve aqui: la base local se recrea
        # desde el volcado y su rol 'cuep' tiene la contrasena local.
        m = re.match(r"^DATABASE_URL=postgresql\+asyncpg://([^:]+):[^@]*@([^/]+)/(.+)$", linea)
        if m:
            usuario, _host, base = m.group(1), m.group(2), m.group(3)
            lineas[i] = f"DATABASE_URL=postgresql+asyncpg://{usuario}:{db_password}@db:5432/{base}"

poner("CUEP_API_URL", f"http://localhost:{back_port}")
poner("PUBLIC_APP_URL", f"http://localhost:{front_port}")

with open(salida, "w", encoding="utf-8") as f:
    f.write("\n".join(lineas) + "\n")
PY

    rm -f "$DEV_ENV.tmp"
    chmod 600 "$DEV_ENV"
    log "Entorno importado en $DEV_ENV (chmod 600; no se muestra su contenido)"

    cat > "$OVERRIDE" <<YAML
# Generado por scripts/importar-dev.sh. NO versionar.
services:
  backend:
    env_file:
      - ./.env.dev-import
  frontend:
    build:
      args:
        API_URL: http://localhost:${BACK_PORT:-2013}/api/v1
YAML
    log "Override generado en $OVERRIDE"
}

exportar_password() {
    export DB_PASSWORD
    if [[ ${#DOCKER_SUDO[@]} -gt 0 ]]; then
        DOCKER_SUDO=(sudo -E env "DB_PASSWORD=$DB_PASSWORD")
    fi
}

do_restore() {
    [[ -s "$DUMP" ]] || die "Falta el dump; ejecuta primero 'dump'."
    exportar_password
    log "Levantando solo el servicio db ..."
    compose_base up -d db

    log "Esperando a pg_isready ..."
    for _ in $(seq 1 30); do
        if compose_base exec -T db pg_isready -U cuep -d cuep >/dev/null 2>&1; then
            break
        fi
        sleep 1
    done

    log "Restaurando SQL con --clean (esto REEMPLAZA la base local) ..."
    compose_base exec -T db psql -U cuep -d cuep < "$DUMP"

    # El rol 'cuep' del contenedor conserva la contrasena con la que se creo el
    # volumen. Se fija a la misma DB_PASSWORD que usa docker-compose para que
    # el backend pueda autenticarse por TCP contra 'db'.
    log "Alineando la contrasena del rol local con DB_PASSWORD ..."
    compose_base exec -T db psql -U cuep -d postgres <<SQL
ALTER ROLE cuep WITH PASSWORD '$DB_PASSWORD';
SQL

    local tablas
    tablas="$(compose_base exec -T db psql -U cuep -d cuep -Atc \
        "select count(*) from information_schema.tables where table_schema='public'")"
    log "Tablas publicas tras la restauracion: $tablas"
}

do_up() {
    exportar_password
    log "ADVERTENCIA: SMTP y TextBee reales activos; puede enviar correos y SMS reales."
    log "Levantando el stack con el entorno importado ..."
    compose_import up --build -d
    log "Backend: http://localhost:${BACK_PORT:-2013}/docs | Frontend: http://localhost:${FRONT_PORT:-2014}"
    verificar_api
}

# Comprueba que la API responda y, si no, muestra el estado y los logs del
# contenedor para no tener que revisar la consola a mano.
verificar_api() {
    local url="http://localhost:${BACK_PORT:-2013}/openapi.json"
    local i codigo

    log "Comprobando la API en $url ..."
    for i in $(seq 1 20); do
        codigo="$(curl -s -o /dev/null -w '%{http_code}' --max-time 3 "$url" 2>/dev/null || echo 000)"
        if [[ "$codigo" == "200" ]]; then
            log "API lista (HTTP $codigo)"
            return 0
        fi
        sleep 1
    done

    log "La API no responde (ultimo codigo: $codigo). Estado de los servicios:"
    compose_import ps -a || true
    log "Ultimas lineas del log del backend:"
    compose_import logs --tail 30 backend || true
    return 1
}

do_status() {
    exportar_password
    log "Servicios del stack importado:"
    compose_import ps || true
}

do_all() {
    do_dump
    do_env
    do_restore
    do_up
}

case "${1:-all}" in
    dump)    do_dump ;;
    env)     do_env ;;
    restore) do_restore ;;
    up)      do_up ;;
    status)  do_status ;;
    all)     do_all ;;
    *)       die "Uso: $0 [dump|env|restore|up|status|all]" ;;
esac
