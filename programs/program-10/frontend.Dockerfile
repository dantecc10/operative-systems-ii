# ---------------------------------------------------------------------------
# CUEP · Web (Next.js 14) — Programa 10
# La imagen contiene Node 20 + npm + node_modules instalados desde
# package-lock.json y el bundle de producción compilado por next build.
# NO se copia el node_modules del host.
# ---------------------------------------------------------------------------
FROM node:20-alpine

WORKDIR /app

# Next.js sustituye NEXT_PUBLIC_* en tiempo de COMPILACIÓN: por eso la URL de
# la API se pasa como ARG (build-arg de Compose) y se exporta antes del build.
ARG API_URL=http://localhost:8001/api/v1
ENV NEXT_PUBLIC_API_URL=$API_URL

# 1) Manifiestos primero: npm ci instala EXACTAMENTE lo que fija el lockfile.
#    Esta capa se reutiliza mientras package.json / package-lock.json no cambien.
COPY package.json package-lock.json ./
RUN npm ci

# 2) Sólo código fuente y configuración. Quedan fuera el node_modules local,
#    el .next anterior y los .env del host (p. ej. .env.e2e).
COPY src ./src
COPY public ./public
COPY components.json next-env.d.ts next.config.mjs postcss.config.mjs tailwind.config.ts tsconfig.json ./

# 3) Compilación de producción DENTRO de la imagen → /app/.next
RUN npm run build

EXPOSE 3001

# `npm run start -- -p 3001` reenvía el puerto a `next start`.
CMD ["npm", "run", "start", "--", "-p", "3001"]
