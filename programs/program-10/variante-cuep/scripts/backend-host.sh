#!/usr/bin/env bash
# Programa 10 - levantar SOLO el backend en el host, usando el entorno y la
# base de datos reales importados del servidor de desarrollo.
#
# Util cuando el contenedor 'backend' no arranca pero el front (contenedor en
# 2014) ya estaLevantado: el navegador pide la API a http://localhost:2013 y
# este proceso la responde en el host.
#
#   ./scripts/backend-host.sh          # arranque en primer plano (Ctrl+C para salir)
#
# Requisitos: venv del backend de CUEP y la base importada en el contenedor db.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
APP_DIR="$ROOT_DIR/programs/program-10/variante-cuep"
DEV_ENV="$APP_DIR/.env.dev-import"
CUEP_BACKEND="${CUEP_BACKEND:-/media/darkseid/DATA/Repos/cuep/backend}"
BACK_PORT="${BACK_PORT:-2013}"
DB_PORT="${DB_PORT:-5434}"
DB_PASSWORD="${DB_PASSWORD:-cuep_demo_password}"

log() { printf '[backend-host] %s\n' "$*"; }
die() { printf '[backend-host] ERROR: %s\n' "$*" >&2; exit 1; }

# Evita pelearse con el contenedor del backend por el mismo puerto.
if python3 - "$BACK_PORT" <<'PY'
import socket, sys
puerto = int(sys.argv[1])
s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
try:
    s.bind(("0.0.0.0", puerto))
except OSError:
    sys.exit(0)
finally:
    s.close()
sys.exit(1)
PY
then
    log "AVISO: el puerto $BACK_PORT ya esta ocupado."
    log "       Quien lo ocupa:  sudo ss -ltnp | grep $BACK_PORT"
    log "       Si es el contenedor 'backend', deténlo con:"
    log "         docker compose stop backend"
    log "       Si es esta misma API en el host, no la vuelvas a levantar."
    exit 1
fi

[[ -f "$DEV_ENV" ]] || die "Falta $DEV_ENV; ejecuta antes './scripts/importar-dev.sh env'."
[[ -x "$CUEP_BACKEND/.venv/bin/uvicorn" ]] || die "No encuentro el venv en $CUEP_BACKEND/.venv"

log "Levantando la API de CUEP en el host, puerto $BACK_PORT"
log "Base de datos: contenedor db en 127.0.0.1:$DB_PORT"
log "Front (contenedor): http://localhost:${FRONT_PORT:-2014}"

cd "$CUEP_BACKEND"
exec ./.venv/bin/python - <<PY
from dotenv import load_dotenv
import os

load_dotenv("$DEV_ENV")
os.environ["DATABASE_URL"] = "postgresql+asyncpg://cuep:${DB_PASSWORD}@127.0.0.1:${DB_PORT}/cuep"
os.environ["CUEP_API_URL"] = "http://localhost:${BACK_PORT}"
os.environ.setdefault("PUBLIC_APP_URL", "http://localhost:${FRONT_PORT:-2014}")
os.environ["CORS_ORIGINS"] = '["http://localhost:${FRONT_PORT:-2014}"]'

import uvicorn
uvicorn.run("app.main:app", host="0.0.0.0", port=${BACK_PORT}, log_level="info")
PY
