# Programa 12 - nodo de red con tolerancia a fallos
# La imagen de gcc ya trae gcc, libc6-dev, make y las cabeceras POSIX,
# asi que el binario se compila dentro del build y no hace falta instalar nada.
FROM gcc:13-bookworm

WORKDIR /app

COPY nodo.c .

RUN gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo

# NODE_ID (1..4) se define por servicio en docker-compose.yml.
# NODO_HOST usa la plantilla "n%d" para resolver n1, n2, n3 y n4.
ENV NODE_ID=1
ENV PUERTO_BASE=7100
ENV NODO_HOST=n%d

EXPOSE 7101 7102 7103 7104

CMD exec ./nodo --auto
