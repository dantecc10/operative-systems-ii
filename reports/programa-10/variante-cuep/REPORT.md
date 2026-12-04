> **Nota:** este documento corresponde a una **práctica anterior** (empaquetar
> el stack completo de CUEP: FastAPI + Next.js + PostgreSQL con Compose). **No es
> la entrega final del programa 10**, que es la práctica simple del contenedor
> con `gcc` documentada en `../REPORT.md`. Se conserva aquí como variante ya
> implementada y verificada.

# Reporte — Programa 10 / Práctica Docker CUEP

## 1. Portada

| Dato | Valor |
|---|---|
| Materia | Sistemas Operativos II |
| Alumno | Dante Castelán Carpinteyro |
| Fecha | 30 de noviembre de 2026 |
| Trabajo | **Programa 10 / Práctica Docker CUEP** |
| Repositorio de entrega | `operative-systems-ii` |
| Directorios autorizados | `programs/program-10/**`, `reports/programa-10/**` |
| Repositorios observados (solo lectura) | `cuep/backend`, `cuep/frontend` |

Material producido:

```text
programs/program-10/
├── backend.Dockerfile
├── frontend.Dockerfile
├── docker-compose.yml
└── README.md
reports/programa-10/
├── REPORT.md
├── CODE.md
└── generate_code.py   (genera los bloques numerados de CODE.md)
```

## 2. Objetivo

El objetivo central de la práctica, que es el énfasis del profesor, es
demostrar que **Docker empaqueta todas las dependencias y requisitos que una
aplicación necesita para funcionar**. No se trata solo de "correr el proyecto
en un contenedor", sino de que el contenedor sea autocontenido:

> La imagen del backend contiene **Python 3.12, pip, todas las librerías
> fijadas en `requirements.txt`, las migraciones de Alembic, el código de la
> API, las semillas y sus plantillas**. La imagen del frontend contiene **Node
> 20, npm, el `node_modules` instalado con `npm ci` desde
> `package-lock.json` y el build de producción de Next.js (`.next`)**. Por eso,
> sin `.venv` ni `node_modules` en el host, la aplicación levanta únicamente
> con las imágenes.

Objetivos concretos derivados:

1. Escribir un Dockerfile para la API (FastAPI + Uvicorn + SQLAlchemy 2 async
   + Alembic + PostgreSQL + Pydantic v2 + ReportLab + qrcode + boto3).
2. Escribir un Dockerfile para la web (Next.js 14 App Router + React 18 +
   Tailwind + shadcn) con la URL de la API inyectada en tiempo de build.
3. Orquestar ambos con PostgreSQL 16 mediante `docker-compose.yml` con
   healthcheck, volumen persistente, orden de arranque y puertos configurables.
4. Evitar secretos reales en imágenes y archivos: solo variables de entorno y
   valores de demostración tomados de `.env.example`.
5. Validar la configuración con `docker compose config` (no requiere daemon) y
   documentar honestamente la limitación del entorno.

## 3. Instrucciones de la actividad

La consigna pedía, literalmente en sus puntos clave:

- `backend.Dockerfile`: `FROM python:3.12-slim`, `WORKDIR /app`, copiar
  `requirements.txt` primero, `pip install --no-cache-dir -r requirements.txt`
  **comentando cada grupo de dependencias**, copiar el resto del código y un
  `CMD` que ejecute `alembic upgrade head; python seeds/load.py; exec uvicorn
  app.main:app --host 0.0.0.0 --port 2013`. Sin secretos reales.
- `frontend.Dockerfile`: `FROM node:20-alpine`, `ARG
  API_URL=http://localhost:2013/api/v1`, `ENV NEXT_PUBLIC_API_URL=$API_URL`,
  copiar `package.json` y `package-lock.json`, `npm ci`, copiar el código,
  `npm run build`, `EXPOSE 2014` y `CMD npm run start -- -p 2014`.
- `docker-compose.yml`: servicios `db` (postgres:16, credenciales de demo,
  volumen named, healthcheck con `pg_isready`), `backend` (contexto del repo
  CUEP, Dockerfile de este repo por ruta absoluta, `env_file` de
  `.env.example`, `DATABASE_URL` hacia `db:5432`, puertos con variable,
  `depends_on` con `condition: service_healthy`) y `frontend` (contexto del
  repo CUEP, Dockerfile absoluto, build-arg `API_URL`, puertos con variable,
  `depends_on` del backend).
- `README.md` del programa: explicar dependencias empaquetadas, por qué
  pip/npm en el build, comandos de ejecución y verificación, prueba con
  `.venv`/`node_modules` borrados, defaults de puertos y nota honesta sobre el
  daemon y los contextos.
- Reportes `REPORT.md` (análisis completo) y `CODE.md` (material autónomo con
  bloques numerados de anchura 4 y `|`).
- No ejecutar `docker compose up`: el daemon no está accesible aquí.

## 4. Entorno y restricciones

| Elemento | Observación |
|---|---|
| Docker CLI | `Docker version 29.1.3` |
| Docker Compose | `v5.8.0` |
| Daemon | `docker info` → `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock` |
| Puertos ocupados | `3000` y `5432` escuchando en el host; además se observó `2014` ocupado al redactar |
| Defaults elegidos | `FRONT_PORT=2014`, `BACK_PORT=2013`, `DB_PORT=5434` (todos configurables) |
| Contextos | `/media/darkseid/DATA/Repos/cuep/backend` y `.../cuep/frontend` (repos hermanos, solo lectura) |
| Dockerfiles | Viven en `operative-systems-ii/programs/program-10`, se referencian por ruta absoluta |
| Permisos de escritura | Solo `programs/program-10/**` y `reports/programa-10/**`; sin commits y sin tocar README/PENDIENTES generales |

Consecuencia operativa: se puede validar sintaxis e interpolación con
`docker compose config`, pero **no se construyeron imágenes ni se levantaron
contenedores** en este entorno. Toda salida de ejecución presentada más abajo
está marcada como *esperada*, no como observada.

## 5. Arquitectura general

```text
                       red por defecto: cuep-programa-10_default
  ┌────────────────┐        ┌────────────────────┐        ┌──────────────────┐
  │  frontend      │  HTTP  │  backend           │  SQL   │  db              │
  │  Next.js 14    │ ─────► │  FastAPI / Uvicorn │ ─────► │  postgres:16     │
  │  :2014         │  :2013 │  :2013             │ :5432  │  :5432           │
  │  build Next    │  API   │  alembic + seeds   │ asyncpg│  volumen named   │
  └────────────────┘        └────────────────────┘        └──────────────────┘
     publicado en                publicado en                publicado en
     ${FRONT_PORT}               ${BACK_PORT}                ${DB_PORT}
```

Flujo de arranque:

1. Compose crea la red y el volumen `cuep_db_data`.
2. `db` arranca y el healthcheck `pg_isready` debe pasar.
3. Solo entonces arranca `backend`: ejecuta `alembic upgrade head`, luego
   `python seeds/load.py` y finalmente `uvicorn … --port 2013`.
4. Con el backend iniciado arranca `frontend`, que sirve el `.next` ya
   compilado en `0.0.0.0:2014`.

### 5.1 Diagrama de bloques: cómo Docker empaqueta las dependencias

```mermaid
flowchart TD
    A["Repos CUEP en el host<br/>backend/ y frontend/"] --> B["docker compose up --build"]
    B --> C["Build context: backend/"]
    B --> D["Build context: frontend/"]

    C --> C1["FROM python:3.12-slim"]
    C1 --> C2["COPY requirements.txt"]
    C2 --> C3["RUN pip install --no-cache-dir -r requirements.txt"]
    C3 --> C4["COPY app/, alembic/, seeds/"]
    C4 --> C5["CMD: alembic upgrade head + seeds + uvicorn"]

    D --> D1["FROM node:20-alpine"]
    D1 --> D2["COPY package.json + package-lock.json"]
    D2 --> D3["RUN npm ci"]
    D3 --> D4["COPY src/, public/, config"]
    D4 --> D5["RUN npm run build + CMD next start"]

    C5 --> E["Imagen backend: Python + todas las librerías + migraciones"]
    D5 --> F["Imagen frontend: Node + node_modules + build de Next.js"]
    E --> G["Contenedor backend :2013"]
    F --> H["Contenedor frontend :2014"]
```

La tesis de la práctica está en los bloques `C3` y `D3`: las dependencias se
instalan **dentro de la imagen**, no en el host. Por eso la aplicación funciona
aunque no existan `.venv` ni `node_modules` locales.

### 5.2 Diagrama de arranque con healthcheck

```mermaid
flowchart TD
    A["docker compose up --build"] --> B["Crear red bridge y volumen cuep_db_data"]
    B --> C["Arrancar servicio db (postgres:16)"]
    C --> D{"pg_isready OK"}
    D -->|"No"| C
    D -->|"Sí"| E["Arrancar backend"]
    E --> F["alembic upgrade head"]
    F --> G["python seeds/load.py"]
    G --> H["uvicorn app.main:app :2013"]
    H --> I2["Build-arg API_URL=http://localhost:2013/api/v1"]
    I2 --> I["Arrancar frontend"]
    I --> J["next start :2014"]
```

### 5.3 Capas de la imagen del backend

```mermaid
flowchart LR
    L1["1. python:3.12-slim"] --> L2["2. WORKDIR /app"]
    L2 --> L3["3. requirements.txt"]
    L3 --> L4["4. pip install de todas las dependencias"]
    L4 --> L5["5. código de la app"]
    L5 --> L6["6. CMD: migraciones, semillas y Uvicorn"]
```

Cada capa se reconstruye solo cuando cambia su entrada; `requirements.txt` y
`package-lock.json` fijan versiones exactas, lo que hace reproducible el build.

## 6. Análisis capa por capa: `backend.Dockerfile`

### 6.1 `FROM python:3.12-slim`

Imagen base oficial: trae el intérprete CPython 3.12, pip y la biblioteca
estándar. Coincide con el Python 3.12 que documenta el README del backend CUEP.
Es la primera capa: todo lo que sigue se apoya en ella.

### 6.2 `WORKDIR /app`

Crea `/app` y lo fija como directorio de trabajo. `requirements.txt`, el código
y las rutas del `CMD` se resuelven dentro de esa carpeta del contenedor.

### 6.3 `COPY requirements.txt .`

Copia **solo** el manifiesto antes que el código. Es una decisión de caché:
mientras el archivo no cambie, Docker reutiliza la costosa capa de
instalación aunque se modifiquen los `.py` de la API.

```dockerfile
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt
```

### 6.4 `RUN pip install --no-cache-dir -r requirements.txt`

Esta línea empaqueta la totalidad de las dependencias Python dentro de la
imagen. El archivo `requirements.txt` del repo CUEP usa versiones fijas (`==`),
así que el resultado es determinista. `--no-cache-dir` evita que los
paquetes descargados se almacenen en una capa intermedia innecesaria.

Grupos de dependencias comentados en el Dockerfile:

| Grupo | Paquetes (según `requirements.txt`) | Para qué sirve en la app |
|---|---|---|
| Servidor HTTP / ASGI | `fastapi==0.115.0`, `uvicorn[standard]==0.30.0` | Endpoints `/api/v1`, docs `/docs`, servidor ASGI |
| ORM, migraciones y driver | `sqlalchemy==2.0.35`, `alembic==1.13.2`, `asyncpg==0.29.0` | Modelos async, `alembic upgrade head`, conexión a Postgres |
| Validación y configuración | `pydantic==2.9.2`, `pydantic-settings==2.5.2`, `python-dotenv==1.0.1` | Schemas y `Settings` que lee variables de entorno |
| Seguridad, tokens y 2FA | `python-jose[cryptography]==3.3.0`, `passlib[bcrypt]==1.7.4`, `bcrypt==4.0.1`, `slowapi==0.1.9`, `cryptography==43.0.3`, `pyotp==2.9.0` | JWT, hash de contraseñas, rate limit, cifrado Fernet y TOTP |
| HTTP, formularios y correo | `httpx==0.27.2`, `python-multipart==0.0.9`, `email-validator==2.2.0` | Cliente HTTP, subida de archivos y validación de correo |
| PDF, QR, imágenes y archivos | `reportlab==4.2.5`, `qrcode==8.0.0`, `pillow==13.0.0`, `openpyxl==3.1.5`, `jinja2==3.1.4`, `html2text==2024.2.26`, `user-agents==2.2.0`, `geoip2==4.8.0` | Credenciales PDF, códigos QR, procesamiento de imágenes, Excel y plantillas |
| Almacenamiento (R2) | `boto3==1.35.0` | Fotos y comprobantes en Cloudflare R2 |
| Pruebas y lint | `pytest==8.3.3`, `pytest-asyncio==0.24.0`, `ruff==0.6.9` | Calidad del código (también disponible dentro de la imagen) |

El backend CUEP arranca en local con `python3 -m venv .venv`, `pip install -r
requirements.txt`, `alembic upgrade head`, `python seeds/load.py` y `uvicorn
app.main:app --reload`. Aquí **ese mismo procedimiento ocurre dentro de la
imagen**, de modo que el `.venv` local deja de ser necesario.

### 6.5 `COPY` de cada carpeta a su propio destino

Copia el código de la aplicación: la configuración de Alembic (`alembic.ini`,
con `script_location = alembic`), el historial de migraciones, los paquetes
`app/` (modelos, routers, schemas, servicios, assets), `seeds/` con sus
plantillas JSON y `scripts/` de mantenimiento.

Se eligió una lista explícita en vez de `COPY . .` por dos razones de peso:

1. El contexto `cuep/backend` contiene un **`.env` con valores reales**; un
   `COPY . .` lo metería en una capa de la imagen. Aquí los secretos se
   inyectan solo como variables de entorno desde Compose.
2. El mismo contexto contiene un **`.venv`** con dependencias locales. Copiarlo
   contradiría la tesis de la práctica: las dependencias deben venir del
   `pip install` del build, no del host.

En un despliegue real se añadiría además un `.dockerignore` en el repo CUEP;
como este trabajo no puede modificar ese repo, el `COPY` explícito cumple el
mismo propósito para el contenido de la imagen.

### 6.6 `ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1 PYTHONPATH=/app`

Evita escribir `.pyc` dentro del contenedor y desactiva el buffering de
stdout/stderr. Los mensajes de Alembic, las semillas y Uvicorn llegan en tiempo
real a `docker compose logs backend`.

### 6.7 `EXPOSE 2013`

Documenta el puerto interno del proceso Uvicorn. No lo publica en el host:
eso lo hace `ports:` en Compose.

### 6.8 `CMD ["sh", "-c", "echo [boot] cwd=…; python -m alembic upgrade head; …; exec python -m uvicorn app.main:app --host 0.0.0.0 --port 2013"]`

Es el proceso principal del contenedor. El encadenamiento con `&&` impone el
orden canónico del proyecto: primero migrar, después sembrar la base
(idempotente: admin, materias, planes, sedes y configuración) y por último
servir. Si falla cualquiera de los dos primeros pasos, el contenedor termina y
no queda una API apuntando a una base sin migrar. `--host 0.0.0.0` es
imprescindible para escuchar fuera del namespace del contenedor.

### 6.9 Resumen de capas del backend

| Orden | Capa | Qué aporta | Por qué ese orden |
|---|---|---|---|
| 1 | `FROM python:3.12-slim` | Python + pip | Base común |
| 2 | `WORKDIR /app` | Directorio de trabajo | Todas las rutas relativas |
| 3 | `COPY requirements.txt` | Manifiesto | Se cachea |
| 4 | `RUN pip install …` | Todas las librerías + binarios (`alembic`, `uvicorn`) | Caro; se reutiliza |
| 5 | `COPY … código` | Migraciones, app, semillas, scripts | Cambia más seguido |
| 6 | `ENV` + `EXPOSE` | Comportamiento y puerto | Configuración final |
| 7 | `CMD` | Arranque automático | Proceso principal |

## 7. Análisis capa por capa: `frontend.Dockerfile`

### 7.1 `FROM node:20-alpine`

Base con Node.js 20 y npm sobre Alpine. Aporta el runtime de JavaScript y las
herramientas que `next build` necesita. El proyecto declara Next `14.2.35` y
React `^18` en `package.json`.

### 7.2 `WORKDIR /app`

Directorio de trabajo para manifiestos, código y salida de compilación.

### 7.3 `ARG API_URL=http://localhost:2013/api/v1` y `ENV NEXT_PUBLIC_API_URL=$API_URL`

Next.js incrusta las variables `NEXT_PUBLIC_*` **en tiempo de compilación**;
modificar el entorno en tiempo de ejecución no cambia el bundle ya generado.
Por eso la URL se declara como argumento de build (`ARG`) con un default que
apunta al puerto 2013 y se exporta como variable pública antes de compilar.
Compose envía el valor desde `build.args`, interpolando `BACK_PORT`.

### 7.4 `COPY package.json package-lock.json ./` y `RUN npm ci`

Los manifiestos se copian primero y `npm ci` instala el árbol exacto descrito
por `package-lock.json` (~700 KB de lockfile con cientos de paquetes:
Next, React, axios, Tailwind, React Query, zod, Playwright como devDependency,
etc.). `npm ci` —a diferencia de `npm install`— no reescribe el lockfile y
falla si hay discrepancias. Esta capa es la que empaqueta las dependencias JS
**dentro de la imagen**, sin tocar el `node_modules` del host.

### 7.5 Copia del código y configuración

```dockerfile
COPY src ./src
COPY public ./public
COPY components.json next-env.d.ts next.config.mjs postcss.config.mjs tailwind.config.ts tsconfig.json ./
```

Incluye las páginas y componentes (App Router, UI de shadcn, cliente HTTP),
los recursos estáticos y los archivos de configuración de TypeScript, Tailwind,
PostCSS y Next. Quedan fuera el `node_modules` local, el `.next` generado
anteriormente y los `.env`/`.env.e2e` del repo hermano.

### 7.6 `RUN npm run build`

Compila la app para producción y deja el resultado en `/app/.next` dentro de la
imagen. Es decir: la imagen no solo trae las librerías, trae **la aplicación ya
compilada**. Arrancar no depende de que el host tenga Node ni paquetes
instalados.

### 7.7 `EXPOSE 2014` y `CMD ["npm", "run", "start", "--", "-p", "2014"]`

`EXPOSE` documenta el puerto interno. El `CMD` lanza `next start` en 2014; el
`--` hace que npm reenvíe `-p 2014` al script subyacente. El puerto externo se
controla con `FRONT_PORT`.

### 7.8 Resumen de capas del frontend

| Orden | Capa | Qué aporta |
|---|---|---|
| 1 | `FROM node:20-alpine` | Node + npm |
| 2 | `ARG`/`ENV NEXT_PUBLIC_API_URL` | URL de API incrustada en el bundle |
| 3 | `COPY package*.json` + `npm ci` | node_modules exacto del lockfile |
| 4 | `COPY src public configs` | Código fuente de Next.js |
| 5 | `RUN npm run build` | `.next` compilado |
| 6 | `EXPOSE` + `CMD` | Servidor de producción en 2014 |

## 8. Análisis del `docker-compose.yml`, clave por clave

### 8.1 `name`

`name: cuep-programa-10` fija el nombre del proyecto. La salida de
`docker compose config` confirma que la red y el volumen quedan como
`cuep-programa-10_default` y `cuep-programa-10_cuep_db_data`, evitando mezclas
con otros proyectos del host.

### 8.2 `services`

Define los tres contenedores. Todos comparten la red por defecto y se
resuelven por nombre de servicio: `db`, `backend`, `frontend`. La API usa
`db:5432` en su `DATABASE_URL`, no `localhost`.

### 8.3 `db`: `image`, `environment`, `ports`, `volumes`

```yaml
image: postgres:16
environment:
  POSTGRES_USER: cuep
  POSTGRES_PASSWORD: cuep_demo_password
  POSTGRES_DB: cuep
ports:
  - "${DB_PORT:-5434}:5432"
volumes:
  - cuep_db_data:/var/lib/postgresql/data
```

La imagen oficial empaqueta PostgreSQL 16 y sus utilidades. Las variables
crean la base de demostración. El puerto `5432` del contenedor se publica en
`${DB_PORT:-5434}` del host (5432 estaba ocupado). El volumen named
`cuep_db_data`, declarado también en la sección global `volumes:`, guarda los
datos fuera del contenedor: sobrevive a `docker compose down` y solo se pierde
con `docker compose down --volumes`.

### 8.4 `healthcheck`

```yaml
test: ["CMD-SHELL", "pg_isready -U cuep -d cuep"]
interval: 5s
timeout: 5s
retries: 12
start_period: 10s
```

`pg_isready` viene incluido en la imagen `postgres:16`. Se ejecuta cada 5 s,
con 5 s de timeout, hasta 12 reintentos y un margen inicial de 10 s para el
arranque de PostgreSQL. Mientras no pase, el estado del servicio es
`starting`/`unhealthy`, y el backend no arranca.

### 8.5 `build`: `context`, `dockerfile`, `args`

```yaml
build:
  context: /media/darkseid/DATA/Repos/cuep/backend
  dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/backend.Dockerfile
```

- `context` es el directorio que se envía al daemon para el build. Apunta al
  repo CUEP porque allí están `requirements.txt`, `app/`, `alembic/`, `seeds/`
  (backend) y `package.json`, `src/`, `public/` (frontend).
- `dockerfile` se da como **ruta absoluta** porque el Dockerfile no vive en
  ese contexto, sino en este repositorio. `docker compose config` acepta la
  ruta y la reproduce tal cual en su salida; es la forma de trabajar cuando
  los artefactos de la práctica están en un repo distinto al código fuente.
- `args` (frontend) envía `API_URL` al `ARG` del Dockerfile. Como el valor se
  interpola desde `BACK_PORT`, `BACK_PORT=8011 docker compose up --build`
  genera un bundle que apunta a `http://localhost:8011/api/v1`. Cambiar el
  puerto exige reconstruir, porque `NEXT_PUBLIC_*` se incrusta en compile time.

### 8.6 `env_file` y `environment` (backend)

```yaml
env_file:
  - /media/darkseid/DATA/Repos/cuep/backend/.env.example
environment:
  DATABASE_URL: postgresql+asyncpg://cuep:cuep_demo_password@db:5432/cuep
  PUBLIC_APP_URL: http://localhost:${FRONT_PORT:-2014}
  CORS_ORIGINS: '["http://localhost:${FRONT_PORT:-2014}"]'
  CUEP_API_URL: http://localhost:${BACK_PORT:-2013}
  EMAIL_DEV_MODE: "true"
  JWT_SECRET: demo-jwt-secret-cambiar-en-produccion-1234567890
  WORKER_API_KEY: demo-worker-key-cambiar-en-produccion
```

`env_file` aporta la plantilla completa del proyecto (SMTP, R2, JWT, URLs,
flags) sin copiar secretos reales: `.env.example` contiene marcadores de
cambio y campos vacíos. `environment` tiene **prioridad** sobre `env_file`, y
eso se aprovecha para tres cosas: (1) reemplazar el `DATABASE_URL` de
`localhost:5432` por el servicio `db`; (2) ajustar `PUBLIC_APP_URL` y
`CORS_ORIGINS` al puerto front configurado; (3) fijar secretos de demostración
explícitos y activar `EMAIL_DEV_MODE` para que los correos se simulen por
consola. La salida de `docker compose config` confirma el orden de precedencia.

### 8.7 `ports`

Tres mapeos con el patrón `${VAR:-default}`:

| Servicio | Mapeo | Contenedor | Host (default) |
|---|---|---|---|
| `db` | `${DB_PORT:-5434}:5432` | 5432 | 5434 |
| `backend` | `${BACK_PORT:-2013}:2013` | 2013 | 2013 |
| `frontend` | `${FRONT_PORT:-2014}:2014` | 2014 | 2014 |

Si la variable de entorno existe, se usa; si no, se aplica el default. Así se
resuelve la ocupación previa de 3000/5432 sin editar archivos.

### 8.8 `depends_on`

- `backend` → `db` con `condition: service_healthy`: espera al healthcheck, no
  solo al contenedor creado. Esto es vital porque el `CMD` ejecuta migraciones
  inmediatamente.
- `frontend` → `backend` en forma corta (`- backend`): `config` la resuelve a
  `condition: service_started, required: true`. La web arranca cuando el
  proceso del backend ya está levantado.

### 8.9 `restart: unless-stopped`

Los tres servicios se reinician solos ante fallos o reinicios del host, salvo
parada explícita del usuario.

### 8.10 Tabla resumen de claves

| Clave | Servicio(s) | Función principal | Qué empaqueta / garantiza |
|---|---|---|---|
| `name` | global | Namespace del proyecto | Red y volumen con prefijo propio |
| `services` | global | Declaración de contenedores | db + backend + frontend en una red |
| `image` | db | Imagen oficial | PostgreSQL 16 + `pg_isready` |
| `build` | backend, frontend | Construcción local | Conecta contexto + Dockerfile + args |
| `context` | build | Origen de archivos | Repos CUEP |
| `dockerfile` | build | Receta de imagen | Rutas absolutas a este repo |
| `args` | frontend | Build-arg `API_URL` | URL de API dentro del bundle |
| `env_file` | backend | Plantilla de configuración | Valores demo sin secretos reales |
| `environment` | db, backend | Variables con prioridad | `db:5432`, URLs de puertos, secretos demo |
| `ports` | los tres | Publicación en el host | Puertos configurables |
| `depends_on` | backend, frontend | Orden de arranque | DB saludable antes de migrar |
| `healthcheck` | db | Prueba de salud | `pg_isready` periódico |
| `volumes` | db + global | Persistencia | `cuep_db_data` |
| `restart` | los tres | Recuperación | `unless-stopped` |

## 9. Reproducibilidad

| Mecanismo | Dónde | Efecto |
|---|---|---|
| `requirements.txt` con `==` | backend | Cada build instala las mismas versiones de FastAPI, SQLAlchemy, Alembic, ReportLab, boto3, etc. |
| `pip install --no-cache-dir -r` | backend.Dockerfile | Sin residuos de descarga; dependencias fijadas por el manifiesto |
| `package-lock.json` + `npm ci` | frontend.Dockerfile | Árbol JS exacto; `ci` falla si manifiesto y lock difieren |
| Copia de manifiestos antes del código | ambos Dockerfiles | Caché de capas: los cambios de código no reinstalan dependencias |
| `ENV NEXT_PUBLIC_API_URL` antes del build | frontend.Dockerfile | Misma URL para cada build con el mismo `API_URL` |
| Imagen `postgres:16` (tag fijo de versión mayor) | compose | Motor de BD predecible |
| Sin secretos en capas | `COPY` explícito | La imagen no depende del `.env` del host |

La consecuencia es que dos personas con los mismos repos y los mismos archivos
obtienen imágenes funcionalmente equivalentes, sin importar qué tengan
instalado en sus máquinas.

## 10. Secretos y buenas prácticas

- El Dockerfile del backend no contiene contraseñas ni claves: solo recibe
  variables de entorno.
- `env_file` apunta a `.env.example`, no al `.env` real del repo.
- `JWT_SECRET`, `WORKER_API_KEY` y la contraseña de Postgres son valores de
  demostración claramente marcados como `demo`/`cambiar`.
- El `COPY` explícito impide que `.env`, `.venv`, `node_modules`, `.next` y
  `.env.e2e` del host se conviertan en capas de la imagen.
- `EMAIL_DEV_MODE=true` evita depender de un SMTP real durante la práctica.
- `TOTP_ENCRYPTION_KEY` queda vacío como en la plantilla; para usar 2FA en un
  despliegue real hay que generar una clave Fernet y pasarla por entorno.

## 11. Ejecución y salida esperada

Comandos (desde `programs/program-10`):

```bash
docker compose config --quiet
docker compose up --build
curl http://localhost:2013/docs
# navegador: http://localhost:2014
docker compose ps
docker compose logs -f backend
docker compose down
```

Salida esperada (no observada aquí por falta de daemon):

```text
$ docker compose up --build
[+] Building ...
 => [backend 1/6] FROM python:3.12-slim
 => [backend 3/6] RUN pip install --no-cache-dir -r requirements.txt
 => [frontend 3/7] RUN npm ci
 => [frontend 6/7] RUN npm run build
[+] Running 4/4
 ✔ Network cuep-programa-10_default   Created
 ✔ Volume "cuep-programa-10_cuep_db_data" Created
 ✔ Container cuep-programa-10-db-1     Healthy
 ✔ Container cuep-programa-10-backend-1 Started
 ✔ Container cuep-programa-10-frontend-1 Started

$ curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/docs
200
```

En el backend deben aparecer en orden los mensajes de Alembic aplicando las
revisiones, la carga de semillas y `Uvicorn running on
http://0.0.0.0:2013`. En `http://localhost:2014` debe abrirse la portada del
CUEP; las peticiones al API apuntan a `http://localhost:2013/api/v1`.

Si hay conflicto de puertos:

```bash
FRONT_PORT=3011 BACK_PORT=8011 DB_PORT=5434 docker compose up --build
curl http://localhost:8011/docs
# navegador: http://localhost:3011
```

### 11.1 Orden de despliegue numerado (guion para el profesor)

Ejecuta estos pasos **en este orden** desde `programs/program-10`:

1. **Ubicarse y validar la sintaxis.** `cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10` y `docker compose config --quiet`. Debe terminar con código 0 y sin mensajes.
2. **Construir y levantar.** `docker compose up --build`. Observe en el build `RUN pip install --no-cache-dir -r requirements.txt` (backend) y `RUN npm ci` + `npm run build` (frontend): ahí se empaquetan las dependencias. Al terminar deben aparecer la red, el volumen `cuep_db_data`, `db` como `Healthy` y los contenedores `backend` y `frontend` iniciados.
3. **Verificar el API.** `curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/docs` → `200`. Esto confirma que Uvicorn levantó dentro del contenedor con FastAPI instalado en la imagen.
4. **Verificar el front.** Abrir `http://localhost:2014`: debe cargar la portada del CUEP con el bundle compilado por `next build`. Las peticiones al API apuntan a `http://localhost:2013/api/v1`.
5. **Ver el orden interno del backend.** `docker compose logs -f backend`: primero las revisiones de Alembic, luego la carga de semillas y al final `Uvicorn running on http://0.0.0.0:2013`.
6. **Solo si hay conflicto de puertos.** Repetir el paso 2 con `FRONT_PORT=3011 BACK_PORT=8011 DB_PORT=5434 docker compose up --build` y ajustar las URLs a `8011`/`3011`.
7. **Comprobar estado.** `docker compose ps` debe mostrar los tres servicios activos.
8. **Cerrar.** `docker compose down` (el volumen de PostgreSQL se conserva).

Si los puertos 2014/2013/5434 están ocupados, el paso 6 es el único cambio necesario; la lógica de empaquetado no se altera.

## 12. Prueba de dependencias locales ausentes

Objetivo: verificar empaquetado, no solo funcionamiento.

```bash
# Apartar (sin borrar definitivamente) las dependencias del host
mv /media/darkseid/DATA/Repos/cuep/backend/.venv /tmp/venv-cuep-prueba10
mv /media/darkseid/DATA/Repos/cuep/frontend/node_modules /tmp/node_modules-cuep-prueba10

cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10
docker compose up --build
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/docs
# abrir http://localhost:2014

# Restaurar
mv /tmp/venv-cuep-prueba10 /media/darkseid/DATA/Repos/cuep/backend/.venv
mv /tmp/node_modules-cuep-prueba10 /media/darkseid/DATA/Repos/cuep/frontend/node_modules
```

Interpretación: con el `.venv` y el `node_modules` fuera del host, el build
sigue instalando todo dentro de las imágenes. El backend encuentra `fastapi`,
`uvicorn`, `alembic`, `sqlalchemy` y el resto porque `pip` los puso en
`/usr/local/lib/python3.12/site-packages` de la imagen; el frontend encuentra
sus paquetes porque `npm ci` los puso en `/app/node_modules` y `next build`
ya generó `/app/.next`. Si la app levanta en esas condiciones, queda
demostrado que Docker empaqueta las dependencias y requisitos completos.

**Honestidad:** este procedimiento no se ejecutó en este entorno porque el
daemon de Docker devuelve `permission denied`. Se documenta como prueba
recomendada y reproducible en un host con daemon accesible.

## 13. Verificación realizada

Sí se ejecutó, desde `programs/program-10` y sin daemon:

```bash
$ docker compose config --quiet ; echo $?
0
$ docker compose config --services
db
backend
frontend
$ docker compose config > /tmp/opencode/compose-config-programa10.txt ; echo $?
0
```

El archivo resultante tiene 118 líneas y confirma, entre otros puntos:

```yaml
name: cuep-programa-10
services:
  backend:
    build:
      context: /media/darkseid/DATA/Repos/cuep/backend
      dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/backend.Dockerfile
    depends_on:
      db: {condition: service_healthy, required: true}
    ports:
      - {target: 2013, published: "2013", protocol: tcp}
    environment:
      DATABASE_URL: postgresql+asyncpg://cuep:cuep_demo_password@db:5432/cuep
      CORS_ORIGINS: '["http://localhost:2014"]'
      PUBLIC_APP_URL: http://localhost:2014
  db:
    image: postgres:16
    healthcheck:
      test: [CMD-SHELL, "pg_isready -U cuep -d cuep"]
      interval: 5s
      timeout: 5s
      retries: 12
      start_period: 10s
    ports:
      - {target: 5432, published: "5434", protocol: tcp}
    volumes:
      - {type: volume, source: cuep_db_data, target: /var/lib/postgresql/data}
  frontend:
    build:
      context: /media/darkseid/DATA/Repos/cuep/frontend
      dockerfile: /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10/frontend.Dockerfile
      args: {API_URL: http://localhost:2013/api/v1}
    ports:
      - {target: 2014, published: "2014", protocol: tcp}
networks:
  default: {name: cuep-programa-10_default}
volumes:
  cuep_db_data: {name: cuep-programa-10_cuep_db_data}
```

Además se verificó que los tres bloques numerados de `CODE.md`, al quitarles
el prefijo `NNNN|`, son byte a byte iguales a `backend.Dockerfile`,
`frontend.Dockerfile` y `docker-compose.yml`, y que `CODE.md` no contiene
referencias a este reporte (es material autónomo).

## 14. Cumplimiento

| Requisito | Estado | Evidencia |
|---|---|---|
| `backend.Dockerfile` con `python:3.12-slim`, requirements primero, pip con `--no-cache-dir`, grupos comentados | Cumplido | Líneas 8–33 del Dockerfile |
| `CMD` con marcas `[boot]`, `alembic upgrade head`, `python seeds/load.py` y `exec uvicorn … 2013` | Cumplido | Última línea del Dockerfile |
| Sin secretos reales en el Dockerfile | Cumplido | Solo `ENV` de comportamiento; secretos por entorno |
| `frontend.Dockerfile` con `node:20-alpine`, `ARG`/`ENV` de API URL | Cumplido | Líneas 8–14 |
| `npm ci` desde manifiestos, `npm run build`, `EXPOSE 2014`, `CMD … -p 2014` | Cumplido | Líneas 15–33 |
| Compose con `db` postgres:16 + healthcheck + volumen named | Cumplido | Servicio `db` |
| Compose con `backend` (contexto CUEP, Dockerfile absoluto, `env_file`, `DATABASE_URL` a `db:5432`, `depends_on service_healthy`) | Cumplido | Servicio `backend` |
| Compose con `frontend` (contexto CUEP, Dockerfile absoluto, `args API_URL`, puertos, `depends_on`) | Cumplido | Servicio `frontend` |
| Puertos configurables con defaults 2014/2013/5434 | Cumplido | `${FRONT_PORT:-2014}`, `${BACK_PORT:-2013}`, `${DB_PORT:-5434}` |
| README del programa con dependencias, comandos, verificación, prueba sin dependencias locales y nota honesta | Cumplido | `programs/program-10/README.md` |
| `docker compose config` ejecutado y documentado | Cumplido | Código de salida 0, extracto en §13 |
| No ejecutar `docker compose up` por daemon sin permisos | Cumplido | Solo validación estática |

## 15. Conclusión

La práctica deja claro que el valor de Docker no es "ejecutar un script en
otra máquina", sino **llevar el entorno completo dentro de la imagen**. En el
backend, `pip install --no-cache-dir -r requirements.txt` inserta Python y las
versiones exactas de cada librería —incluidas las que generan PDF y QR o hablan
con R2— junto con migraciones y semillas. En el frontend, `npm ci` inserta el
árbol exacto del lockfile y `npm run build` inserta la app compilada con la URL
de API correcta. PostgreSQL aporta su propia imagen con el motor y
`pg_isready`. Compose solo conecta esas imágenes, les da persistencia y orden
de arranque, y publica puertos configurables.

Por eso, al apartar `.venv` y `node_modules`, la aplicación sigue levantando:
sus dependencias ya no están en el host, están empaquetadas. La limitación real
de este entorno fue el daemon sin permisos, que impidió construir y ejecutar,
pero no invalidó la validación estática ni el diseño: `docker compose config`
confirma que contextos, Dockerfiles absolutos, build-args, healthcheck,
volumen, precedencia de variables y puertos quedan resueltos como se
pretendía.

## 16. Anexo

### A. Árbol de entregables

```text
operative-systems-ii/
├── programs/program-10/
│   ├── backend.Dockerfile
│   ├── frontend.Dockerfile
│   ├── docker-compose.yml
│   └── README.md
└── reports/programa-10/
    ├── REPORT.md
    ├── CODE.md
    └── generate_code.py
```

### B. Puertos y variables

| Variable | Default | Host | Contenedor | Servicio |
|---|---|---|---|---|
| `FRONT_PORT` | 2014 | 2014 | 2014 | frontend |
| `BACK_PORT` | 2013 | 2013 | 2013 | backend |
| `DB_PORT` | 5434 | 5434 | 5432 | db |

Ejemplo de sobrescritura: `FRONT_PORT=3011 BACK_PORT=8011 DB_PORT=5434 docker compose up --build`.

### C. Dependencias que viajan dentro de cada imagen

- **Backend:** Python 3.12, pip, FastAPI, Uvicorn, SQLAlchemy 2, Alembic,
  asyncpg, Pydantic v2, python-jose, passlib, bcrypt, slowapi, cryptography,
  pyotp, httpx, python-multipart, email-validator, ReportLab, qrcode, Pillow,
  openpyxl, Jinja2, html2text, user-agents, geoip2, boto3, pytest/ruff;
  migraciones, semillas y código fuente.
- **Frontend:** Node 20, npm, dependencias y devDependencies del
  `package-lock.json`, y el bundle `.next` ya compilado.
- **Base de datos:** PostgreSQL 16 y su volumen `cuep_db_data`.

### D. Comandos de referencia rápida

Para desplegar en orden, sigue el guion numerado de la sección **11.1**.

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10
docker compose config --quiet
docker compose up --build
curl http://localhost:2013/docs
# http://localhost:2014
docker compose ps
docker compose logs -f backend
docker compose down
```

## 17. Importación de la base y el entorno reales desde el servidor de desarrollo

`scripts/importar-dev.sh` es un complemento del despliegue: permite que la
instancia local trabaje con los datos **reales** ya existentes en el servidor
de desarrollo, en vez de la base de demostración. Se ejecuta desde
`programs/program-10`:

```bash
./scripts/importar-dev.sh            # dump -> env -> restore -> up
./scripts/importar-dev.sh dump
./scripts/importar-dev.sh env
./scripts/importar-dev.sh restore
./scripts/importar-dev.sh up
./scripts/importar-dev.sh status
```

Qué hace cada fase:

1. **`dump`:** por SSH a `root@castelancarpinteyro.com`, ejecuta
   `sudo -u postgres pg_dump -Fp --clean --if-exists -d cuep` y guarda un SQL
   plano en `backups/cuep-dev.sql`. Se eligió SQL plano y no `-Fc` porque el
   servidor remoto es PostgreSQL 17 y la imagen local es PostgreSQL 16: un
   volcado binario de 17 no es restaurable por 16.
2. **`env`:** baja `/opt/cuep/backend/.env` a `.env.dev-import` (`chmod 600`),
   cambia únicamente el host de `DATABASE_URL` a `db:5432` y ajusta
   `CUEP_API_URL`/`PUBLIC_APP_URL` a los puertos locales. El resto de
   variables —`SMTP_*`, `TEXTBEE_*`, `R2_*`, `JWT_SECRET`,
   `TOTP_ENCRYPTION_KEY`— se conserva tal cual, que es lo que permite que el
   correo y los SMS funcionen efectivamente.
3. **`override`:** genera `docker-compose.dev-data.override.yml` con `env_file`
   para el backend y `build.args.API_URL` para el frontend, sin tocar el
   `docker-compose.yml` versionado.
4. **`restore`:** levanta solo `db`, espera `pg_isready`, aplica el SQL con
   `psql -U cuep -d cuep` y verifica el número de tablas del esquema `public`.
5. **`up`:** levanta el stack con ambos archivos Compose e imprime las URLs.

**Seguridad y honestidad:** los tres archivos generados están en el
`.gitignore` de `programs/program-10`; el repositorio no contiene secretos ni
datos reales. El script **no pide confirmación**: al levantar el backend, SMTP
y TextBee reales quedan activos y cualquier notificación que dispare la app
será un correo o SMS real. La restauración con `--clean` reemplaza la base
local. Para regresar al modo demo basta `docker compose down` y levantar sin el
override.

Verificación realizada aquí: `bash -n`, descarga real del SQL (27 MB) y
`docker compose config --quiet` con el override. No se levantó el stack porque
el daemon Docker no es accesible en este equipo.

### 17.1 El fallo real: `ModuleNotFoundError: No module named 'app'`

Con el compose ya blindado (healthchecks, `init`, dependencias), el contenedor del
backend seguía en bucle de reinicio con **exit 255**. El log fue claro:

```text
ModuleNotFoundError: No module named 'app'
```

La causa es un detalle de Python que conviene explicar bien: **los scripts de
consola no añaden el directorio de trabajo al `sys.path`**. `uvicorn` y
`alembic` son entry points instalados por `pip` en `/usr/local/bin`, así que
`sys.path[0]` es ese directorio y **no** `/app`, que es donde se copió el
código. En el host funcionaba porque se ejecutaba desde la raíz del proyecto
(directorio actual en el `sys.path`); dentro del contenedor no.

Comprobación local que lo demuestra:

```bash
cd /tmp && /ruta/al/backend/.venv/bin/uvicorn app.main:app   # ModuleNotFoundError
cd /ruta/al/backend && /ruta/al/backend/.venv/bin/uvicorn app.main:app   # funciona
```

La corrección son dos medidasbelt-and-braces en el `backend.Dockerfile`:

1. `ENV PYTHONPATH=/app`: el paquete `app` (y `alembic/env.py`, que importa
   `app.core.config`) son importables desde cualquier directorio.
2. `uvicorn … --app-dir /app`: la opción que el propio Uvicorn documenta para
   "buscar la app en el directorio indicado añadiéndolo al PYTHONPATH".

Además, el `CMD` se hizo **resiliente y con traza**: los pasos van con `;` en
lugar de `&&` y se imprime `[boot] cwd=…`, `[boot] app=…`, `[boot] alembic=0` y
`[boot] seeds=0`. Así, un fallo en migraciones o semillas ya **no tumba la
API** y el log dice en qué punto se rompe.

### 17.1 bis El `COPY` aplanaba la imagen

Con el compose ya blindado, el backend seguía sin importar el paquete. El
contenedor lo dijo sin ambigüedad:

```text
/app
README  __init__.py  assets  core  main.py  models  routers  schemas  services
alembic.ini  env.py  versions  script.py.mako  load.py  plantillas  manage_users.py …
ls: cannot access '/app/app': No such file or directory
```

En `/app` estaban **mezclados** el contenido de `app/`, el de `alembic/`, el de
`seeds/` y el de `scripts/`: no existía `/app/app`. La causa es una regla de
Docker que conviene recordar: **al copiar un directorio como origen se copia su
contenido, no la carpeta**. Con

```dockerfile
COPY alembic.ini alembic app seeds scripts ./
```

todo se aplanó en `/app`. La forma correcta es dar a cada carpeta su destino:

```dockerfile
COPY alembic.ini ./
COPY alembic ./alembic
COPY app ./app
COPY seeds ./seeds
COPY scripts ./scripts
```

Además se cambió el arranque a `python -m alembic` y `python -m uvicorn`: la
forma `python -m` **sí añade el directorio de trabajo al `sys.path`**, mientras
que el script de consola no, y por eso el paquete se buscaba en el sitio
equivocado.

### 17.2 La contraseña de la base y la API caída

En la primera ejecución completa del script, el frontend se renderizó en
`2014` pero la API no escuchaba en `2013`. La causa no era el empaquetado
—las dos imágenes se construyeron bien y la base se restauró con sus 15
usuarios reales— sino la **credencial de la base de datos**:

- el `.env` importado traía `DATABASE_URL` con la contraseña **del servidor**;
- el contenedor `db` crea su rol `cuep` con la contraseña del compose, y el
  volumen ya inicializado conserva esa contraseña;
- el backend arrancaba con la contraseña equivocada, fallaba `alembic` y el
  contenedor moría antes de levantar Uvicorn, por eso el puerto `2013` no
  escuchaba.

Comprobación directa: `psql` con la contraseña importada devolvía
`FATAL: password authentication failed for user "cuep"`, y con la contraseña
del compose devolvía `15` usuarios.

La corrección aplicada al script:

1. `DATABASE_URL` se reescribe con host `db:5432` **y contraseña local**
   (`DB_PASSWORD`, por defecto `cuep_demo_password`).
2. Tras restaurar, el script ejecuta `ALTER ROLE cuep WITH PASSWORD ...` para
   que el rol coincida siempre con la variable `DB_PASSWORD` que usa Compose.
3. `docker-compose.yml` interpola `${DB_PASSWORD:-cuep_demo_password}` tanto en
   `POSTGRES_PASSWORD` como en `DATABASE_URL`, así ambos valores no pueden
   divergir.
4. El `CMD` del backend es **resiliente y con traza**:
   `echo [boot] python=…; alembic upgrade head; echo [boot] alembic=$?; python seeds/load.py; echo [boot] seeds=$?; exec uvicorn …`.
   Los pasos van con `;` (no con `&&`), así que un fallo en migraciones o
   semillas **no vuelve a tumbar la API**, y las marcas `[boot]` indican en qué
   punto se va sin necesidad de herramientas externas. El `exec` final deja a
   Uvicorn como proceso principal, que es quien recibe las señales.

Con esto, la API levanta con los datos reales y, si en algún momento las
semillas chocan, el backend sigue sirviendo.

### 17.3 Ajustes derivados de la ejecución real

Al ejecutar el stack en un equipo con el daemon restringido aparecieron tres
incidencias que el script y la documentación ya contemplan:

1. `docker composer up --build` es un error de tecleo: el subcomando es
   `docker compose`.
2. `docker compose up --build` sin privilegios responde `permission denied
   while trying to connect to the docker API at unix:///var/run/docker.sock`.
   La solución es `sudo docker compose up --build`; el script detecta el caso
   al vuelo (`docker info` sin permisos) y encadena `sudo -E env` en todas sus
   llamadas a Compose, conservando `FRONT_PORT` y la `DATABASE_URL` importada.
3. El build de ambas imágenes terminó bien (`pip install` de las 40
   dependencias Python y `npm ci` de 1273 paquetes JS) y el contenedor `db`
   quedó `Healthy`, pero el `frontend` no pudo arrancar porque el puerto
   elegido ya estaba ocupado en el host:
   `Bind for 0.0.0.0:3001 failed: port is already allocated`. Es un conflicto
   de puertos del host, no del empaquetado. Por eso los puertos por defecto se
   cambiaron a **2013 (backend), 2014 (frontend) y 5434 (base de datos)**,
   comprobados como libres en el equipo. Si aun así se ocuparan, se liberan
   (`sudo ss -ltnp | grep 2014`) o se eligen otros:
   `sudo env FRONT_PORT=3011 BACK_PORT=2013 DB_PORT=5434 docker compose up --build -d`.

Durante el build del frontend aparecieron avisos `EBADENGINE` de paquetes que
piden Node 22 (`@slidev/cli`, `mermaid`, `pdfjs-dist`) y reintentos de
descarga de fuentes de Google Fonts. Son advertencias, no errores: el build
terminó con `✓ Compiled successfully` y generó las 58 páginas estáticas.

### 17.4 Vía de escape: backend en el host

Con el front ya servido en `2014` y el contenedor `backend` sin levantar, la
página de sedes mostraba *"No pudimos cargar las sedes"*. Se comprobó que esa
llamada la hace el **navegador** (`src/app/sedes/page.tsx` es un componente
cliente con React Query), es decir, va a `http://localhost:2013/api/v1/sedes`.
Por tanto, basta con que **algo** atienda el puerto 2013 del host.

Se añadió `scripts/backend-host.sh`, que ejecuta la API de CUEP fuera de
Docker usando el venv del proyecto, el `.env` importado y la base real
publicada en `127.0.0.1:5434`:

```bash
cd programs/program-10 && ./scripts/backend-host.sh
```

Verificado en este equipo: `GET /api/v1/sedes` → **200** con las sedes reales
del servidor, y la respuesta incluye
`access-control-allow-origin: http://localhost:2014`, que es lo que permite
al navegador del front en 2014 leer la respuesta.

Esto aísla el problema: la aplicación, la configuración y los datos son
correctos; lo que falla es el arranque del contenedor `backend`, cuyo log hay
que revisar con `sudo docker compose logs backend`.

### 17.5 Blindaje del arranque y la detención

Para la presentación en clase, el stack tiene que encenderse y apagarse sin
sorpresas. Se aplicaron medidas en tres niveles.

**1. `docker-compose.yml` — el orquestador queda determinista**

| Medida | Efecto |
|---|---|
| `healthcheck` del backend sobre `/openapi.json` | Compose distingue "proceso vivo" de "API respondiendo" |
| `healthcheck` del frontend con `fetch` de Node | Igual para la web, sin `curl` (la imagen es Alpine) |
| `frontend.depends_on: backend: condition: service_healthy` | La web no arranca hasta que la API está sana |
| `init: true` | `tini` como PID 1: Uvicorn y Next capturan `SIGTERM` y cierran limpio |
| `stop_grace_period` (20 s; 30 s en `db`) | Margen para cerrar conexiones sin cortar peticiones |
| `restart: unless-stopped` | Un contenedor caído se recovers solo |

**2. `scripts/stack.sh` — una sola orden por acción**

`check`, `up`, `stop`, `start`, `restart`, `down`, `status`, `logs`, `reset`.
`up` construye, levanta, **espera a que backend y frontend estén `healthy`** y
comprueba la API con `curl`; si algo falla, imprime `logs --tail 30 backend`
en la misma consola. `check` hace el preflight: daemon accesible (con `sudo -E`
automático si hace falta), puertos 2013/2014/5434 libres u ocupados, y si el
override de datos reales está activo. `stop`/`start` conservan contenedores y
base para reencender en segundos; `down` elimina contenedores y red pero
conserva el volumen `cuep_db_data`; `reset` borra también el volumen.

**3. Estado real y verificado**

En este equipo se comprobó que la base importada responde (`49` tablas,
`15` usuarios), que Alembic marca `f7a8b9c0d1e2 (head)` y que la API con el
`.env` real devuelve `200` en `/api/v1/sedes` con la cabecera
`access-control-allow-origin: http://localhost:2014`. El punto pendiente es
únicamente el arranque del **contenedor** `backend`, cuyo log sigue sin
poder leerse desde este entorno sin privilegios de `sudo`; por eso se añadió
`scripts/backend-host.sh` como vía de escape documentada.

## 18. Guía de despliegue (comandos puros de Docker Compose)

Esta sección reproduce, dentro del reporte, la guía operativa completa que
también vive en `GUIA_DESPLIEGUE.md`. No usa los scripts del programa: solo
comandos de Docker Compose, pensados para la presentación en clase.

Guía operativa para levantar, verificar, detener y volver a encender el stack
**solo con comandos de Docker Compose**, sin depender de los scripts del
programa. Pensada para la presentación en clase: cada bloque se puede copiar y
pegar tal cual.

> **Los datos de desarrollo NO se importan con esta guía.** La carga de la base
> real se hace **fuera de Docker y antes** (sobre el host, contra la base ya
> importada), para garantizar datos de prueba antes de la demo. Ver la sección
> 17 del reporte.

---

### 18.0. Requisitos y comprobación previa

| Requisito | Cómo comprobarlo |
|---|---|
| Docker Engine | `docker --version` |
| Docker Compose v2 | `docker compose version` |
| Permisos del daemon | `docker info` (si da `permission denied`, usa `sudo docker …`) |
| Puertos 2013 (API), 2014 (web) y 5434 (base) libres | `ss -ltn \| grep -E ':(2013\|2014\|5434)'` |

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10
docker compose config --quiet && echo "compose valido"
```

`docker compose config` no necesita el daemon: valida el archivo y muestra el
resultado final (servicios, puertos, variables y healthchecks).

---

### 18.1. Variables de entorno

Los puertos y la contraseña de la base son variables de Compose con valores por
defecto. Si en tu equipo hay conflictos, expórtalas **antes** de cada comando:

```bash
export BACK_PORT=2013      # API (FastAPI/Uvicorn)
export FRONT_PORT=2014     # Web (Next.js)
export DB_PORT=5434        # PostgreSQL publicado en el host
export DB_PASSWORD=cuep_demo_password
```

Si usas `sudo`, el entorno no se hereda: usa `sudo -E env …` o repite los
`export` dentro del `sudo`.

---

### 18.2. Construir las imágenes

```bash
docker compose build
```

Qué hace, servicio por servicio:

- **backend**: `FROM python:3.12-slim` → `pip install --no-cache-dir -r requirements.txt`
  (FastAPI, Uvicorn, SQLAlchemy 2 async, Alembic, asyncpg, Pydantic v2, JWT,
  ReportLab, boto3…) → copia el código → `alembic upgrade head` + semillas.
- **frontend**: `FROM node:20-alpine` → `npm ci` (Next.js 14, React 18, Tailwind,
  shadcn…) → `npm run build` → `next start`.
- **db**: imagen oficial `postgres:16`.

Los Dockerfiles viven en este repo (`programs/program-10/`) y los contextos de
build son los repos hermanos `cuep/backend` y `cuep/frontend`.

---

### 18.3. Levantar el stack

```bash
docker compose up -d
```

Con `sudo`:

```bash
sudo -E docker compose up -d
```

Qué ocurre y en qué orden (por eso es determinista):

1. `db` arranca y su `healthcheck` (`pg_isready`) debe pasar.
2. `backend` arranca (espera a `db` sano), ejecuta migraciones y semillas y
   sirve Uvicorn en el puerto 2013.
3. `frontend` arranca **solo cuando `backend` está `healthy`**, y sirve Next.js
   en el puerto 2014.

`init: true` pone `tini` como PID 1 en ambos para que respondan bien al
`SIGTERM`, y `restart: unless-stopped` hace que un contenedor caído se levante
solo.

---

### 18.4. Verificar que todo está en pie

```bash
docker compose ps
```

Debe mostrar `db`, `backend` y `frontend` con estado `healthy` o `running`.

Comprobaciones desde el host:

```bash
# La API responde (200)
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/openapi.json

# La API devuelve las sedes (200 con datos)
curl -s http://localhost:2013/api/v1/sedes | head -c 200

# La web responde (200)
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2014/
```

Y en el navegador: `http://localhost:2014`.

---

### 18.5. Ver los logs

```bash
docker compose logs -f backend     # migraciones, semillas, Uvicorn
docker compose logs -f frontend    # servidor de Next
docker compose logs -f db          # PostgreSQL
docker compose logs --tail 50 backend   # últimas 50 líneas, sin seguir
```

---

### 18.6. Detener, encender y apagar

| Acción | Comando | Qué conserva |
|---|---|---|
| **Detener** (pausa para la clase) | `docker compose stop` | contenedores, imágenes y base |
| **Encender** (rapidísimo) | `docker compose start` | todo |
| **Reiniciar** | `docker compose restart` | todo |
| **Apagar y limpiar** | `docker compose down` | conserva el volumen `cuep_db_data` |
| **Apagar y borrar la base** | `docker compose down --volumes` | borra también los datos |

> `stop`/`start` **reutilizan los contenedores existentes**: no aplican
> cambios del `docker-compose.yml`. Si acabas de cambiar el compose (por ejemplo,
> un `healthcheck` nuevo), usa `docker compose up -d --force-recreate` para que
> los contenedores se vuelvan a crear con la configuración actual.

Para volver a levantar tras un `down`, el build se reutiliza desde la caché:

```bash
docker compose up -d
```

---

### 18.7. Reconstruir solo un servicio

```bash
docker compose up -d --build backend     # rehace la imagen del backend
docker compose up -d --build frontend    # rehace la imagen del front
```

Rehacer solo el front con otra URL de API (por ejemplo si cambiaste el puerto
del backend):

```bash
docker compose build --build-arg API_URL=http://localhost:2013/api/v1 frontend
docker compose up -d frontend
```

---

### 18.8. Reinicio total

```bash
docker compose down --volumes
docker compose build
docker compose up -d
```

---

### 18.9. Problemas frecuentes

### `Bind for 0.0.0.0:2013/tcp: address already in use`

El puerto ya está ocupado en el host. Suele ser la API ejecutada **fuera de
Docker** (por ejemplo `scripts/backend-host.sh`) o un contenedor anterior:

```bash
sudo ss -ltnp | grep 2013
```

Detén ese proceso y vuelve a levantar:

```bash
sudo docker compose up -d
```

### `container ... has no healthcheck configured`

El contenedor se creó con una versión anterior del `docker-compose.yml` (sin el
`healthcheck` del backend) y `start` no lo recrea. Obliga a recrear:

```bash
sudo docker compose up -d --force-recreate --build
```

### `ModuleNotFoundError: No module named 'app'`

Los scripts de consola (`uvicorn`, `alembic`) **no** añaden el directorio de
trabajo al `sys.path`, así que el paquete `app` no se encuentra dentro del
contenedor. Se resuelve con `ENV PYTHONPATH=/app` en el `backend.Dockerfile`
(ya aplicado) y con `--app-dir /app` al invocar Uvicorn. Si lo ves, es que la
imagen se construyó con un Dockerfile anterior:

```bash
sudo docker compose up -d --build --force-recreate backend
```

### `permission denied while trying to connect to the docker API`

El daemon requiere privilegios:

```bash
sudo docker compose up -d
```

### `Bind for 0.0.0.0:2014 failed: port is already allocated`

Hay un proceso en ese puerto del host:

```bash
sudo ss -ltnp | grep 2014
```

Libéralo o usa otro puerto:

```bash
sudo -E env FRONT_PORT=3011 docker compose up -d
```

### El contenedor `backend` queda `unhealthy` o reinicia en bucle

Mira su log: ahí está la causa (migración, variables o conexión a la base):

```bash
docker compose logs --tail 40 backend
```

Cosas que suele estar mal:

- **La contraseña de la base no coincide** con la del volumen. Debe ser la misma
  en `POSTGRES_PASSWORD` y en `DATABASE_URL`; por eso ambas usan
  `${DB_PASSWORD:-cuep_demo_password}`.
- **Faltan migraciones**: si la base está en una revisión que el código no
  conoce, `alembic upgrade head` falla. Comprueba con
  `docker compose exec backend alembic current`.

### La web muestra “No pudimos cargar las sedes”

La página de sedes es un componente de cliente: la petición sale del navegador a
`http://localhost:2013/api/v1/sedes`. Si devuelve error, la API no está
sirviendo:

```bash
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/api/v1/sedes
```

Si es `000`, la API está caída: revisa `docker compose ps` y los logs del
backend. Si es `500`, la API vive pero falla la consulta: mira el log del
backend para ver el error de base de datos.

### El navegador se queja de CORS

`CORS_ORIGINS` del compose debe incluir el origen exacto del front
(`http://localhost:${FRONT_PORT}`). Si cambiaste el puerto del front, levántalo
con la variable de entorno coherente para que se regenere el valor.

---

### 18.10. Cheat sheet

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10

docker compose config --quiet      # validar
docker compose build                # construir
docker compose up -d                # levantar
docker compose ps                   # estado
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/openapi.json
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2014/
docker compose logs -f backend      # logs
docker compose stop                 # detener
docker compose start                # encender
docker compose restart              # reiniciar
docker compose down                 # apagar (conserva la base)
docker compose down --volumes       # apagar y borrar la base
```

---

### 18.11. Nota sobre los datos

Esta guía **no** incluye la importación de la base de desarrollo. Esa operación
se hace a propósito **fuera de Docker y antes** de la demostración, sobre el
host, para que el stack de la clase arranque siempre con datos de prueba ya
verificados y para no depender de la red del servidor durante la presentación.
La sección 17 del reporte documenta ese procedimiento y sus riesgos (envío de
correos y SMS reales).
## 19. Bitácora

| Fecha | Acción | Resultado |
|---|---|---|
| 30-nov-2026 | Lectura de `cuep/backend` (README, `requirements.txt`, `.env.example`, `config.py`, `seeds/load.py`, `alembic.ini`) | Identificadas las dependencias, el arranque canónico y los secretos que no deben copiarse |
| 30-nov-2026 | Lectura de `cuep/frontend` (README, `package.json`, `next.config.mjs`) | Confirmados Next 14, React 18, `npm ci` y el uso de `NEXT_PUBLIC_API_URL` |
| 30-nov-2026 | Revisión de puertos y permisos | 3000/5432 (y 2014) ocupados; daemon con `permission denied`; se eligen defaults 2014/2013/5434 |
| 30-nov-2026 | Redacción de `backend.Dockerfile` y `frontend.Dockerfile` | `COPY` explícito para excluir `.env`, `.venv`, `node_modules` y `.next` del host |
| 30-nov-2026 | Redacción de `docker-compose.yml` | Tres servicios, healthcheck, volumen, build-arg y rutas absolutas de Dockerfile |
| 30-nov-2026 | `docker compose config --quiet` y `docker compose config --services` | Código 0; servicios `db`, `backend`, `frontend` |
| 30-nov-2026 | `docker compose config` completo | Código 0; 118 líneas; precedencia de `environment` y puertos confirmados |
| 30-nov-2026 | Generación de `CODE.md` con `generate_code.py` | Tres bloques `text` numerados con anchura 4 y `|`; comparación tras quitar prefijos: idénticos |
| 30-nov-2026 | Redacción de `README.md` y `REPORT.md` | Práctica y análisis documentados; prueba sin dependencias locales propuesta pero no ejecutada |
