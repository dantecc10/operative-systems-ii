#!/usr/bin/env bash
#
# Compila los programas en C de la materia dentro del contenedor `so2-c-dev`.
#
# Uso:
#   bash docker/build-programs.sh
#
# El script detecta si `docker` funciona sin sudo; si no es asi, usa `sudo
# docker` internamente. Construye la imagen si aun no existe.
#
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROGRAMS_DIR="$REPO_ROOT/programs"
IMAGE="${IMAGE:-so2-c-dev}"

if docker info >/dev/null 2>&1; then
    DOCKER=(docker)
else
    DOCKER=(sudo docker)
fi

if ! "${DOCKER[@]}" image inspect "$IMAGE" >/dev/null 2>&1; then
    echo "==> Construyendo la imagen $IMAGE"
    "${DOCKER[@]}" build -f "$PROGRAMS_DIR/Dockerfile.dev" -t "$IMAGE" "$REPO_ROOT"
fi

echo "==> Compilando dentro del contenedor (los binarios quedan en programs/)"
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

echo "==> Listo. Binarios en $PROGRAMS_DIR"
echo "    Si quedaron de root: sudo chown -R \$USER:\$USER \"$PROGRAMS_DIR\""
