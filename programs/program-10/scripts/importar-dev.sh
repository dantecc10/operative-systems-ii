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

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
APP_DIR="$ROOT_DIR/programs/program-10"
DUMP="$APP_DIR/backups/${REMOTE_DB}-dev.sql"
DEV_ENV="$APP_DIR/.env.dev-import"
OVERRIDE="$APP_DIR/docker-compose.dev-data.override.yml"
BASE_COMPOSE="$APP_DIR/docker-compose.yml"

log() { printf '[importar-dev] %s\n' "$*"; }
die() { printf '[importar-dev] ERROR: %s\n' "$*" >&2; exit 1; }

# En algunos equipos el daemon solo es accesible con sudo. Se detecta una vez
# y se reutiliza en todas las llamadas a Compose. sudo -E conserva variables
# como FRONT_PORT o CUEP_IMPORT_DATABASE_URL.
DOCKER_SUDO=()
if ! docker info >/dev/null 2>&1; then
    DOCKER_SUDO=(sudo -E env "CUEP_IMPORT_DATABASE_URL=${CUEP_IMPORT_DATABASE_URL:-}")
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

    python3 - "$DEV_ENV.tmp" "$DEV_ENV" "${BACK_PORT:-2013}" "${FRONT_PORT:-2014}" <<'PY'
import re
import sys

entrada, salida = sys.argv[1], sys.argv[2]
back_port, front_port = sys.argv[3], sys.argv[4]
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
        # Solo se cambia el host: se conserva el usuario y la contrasena reales.
        lineas[i] = re.sub(r"@[^/@]+:5432/", "@db:5432/", linea)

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
    environment:
      # La contrasena real viaja dentro de .env.dev-import; Compose la lee
      # desde la variable exportada por el script, nunca desde este archivo.
      DATABASE_URL: \${CUEP_IMPORT_DATABASE_URL}
  frontend:
    build:
      args:
        API_URL: http://localhost:${BACK_PORT:-2013}/api/v1
YAML
    log "Override generado en $OVERRIDE"
}

exportar_url() {
    [[ -f "$DEV_ENV" ]] || die "Falta $DEV_ENV; ejecuta primero 'env'."
    CUEP_IMPORT_DATABASE_URL="$(grep -m1 '^DATABASE_URL=' "$DEV_ENV" | cut -d= -f2-)"
    export CUEP_IMPORT_DATABASE_URL
    if [[ ${#DOCKER_SUDO[@]} -gt 0 ]]; then
        DOCKER_SUDO=(sudo -E env "CUEP_IMPORT_DATABASE_URL=$CUEP_IMPORT_DATABASE_URL")
    fi
}

do_restore() {
    [[ -s "$DUMP" ]] || die "Falta el dump; ejecuta primero 'dump'."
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

    local tablas
    tablas="$(compose_base exec -T db psql -U cuep -d cuep -Atc \
        "select count(*) from information_schema.tables where table_schema='public'")"
    log "Tablas publicas tras la restauracion: $tablas"
}

do_up() {
    exportar_url
    log "ADVERTENCIA: SMTP y TextBee reales activos; puede enviar correos y SMS reales."
    log "Levantando el stack con el entorno importado ..."
    compose_import up --build -d
    log "Backend: http://localhost:${BACK_PORT:-2013}/docs | Frontend: http://localhost:${FRONT_PORT:-2014}"
}

do_status() {
    exportar_url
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
    restore) exportar_url; do_restore ;;
    up)      do_up ;;
    status)  do_status ;;
    all)     do_all ;;
    *)       die "Uso: $0 [dump|env|restore|up|status|all]" ;;
esac
