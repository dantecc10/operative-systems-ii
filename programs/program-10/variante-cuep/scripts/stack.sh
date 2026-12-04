#!/usr/bin/env bash
# Programa 10 - control del stack de CUEP en Docker para la presentacion.
#
#   ./scripts/stack.sh check     # preflight: daemon y puertos
#   ./scripts/stack.sh up        # construir, levantar y esperar a que esté sano
#   ./scripts/stack.sh stop      # detener (conserva contenedores y datos)
#   ./scripts/stack.sh start     # volver a encender sin reconstruir
#   ./scripts/stack.sh restart   # stop + start
#   ./scripts/stack.sh down      # eliminar contenedores y red (conserva la base)
#   ./scripts/stack.sh status    # tabla de estado y salud
#   ./scripts/stack.sh logs [servicio]
#   ./scripts/stack.sh reset     # down --volumes + rebuild + restaurar datos reales

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
APP_DIR="$ROOT_DIR/programs/program-10/variante-cuep"
BASE_COMPOSE="$APP_DIR/docker-compose.yml"
OVERRIDE="$APP_DIR/docker-compose.dev-data.override.yml"

BACK_PORT="${BACK_PORT:-2013}"
FRONT_PORT="${FRONT_PORT:-2014}"
DB_PORT="${DB_PORT:-5434}"
DB_PASSWORD="${DB_PASSWORD:-cuep_demo_password}"
export BACK_PORT FRONT_PORT DB_PORT DB_PASSWORD

log() { printf '[stack] %s\n' "$*"; }
die() { printf '[stack] ERROR: %s\n' "$*" >&2; exit 1; }

# ---------------------------------------------------------------- Docker/sudo
DOCKER_SUDO=()
if ! docker info >/dev/null 2>&1; then
    if command -v sudo >/dev/null 2>&1; then
        DOCKER_SUDO=(sudo -E env "BACK_PORT=$BACK_PORT" "FRONT_PORT=$FRONT_PORT" \
            "DB_PORT=$DB_PORT" "DB_PASSWORD=$DB_PASSWORD")
        log "El daemon necesita sudo; se usara 'sudo -E env'."
    else
        die "El daemon de Docker no es accesible y no hay sudo."
    fi
fi

compose() {
    if [[ -f "$OVERRIDE" ]]; then
        "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" -f "$OVERRIDE" "$@"
    else
        "${DOCKER_SUDO[@]}" docker compose -f "$BASE_COMPOSE" "$@"
    fi
}

# ------------------------------------------------------------------ preflight
puerto_ocupado() {
    python3 - "$1" <<'PY'
import socket, sys
puerto = int(sys.argv[1])
s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
try:
    s.bind(("0.0.0.0", puerto))
except OSError:
    sys.exit(0)   # ocupado
finally:
    s.close()
sys.exit(1)       # libre
PY
}

do_check() {
    log "Daemon: ${DOCKER_SUDO[*]:-docker} (compose v$(docker compose version --short 2>/dev/null || echo '?'))"
    local p estado_servicios
    estado_servicios="$(compose ps --format '{{.Service}} {{.Status}}' 2>/dev/null || true)"
    for p in "$BACK_PORT" "$FRONT_PORT" "$DB_PORT"; do
        if puerto_ocupado "$p"; then
            log "AVISO: el puerto $p esta ocupado (puede ser el propio stack o './scripts/backend-host.sh')."
            log "       Si es el backend en el host, detenlo antes de levantar el contenedor."
        else
            log "Puerto $p libre"
        fi
    done
    [[ -n "$estado_servicios" ]] && log "Servicios: ${estado_servicios//$'\n'/, }"
    if [[ -f "$OVERRIDE" ]]; then
        log "Override de datos reales: activo (.env.dev-import)"
    else
        log "Override de datos reales: NO activo (modo demo)"
    fi
}

# --------------------------------------------------------------------- up/down
esperar_sano() {
    local servicio="$1" limite="$2" i estado
    log "Esperando a que '$servicio' esté sano ..."
    for i in $(seq 1 "$limite"); do
        estado="$(compose ps --format '{{.Service}} {{.Status}}' 2>/dev/null | grep "^$servicio " | awk '{print $2}' | head -1)"
        if [[ "$estado" == *healthy* ]]; then
            log "'$servicio' healthy"
            return 0
        fi
        sleep 2
    done
    log "'$servicio' NO quedo healthy (estado: ${estado:-desconocido})"
    return 1
}

do_up() {
    do_check
    log "Construyendo y levantando el stack ..."
    compose up --build -d
    if esperar_sano backend 45; then
        esperar_sano frontend 20 || true
        log "API:  http://localhost:${BACK_PORT}/docs"
        log "Web:  http://localhost:${FRONT_PORT}"
    else
        log "El backend no llego a estado healthy. Logs:"
        compose logs --tail 30 backend || true
        return 1
    fi
}

do_stop() {
    log "Deteniendo el stack (los contenedores y la base se conservan) ..."
    compose stop
    log "Detenido. Para volver a encender: ./scripts/stack.sh start"
}

do_start() {
    log "Encendiendo el stack ..."
    compose start
    esperar_sano backend 30 || true
    log "API:  http://localhost:${BACK_PORT}/docs | Web: http://localhost:${FRONT_PORT}"
}

do_restart() {
    do_stop
    sleep 2
    do_start
}

do_down() {
    log "Eliminando contenedores y red (la base cuep_db_data se conserva) ..."
    compose down
    log "Apagado. Para volver: ./scripts/stack.sh up"
}

do_status() {
    compose ps -a
    local api
    api="$(curl -s -o /dev/null -w '%{http_code}' --max-time 4 \
        "http://localhost:${BACK_PORT}/openapi.json" 2>/dev/null || echo 000)"
    log "API en localhost:${BACK_PORT} -> HTTP ${api}"
}

do_logs() {
    compose logs -f --tail 40 "${1:-backend}"
}

do_reset() {
    log "Reinicio total: se borra la base y se reconstruyen las imagenes ..."
    compose down --volumes
    compose up --build -d
    log "Para volver a traer los datos reales: ./scripts/importar-dev.sh"
}

case "${1:-status}" in
    check)   do_check ;;
    up)      do_up ;;
    stop)    do_stop ;;
    start)   do_start ;;
    restart) do_restart ;;
    down)    do_down ;;
    status)  do_status ;;
    logs)    do_logs "${2:-backend}" ;;
    reset)   do_reset ;;
    *)       die "Uso: $0 [check|up|stop|start|restart|down|status|logs|reset]" ;;
esac
